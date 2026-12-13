// Redivivus' own code, not recovered from any Blizzard binary.
//
// Fog's online QServer (Src/QServer/QServer98.cpp) on a real listener: a server of the case's own
// made by QSInit for a dedicated server on a port the system picks, its accept thread
// (sServerThread) and the stop in CloseAllConnections that Shutdown runs before it frees the
// server. Pure: no tables.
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
const int kMsgOob = 1;  // Winsock's MSG_OOB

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

// A client with one urgent byte pending stays in select's except set on every pass, and the
// thread never reads it (it skips the sockets in that set), so no select of the thread comes back
// empty. 1.14d read the stop flag only after an empty select and CloseAllConnections waited
// 2000 ms for the thread, after which Shutdown freed the server and its clients under it. The
// thread now reads the flag on every pass: it has ended when CloseAllConnections returns.
TEST_CASE("fog: CloseAllConnections returns once the accept thread has ended, a client's urgent byte pending") {
    D2QServerStrc * p = Q::QSInit(CONNECTIONTYPE_SERVER, 3, 0, GAMETYPE_BNET, Classify, nullptr, OnFreed, nullptr);
    REQUIRE(p != nullptr);
    REQUIRE(p->bUseNtLocalMode == 0);
    REQUIRE(p->aListenSockets[0] != kNoSocket);
    REQUIRE(p->aAcceptThreadHandles[0] != nullptr);

    sockaddr_in tAddr;
    int nLen = (int)sizeof(tAddr);
    memset(&tAddr, 0, sizeof(tAddr));
    REQUIRE(getsockname(p->aListenSockets[0], (sockaddr *)&tAddr, &nLen) == 0);
    const uint8_t aLoopback[] = {127, 0, 0, 1};
    memcpy(&tAddr.sin_addr, aLoopback, sizeof(aLoopback));
    SOCKET hClient = socket(AF_INET, SOCK_STREAM, 0);
    REQUIRE(hClient != kNoSocket);
    REQUIRE(connect(hClient, (sockaddr *)&tAddr, (int)sizeof(tAddr)) == 0);
    // The thread accepts it within a pass or two.
    for (int i = 0; i < 500 && Q::GetConnectedClients(p) == 0; i++) {
        Sleep(10);
    }
    REQUIRE(Q::GetConnectedClients(p) == 1);
    const char cUrgent = 0x55;
    REQUIRE(send(hClient, &cUrgent, 1, kMsgOob) == 1);
    Sleep(200);

    const HANDLE hThread = p->aAcceptThreadHandles[0];
    Q::QServer::QServer98::CloseAllConnections(p);
    CHECK(WaitForSingleObject(hThread, 0) == WAIT_OBJECT_0);

    // Shutdown stops the thread again (it has ended) and frees the server; its WSACleanup gives
    // back QSInit's WSAStartup.
    CHECK(Q::Shutdown(p, nullptr, 0) == 1);
    Q::Safesock::CloseSocket(hClient);
}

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
