// Part C reproducible policy and persistence tests.
// Group G2: Tianyi Chen (tchen532), Hua Zhou (hzhou397),
// Tianrui Shang (NetID pending).
#include <iostream>
#include <vector>
#include <string>
#include <cstring>
#include <cstdlib>
#include "page.h"

#include "db.h"
// Test-only access to descriptor state. Production headers remain unchanged.
#define private public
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
                ok(manager.allocPage(file, pages[i], page));
                std::memset(page, 0, sizeof(Page));
                ok(manager.unPinPage(file, pages[i], false));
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
                    for (int step = 1; step <= 3; ++step) {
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
int main() {
    apiTests();
    policyTests();
    const char* names[] = {"sequential", "hot", "scan_pollution", "mixed"};
    for (int capacity = 4; capacity <= 16; capacity *= 2)
        for (int i = 0; i < 4; ++i) workload(names[i], capacity);
    std::cerr << "PART C PASSED" << std::endl;
}
