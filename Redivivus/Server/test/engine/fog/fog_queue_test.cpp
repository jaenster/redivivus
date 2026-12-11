// Redivivus' own code, not recovered from any Blizzard binary.
//
// Fog's message queue (Src/D2QSQueue.cpp), the inbound queue of a QServer socket, on a queue the
// case makes itself: no socket, no thread. EnqueueMessage copies a message behind an 8-byte header
// (002ed0e7); D2QSQueueDequeue hands them out in order and drops one longer than the caller's
// buffer, setting bOverflow (002ed19e). Pure: no tables.
#include "Source/Fog/Src/D2QSQueue.h"
#include "Source/Fog/D2QSSocketStrc.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <stdint.h>
#include <string.h>

namespace {

namespace Queue = Fog::Src::D2QSQueue;

// The queue is packed with its lock after the 4-byte bOverflow: placed that far into 8-aligned
// storage, the lock is 8-aligned on a 64-bit target as well.
const size_t kLockShift = sizeof(int32_t);

struct OwnQueue {
    uint64_t aStorage[(sizeof(D2QSQueueStrc) + kLockShift) / sizeof(uint64_t) + 1];
    D2QSQueueStrc * pQueue;

    OwnQueue() {
        memset(aStorage, 0xcd, sizeof(aStorage));
        pQueue = (D2QSQueueStrc *)((char *)aStorage + kLockShift);
        Queue::Init(pQueue);
    }
    ~OwnQueue() { Queue::Free(pQueue); }

    D2QSQueueEntryStrc * Head() const { D2QSQueueEntryStrc * p; memcpy(&p, (const char *)pQueue + offsetof(D2QSQueueStrc, pHead), sizeof(p)); return p; }
    D2QSQueueEntryStrc * Tail() const { D2QSQueueEntryStrc * p; memcpy(&p, (const char *)pQueue + offsetof(D2QSQueueStrc, pTail), sizeof(p)); return p; }
    int32_t Overflow() const { int32_t n; memcpy(&n, pQueue, sizeof(n)); return n; }
    void SetOverflow(int32_t n) { memcpy(pQueue, &n, sizeof(n)); }
};

void Put(OwnQueue & q, const char * szText) {
    Queue::EnqueueMessage(q.pQueue, (void *)szText, (uint16_t)strlen(szText));
}

}  // namespace

TEST_CASE("fog: a new message queue is empty") {
    OwnQueue q;
    CHECK(q.Head() == nullptr);
    CHECK(q.Tail() == nullptr);
    CHECK(q.Overflow() == 0);
    char aOut[8];
    memset(aOut, 0x55, sizeof(aOut));
    CHECK(Queue::D2QSQueueDequeue(q.pQueue, aOut, sizeof(aOut)) == 0u);
    CHECK(aOut[0] == 0x55);
    CHECK(q.Overflow() == 0);
}

TEST_CASE("fog: the message queue hands messages out first in, first out") {
    OwnQueue q;
    Put(q, "alpha");
    D2QSQueueEntryStrc * pFirst = q.Head();
    REQUIRE(pFirst != nullptr);
    CHECK(q.Tail() == pFirst);
    const uint16_t nFirstSize = pFirst->wMsgSize;
    CHECK(nFirstSize == 5);
    // The bytes follow the entry header (8 bytes on the 32-bit target).
    CHECK(memcmp(pFirst + 1, "alpha", 5) == 0);

    Put(q, "be");
    Put(q, "gamma ray");
    CHECK(q.Head() == pFirst);
    CHECK(q.Tail() != pFirst);
    CHECK(pFirst->pNext != nullptr);

    char aOut[16];
    memset(aOut, 0, sizeof(aOut));
    CHECK(Queue::D2QSQueueDequeue(q.pQueue, aOut, sizeof(aOut)) == 5u);
    CHECK(memcmp(aOut, "alpha", 5) == 0);
    memset(aOut, 0, sizeof(aOut));
    CHECK(Queue::D2QSQueueDequeue(q.pQueue, aOut, sizeof(aOut)) == 2u);
    CHECK(strcmp(aOut, "be") == 0);
    memset(aOut, 0, sizeof(aOut));
    CHECK(Queue::D2QSQueueDequeue(q.pQueue, aOut, sizeof(aOut)) == 9u);
    CHECK(strcmp(aOut, "gamma ray") == 0);
    // The last one out clears the tail as well.
    CHECK(q.Head() == nullptr);
    CHECK(q.Tail() == nullptr);
    CHECK(Queue::D2QSQueueDequeue(q.pQueue, aOut, sizeof(aOut)) == 0u);
    CHECK(q.Overflow() == 0);
}

TEST_CASE("fog: a message longer than the buffer is dropped and flags an overflow") {
    OwnQueue q;
    Put(q, "toolong");
    Put(q, "ok");
    char aOut[4];
    memset(aOut, 0x55, sizeof(aOut));
    CHECK(Queue::D2QSQueueDequeue(q.pQueue, aOut, sizeof(aOut)) == 0u);
    CHECK(aOut[0] == 0x55);  // nothing copied
    CHECK(q.Overflow() == 1);
    // The long message is gone: the next one comes out.
    CHECK(Queue::D2QSQueueDequeue(q.pQueue, aOut, sizeof(aOut)) == 2u);
    CHECK(memcmp(aOut, "ok", 2) == 0);
    // A message exactly the buffer's size fits.
    Put(q, "four");
    CHECK(Queue::D2QSQueueDequeue(q.pQueue, aOut, 4) == 4u);
    CHECK(memcmp(aOut, "four", 4) == 0);
    // The flag stays set: only the socket code clears it.
    CHECK(q.Overflow() == 1);
}

TEST_CASE("fog: GetAddress reads the queue's first dword under its lock") {
    // The dword at +0 is bOverflow; the lock follows it at +4.
    OwnQueue q;
    CHECK(Queue::GetAddress((uint32_t *)q.pQueue) == 0u);
    q.SetOverflow(1);
    CHECK(Queue::GetAddress((uint32_t *)q.pQueue) == 1u);
    q.SetOverflow(0x12345678);
    CHECK(Queue::GetAddress((uint32_t *)q.pQueue) == 0x12345678u);
    q.SetOverflow(0);
}

TEST_CASE("fog: freeing a message queue drops the messages still in it") {
    OwnQueue * pOwn = new OwnQueue();
    Put(*pOwn, "one");
    Put(*pOwn, "two");
    Put(*pOwn, "three");
    Queue::Free(pOwn->pQueue);
    CHECK(pOwn->Head() == nullptr);
    CHECK(pOwn->Tail() == nullptr);
    // Free again in the destructor: an empty queue and a new lock.
    Queue::Init(pOwn->pQueue);
    delete pOwn;
}
