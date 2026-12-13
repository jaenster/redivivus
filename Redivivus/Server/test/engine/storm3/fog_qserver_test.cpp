// Redivivus' own code, not recovered from any Blizzard binary.
//
// Fog's QServer (Src/QServer/QServer.cpp) without a network: a server of the case's own made by
// QSInit in single-player mode, which opens no socket, and clients added by QSrvAddClient with an
// invalid socket (closing it fails harmlessly). It covers the classified mode queues, the per-IP
// connection counts and rate window, the hacklist and its sweep, the game-token filter and the
// disconnect paths. Expected values follow the asm of each function (addresses at the checks).
// Pure: no tables.
#include "Source/Fog/Fog.h"
#include "Source/Fog/Src/QServer/QServer.h"
#include "Source/Fog/Src/Safesock.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <stdint.h>
#include <string.h>

namespace storm3_qserver {

namespace Q = Fog::Src;

// Byte 0 picks the mode and is cut off as the header; mode 9 is refused.
int32_t __fastcall Classify(uint8_t * pbPacket, size_t nSize, uint32_t * pnPacketSize, int * pnHeader, int * pnMode,
                            int * pnTimeoutMs, uint32_t, uint32_t, uint32_t) {
    (void)pnTimeoutMs;
    *pnPacketSize = (uint32_t)nSize;
    *pnHeader = 1;
    *pnMode = pbPacket[0];
    return pbPacket[0] == 9 ? 0 : 1;
}

int gnFreed;
int32_t __fastcall OnFreed(D2QServerStrc *, uint32_t, char *, int) {
    gnFreed++;
    return 0;
}

int gnSpSends;
uint32_t gnSpLastSize;
int32_t __fastcall OnSpSend(D2QServerStrc *, char *, uint32_t nSize) {
    gnSpSends++;
    gnSpLastSize = nSize;
    return 7;
}

int gnLineHook;
uint32_t gnLineHookIp;
void __fastcall OnHacklistAdd(uint32_t nIp, char *, int) {
    gnLineHook++;
    gnLineHookIp = nIp;
}

// A single-player QServer with three packet modes, shut down at the end of the case. Shutdown
// calls WSACleanup, so a WSAStartup of our own keeps a host's Winsock count where it was.
struct Server {
    D2QServerStrc * p;
    Server() {
        gnFreed = 0;
        gnSpSends = 0;
        gnLineHook = 0;
        p = Q::QSInit(CONNECTIONTYPE_SINGLEPLAYER, 3, 0, GAMETYPE_SINGLEPLAYER, Classify, nullptr, OnFreed, OnSpSend);
    }
    ~Server() {
        if (p) {
            Q::Safesock::StartUp();
            Q::Shutdown(p, nullptr, 0);
        }
    }
};

// 127.0.0.1, 192.168.1.2, 192.168.1.3 and 10.0.0.1 as in_addr values (network byte order).
const uint32_t kIpA = 0x0100007F;
const uint32_t kIpB = 0x0201A8C0;
const uint32_t kIpB2 = 0x0301A8C0;
const uint32_t kIpC = 0x0100000A;

const SOCKET kNoSocket = (SOCKET)-1;

D2QServerHacklistEntryStrc * FindHack(D2QServerStrc * p, uint32_t nIp) {
    for (uint32_t i = 0; i < p->nHacklistBucketCount; i++) {
        for (D2QServerHacklistEntryStrc * e = p->ppHacklistBuckets[i]; e; e = e->pNext) {
            if (e->ipAddress.S_un.S_addr == nIp) {
                return e;
            }
        }
    }
    return nullptr;
}

in_addr Addr(uint32_t n) {
    in_addr a;
    a.S_un.S_addr = n;
    return a;
}

}  // namespace storm3_qserver

using namespace storm3_qserver;

TEST_CASE("fog: QServer queues classified packets per mode and dequeues them in order") {
    Server s;
    REQUIRE(s.p != nullptr);
    CHECK(Q::IsSingleplayer(s.p) == 1u);
    CHECK(Q::IsSingleplayer(nullptr) == 0u);
    CHECK(Q::GetConnectedClients(s.p) == 0);
    char a0[] = "\x00" "ABC";
    char a1[] = "\x01" "XY";
    char a2[] = "\x00" "DEFG";
    char aRefused[] = "\x09" "Z";
    CHECK(Q::EnqueueClientPacket(s.p, a0, 4, 11) == 1);
    CHECK(Q::EnqueueClientPacket(s.p, a1, 3, 12) == 1);
    CHECK(Q::EnqueueClientPacket(s.p, a2, 5, 13) == 1);
    // The classifier's 0 drops the packet before a node is taken.
    CHECK(Q::EnqueueClientPacket(s.p, aRefused, 2, 14) == 0);
    CHECK(Q::CountQueuedPacketsInMode(s.p, 0) == 2);
    CHECK(Q::CountQueuedPacketsInMode(s.p, 1) == 1);
    CHECK(Q::CountQueuedPacketsInMode(s.p, 2) == 0);
    CHECK(Q::CountQueuedPacketsInMode(s.p, 3) == -1);
    CHECK(Q::CountAllQueuedPackets(s.p) == 3);
    CHECK(Q::CountAllQueuedPackets(nullptr) == 0);

    // A dequeue copies the node from its start: the client token, then the payload.
    uint8_t aOut[64];
    memset(aOut, 0xEE, sizeof(aOut));
    CHECK(Q::DequeueModePacket(s.p, 0, (char *)aOut, sizeof(aOut)) == 3);
    int32_t nToken;
    memcpy(&nToken, aOut, 4);
    CHECK(nToken == 11);
    CHECK(memcmp(aOut + 4, "ABC", 3) == 0);
    CHECK(aOut[7] == 0xEE);
    // Six bytes hold the token and two payload bytes. The shipped code returned the full payload
    // size (4); D2_HARDENED returns what was copied.
    memset(aOut, 0xEE, sizeof(aOut));
#if D2_HARDENED
    CHECK(Q::DequeueModePacket(s.p, 0, (char *)aOut, 6) == 2);
#else
    CHECK(Q::DequeueModePacket(s.p, 0, (char *)aOut, 6) == 4);
#endif
    CHECK(memcmp(aOut + 4, "DE", 2) == 0);
    CHECK(aOut[6] == 0xEE);
    CHECK(Q::DequeueModePacket(s.p, 0, (char *)aOut, sizeof(aOut)) == -1);
    CHECK(Q::DequeueModePacket(s.p, 5, (char *)aOut, sizeof(aOut)) == -1);
    CHECK(Q::DequeueModePacket(nullptr, 0, (char *)aOut, sizeof(aOut)) == -1);
    // The dequeued nodes went to the free list; the next enqueue takes one from it.
    REQUIRE(s.p->pModePacketFreeList != nullptr);
    D2QServerModePacketNodeStrc * pFree = s.p->pModePacketFreeList;
    CHECK(Q::EnqueueClientPacket(s.p, a2, 5, 15) == 1);
    CHECK(s.p->ppModePacketQueueTails[0] == pFree);
    CHECK(Q::CountAllQueuedPackets(s.p) == 2);
    // ClearModePacketQueues frees what is queued.
    CHECK(Q::ClearModePacketQueues(s.p));
    CHECK(Q::CountAllQueuedPackets(s.p) == 0);
    // Single-player sends go to the hook, whatever the client id.
    CHECK(Q::SendPacketByClientId(s.p, 99, a0, 4) == 7);
    CHECK(gnSpSends == 1);
    CHECK(gnSpLastSize == 4u);
    CHECK(Q::SendPacketByClientId(nullptr, 1, a0, 4) == 0);
}

TEST_CASE("fog: QServer counts clients per IP and closes them by IP and by id") {
    Server s;
    REQUIRE(s.p != nullptr);
    // SetPerIpConnectionLimit stores a limit of 0 as 1.
    Q::SetPerIpConnectionLimit(s.p, 0);
    CHECK(s.p->nPerIpConnectionLimit == 1);
    Q::SetPerIpConnectionLimit(s.p, 2);
    CHECK(s.p->nPerIpConnectionLimit == 2);

    D2QServerClientContainerStrc * c1 = Q::QSrvAddClient(s.p, kNoSocket, kIpA);
    D2QServerClientContainerStrc * c2 = Q::QSrvAddClient(s.p, kNoSocket, kIpA);
    D2QServerClientContainerStrc * c3 = Q::QSrvAddClient(s.p, kNoSocket, kIpB);
    REQUIRE(c1 != nullptr);
    REQUIRE(c2 != nullptr);
    REQUIRE(c3 != nullptr);
    // Tokens count up from the server's client counter (QSrvAddClient 006bfb70).
    const int t1 = c1->client.nClientToken;
    const int t2 = c2->client.nClientToken;
    const int t3 = c3->client.nClientToken;
    CHECK(t2 == t1 + 1);
    CHECK(t3 == t1 + 2);
    CHECK(Q::GetConnectedClients(s.p) == 3);
    in_addr a = Addr(kIpA), b = Addr(kIpB), c = Addr(kIpC);
    CHECK(Q::IsPerIpLimitReached(s.p, &a) == TRUE);
    CHECK(Q::IsPerIpLimitReached(s.p, &b) == FALSE);
    CHECK(Q::IsPerIpLimitReached(s.p, &c) == FALSE);

    CHECK(Q::FindClientByClientId(s.p, t3) == &c3->client);
    CHECK(Q::FindClientByClientId(s.p, t3 + 100) == nullptr);
    CHECK(Q::FindClientBySocket(s.p, kNoSocket) != nullptr);
    CHECK(Q::GetClientIpByToken(s.p, t3) == kIpB);
    CHECK(Q::GetClientIpByToken(s.p, t3 + 100) == 0u);
    CHECK(Q::GetClientSocketByToken(s.p, t1) == kNoSocket);
    CHECK(Q::GetClientSocketByToken(s.p, t3 + 100) == kNoSocket);
    // No real socket: the stored addresses are the zeroes QSrvAddClient left.
    CHECK(Q::GetClientLocalIpByToken(s.p, t1) == 0u);
    CHECK(Q::GetClientPeerPortByToken(s.p, t1) == 0);
    char szIp[32];
    Q::GetClientIpStringByClientId(s.p, t3, szIp, sizeof(szIp));
    CHECK(strcmp(szIp, "192.168.1.2") == 0);
    Q::GetClientIpStringByClientId(s.p, t3 + 100, szIp, sizeof(szIp));
    CHECK(szIp[0] == '\0');
    Q::SetClientServerTokenByClientId(s.p, t2, 0x1234);
    CHECK(Q::GetClientServerTokenByClientId(s.p, t2) == 0x1234u);
    CHECK(Q::GetClientServerTokenByClientId(s.p, 0) == 0u);
    CHECK(Q::GetClientServerTokenByClientId(s.p, t3 + 100) == 0u);

    // QSDisconnectIP closes the newest client of the IP (the head of its IP-hash chain) and bans
    // nothing.
    Q::QSDisconnectIP(s.p, a, (char *)"t", 1);
    CHECK(gnFreed == 1);
    CHECK(Q::GetConnectedClients(s.p) == 2);
    CHECK(Q::FindClientByClientId(s.p, t2) == nullptr);
    CHECK(Q::FindClientByClientId(s.p, t1) != nullptr);
    CHECK(Q::IsPerIpLimitReached(s.p, &a) == FALSE);
    CHECK(s.p->nHacklistSize == 0);
    // An IP with no client: nothing to close.
    Q::QSDisconnectIP(s.p, c, (char *)"t", 2);
    CHECK(gnFreed == 1);
    // By id, then a second close of the same id finds nothing.
    Q::QSrvCloseRemoteConnectionThunk(s.p, t3, (char *)"t", 3);
    CHECK(gnFreed == 2);
    CHECK(Q::GetConnectedClients(s.p) == 1);
    Q::QSrvCloseRemoteConnection(s.p, t3, (char *)"t", 4);
    CHECK(gnFreed == 2);
    Q::QSrvCloseRemoteConnection(s.p, t1, (char *)"t", 5);
    CHECK(gnFreed == 3);
    CHECK(Q::GetConnectedClients(s.p) == 0);
}

TEST_CASE("fog: QServer hacklists IPs, honours the token filter and sweeps expired entries") {
    Server s;
    REQUIRE(s.p != nullptr);
    Q::SetHacklistLineHook(s.p, OnHacklistAdd);
    D2QServerClientContainerStrc * c1 = Q::QSrvAddClient(s.p, kNoSocket, kIpA);
    D2QServerClientContainerStrc * c2 = Q::QSrvAddClient(s.p, kNoSocket, kIpB);
    REQUIRE(c1 != nullptr);
    REQUIRE(c2 != nullptr);
    const int t1 = c1->client.nClientToken;
    const int t2 = c2->client.nClientToken;

    // The filter: mask index 24 is 0x00ffffff (the prefix-mask table of MatchesGameTokenFilter
    // 006bf660), so 192.168.1.x matches. A second entry with the same token is ignored.
    Q::AddGameTokenFilter(s.p, 24, kIpB & 0x00FFFFFF);
    Q::AddGameTokenFilter(s.p, 16, kIpB & 0x00FFFFFF);
    CHECK(s.p->nGameTokenFilterCount == 1);
    CHECK(Q::MatchesGameTokenFilterThunk(s.p, kIpB) == 1);
    CHECK(Q::MatchesGameTokenFilterThunk(s.p, kIpB2) == 1);
    CHECK(Q::MatchesGameTokenFilterThunk(s.p, kIpA) == 0);

    // A filtered address is never banned: QSBanByAddr finds the client and leaves it.
    in_addr a = Addr(kIpA), b = Addr(kIpB), c = Addr(kIpC);
    CHECK(Q::QSBanByAddr(s.p, &b, (char *)"t", 1) == 1);
    CHECK(Q::FindClientByClientId(s.p, t2) != nullptr);
    CHECK(gnLineHook == 0);
    CHECK(Q::QSBanByAddr(s.p, &c, (char *)"t", 2) == 1);
    // A banned one is closed and listed with a primary TTL of 0x78 seconds (BanIpAddress 006bfea0).
    CHECK(Q::QSBanByAddr(s.p, &a, (char *)"t", 3) == 1);
    CHECK(Q::FindClientByClientId(s.p, t1) == nullptr);
    CHECK(gnFreed == 1);
    CHECK(gnLineHook == 1);
    CHECK(gnLineHookIp == kIpA);
    CHECK(s.p->nHacklistSize == 1);
    D2QServerHacklistEntryStrc * e = FindHack(s.p, kIpA);
    REQUIRE(e != nullptr);
    CHECK(e->nPrimaryTtlSec == 0x78u);
    CHECK(e->nSecondaryTtlSec == 0u);
    // HacklCheckAndResetHacklistEntry: no secondary TTL, 0; banned again, the entry gets a
    // secondary TTL of 0x78 and the check answers 1.
    CHECK(Q::HacklCheckAndResetHacklistEntry(s.p, kIpA) == 0);
    CHECK(Q::HacklCheckAndResetHacklistEntry(s.p, kIpC) == 0);
    Q::QSHackListIP(s.p, kIpA, (char *)"t", 4);
    CHECK(s.p->nHacklistSize == 1);
    CHECK(e->nSecondaryTtlSec == 0x78u);
    CHECK(Q::HacklCheckAndResetHacklistEntry(s.p, kIpA) == 1);
    // QSHackList by id closes the client and lists its IP; an unknown id only logs.
    Q::QSHackList(s.p, t2 + 100, (char *)"t", 5);
    CHECK(s.p->nHacklistSize == 1);
    Q::QSHackListIP(s.p, kIpC, (char *)"t", 6);
    CHECK(s.p->nHacklistSize == 2);

    // The sweep (SweepExpiredHackEntries 006be700) ages entries by whole seconds since the last
    // sweep. 60 s: A (primary 120, secondary 120) drops to 60/60, C (primary 120) to 60.
    D2QServerHacklistEntryStrc * eC = FindHack(s.p, kIpC);
    REQUIRE(eC != nullptr);
    s.p->dwLastHacklistSweepTick = GetTickCount() - 60500;
    Q::SweepExpiredHackEntries(s.p);
    CHECK(e->nPrimaryTtlSec == 60u);
    CHECK(e->nSecondaryTtlSec == 60u);
    CHECK(eC->nPrimaryTtlSec == 60u);
    // 61 s more: C's primary runs out and it is freed; A's secondary runs out, which sets the
    // primary to (0x78 - 61) + 61 = 120 before the primary step takes 61 off: 59.
    s.p->dwLastHacklistSweepTick = GetTickCount() - 61500;
    Q::SweepExpiredHackEntries(s.p);
    CHECK(s.p->nHacklistSize == 1);
    CHECK(FindHack(s.p, kIpC) == nullptr);
    CHECK(FindHack(s.p, kIpA) == e);
    CHECK(e->nSecondaryTtlSec == 0u);
    CHECK(e->nPrimaryTtlSec == 59u);
    // Under a second since the last sweep: nothing changes.
    Q::SweepExpiredHackEntries(s.p);
    CHECK(e->nPrimaryTtlSec == 59u);
    // Unlisting removes it; with the hack mode off, banning does nothing.
    Q::QSHackUnlistIP(s.p, a, (char *)"t", 8);
    CHECK(s.p->nHacklistSize == 0);
    CHECK(FindHack(s.p, kIpA) == nullptr);
    Q::SetHackMode(s.p, FALSE);
    Q::QSHackListIP(s.p, kIpA, (char *)"t", 9);
    CHECK(s.p->nHacklistSize == 0);
    Q::SetHackMode(s.p, TRUE);
    // QSHackListSize formats the size with %s (ORIGINAL: 006bf015 pushes [+0x890], an int, for
    // the "Size:%s" of 006fc50c). Windows' SEH in EnqueueFormattedLogMessage turns a non-zero
    // size into "Bad message"; elsewhere it would fault. Only an empty list (a null %s) is safe.
    Q::QSHackListSize(s.p, (char *)"t", 7);
    Q::QSrvCloseRemoteConnection(s.p, t2, (char *)"t", 10);
    CHECK(Q::GetConnectedClients(s.p) == 0);
}

// CheckIpConnectionRate (006bffa0): with a per-IP limit L every call in the 15-second window adds
// one to each earlier entry of the address and then appends a new entry, so the first entry's
// count is the number of calls; the call that takes it past 2L + 3 is refused.
TEST_CASE("fog: QServer refuses an IP past its connection rate") {
    Server s;
    REQUIRE(s.p != nullptr);
    in_addr a = Addr(kIpA), b = Addr(kIpB);
    s.p->nPerIpConnectionLimit = -1;
    // Below 1 there is no rate check.
    for (int i = 0; i < 8; i++) {
        CHECK(Q::CheckIpConnectionRate(s.p, &a) == 1);
    }
    CHECK(s.p->pIpRateListHead == nullptr);
    CHECK(Q::IsPerIpLimitReached(s.p, &a) == FALSE);
    Q::SetPerIpConnectionLimit(s.p, 1);
    for (int i = 0; i < 5; i++) {
        CAPTURE(i);
        CHECK(Q::CheckIpConnectionRate(s.p, &a) == 1);
    }
    CHECK(Q::CheckIpConnectionRate(s.p, &a) == 0);
    CHECK(Q::CheckIpConnectionRate(s.p, &a) == 0);
    CHECK(Q::CheckIpConnectionRate(s.p, &b) == 1);
}
