// Redivivus' own code, not recovered from any Blizzard binary.
//
// Fog's socket wrapper (Src/Safesock.cpp) over loopback TCP: Create connecting to a listener of
// the case's own on 127.0.0.1 (an ephemeral port, never 4000), send and read both ways, the
// readiness poll, peer and local names, the error record, non-blocking reads, the connect
// thread, a refused connect, and the address helpers. No outside host. No tables.
#include "Source/Fog/Src/Safesock.h"
#include "Source/Fog/D2QSSocketStrc.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <stdio.h>
#include <string.h>

namespace stormfog4 {

namespace Sock = Fog::Src::Safesock;

const SOCKET kNoSocket = (SOCKET)-1;
const int kWouldBlock = 10035;  // WSAEWOULDBLOCK

void CloseIfOpen(SOCKET h) {
    if (h != kNoSocket) {
        Sock::CloseSocket(h);
    }
}

// A listener on 127.0.0.1 at a port the system picks.
struct Listener {
    SOCKET h;
    u_short nPort;
    Listener() : h(kNoSocket), nPort(0) {
        h = socket(AF_INET, SOCK_STREAM, 0);
        if (h == kNoSocket) {
            return;
        }
        sockaddr_in tAddr;
        memset(&tAddr, 0, sizeof(tAddr));
        tAddr.sin_family = AF_INET;
        const uint8_t aLoopback[] = {127, 0, 0, 1};
        memcpy(&tAddr.sin_addr, aLoopback, sizeof(aLoopback));
        int nLen = (int)sizeof(tAddr);
        if (_Wrappers::bind(h, (sockaddr *)&tAddr, (int)sizeof(tAddr)) != 0 || _Wrappers::listen(h, 4) != 0 ||
            getsockname(h, (sockaddr *)&tAddr, &nLen) != 0) {
            CloseIfOpen(h);
            h = kNoSocket;
            return;
        }
        nPort = ntohs(tAddr.sin_port);
    }
    ~Listener() { CloseIfOpen(h); }
    bool Ok() const { return h != kNoSocket && nPort != 0 && nPort != 4000; }
    SOCKET Accept() { return _Wrappers::accept(h, nullptr, nullptr); }
};

// The packed fields, read by value.
int Error(const D2NetDataStrc * p) { return p->nError; }
int Connected(const D2NetDataStrc * p) { return p->bConnected; }
int InitFlag(const D2NetDataStrc * p) { return p->bInit; }

int gnThreadRuns;
void * gpThreadParam;
DWORD __stdcall ConnectThread(LPVOID pParam) {
    gpThreadParam = pParam;
    gnThreadRuns++;
    return 0;
}

char gszLoopback[] = "127.0.0.1";

}  // namespace stormfog4

using namespace stormfog4;

TEST_CASE("fog: Safesock Create connects to a loopback listener and moves bytes both ways") {
    REQUIRE(Sock::StartUp());
    Listener tListen;
    REQUIRE(tListen.Ok());
    char szAlias[] = "stormfog4 peer";
    D2NetDataStrc * pNet = Sock::Create(gszLoopback, tListen.nPort, nullptr, nullptr, szAlias, 0);
    REQUIRE(pNet != nullptr);
    SOCKET hServer = tListen.Accept();
    REQUIRE(hServer != kNoSocket);
    // A blocking connect is connected at once (Create 002f2914, dwFlags bit 0 clear).
    CHECK(Connected(pNet) == 1);
    CHECK(InitFlag(pNet) == 0);
    CHECK(strcmp(pNet->szHost, szAlias) == 0);
    CHECK(Error(pNet) == 0);

    // Client to server.
    char szOut[] = "hello";
    CHECK(Sock::WSASocket2Send(pNet, szOut, 5) == 5);
    char aIn[16] = {};
    CHECK(recv(hServer, aIn, sizeof(aIn), 0) == 5);
    CHECK(memcmp(aIn, "hello", 5) == 0);
    CHECK(Sock::WSASocket2SendOrCloseOnTimeout(pNet, szOut, 3) == 3);
    CHECK(recv(hServer, aIn, sizeof(aIn), 0) == 3);

    // Nothing to read: the poll waits its 100 ms and says no.
    CHECK(Sock::PollReadReady(pNet) == 0);
    // Server to client: the poll sees it and the read takes it.
    CHECK(send(hServer, "world!", 6, 0) == 6);
    CHECK(Sock::PollReadReady(pNet) == 1);
    memset(aIn, 0, sizeof(aIn));
    CHECK(Sock::WSASocket2Read(pNet, aIn, sizeof(aIn)) == 6);
    CHECK(memcmp(aIn, "world!", 6) == 0);

    // The peer is the listener's port on 127.0.0.1, the local end is on 127.0.0.1 too.
    sockaddr_in tPeer;
    int nLen = (int)sizeof(tPeer);
    CHECK(Sock::GetPeerNameDoesReturn(pNet, (sockaddr *)&tPeer, &nLen) == 1);
    CHECK(ntohs(tPeer.sin_port) == tListen.nPort);
    CHECK(strcmp(Sock::MakeIPV4AddressHumanFriendly(*(uint32_t *)&tPeer.sin_addr), "127.0.0.1") == 0);
    sockaddr_in tSelf;
    nLen = (int)sizeof(tSelf);
    CHECK(Sock::GetSockNameDoesReturn(pNet, (sockaddr *)&tSelf, &nLen) == 1u);
    CHECK(strcmp(Sock::MakeIPV4AddressHumanFriendly(*(uint32_t *)&tSelf.sin_addr), "127.0.0.1") == 0);

    // Non-blocking, a read with nothing there fails with WSAEWOULDBLOCK in the error record.
    Sock::SafesockEnterCriticalSection(pNet);
    Sock::LeaveCriticalSectionSafesock(pNet);
    CHECK(Sock::SetSocketNonBlocking(pNet, 1) == 1);
    CHECK(Sock::WSASocket2Read(pNet, aIn, sizeof(aIn)) <= 0);
    int nStatus = 0, nWsa = 0;
    CHECK(Sock::GetSocketStatusAndWsaResultToArguments(pNet, &nStatus, &nWsa) == 1);
    CHECK(nStatus == 4);
    CHECK(nWsa == kWouldBlock);
    Sock::DisableNonBlocking(pNet);
    Sock::EnableNonBlocking(pNet);
    Sock::DisableNonBlocking(pNet);
    // Blocking again: the read waits for the bytes.
    CHECK(send(hServer, "x", 1, 0) == 1);
    CHECK(Sock::WSASocket2Read(pNet, aIn, 1) == 1);
    CHECK(aIn[0] == 'x');

    // The server closing ends the stream: the read returns 0 and records error 4.
    CloseIfOpen(hServer);
    CHECK(Sock::WSASocket2Read(pNet, aIn, sizeof(aIn)) == 0);
    CHECK(Error(pNet) == 4);

    // A blocked connection neither reads, sends nor polls.
    pNet->bBlocked = 1;
    CHECK(Sock::WSASocket2Read(pNet, aIn, 1) == 0);
    CHECK(Sock::WSASocket2Send(pNet, szOut, 1) == 0);
    CHECK(Sock::PollReadReady(pNet) == 0);
    pNet->bBlocked = 0;
    CHECK(Sock::WSASocket2Read(nullptr, aIn, 1) == 0);
    CHECK(Sock::WSASocket2Send(nullptr, szOut, 1) == 0);
    CHECK(Sock::PollReadReady(nullptr) == 0);
    Sock::Free(pNet);
    Sock::WSACleanup();
}

TEST_CASE("fog: Safesock Create runs the connect thread and names an unnamed connection UNKNOWN") {
    REQUIRE(Sock::StartUp());
    Listener tListen;
    REQUIRE(tListen.Ok());
    gnThreadRuns = 0;
    gpThreadParam = nullptr;
    int nParam = 0;
    D2NetDataStrc * pNet = Sock::CreateBlocking(gszLoopback, tListen.nPort, ConnectThread, &nParam, nullptr);
    REQUIRE(pNet != nullptr);
    SOCKET hServer = tListen.Accept();
    CHECK(hServer != kNoSocket);
    CHECK(strcmp(pNet->szHost, "UNKNOWN") == 0);
    CHECK(pNet->hSocketThread != nullptr);
    // Free waits for the thread (up to 5 s) and closes its handle.
    Sock::Free(pNet);
    CHECK(gnThreadRuns == 1);
    CHECK(gpThreadParam == &nParam);
    CloseIfOpen(hServer);
    Sock::WSACleanup();
}

TEST_CASE("fog: Safesock Create with the non-blocking flag connects in the background") {
    REQUIRE(Sock::StartUp());
    Listener tListen;
    REQUIRE(tListen.Ok());
    char szAlias[] = "nb";
    D2NetDataStrc * pNet = Sock::Create(gszLoopback, tListen.nPort, nullptr, nullptr, szAlias, 1);
    REQUIRE(pNet != nullptr);
    // Not marked connected: the caller checks the socket itself (bInit stays 1).
    CHECK(Connected(pNet) == 0);
    CHECK(InitFlag(pNet) == 1);
    SOCKET hServer = tListen.Accept();
    CHECK(hServer != kNoSocket);
    // The poll asks for a connected socket.
    CHECK(Sock::PollReadReady(pNet) == 0);
    Sock::Free(pNet);
    CloseIfOpen(hServer);
    Sock::WSACleanup();
}

TEST_CASE("fog: Safesock Create returns null when the connection is refused") {
    REQUIRE(Sock::StartUp());
    u_short nPort;
    {
        // A port that was just listening and is now closed refuses.
        Listener tListen;
        REQUIRE(tListen.Ok());
        nPort = tListen.nPort;
    }
    char szAlias[] = "refused";
    CHECK(Sock::Create(gszLoopback, nPort, nullptr, nullptr, szAlias, 0) == nullptr);
    Sock::WSACleanup();
}

TEST_CASE("fog: Safesock address helpers print dotted quads and keep numeric names") {
    REQUIRE(Sock::StartUp());
    // inet_ntoa of the network-order address bytes.
    const uint8_t aAddr[4] = {10, 1, 200, 255};
    uint32_t nAddr;
    memcpy(&nAddr, aAddr, 4);
    CHECK(strcmp(Sock::MakeIPV4AddressHumanFriendly(nAddr), "10.1.200.255") == 0);
    // Four numbers are returned as given, the same buffer (InetNameToIp 002f323a, the sscanf
    // short cut).
    char szNumeric[] = "192.168.0.7";
    CHECK(Sock::InetNameToIp(szNumeric) == szNumeric);
    // A name resolves through gethostbyname into the shared local-ip buffer.
    char szLocalhost[] = "localhost";
    char * szResolved = Sock::InetNameToIp(szLocalhost);
    if (szResolved) {
        CHECK(strcmp(szResolved, "127.0.0.1") == 0);
    }
    // The local address is a dotted quad.
    char * szLocal = Sock::GetLocalIp();
    REQUIRE(szLocal != nullptr);
    int a, b, c, d;
    CHECK(sscanf(szLocal, "%d.%d.%d.%d", &a, &b, &c, &d) == 4);
    Sock::WSACleanup();
}
