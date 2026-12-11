// Redivivus' own code, not recovered from any Blizzard binary.
//
// Server-to-client packets built on the stack (cases of redivivus_engine_test, engine_test.h):
// every byte a sender queues must be one it wrote or zeroed, never what an earlier call left on
// the stack. Each case dirties the stack, calls a sender whose shipped code leaves bytes of its
// packet unwritten, and reads the queued bytes from the client's free packet list.
#include "Source/D2Client/D2ClientStrc.h"
#include "Source/D2Game/Game/Clients.h"
#include "Source/D2Game/Game/SCmd.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <string.h>

namespace {

// Fill the stack below the caller with a pattern no sender writes.
__attribute__((noinline)) void DirtyStack() {
    volatile uint8_t aBytes[4096];
    for (size_t i = 0; i < sizeof(aBytes); i++) {
        aBytes[i] = 0xa5;
    }
}

// A client with no game whose next packet list is pList: sQueuePacketForClient takes it from
// pEmpty and writes the packet at its start.
struct CaptureClient {
    D2ClientStrc sClient;
    D2PacketListStrc sList;

    CaptureClient() {
        memset(&sClient, 0, sizeof(sClient));
        memset(&sList, 0, sizeof(sList));
        sClient.pEmpty = &sList;
    }
};

}  // namespace

TEST_CASE("packet padding: 0x62 interaction stop zeroes its unused byte") {
    CaptureClient tCapture;
    DirtyStack();
    D2Game::GAME::SCmd::SendInteractionStop(&tCapture.sClient, 0x62, 1, 0x11223344, 0);
    REQUIRE(tCapture.sList.nSize == 7);
    const uint8_t aExpected[7] = {0x62, 0x01, 0x44, 0x33, 0x22, 0x11, 0x00};
    CHECK(memcmp(tCapture.sList.pBytes, aExpected, sizeof(aExpected)) == 0);
}

TEST_CASE("packet padding: 0x7E load monster cofs sends only its opcode") {
    CaptureClient tCapture;
    DirtyStack();
    D2Game::GAME::SCmd::SendLoadMonsterCof(&tCapture.sClient, 0xdeadbeef);
    REQUIRE(tCapture.sList.nSize == 5);
    const uint8_t aExpected[5] = {0x7e, 0x00, 0x00, 0x00, 0x00};
    CHECK(memcmp(tCapture.sList.pBytes, aExpected, sizeof(aExpected)) == 0);
}

TEST_CASE("packet padding: 0x2A npc transaction zeroes bytes 3 to 6") {
    CaptureClient tCapture;
    DirtyStack();
    D2Game::GAME::SCmd::SendNpcTransaction(&tCapture.sClient, 0x2a, 0x0b, 1234, -1, 0);
    REQUIRE(tCapture.sList.nSize == 15);
    const uint8_t* pBytes = (const uint8_t*)tCapture.sList.pBytes;
    CHECK(pBytes[0] == 0x2a);
    CHECK(pBytes[1] == 0x00);
    CHECK(pBytes[2] == 0x0b);
    for (int i = 3; i < 7; i++) {
        CHECK(pBytes[i] == 0x00);
    }
}
