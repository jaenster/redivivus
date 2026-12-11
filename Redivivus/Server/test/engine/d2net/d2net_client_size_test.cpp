// Redivivus' own code, not recovered from any Blizzard binary.
//
// D2Net's client packet queues (cases of redivivus_engine_test, engine_test.h): a single-player
// connection (no socket, no thread) splits the server's byte stream into packets by their
// sizes, queues opcodes below 0xAF and from 0xAF on in two lists, and hands them out in order
// (ExtractPacketSize, 1.14d mac 002dd7d1). Also the connected flag and the list helpers of
// D2Net.cpp on a list the case builds itself.
#include "Source/D2Net/Src/Client.h"
#include "Source/D2Net/Src/D2Net.h"
#include "Source/D2Net/Src/Server.h"
#include "Source/D2Net/D2Net.globals.h"
#include "Source/Fog/Fog.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <string.h>

namespace {

namespace Net = D2Net::Game::Server;
namespace Client = D2Net::SRC::Client;

const uint32_t kEmpty = 0xffffffffu;  // ExtractPacketSize's "no packet"

// A single-player client connection, shut down at the end of the case. ConnectToServer
// queues the 0xAF00 start packet (SendStartLogon, 002ddf73) in the list from 0xAF on.
struct SinglePlayerClient {
    eD2GSConnectionType nSavedType;
    int nSavedConnected;

    SinglePlayerClient()
        : nSavedType(Net::nD2GSConnectionType), nSavedConnected(Client::gbClientConnected) {
        Client::ConnectToServer(CONNECTIONTYPE_SINGLEPLAYER, nullptr);
    }
    ~SinglePlayerClient() {
        // Shut down as single player: a network client would close its socket.
        Net::SetD2GSConnectionType(CONNECTIONTYPE_SINGLEPLAYER);
        Client::ShutdownConnection();
        Net::SetD2GSConnectionType(nSavedType);
        Client::gbClientConnected = nSavedConnected;
    }
};

struct Taken {
    uint32_t nSize;
    uint8_t aBytes[0x210];
};

Taken TakeLow(uint32_t nBufferSize = 0x204) {
    Taken t;
    memset(t.aBytes, 0xcc, sizeof(t.aBytes));
    t.nSize = Client::ExtractPacketSizeTo0xAE((char *)t.aBytes, nBufferSize);
    return t;
}

Taken TakeHigh(uint32_t nBufferSize = 0x204) {
    Taken t;
    memset(t.aBytes, 0xcc, sizeof(t.aBytes));
    t.nSize = Client::ExtractPacketSizeFrom0xAE((char *)t.aBytes, nBufferSize);
    return t;
}

void Feed(const uint8_t * pBytes, size_t nSize) {
    Client::HandleIncomingBufferAndCreatePacket((char *)pBytes, nSize);
}

}  // namespace

TEST_CASE("d2net: a single-player connection starts with the 0xAF00 packet") {
    SinglePlayerClient tClient;
    CHECK(Net::CheckIfConnectionTypeIsSinglePlayer() == 1);
    Taken tStart = TakeHigh();
    CHECK(tStart.nSize == 2);
    CHECK(tStart.aBytes[0] == 0xaf);
    CHECK(tStart.aBytes[1] == 0x00);
    CHECK(TakeHigh().nSize == kEmpty);
    CHECK(TakeLow().nSize == kEmpty);
}

TEST_CASE("d2net: the client splits a stream by packet size into two queues in order") {
    SinglePlayerClient tClient;
    REQUIRE(TakeHigh().nSize == 2);  // the start packet
    const uint8_t aStream[] = {
        0x00,                                            // game loading, 1
        0xb4, 0x11, 0x22, 0x33, 0x44,                    // connection timeout, 5
        0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08,  // game flags, 8
        0xae, 0x02, 0x00, 0xaa, 0xbb,                    // warden, 2 + 3: below 0xAF
        0xaf, 0x01,                                      // compressed start, 2: from 0xAF on
        0x9c, 0x05, 0x04, 0x99,                          // item action, its byte 2 says 4
        0xb0,                                            // connection terminated, 1
    };
    Feed(aStream, sizeof(aStream));

    Taken t = TakeLow();
    CHECK(t.nSize == 1);
    CHECK(t.aBytes[0] == 0x00);
    t = TakeLow();
    CHECK(t.nSize == 8);
    CHECK(memcmp(t.aBytes, &aStream[6], 8) == 0);
    t = TakeLow();
    CHECK(t.nSize == 5);
    CHECK(memcmp(t.aBytes, &aStream[14], 5) == 0);
    t = TakeLow();
    CHECK(t.nSize == 4);
    CHECK(memcmp(t.aBytes, &aStream[21], 4) == 0);
    CHECK(TakeLow().nSize == kEmpty);

    t = TakeHigh();
    CHECK(t.nSize == 5);
    CHECK(memcmp(t.aBytes, &aStream[1], 5) == 0);
    t = TakeHigh();
    CHECK(t.nSize == 2);
    CHECK(t.aBytes[0] == 0xaf);
    CHECK(t.aBytes[1] == 0x01);
    t = TakeHigh();
    CHECK(t.nSize == 1);
    CHECK(t.aBytes[0] == 0xb0);
    CHECK(TakeHigh().nSize == kEmpty);
}

TEST_CASE("d2net: the client stops at an opcode it has no size for") {
    // 0x17 has size 0: the rest of the buffer is dropped (002dd5e9).
    SinglePlayerClient tClient;
    REQUIRE(TakeHigh().nSize == 2);
    const uint8_t aStream[] = {0x02, 0x17, 0x00, 0x06};
    Feed(aStream, sizeof(aStream));
    Taken t = TakeLow();
    CHECK(t.nSize == 1);
    CHECK(t.aBytes[0] == 0x02);
    CHECK(TakeLow().nSize == kEmpty);
}

TEST_CASE("d2net: taking a packet copies no more than the buffer size, at most 0x204") {
    SinglePlayerClient tClient;
    REQUIRE(TakeHigh().nSize == 2);
    const uint8_t aFlags[] = {0x01, 0x10, 0x20, 0x30, 0x40, 0x50, 0x60, 0x70};
    Feed(aFlags, sizeof(aFlags));
    Taken t = TakeLow(3);
    CHECK(t.nSize == 8);  // the packet's size, not the bytes copied
    CHECK(memcmp(t.aBytes, aFlags, 3) == 0);
    CHECK(t.aBytes[3] == 0xcc);

    Feed(aFlags, sizeof(aFlags));
    t = TakeLow(0x1000);
    CHECK(t.nSize == 8);
    CHECK(memcmp(t.aBytes, aFlags, 8) == 0);
    CHECK(t.aBytes[0x204] == 0xcc);  // clamped to the 0x204-byte packet buffer
}

TEST_CASE("d2net: an uncapped single-player client holds a packet for 500 ms") {
    // ExtractPacketSize gives nothing while a packet is younger than 500 ticks.
    SinglePlayerClient tClient;
    REQUIRE(TakeHigh().nSize == 2);
    Net::SetD2GSConnectionType(CONNECTIONTYPE_SINGLEPLAYERUNCAPPED);
    const uint8_t aPacket[] = {0x04};
    Feed(aPacket, sizeof(aPacket));
    CHECK(TakeLow().nSize == kEmpty);
    Net::SetD2GSConnectionType(CONNECTIONTYPE_SINGLEPLAYER);
    Taken t = TakeLow();
    CHECK(t.nSize == 1);
    CHECK(t.aBytes[0] == 0x04);
}

TEST_CASE("d2net: a single-player server send loops back into the client queue") {
    SinglePlayerClient tClient;
    REQUIRE(TakeHigh().nSize == 2);
    uint8_t aPacket[] = {0x5c, 0x78, 0x56, 0x34, 0x12};  // player left game, 5
    CHECK(Net::SendPacketToClient(0, 1, (char *)aPacket, sizeof(aPacket)) == (int32_t)sizeof(aPacket));
    Taken t = TakeLow();
    CHECK(t.nSize == 5);
    CHECK(memcmp(t.aBytes, aPacket, 5) == 0);
}

TEST_CASE("d2net: the QServer single-player hook queues the bytes for the client") {
    // HandleIncomingPacketBuffer (002ddc40) ignores its QServer and always returns 1.
    SinglePlayerClient tClient;
    REQUIRE(TakeHigh().nSize == 2);
    uint8_t aStream[] = {0x97, 0x4f};  // weapon switch, start merc list
    CHECK(Net::HandleIncomingPacketBuffer(nullptr, (char *)aStream, sizeof(aStream)) == 1);
    CHECK(TakeLow().nSize == 1);
    Taken t = TakeLow();
    CHECK(t.nSize == 1);
    CHECK(t.aBytes[0] == 0x4f);
    CHECK(TakeLow().nSize == kEmpty);
}

TEST_CASE("d2net: the connected flag is kept only for a network client") {
    SinglePlayerClient tClient;
    // Single player is always connected and ignores the flag.
    CHECK(Client::IsConnected() == 1);
    Client::gbClientConnected = 0;
    Client::SetConnected(1);
    CHECK(Client::gbClientConnected == 0);
    Client::ClearClientConnected();
    Client::ClearClientConnectedOnSocketError();
    CHECK(Client::IsConnected() == 1);

    Net::SetD2GSConnectionType(CONNECTIONTYPE_SERVER);
    CHECK(Client::IsConnected() == 0);
    Client::SetConnected(1);
    CHECK(Client::IsConnected() == 1);
    Client::ClearClientConnected();
    CHECK(Client::IsConnected() == 0);
    Client::SetConnected(1);
    Client::ClearClientConnectedOnSocketError();
    CHECK(Client::IsConnected() == 0);
}

TEST_CASE("d2net: a network client with no connection is not connected and sends nothing") {
    const eD2GSConnectionType nSaved = Net::nD2GSConnectionType;
    const int nSavedConnected = Client::gbClientConnected;
    Net::SetD2GSConnectionType(CONNECTIONTYPE_SERVER);
    Client::gbClientConnected = 1;
    // No packet buffer outside ConnectToServer .. ShutdownConnection.
    CHECK(Client::IsConnected() == 0);
    char aPacket[] = {0x6d, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
    CHECK(Client::SendPacketAfterChecks(sizeof(aPacket), 0, aPacket) == 0);
    Net::SetD2GSConnectionType(CONNECTIONTYPE_SINGLEPLAYER);
    CHECK(Client::SendPacketAfterChecks(sizeof(aPacket), 0, aPacket) == 0);
    Client::gbClientConnected = nSavedConnected;
    Net::SetD2GSConnectionType(nSaved);
}

// --- D2Net.cpp on a list of the case's own -------------------------------------------------

namespace {

D2OnePacketClientStrc * NewPacket(uint8_t nOpcode, uint32_t nSize, D2OnePacketClientStrc * pNext) {
    D2OnePacketClientStrc * pPacket = (D2OnePacketClientStrc *)Fog::Memory::AllocClientMemory(
        sizeof(D2OnePacketClientStrc), (char *)__FILE__, __LINE__, 0);
    memset(pPacket, 0, sizeof(*pPacket));
    pPacket->pBytes[0] = (char)nOpcode;
    pPacket->nSize = nSize;
    pPacket->pD2PacketClientNext = pNext;
    return pPacket;
}

struct OwnLock {
    _RTL_CRITICAL_SECTION tLock;
    OwnLock() { InitializeCriticalSection(&tLock); }
    ~OwnLock() { DeleteCriticalSection(&tLock); }
};

}  // namespace

TEST_CASE("d2net: ExtractPacketSize takes a list's packets front to back") {
    const eD2GSConnectionType nSaved = Net::nD2GSConnectionType;
    Net::SetD2GSConnectionType(CONNECTIONTYPE_SERVER);
    OwnLock tLock;
    D2OnePacketClientStrc * pList = NewPacket(0x0b, 6, NewPacket(0x97, 1, nullptr));
    char aBytes[16];
    LPCRITICAL_SECTION * pLock = (LPCRITICAL_SECTION *)&tLock.tLock;
    CHECK(D2Net::SRC::D2Net::ExtractPacketSize(pLock, &pList, aBytes, sizeof(aBytes)) == 6);
    CHECK(aBytes[0] == 0x0b);
    REQUIRE(pList != nullptr);
    CHECK(D2Net::SRC::D2Net::ExtractPacketSize(pLock, &pList, aBytes, sizeof(aBytes)) == 1);
    CHECK((uint8_t)aBytes[0] == 0x97);
    CHECK(pList == nullptr);
    CHECK(D2Net::SRC::D2Net::ExtractPacketSize(pLock, &pList, aBytes, sizeof(aBytes)) == kEmpty);
    Net::SetD2GSConnectionType(nSaved);
}

TEST_CASE("d2net: FreeAllClientD2Packets empties a list") {
    OwnLock tLock;
    D2OnePacketClientStrc * pList = NewPacket(1, 1, NewPacket(2, 1, NewPacket(3, 1, nullptr)));
    CHECK(D2Net::SRC::D2Net::FreeAllClientD2Packets(&tLock.tLock, &pList) == TRUE);
    CHECK(pList == nullptr);
    CHECK(D2Net::SRC::D2Net::FreeAllClientD2Packets(&tLock.tLock, &pList) == TRUE);  // empty
    CHECK(pList == nullptr);
}
