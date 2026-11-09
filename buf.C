// Minirel buffer manager.
// CS 564 Stage 3 - Group G2
// Tianyi Chen   | NetID: tchen532 | Email: tchen532@wisc.edu
// Hua Zhou      | NetID: hzhou397 | Email: hzhou397@wisc.edu
// Tianrui Shang | NetID: tshang7  | Email: tshang7@wisc.edu
// Part A: page access, pinning, allocation, file flushing, and cleanup.
// Part B: Standard Clock by default; -DENHANCED_CLOCK selects Enhanced Clock.
// Description: Manages cached database pages, pinning, dirty-page writeback, and page replacement.

#include <memory.h>
#include <unistd.h>
#include <errno.h>
#include <stdlib.h>
#include <fcntl.h>
#include <iostream>
#include <stdio.h>
#include "page.h"
#include "buf.h"

#define ASSERT(c)  { if (!(c)) { \
		       cerr << "At line " << __LINE__ << ":" << endl << "  "; \
                       cerr << "This condition should hold: " #c << endl; \
                       exit(1); \
		     } \
                   }

//----------------------------------------
// Constructor of the class BufMgr
//----------------------------------------

BufMgr::BufMgr(const int bufs)
{
    numBufs = bufs;

    bufTable = new BufDesc[bufs];
    memset(bufTable, 0, bufs * sizeof(BufDesc));
    for (int i = 0; i < bufs; i++) 
    {
        bufTable[i].frameNo = i;
        bufTable[i].valid = false;
    }

    bufPool = new Page[bufs];
    memset(bufPool, 0, bufs * sizeof(Page));

    int htsize = ((((int) (bufs * 1.2))*2)/2)+1;
    hashTable = new BufHashTbl (htsize);  // allocate the buffer hash table

    clockHand = bufs - 1;
}


// Flush valid dirty pages and release the hash table and buffer arrays.
// Report write failures with Error because a destructor cannot return Status.
BufMgr::~BufMgr() {

    // flush out all unwritten pages
    for (int i = 0; i < numBufs; i++) 
    {
        BufDesc* tmpbuf = &bufTable[i];
        if (tmpbuf->valid == true && tmpbuf->dirty == true) {

#ifdef DEBUGBUF
            cout << "flushing page " << tmpbuf->pageNo
                 << " from frame " << i << endl;
#endif

            Status status = tmpbuf->file->writePage(tmpbuf->pageNo,
                                                   &(bufPool[i]));
            if (status == OK)
                bufStats.diskwrites++;
            else {
                Error error;
                error.print(status);
            }
        }
    }

    delete hashTable;
    delete [] bufTable;
    delete [] bufPool;
}


// Return a reusable frame in frame, using the selected replacement policy.
// Skip pinned pages, write dirty victims before removing their hash entries,
// and leave frame unchanged on failure. Only successful writebacks are counted.
const Status BufMgr::allocBuf(int & frame)
{
    if (numBufs <= 0)
        return BUFFEREXCEEDED;

    int victim = -1;

#ifdef ENHANCED_CLOCK
    // Enhanced Pass 1 starts at the current clock hand, as specified.
    // Keep the provided constructor's initial hand and inspect it first.
    // A complete Pass 2 clears reference bits. A second pair of passes then
    // finds a victim if any frame is unpinned: at most four complete sweeps.
    for (int round = 0; round < 2 && victim == -1; ++round) {
        bool hasUnpinned = false;

        // Pass 1: prefer an unused frame or an unpinned (0,0) page.
        // Do not clear reference bits in this pass.
        for (int scanned = 0; scanned < numBufs; ++scanned) {
            const BufDesc& desc = bufTable[clockHand];
            if (!desc.valid ||
                (desc.pinCnt == 0 && !desc.refbit && !desc.dirty)) {
                victim = clockHand;
                break;
            }
            if (desc.pinCnt == 0)
                hasUnpinned = true;
            advanceClock();
        }
        if (victim != -1)
            break;
        if (!hasUnpinned)
            return BUFFEREXCEEDED;

        // Pass 2: test the existing (refbit,dirty) pair for (0,1), THEN
        // clear refbit on skipped frames. A (1,1) page gets a second chance.
        // A full sweep returns the hand to this pass's starting position.
        for (int scanned = 0; scanned < numBufs; ++scanned) {
            BufDesc& desc = bufTable[clockHand];
            if (desc.pinCnt == 0 && !desc.refbit && desc.dirty) {
                victim = clockHand;
                break;
            }
            desc.refbit = false;
            advanceClock();
        }
    }
#else
    // The first sweep gives referenced pages a second chance. If a free
    // frame exists, the second sweep must find one; otherwise all are pinned.
    for (int round = 0; round < 2 && victim == -1; ++round) {
        for (int scanned = 0; scanned < numBufs; ++scanned) {
            advanceClock();
            BufDesc& desc = bufTable[clockHand];
            if (!desc.valid) {
                victim = clockHand;
                break;
            }
            if (desc.refbit) {
                desc.refbit = false;
                continue;
            }
            if (desc.pinCnt == 0) {
                victim = clockHand;
                break;
            }
        }
    }
#endif

    if (victim == -1)
        return BUFFEREXCEEDED;

    // Shared eviction path: preserve the old page and mapping if writeback
    // fails, so the caller can retry without losing dirty data.
    BufDesc& desc = bufTable[victim];
    if (desc.valid) {
        if (desc.dirty) {
            Status status = desc.file->writePage(desc.pageNo, &bufPool[victim]);
            if (status != OK)
                return status;
            ++bufStats.diskwrites;
            desc.dirty = false;
        }
        Status status = hashTable->remove(desc.file, desc.pageNo);
        if (status != OK)
            return status;
    }
    desc.Clear();
    // The supplied Clear() does not reset refbit.
    desc.refbit = false;
    frame = victim;
    return OK;
}

	
// Return the requested page pinned in memory; set page only on success.
// Hits update refbit/pinCnt; misses propagate allocator, I/O, and hash errors.
const Status BufMgr::readPage(File* file, const int PageNo, Page*& page)
{
    page = NULL;
    if (file == NULL)
        return BADFILEPTR;
    if (PageNo < 1)
        return BADPAGENO;

    bufStats.accesses++;
    int frame;
    Status status = hashTable->lookup(file, PageNo, frame);
    if (status == OK) {
        BufDesc& desc = bufTable[frame];
        desc.refbit = true;
        desc.pinCnt++;
        page = &bufPool[frame];
        return OK;
    }
    if (status != HASHNOTFOUND)
        return status;

    status = allocBuf(frame);
    if (status != OK)
        return status;

    status = file->readPage(PageNo, &bufPool[frame]);
    if (status != OK)
        return status;
    bufStats.diskreads++;

    status = hashTable->insert(file, PageNo, frame);
    if (status != OK)
        return status;

    bufTable[frame].Set(file, PageNo);
    page = &bufPool[frame];
    return OK;
}


// Release one pin, retaining dirty=true until the page has been written.
// Return HASHNOTFOUND for a missing page or PAGENOTPINNED at pinCnt == 0.
const Status BufMgr::unPinPage(File* file, const int PageNo,
                              const bool dirty)
{
    if (file == NULL)
        return BADFILEPTR;

    int frame;
    Status status = hashTable->lookup(file, PageNo, frame);
    if (status != OK)
        return status;

    BufDesc& desc = bufTable[frame];
    if (desc.pinCnt == 0)
        return PAGENOTPINNED;

    desc.pinCnt--;
    desc.dirty = desc.dirty || dirty;
    return OK;
}

// Allocate a disk page and return its number and a pinned, zeroed buffer frame.
// Leave outputs unset on failure and return the original I/O/allocator/hash error.
const Status BufMgr::allocPage(File* file, int& pageNo, Page*& page)
{
    page = NULL;
    pageNo = -1;
    if (file == NULL)
        return BADFILEPTR;

    bufStats.accesses++;
    int newPageNo;
    Status status = file->allocatePage(newPageNo);
    if (status != OK)
        return status;
    // BufStats counts disk allocations as reads.
    bufStats.diskreads++;

    int frame;
    status = allocBuf(frame);
    if (status != OK) {
        // The I/O layer can reclaim all but the file's first user page.
        // Preserve the original failure if reclamation is not possible.
        file->disposePage(newPageNo);
        return status;
    }

    status = hashTable->insert(file, newPageNo, frame);
    if (status != OK) {
        file->disposePage(newPageNo);
        return status;
    }

    memset(&bufPool[frame], 0, sizeof(Page));
    bufTable[frame].Set(file, newPageNo);
    // Reused disk pages may contain free-list metadata. Persist the empty
    // buffer even if the caller makes no changes before unpinning it.
    bufTable[frame].dirty = true;
    pageNo = newPageNo;
    page = &bufPool[frame];
    return OK;
}

// Dispose an unpinned page. Preserve cached data if the disk operation fails.
// Return PAGEPINNED for a pinned resident page; propagate I/O/hash errors.
const Status BufMgr::disposePage(File* file, const int pageNo)
{
    if (file == NULL)
        return BADFILEPTR;
    if (pageNo < 1)
        return BADPAGENO;

    int frame = -1;
    Status lookup = hashTable->lookup(file, pageNo, frame);
    if (lookup != OK && lookup != HASHNOTFOUND)
        return lookup;
    if (lookup == OK) {
        if (!bufTable[frame].valid)
            return BADBUFFER;
        if (bufTable[frame].pinCnt > 0)
            return PAGEPINNED;
    }

    Status status = file->disposePage(pageNo);
    if (status != OK)
        return status;

    if (lookup == OK) {
        status = hashTable->remove(file, pageNo);
        if (status != OK)
            return status;
        bufTable[frame].Clear();
        bufTable[frame].refbit = false;
    }
    return OK;
}


// Flush/remove this file's cached pages, returning PAGEPINNED before any
// changes if a page is pinned. Retain a frame when its write/removal fails.
const Status BufMgr::flushFile(const File* file)
{
    if (file == NULL)
        return BADFILEPTR;

    // Preflight the whole file so a pinned page cannot cause a partial flush.
    for (int i = 0; i < numBufs; i++) {
        const BufDesc& desc = bufTable[i];
        if (desc.file == file) {
            if (!desc.valid)
                return BADBUFFER;
            if (desc.pinCnt > 0)
                return PAGEPINNED;
        }
    }

    for (int i = 0; i < numBufs; i++) {
        BufDesc& desc = bufTable[i];
        if (!desc.valid || desc.file != file)
            continue;

        if (desc.dirty) {
            Status status = desc.file->writePage(desc.pageNo, &bufPool[i]);
            if (status != OK)
                return status;
            desc.dirty = false;
            bufStats.diskwrites++;
        }

        Status status = hashTable->remove(file, desc.pageNo);
        if (status != OK)
            return status;

        desc.Clear();
        // The provided Clear() does not reset refbit.
        desc.refbit = false;
    }
    return OK;
}


void BufMgr::printSelf(void) 
{
    BufDesc* tmpbuf;
  
    cout << endl << "Print buffer...\n";
    for (int i=0; i<numBufs; i++) {
        tmpbuf = &(bufTable[i]);
        cout << i << "\t" << (char*)(&bufPool[i]) 
             << "\tpinCnt: " << tmpbuf->pinCnt;
    
        if (tmpbuf->valid == true)
            cout << "\tvalid\n";
        cout << endl;
    };
}


