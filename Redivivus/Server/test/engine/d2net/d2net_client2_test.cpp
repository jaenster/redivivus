// Redivivus' own code, not recovered from any Blizzard binary.
//
// More of D2Net's client (Src/Client.cpp, cases of redivivus_engine_test): the receive-buffer
// parser on an empty buffer, and the network client's send and shutdown on the invalid socket a
// client has before it connects (CLIENT_SocketToServer is -1), so no socket is opened. The
// connection starts as single player, which needs no thread.
#include "Source/D2Net/Src/Client.h"
#include "Source/D2Net/Src/Server.h"
#include "Source/D2Net/D2Net.globals.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <string.h>

namespace {

namespace Net = D2Net::Game::Server;
namespace Client = D2Net::SRC::Client;

const uint32_t kEmpty = 0xffffffffu;  // ExtractPacketSize's "no packet"
const SOCKET kNoSocket = (SOCKET)-1;

// The connection state a case changes, put back at its end.
struct SavedState {
    eD2GSConnectionType nType;
    int nConnected;
    SOCKET hSocket;
    SavedState()
        : nType(Net::nD2GSConnectionType), nConnected(Client::gbClientConnected), hSocket(Client::CLIENT_SocketToServer) {}
    ~SavedState() {
        Net::SetD2GSConnectionType(nType);
        Client::gbClientConnected = nConnected;
        Client::CLIENT_SocketToServer = hSocket;
    }
};

uint32_t TakeLow() {
    char aBytes[0x210];
    return Client::ExtractPacketSizeTo0xAE(aBytes, sizeof(aBytes));
}

uint32_t TakeHigh() {
    char aBytes[0x210];
    return Client::ExtractPacketSizeFrom0xAE(aBytes, sizeof(aBytes));
}

}  // namespace

TEST_CASE("d2net: parsing an empty receive buffer queues nothing") {
    SavedState tSaved;
    Client::ConnectToServer(CONNECTIONTYPE_SINGLEPLAYER, nullptr);
    REQUIRE(TakeHigh() == 2u);  // the 0xAF00 start packet
    // No bytes received: no packet, and no compression packet seen (002dd320).
    CHECK(Client::ParseReceiveBufferIntoPacketQueues() == 0);
    CHECK(TakeLow() == kEmpty);
    CHECK(TakeHigh() == kEmpty);
    Net::SetD2GSConnectionType(CONNECTIONTYPE_SINGLEPLAYER);
    Client::ShutdownConnection();
}

TEST_CASE("d2net: a network client whose send fails is no longer connected") {
    SavedState tSaved;
    Client::ConnectToServer(CONNECTIONTYPE_SINGLEPLAYER, nullptr);
    REQUIRE(TakeHigh() == 2u);
    Net::SetD2GSConnectionType(CONNECTIONTYPE_SERVER);
    Client::CLIENT_SocketToServer = kNoSocket;
    Client::SetConnected(1);
    REQUIRE(Client::IsConnected() == 1);
    // send() on the invalid socket fails: 0 bytes sent and the connected flag cleared (002dd549).
    char aPacket[] = {0x01, 0x10, 0x00, 0x20, 0x00};  // walk to location, 5
    CHECK(Client::SendPacketAfterChecks(sizeof(aPacket), 0, aPacket) == 0u);
    CHECK(Client::IsConnected() == 0);
    // Nothing went to the single-player loop either.
    CHECK(TakeLow() == kEmpty);
    Net::SetD2GSConnectionType(CONNECTIONTYPE_SINGLEPLAYER);
    Client::ShutdownConnection();
}

TEST_CASE("d2net: shutting down a network client closes its socket and drops the buffer") {
    SavedState tSaved;
    Client::ConnectToServer(CONNECTIONTYPE_SINGLEPLAYER, nullptr);
    Net::SetD2GSConnectionType(CONNECTIONTYPE_SERVER);
    Client::CLIENT_SocketToServer = kNoSocket;
    Client::gbClientConnected = 1;
    REQUIRE(Client::IsConnected() == 1);
    // The start packet is still queued: ShutdownConnection frees both queues.
    Client::ShutdownConnection();
    CHECK(Client::CLIENT_SocketToServer == kNoSocket);
    // Without the packet buffer a network client is not connected, whatever the flag says.
    const int nFlag = Client::gbClientConnected;
    CHECK(nFlag == 1);
    CHECK(Client::IsConnected() == 0);
    char aPacket[] = {0x6d, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
    CHECK(Client::SendPacketAfterChecks(sizeof(aPacket), 0, aPacket) == 0u);
}
