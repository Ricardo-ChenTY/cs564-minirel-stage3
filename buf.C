// Minirel buffer manager.
// Part A: page access, pinning, allocation, file flushing, and cleanup.
// Part B supplies the replacement policies in allocBuf().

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


const Status BufMgr::allocBuf(int & frame) 
{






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

const Status BufMgr::disposePage(File* file, const int pageNo) 
{
    // see if it is in the buffer pool
    Status status = OK;
    int frameNo = 0;
    status = hashTable->lookup(file, pageNo, frameNo);
    if (status == OK)
    {
        // clear the page
        bufTable[frameNo].Clear();
    }
    status = hashTable->remove(file, pageNo);

    // deallocate it in the file
    return file->disposePage(pageNo);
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


