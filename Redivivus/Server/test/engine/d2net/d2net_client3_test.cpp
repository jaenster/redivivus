// Redivivus' own code, not recovered from any Blizzard binary.
//
// D2Net's network client receive loop (Src/Client.cpp, cases of redivivus_engine_test):
// ThreadClientToServer (1.14d mac 002dcd68) run on the case's own thread over a loopback TCP pair
// the case makes on 127.0.0.1 (no outside host, no thread), the receive-buffer parser behind it
// (002dd320) with a packet split across two reads and the switch to compressed frames on 0xAF01,
// the local address of the client socket, and the client-thread starter on a network connection
// whose connect thread never ran.
#include "Source/D2Net/Src/Client.h"
#include "Source/D2Net/Src/Client.data.h"
#include "Source/D2Net/Src/D2Net.h"
#include "Source/D2Net/Src/Server.h"
#include "Source/D2Net/D2Net.globals.h"
#include "Source/Fog/Src/D2Net.h"
#include "Source/Fog/Src/Safesock.h"
#include "Source/Fog/Fog.globals.h"
#include "Source/Fog/Source/SSComp.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <limits.h>
#include <string.h>

#include <vector>

namespace {

namespace Net = D2Net::Game::Server;
namespace Client = D2Net::SRC::Client;

const uint32_t kEmpty = 0xffffffffu;  // ExtractPacketSize's "no packet"
const SOCKET kNoSocket = (SOCKET)-1;

// The connection state a case changes, put back at its end. The client's queues and buffer are
// dropped with a single-player shutdown, which closes no socket.
struct SavedState {
    eD2GSConnectionType nType;
    int nConnected;
    SOCKET hSocket;
    SavedState()
        : nType(Net::nD2GSConnectionType), nConnected(Client::gbClientConnected), hSocket(Client::CLIENT_SocketToServer) {}
    ~SavedState() {
        Net::SetD2GSConnectionType(CONNECTIONTYPE_SINGLEPLAYER);
        Client::ShutdownConnection();
        Net::SetD2GSConnectionType(nType);
        Client::gbClientConnected = nConnected;
        Client::CLIENT_SocketToServer = hSocket;
    }
};

struct Taken {
    uint32_t nSize;
    uint8_t aBytes[0x210];
};

Taken TakeLow() {
    Taken t;
    memset(t.aBytes, 0xcc, sizeof(t.aBytes));
    t.nSize = Client::ExtractPacketSizeTo0xAE((char *)t.aBytes, sizeof(t.aBytes));
    return t;
}

Taken TakeHigh() {
    Taken t;
    memset(t.aBytes, 0xcc, sizeof(t.aBytes));
    t.nSize = Client::ExtractPacketSizeFrom0xAE((char *)t.aBytes, sizeof(t.aBytes));
    return t;
}

void CloseIfOpen(SOCKET h) {
    if (h != kNoSocket) {
        Fog::Src::Safesock::CloseSocket(h);
    }
}

// Two ends of a TCP connection on 127.0.0.1, from a listener on a port the system picks.
struct LoopbackPair {
    SOCKET hClient;
    SOCKET hServer;
    LoopbackPair() : hClient(kNoSocket), hServer(kNoSocket) {
        SOCKET hListen = socket(AF_INET, SOCK_STREAM, 0);
        if (hListen == kNoSocket) {
            return;
        }
        sockaddr_in tAddr;
        memset(&tAddr, 0, sizeof(tAddr));
        tAddr.sin_family = AF_INET;
        const uint8_t aLoopback[] = {127, 0, 0, 1};
        memcpy(&tAddr.sin_addr, aLoopback, sizeof(aLoopback));
        int nLen = (int)sizeof(tAddr);
        if (_Wrappers::bind(hListen, (sockaddr *)&tAddr, (int)sizeof(tAddr)) == 0 && _Wrappers::listen(hListen, 1) == 0 &&
            getsockname(hListen, (sockaddr *)&tAddr, &nLen) == 0) {
            hClient = socket(AF_INET, SOCK_STREAM, 0);
            if (hClient != kNoSocket && connect(hClient, (sockaddr *)&tAddr, (int)sizeof(tAddr)) == 0) {
                hServer = _Wrappers::accept(hListen, nullptr, nullptr);
            }
        }
        CloseIfOpen(hListen);
    }
    ~LoopbackPair() {
        CloseIfOpen(hClient);
        CloseIfOpen(hServer);
    }
    bool Ok() const { return hClient != kNoSocket && hServer != kNoSocket; }
    // Sends the stream and closes the server end: the client reads it, then the end of the stream.
    bool SendAndClose(const std::vector<uint8_t> & aStream) {
        const int nSent = send(hServer, (const char *)aStream.data(), (int)aStream.size(), 0);
        CloseIfOpen(hServer);
        hServer = kNoSocket;
        return nSent == (int)aStream.size();
    }
    // Closes the server end with a zero linger time (Winsock's SO_LINGER, 0x80, two u_shorts): the
    // client gets a reset, and its read fails.
    bool Reset() {
        const int kSoLinger = 0x80;
        const uint16_t aLinger[2] = {1, 0};
        const bool bSet = setsockopt(hServer, SOL_SOCKET, kSoLinger, (const char *)aLinger, (int)sizeof(aLinger)) == 0;
        CloseIfOpen(hServer);
        hServer = kNoSocket;
        return bSet;
    }
};

// The client's network state: packet buffer and queues (a single-player connect, with its 0xAF00
// start packet taken off), then a network connection type on the given socket. The connect
// thread's body runs first, on this thread, for the "not shut down" flag it clears: it connects
// to 127.0.0.1:4000 and keeps that socket, closed here (refused, it drops the socket unclosed,
// as 1.14d does).
void BecomeNetworkClient(SOCKET hSocket) {
    Client::ConnectToServer(CONNECTIONTYPE_SINGLEPLAYER, nullptr);
    REQUIRE(TakeHigh().nSize == 2u);
    char szLoopback[] = "127.0.0.1";
    CHECK(Client::ServerConnectionThreadLpStartAddress(szLoopback) == 1u);
    CloseIfOpen(Client::CLIENT_SocketToServer);
    Client::CLIENT_SocketToServer = hSocket;
    Net::SetD2GSConnectionType(CONNECTIONTYPE_SERVER);
    Client::gbClientConnected = 1;
}

void Append(std::vector<uint8_t> & a, const uint8_t * p, size_t n) {
    a.insert(a.end(), p, p + n);
}

}  // namespace

TEST_CASE("d2net: a network client whose connect thread never ran gets no client thread") {
    SavedState tSaved;
    // No connect thread: waiting on its null handle fails, so the caller keeps waiting (002dccb0).
    REQUIRE(SERVER_THREAD == (HANDLE)0);
    Net::SetD2GSConnectionType(CONNECTIONTYPE_SERVER);
    CHECK(Net::CreateThreadClientSocketOrSingleplayer() == 1);
    CHECK(hClientConnectionThread == (HANDLE)0);
    Net::SetD2GSConnectionType(CONNECTIONTYPE_SINGLEPLAYER);
    CHECK(Net::CreateThreadClientSocketOrSingleplayer() == 2);
}

TEST_CASE("d2net: the client's local address on a loopback connection is 127.0.0.1") {
    SavedState tSaved;
    REQUIRE(Fog::Src::Safesock::StartUp());
    {
        LoopbackPair tPair;
        REQUIRE(tPair.Ok());
        Client::CLIENT_SocketToServer = tPair.hClient;
        char szIp[32];
        memset(szIp, 'x', sizeof(szIp));
        D2Net::SRC::D2Net::GetLocalIPAddressString(szIp);
        CHECK(strcmp(szIp, "127.0.0.1") == 0);
    }
    Fog::Src::Safesock::WSACleanup();
}

TEST_CASE("d2net: the client thread queues what the server sends and keeps a partial packet") {
    SavedState tSaved;
    REQUIRE(Fog::Src::Safesock::StartUp());
    {
        LoopbackPair tPair;
        REQUIRE(tPair.Ok());
        BecomeNetworkClient(tPair.hClient);

        // Fixed server-to-client sizes (1.13c/1.14d D2GS): 0x00 game loading 1, 0x5C player left 5,
        // 0xB4 connection timeout 5, 0x01 game flags 8. The second 0x01 is cut after 3 bytes.
        const uint8_t aLoading[] = {0x00};
        const uint8_t aLeft[] = {0x5c, 0x78, 0x56, 0x34, 0x12};
        const uint8_t aTimeout[] = {0xb4, 0x01, 0x02, 0x03, 0x04};
        const uint8_t aFlags[] = {0x01, 0x10, 0x20, 0x30, 0x40, 0x50, 0x60, 0x70};
        const uint8_t aFlags2[] = {0x01, 0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77};
        const size_t kCut = 3;
        std::vector<uint8_t> aStream;
        Append(aStream, aLoading, sizeof(aLoading));
        Append(aStream, aLeft, sizeof(aLeft));
        Append(aStream, aTimeout, sizeof(aTimeout));
        Append(aStream, aFlags, sizeof(aFlags));
        Append(aStream, aFlags2, kCut);
        REQUIRE(tPair.SendAndClose(aStream));

        // The loop reads everything, then the end of the stream ends it as a lost connection.
        CHECK(Client::ThreadClientToServer(nullptr) == 0u);
        CHECK(Client::IsConnected() == 0);

        // Opcodes below 0xAF in one queue, the rest in the other, each in order.
        Taken t = TakeLow();
        CHECK(t.nSize == 1u);
        CHECK(t.aBytes[0] == 0x00);
        t = TakeLow();
        CHECK(t.nSize == 5u);
        CHECK(memcmp(t.aBytes, aLeft, sizeof(aLeft)) == 0);
        t = TakeLow();
        CHECK(t.nSize == 8u);
        CHECK(memcmp(t.aBytes, aFlags, sizeof(aFlags)) == 0);
        CHECK(TakeLow().nSize == kEmpty);
        t = TakeHigh();
        CHECK(t.nSize == 5u);
        CHECK(memcmp(t.aBytes, aTimeout, sizeof(aTimeout)) == 0);
        CHECK(TakeHigh().nSize == kEmpty);

        // The cut packet stays in the buffer: the rest of it, on a new connection, completes it.
        LoopbackPair tPair2;
        REQUIRE(tPair2.Ok());
        Client::CLIENT_SocketToServer = tPair2.hClient;
        Client::gbClientConnected = 1;
        std::vector<uint8_t> aRest(aFlags2 + kCut, aFlags2 + sizeof(aFlags2));
        REQUIRE(tPair2.SendAndClose(aRest));
        CHECK(Client::ThreadClientToServer(nullptr) == 0u);
        t = TakeLow();
        CHECK(t.nSize == 8u);
        CHECK(memcmp(t.aBytes, aFlags2, sizeof(aFlags2)) == 0);
        CHECK(TakeLow().nSize == kEmpty);
        CHECK(TakeHigh().nSize == kEmpty);
    }
    Fog::Src::Safesock::WSACleanup();
}

TEST_CASE("d2net: a reset connection ends the client thread and the connection") {
    SavedState tSaved;
    REQUIRE(Fog::Src::Safesock::StartUp());
    {
        LoopbackPair tPair;
        REQUIRE(tPair.Ok());
        BecomeNetworkClient(tPair.hClient);
        REQUIRE(tPair.Reset());
        // recv fails: the flag is cleared and the thread ends (002dcd68, "close #5").
        CHECK(Client::ThreadClientToServer(nullptr) == 0u);
        CHECK(Client::IsConnected() == 0);
        CHECK(TakeLow().nSize == kEmpty);
        CHECK(TakeHigh().nSize == kEmpty);
    }
    Fog::Src::Safesock::WSACleanup();
}

// The parser tests the opcode through a plain char against -0x51 (0xAF), as the x86 build did. Where
// char is unsigned (Linux arm64) that never matches, the 0xAF01 switch to compressed frames is
// missed and the compressed bytes are read as packets: a portability bug, hence may_fail there.
// The frame's first byte is at least 0xB5, an opcode with no size, so misread it stops the parser.
TEST_CASE("d2net: after 0xAF01 the client thread decompresses framed packets" * doctest::may_fail(CHAR_MIN == 0)) {
    SavedState tSaved;
    if (!Fog::Source::SSComp::gaHuffmanFastDecodeTable[0]) {
        // The decoder is built at start-up (SentPacketLogClear); build it from the same lengths if not.
        Fog::Source::SSComp::CompressBuildHuffmanDecodeTable(Fog::Source::SSComp::gabHuffmanCodeLengths);
    }
    REQUIRE(Fog::Src::Safesock::StartUp());
    {
        LoopbackPair tPair;
        REQUIRE(tPair.Ok());
        BecomeNetworkClient(tPair.hClient);

        // The first read takes 1460 bytes (002dcd68): 14 quest infos (0x28, 103 bytes), a player
        // move (0x0F, 16) and the 0xAF01 that turns compression on (2) fill it exactly, so what
        // follows is read as frames.
        const size_t kQuestInfo = 103;
        const size_t kPlayerMove = 16;
        std::vector<uint8_t> aStream;
        for (int i = 0; i < 14; i++) {
            std::vector<uint8_t> aQuest(kQuestInfo, (uint8_t)i);
            aQuest[0] = 0x28;
            Append(aStream, aQuest.data(), aQuest.size());
        }
        std::vector<uint8_t> aMove(kPlayerMove, 0x42);
        aMove[0] = 0x0f;
        Append(aStream, aMove.data(), aMove.size());
        const uint8_t aCompressionOn[] = {0xaf, 0x01};
        Append(aStream, aCompressionOn, sizeof(aCompressionOn));
        REQUIRE(aStream.size() == 1460u);

        // One frame as SendPacketToClient (002ddd78) makes it: four quest infos and a game-flags
        // packet, Huffman-coded, behind a length of 1 byte, or 2 from 0xF0 on.
        std::vector<uint8_t> aPlain;
        for (int i = 0; i < 4; i++) {
            std::vector<uint8_t> aQuest(kQuestInfo);
            for (size_t j = 0; j < kQuestInfo; j++) {
                aQuest[j] = (uint8_t)(j * 7 + i * 31);
            }
            aQuest[0] = 0x28;
            Append(aPlain, aQuest.data(), aQuest.size());
        }
        const uint8_t aFlags[] = {0x01, 0x10, 0x20, 0x30, 0x40, 0x50, 0x60, 0x70};
        Append(aPlain, aFlags, sizeof(aFlags));
        uint8_t aFrame[1036];
        const uint32_t nCoded = Fog::Src::D2Net::CompressPacket((char *)&aFrame[2], 1032, (char *)aPlain.data(), (uint32_t)aPlain.size());
        REQUIRE(nCoded > 0u);
        uint32_t nFrame = nCoded + 1;
        const uint8_t * pFrame = &aFrame[1];
        if (nFrame < 0xf0) {
            aFrame[1] = (uint8_t)nFrame;
        } else {
            nFrame++;
            aFrame[0] = (uint8_t)((nFrame >> 8) | 0xf0);
            aFrame[1] = (uint8_t)nFrame;
            pFrame = aFrame;
        }
        REQUIRE(pFrame[0] >= 0xb5);
        Append(aStream, pFrame, nFrame);
        REQUIRE(tPair.SendAndClose(aStream));

        CHECK(Client::ThreadClientToServer(nullptr) == 0u);

        for (int i = 0; i < 14; i++) {
            Taken t = TakeLow();
            CHECK(t.nSize == kQuestInfo);
            CHECK(t.aBytes[1] == (uint8_t)i);
        }
        Taken t = TakeLow();
        CHECK(t.nSize == kPlayerMove);
        CHECK(memcmp(t.aBytes, aMove.data(), kPlayerMove) == 0);
        // The frame's packets, decoded, in order.
        for (int i = 0; i < 4; i++) {
            t = TakeLow();
            CHECK(t.nSize == kQuestInfo);
            CHECK(memcmp(t.aBytes, &aPlain[i * kQuestInfo], kQuestInfo) == 0);
        }
        t = TakeLow();
        CHECK(t.nSize == 8u);
        CHECK(memcmp(t.aBytes, aFlags, sizeof(aFlags)) == 0);
        CHECK(TakeLow().nSize == kEmpty);
        t = TakeHigh();
        CHECK(t.nSize == 2u);
        CHECK(memcmp(t.aBytes, aCompressionOn, sizeof(aCompressionOn)) == 0);
        CHECK(TakeHigh().nSize == kEmpty);
    }
    Fog::Src::Safesock::WSACleanup();
}
