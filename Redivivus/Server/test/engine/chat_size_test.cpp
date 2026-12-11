// Redivivus' own code, not recovered from any Blizzard binary.
//
// The size of a client's 0x14/0x15 chat packet (cases of redivivus_engine_test, engine_test.h):
// three NUL-terminated strings after a 3-byte header, each of which must end within the bytes
// received. The shipped size routine added the third string's first (signed) byte instead of
// its length, so a third string starting with a byte >= 0x80 gave a size shorter than the
// packet and the handler read the previous packet's bytes.
#include "Source/D2Net/Src/Server.h"
#include "Redivivus/Server/test/engine/engine_test.h"

namespace {

int32_t ChatSize(const char * pBytes, size_t nSize, int * pSize) {
    *pSize = -12345;
    return D2Net::Game::Server::GetOutgoingPacketSizeFromTableAndVariableSize((char *)pBytes, nSize, pSize);
}

}  // namespace

TEST_CASE("chat size: three strings give the bytes through the third NUL") {
    const char aPacket[] = {0x15, 0x01, 0x00, 'h', 'i', 0x00, 0x00, 'a', 'b', 'c', 0x00};
    int nSize;
    REQUIRE(ChatSize(aPacket, sizeof(aPacket), &nSize) != 0);
    CHECK(nSize == (int)sizeof(aPacket));
}

TEST_CASE("chat size: a third string starting with a high byte counts its length") {
    const char aPacket[] = {0x14, 0x00, 0x00, 'x', 0x00, 0x00, (char)0xff, 'y', 0x00};
    int nSize;
    REQUIRE(ChatSize(aPacket, sizeof(aPacket), &nSize) != 0);
    CHECK(nSize == (int)sizeof(aPacket));
}

TEST_CASE("chat size: a string not terminated within the bytes received is incomplete") {
    // Bytes past the received ones are NULs, so an unbounded strlen would stop there.
    const char aBuffer[16] = {0x15, 0x01, 0x00, 'h', 'i', 0x00, 'm', 0x00, 'n', 'o'};
    int nSize;
    CHECK(ChatSize(aBuffer, 10, &nSize) == 0);
    CHECK(ChatSize(aBuffer, 4, &nSize) == 0);
    CHECK(ChatSize(aBuffer, 3, &nSize) == 0);
}
