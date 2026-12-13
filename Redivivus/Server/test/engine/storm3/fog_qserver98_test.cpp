// Redivivus' own code, not recovered from any Blizzard binary.
//
// Fog's QServer client lifetime across threads (Src/QServer/QServer.cpp, QServer98.cpp): the
// order in which removing a client takes the server's locks. Pure: no tables.
#include "Source/Fog/Fog.h"
#include "Source/Fog/Src/QServer/QServer.h"
#include "Source/Fog/Src/QServer/QServer98.h"
#include "Source/Fog/Src/Safesock.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <stdint.h>
#include <string.h>

namespace storm3_qserver98 {

namespace Q = Fog::Src;

const SOCKET kNoSocket = (SOCKET)-1;

int32_t __fastcall Classify(uint8_t *, size_t nSize, uint32_t * pnPacketSize, int * pnHeader, int * pnMode, int *,
                            uint32_t, uint32_t, uint32_t) {
    *pnPacketSize = (uint32_t)nSize;
    *pnHeader = 1;
    *pnMode = 0;
    return 1;
}

int32_t __fastcall OnFreed(D2QServerStrc *, uint32_t, char *, int) {
    return 0;
}

// The lock-order case's two helper threads: one holds csClientLifecycle while the other tries the
// bucket lock of the client being removed.
struct LockProbe {
    D2QServerStrc * p;
    CRITICAL_SECTION * pBucketLock;
    HANDLE hHolding;      // set once csClientLifecycle is held
    HANDLE hBucketTaken;  // set once the bucket lock was taken and let go
    int bBucketFree;
};

DWORD __stdcall TakeBucket(LPVOID pArg) {
    LockProbe * t = (LockProbe *)pArg;
    EnterCriticalSection(t->pBucketLock);
    LeaveCriticalSection(t->pBucketLock);
    SetEvent(t->hBucketTaken);
    return 0;
}

DWORD __stdcall HoldLifecycle(LPVOID pArg) {
    LockProbe * t = (LockProbe *)pArg;
    EnterCriticalSection(&t->p->csClientLifecycle);
    SetEvent(t->hHolding);
    // The case's thread is now in sRemoveClient, waiting for csClientLifecycle. The bucket lock is
    // free when sRemoveClient takes csClientLifecycle first; 1.14d holds it while it waits.
    Sleep(300);
    HANDLE hTaker = CreateThread(nullptr, 0, TakeBucket, t, 0, nullptr);
    t->bBucketFree = WaitForSingleObject(t->hBucketTaken, 1000) == WAIT_OBJECT_0;
    LeaveCriticalSection(&t->p->csClientLifecycle);
    WaitForSingleObject(hTaker, INFINITE);
    CloseHandle(hTaker);
    return 0;
}

}  // namespace storm3_qserver98

using namespace storm3_qserver98;

// sRemoveClient (the last reference dropped, RemoveClientAndClearLog) takes csClientLifecycle before
// the client's bucket lock, the order of every path that looks a client up under
// csClientLifecycle. 1.14d took the bucket lock first: the accept thread dropping a last reference
// and the game thread closing a client of the same bucket (QSrvCloseRemoteConnection) each held
// the lock the other waited for, and the server stopped for good.
TEST_CASE("fog: removing a client takes csClientLifecycle before the client's bucket lock") {
    D2QServerStrc * p = Q::QSInit(CONNECTIONTYPE_SINGLEPLAYER, 3, 0, GAMETYPE_SINGLEPLAYER, Classify, nullptr, OnFreed, nullptr);
    REQUIRE(p != nullptr);
    D2QServerClientContainerStrc * c = Q::QSrvAddClient(p, kNoSocket, 0x0100007F);
    REQUIRE(c != nullptr);
    REQUIRE(c->client.nRefCount == 1);
    LockProbe t;
    t.p = p;
    t.pBucketLock = p->pClientBucketLocks + (c->client.nClientToken & p->nClientHashMask);
    t.hHolding = CreateEventA(nullptr, TRUE, FALSE, nullptr);
    t.hBucketTaken = CreateEventA(nullptr, TRUE, FALSE, nullptr);
    t.bBucketFree = 0;
    HANDLE hHolder = CreateThread(nullptr, 0, HoldLifecycle, &t, 0, nullptr);
    REQUIRE(hHolder != nullptr);
    REQUIRE(WaitForSingleObject(t.hHolding, 5000) == WAIT_OBJECT_0);
    Q::RemoveClientAndClearLog(p, &c->client);
    WaitForSingleObject(hHolder, INFINITE);
    CHECK(t.bBucketFree == 1);
    CHECK(Q::GetConnectedClients(p) == 0);
    CloseHandle(hHolder);
    CloseHandle(t.hHolding);
    CloseHandle(t.hBucketTaken);
    Q::Safesock::StartUp();
    Q::Shutdown(p, nullptr, 0);
}
