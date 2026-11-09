// Part C reproducible policy and persistence tests.
// Group G2: Tianyi Chen (tchen532), Hua Zhou (hzhou397),
// Tianrui Shang (tshang7).
#include <iostream>
#include <vector>
#include <string>
#include <cstring>
#include <cstdlib>
#include "page.h"

// Test-only access for descriptor setup and file-descriptor error injection.
// Production headers remain unchanged.
#define private public
#include "db.h"
#include "buf.h"
#undef private

BufMgr* bufMgr = NULL;
void check(bool condition, const char* message) {
    if (!condition) { std::cerr << "FAIL: " << message << std::endl; std::exit(2); }
}
void ok(Status status) { check(status == OK, "unexpected status"); }

// Check every hand position and every valid ref/dirty/pin combination in
// three frames against the assignment's pass rules.
void policyTests() {
    int cases = 0;
    for (int hand = 0; hand < 3; ++hand) {
        for (int state = 0; state < 512; ++state) {
            DB db;
            BufMgr manager(3);
            bufMgr = &manager;
            File* file;
            ok(db.createFile("policy.db")); ok(db.openFile("policy.db", file));
            int pages[3];
            for (int i = 0; i < 3; ++i) {
                Page* page;
                int pageNo, frame;
                ok(manager.allocPage(file, pageNo, page));
                std::memset(page, 0, sizeof(Page));
                ok(manager.unPinPage(file, pageNo, false));
                ok(manager.hashTable->lookup(file, pageNo, frame));
                pages[frame] = pageNo;
            }
            bool refs[3], dirty[3], pinned[3];
            int encoded = state;
            for (int i = 0; i < 3; ++i) {
                int bits = encoded % 8; encoded /= 8;
                refs[i] = bits & 1; dirty[i] = bits & 2; pinned[i] = bits & 4;
                manager.bufTable[i].refbit = refs[i];
                manager.bufTable[i].dirty = dirty[i];
                manager.bufTable[i].pinCnt = pinned[i] ? 1 : 0;
            }
            manager.clockHand = hand;
            int expected = -1;
#ifdef ENHANCED_CLOCK
            for (int round = 0; round < 2 && expected < 0; ++round) {
                for (int pass = 0; pass < 2 && expected < 0; ++pass) {
                    for (int step = 0; step < 3; ++step) {
                        int i = (hand + step) % 3;
                        if (!pinned[i] && !refs[i] && dirty[i] == (pass == 1)) {
                            expected = i; break;
                        }
                        if (pass == 1) refs[i] = false;
                    }
                }
            }
#else
            for (int step = 1; step <= 6; ++step) {
                int i = (hand + step) % 3;
                if (refs[i]) { refs[i] = false; continue; }
                if (!pinned[i]) { expected = i; break; }
            }
#endif
            manager.clearBufStats();
            int actual = -1;
            Status status = manager.allocBuf(actual);
            check(status == (expected < 0 ? BUFFEREXCEEDED : OK), "allocation status");
            check(actual == expected, "victim order");
            if (actual >= 0) {
                check(manager.getBufStats().diskwrites == (dirty[actual] ? 1 : 0),
                      "victim write count");
                int frame;
                check(manager.hashTable->lookup(file, pages[actual], frame) == HASHNOTFOUND,
                      "old mapping removed");
                for (int i = 0; i < 3; ++i) {
                    if (i != actual) check(manager.bufTable[i].refbit == refs[i], "reference bits");
                }
            }
            for (int i = 0; i < 3; ++i) manager.bufTable[i].pinCnt = 0;
            ok(manager.flushFile(file)); ok(db.closeFile(file)); ok(db.destroyFile("policy.db"));
            bufMgr = NULL;
            ++cases;
        }
    }
    std::cerr << "Policy states passed: " << cases << std::endl;
}

// A direct regression for the PDF's current-hand starting point. With every
// frame eligible, each hand value must select itself in Enhanced Clock.
// Standard Clock retains its advance-before-inspection convention.
void handStartTests() {
    for (int hand = 0; hand < 3; ++hand) {
        DB db;
        BufMgr manager(3);
        bufMgr = &manager;
        File* file;
        ok(db.createFile("hand.db")); ok(db.openFile("hand.db", file));
        for (int i = 0; i < 3; ++i) {
            int pageNo;
            Page* page;
            ok(manager.allocPage(file, pageNo, page));
            ok(manager.unPinPage(file, pageNo, true));
        }
        for (int i = 0; i < 3; ++i) {
            BufDesc& desc = manager.bufTable[i];
            ok(file->writePage(desc.pageNo, &manager.bufPool[i]));
            desc.dirty = false;
            desc.refbit = false;
        }
        manager.clockHand = hand;
        int victim = -1;
        ok(manager.allocBuf(victim));
#ifdef ENHANCED_CLOCK
        check(victim == hand, "Enhanced Clock must start at the current hand");
#else
        check(victim == (hand + 1) % 3, "Standard Clock advances before inspection");
#endif
        ok(manager.flushFile(file)); ok(db.closeFile(file)); ok(db.destroyFile("hand.db"));
        bufMgr = NULL;
    }
    std::cerr << "Clock-hand start checks passed: 3" << std::endl;
}

// Exercise the public API and compare every read and final disk page to
// a separate integer-version oracle. Setup I/O is excluded from measurements.
void workload(const std::string& name, int capacity) {
    DB db;
    BufMgr manager(capacity); bufMgr = &manager;
    File* file;
    ok(db.createFile("workload.db")); ok(db.openFile("workload.db", file));
    const int count = 64;
    std::vector<int> pages(count), versions(count, 0);
    for (int i = 0; i < count; ++i) {
        Page* page;
        ok(manager.allocPage(file, pages[i], page));
        std::memset(page, 0, sizeof(Page));
        ok(manager.unPinPage(file, pages[i], true));
    }
    ok(manager.flushFile(file)); manager.clearBufStats();
    unsigned random = 564;
    for (int step = 0; step < 12000; ++step) {
        random = random * 1664525u + 1013904223u;
        int index;
        if (name == "sequential") index = step % count;
        else if (name == "hot") index = step % 4;
        else if (name == "scan_pollution") index = step % 5 == 0 ? (step / 5) % count : step % 4;
        else index = (random >> 16) % count;
        bool write = name != "sequential" && step % 3 == 0;
        Page* page;
        ok(manager.readPage(file, pages[index], page));
        int value; std::memcpy(&value, page, sizeof(value));
        check(value == versions[index], "read data oracle");
        if (write) { ++versions[index]; std::memcpy(page, &versions[index], sizeof(int)); }
        ok(manager.unPinPage(file, pages[index], write));
    }
    BufStats before = manager.getBufStats();
    ok(manager.flushFile(file));
    BufStats after = manager.getBufStats();
    for (int i = 0; i < count; ++i) {
        Page page; ok(file->readPage(pages[i], &page));
        int value; std::memcpy(&value, &page, sizeof(value));
        check(value == versions[i], "final disk oracle");
    }
#ifdef ENHANCED_CLOCK
    const char* policy = "enhanced";
#else
    const char* policy = "standard";
#endif
    std::cout << policy << "," << name << "," << capacity << "," << before.accesses
              << "," << before.diskreads << "," << before.diskwrites << ","
              << after.diskwrites << std::endl;
    ok(db.closeFile(file)); ok(db.destroyFile("workload.db")); bufMgr = NULL;
}
// Public API checks for pin protection, dirty retention and failure recovery.
void apiTests() {
    DB db;
    BufMgr manager(1); bufMgr = &manager;
    File* file;
    ok(db.createFile("api.db")); ok(db.openFile("api.db", file));
    int first, second; Page* page;
    ok(manager.allocPage(file, first, page));
    int value = 564; std::memcpy(page, &value, sizeof(value));
    Page* again;
    ok(manager.readPage(file, first, again));
    check(page == again, "cache hit pointer");
    ok(manager.unPinPage(file, first, true));
    check(manager.flushFile(file) == PAGEPINNED, "pinned flush");
    ok(file->allocatePage(second));
    check(manager.readPage(file, second, again) == BUFFEREXCEEDED, "all pinned");
    ok(manager.unPinPage(file, first, false));
    check(manager.unPinPage(file, first, false) == PAGENOTPINNED, "double unpin");
    ok(manager.readPage(file, second, again));
    ok(manager.unPinPage(file, second, false));
    check(manager.unPinPage(file, first, false) == HASHNOTFOUND, "evicted mapping");
    ok(manager.readPage(file, first, again));
    int actual; std::memcpy(&actual, again, sizeof(actual));
    check(actual == value, "dirty retained across clean unpin");
    ok(manager.unPinPage(file, first, false));
    ok(manager.flushFile(file));
    ok(db.closeFile(file)); ok(db.destroyFile("api.db")); bufMgr = NULL;
    std::cerr << "Public API checks passed" << std::endl;
}

// Check deletion failures without losing dirty data, successful reuse, and
// rejection of pinned or invalid pages. Each scenario uses a fresh file.
void disposalTests() {
    for (int scenario = 0; scenario < 7; ++scenario) {
        DB db;
        BufMgr manager(3); bufMgr = &manager;
        File* file;
        ok(db.createFile("dispose.db")); ok(db.openFile("dispose.db", file));
        int first, second, frame;
        Page* page;
        int firstValue = 564, secondValue = 777;
        ok(manager.allocPage(file, first, page));
        std::memcpy(page, &firstValue, sizeof firstValue);
        ok(manager.unPinPage(file, first, true));
        ok(manager.allocPage(file, second, page));
        std::memcpy(page, &secondValue, sizeof secondValue);
        ok(manager.unPinPage(file, second, true));
        ok(manager.hashTable->lookup(file, second, frame));

        if (scenario == 0) {
            check(manager.disposePage(NULL, second) == BADFILEPTR, "dispose null file");
            check(manager.disposePage(file, 0) == BADPAGENO, "dispose page zero");
            check(manager.disposePage(file, -1) == BADPAGENO, "dispose negative page");
        } else if (scenario == 1) {
            ok(manager.readPage(file, second, page));
            check(manager.disposePage(file, second) == PAGEPINNED, "dispose pinned page");
            int mapped = -1;
            ok(manager.hashTable->lookup(file, second, mapped));
            check(mapped == frame && manager.bufTable[frame].pinCnt == 1,
                  "pinned disposal preserves ownership");
            ok(manager.unPinPage(file, second, false));
        } else if (scenario == 2) {
            check(manager.disposePage(file, first) == BADPAGENO, "first user page cannot be disposed");
            ok(manager.readPage(file, first, page));
            int actual; std::memcpy(&actual, page, sizeof actual);
            check(actual == firstValue, "rejected disposal retains dirty data");
            ok(manager.unPinPage(file, first, false));
        } else if (scenario == 3) {
            const int descriptor = file->unixFile;
            file->unixFile = -1;
            Status status = manager.disposePage(file, second);
            file->unixFile = descriptor;
            check(status == UNIXERR, "disposal returns injected I/O failure");
            int mapped = -1;
            ok(manager.hashTable->lookup(file, second, mapped));
            check(mapped == frame && manager.bufTable[frame].dirty,
                  "I/O failure preserves dirty mapping");
            ok(manager.readPage(file, second, page));
            int actual; std::memcpy(&actual, page, sizeof actual);
            check(actual == secondValue, "I/O failure retains dirty contents");
            ok(manager.unPinPage(file, second, false));
        } else if (scenario == 4 || scenario == 5) {
            if (scenario == 5) ok(manager.flushFile(file)); // Nonresident disposal.
            const int writesBefore = manager.getBufStats().diskwrites;
            ok(manager.disposePage(file, second));
            int mapped = -1;
            check(manager.hashTable->lookup(file, second, mapped) == HASHNOTFOUND,
                  "successful disposal removes mapping");
            check(manager.getBufStats().diskwrites == writesBefore,
                  "discarded page is not needlessly written back");
            if (scenario == 4)
                check(!manager.bufTable[frame].valid && !manager.bufTable[frame].refbit,
                      "disposed frame metadata cleared");
            int reused;
            ok(manager.allocPage(file, reused, page));
            check(reused == second, "disposed page returns to free list");
            Page zero; std::memset(&zero, 0, sizeof zero);
            check(std::memcmp(page, &zero, sizeof zero) == 0, "reused page starts empty");
            ok(manager.unPinPage(file, reused, false));
            ok(manager.flushFile(file));
            Page persisted; ok(file->readPage(reused, &persisted));
            check(std::memcmp(&persisted, &zero, sizeof zero) == 0,
                  "zeroed reused page persists after clean unpin");
            secondValue = 0;
        } else {
            manager.bufTable[frame].valid = false;
            Status status = manager.disposePage(file, second);
            manager.bufTable[frame].valid = true;
            check(status == BADBUFFER, "dispose inconsistent descriptor");
        }

        ok(manager.flushFile(file));
        Page persisted;
        int actual;
        ok(file->readPage(first, &persisted));
        std::memcpy(&actual, &persisted, sizeof actual);
        check(actual == firstValue, "first page persisted after disposal scenario");
        ok(file->readPage(second, &persisted));
        std::memcpy(&actual, &persisted, sizeof actual);
        check(actual == secondValue, "second page persisted after disposal scenario");
        ok(db.closeFile(file)); ok(db.destroyFile("dispose.db")); bufMgr = NULL;
    }
    std::cerr << "Disposal scenarios passed: 7" << std::endl;
}

int main() {
    apiTests();
    handStartTests();
    disposalTests();
    policyTests();
    const char* names[] = {"sequential", "hot", "scan_pollution", "mixed"};
    for (int capacity = 4; capacity <= 16; capacity *= 2)
        for (int i = 0; i < 4; ++i) workload(names[i], capacity);
    std::cerr << "PART C PASSED" << std::endl;
}
