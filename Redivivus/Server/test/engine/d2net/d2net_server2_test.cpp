// Redivivus' own code, not recovered from any Blizzard binary.
//
// D2Net's client packet classifier (Src/Server.cpp CheckIfPacketSizeIsCorrect, cases of
// redivivus_engine_test) on a chat packet (0x15) whose strings make it longer than the 0x204-byte
// packet buffer: refused with 4, while one of exactly 0x204 bytes is dispatched as class 1.
#include "Source/D2Net/Src/Server.h"
#include "Source/D2Net/D2Net.globals.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <string.h>

#include <vector>

namespace {

namespace Net = D2Net::Game::Server;

const int kMaxPacket = 0x204;

// 0x15 chat: opcode, a word of chat type, then the name, the message and a third string, each
// NUL-terminated. Empty name and third string, so the message is nSize - 6 characters.
std::vector<uint8_t> Chat(int nSize) {
    std::vector<uint8_t> a(nSize, 'm');
    a[0] = 0x15;
    a[1] = 1;
    a[2] = 0;
    a[3] = 0;                 // empty name
    a[nSize - 2] = 0;         // the message's end
    a[nSize - 1] = 0;         // empty third string
    return a;
}

struct Classified {
    int32_t nResult;
    uint32_t nPacketSize;
    int nUnknown;
    int nClass;
    int nTimeoutMs;
    explicit Classified(std::vector<uint8_t> & a)
        : nPacketSize(0xdeadbeef), nUnknown(-7), nClass(-7), nTimeoutMs(-7) {
        nResult = Net::CheckIfPacketSizeIsCorrect(a.data(), a.size(), &nPacketSize, &nUnknown, &nClass, &nTimeoutMs, 0, 0, 0);
    }
};

}  // namespace

TEST_CASE("d2net: a client packet longer than 0x204 bytes is refused") {
    std::vector<uint8_t> aFits = Chat(kMaxPacket);
    Classified tFits(aFits);
    CHECK(tFits.nResult == 1);
    CHECK(tFits.nPacketSize == (uint32_t)kMaxPacket);
    CHECK(tFits.nClass == 1);
    CHECK(tFits.nTimeoutMs == 100);

    // One byte more: 4, the outputs untouched.
    std::vector<uint8_t> aLong = Chat(kMaxPacket + 1);
    Classified tLong(aLong);
    CHECK(tLong.nResult == 4);
    CHECK(tLong.nPacketSize == 0xdeadbeef);
    CHECK(tLong.nClass == -7);

    // Far past the buffer, still refused before any dispatch.
    std::vector<uint8_t> aHuge = Chat(2000);
    CHECK(Classified(aHuge).nResult == 4);
}
