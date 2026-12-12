// Redivivus' own code, not recovered from any Blizzard binary.
//
// Fog's packet Huffman coder (Src/D2Net.cpp, cases of redivivus_engine_test): CompressPacket
// (1.14d mac 002ececd) and DecompressPacket over the fixed D2GS code lengths
// (gabHuffmanCodeLengths): sizes, round trips and the output-buffer limits of both.
#include "Source/Fog/Src/D2Net.h"
#include "Source/Fog/Source/SSComp.h"
#include "Source/Fog/Fog.globals.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <string.h>

#include <vector>

namespace {

namespace SSComp = Fog::Source::SSComp;
namespace FogNet = Fog::Src::D2Net;

// The decoder is built at start-up (SentPacketLogClear); build it from the same lengths if not yet.
void EnsureCoder() {
    if (!SSComp::gaHuffmanFastDecodeTable[0]) {
        SSComp::CompressBuildHuffmanDecodeTable(SSComp::gabHuffmanCodeLengths);
    }
}

// Bits the coder spends on the bytes: the sum of their code lengths.
uint32_t CodeBits(const std::vector<uint8_t> & a) {
    uint32_t nBits = 0;
    for (size_t i = 0; i < a.size(); i++) {
        nBits += SSComp::gabHuffmanCodeLengths[a[i]];
    }
    return nBits;
}

uint32_t Compress(std::vector<uint8_t> & aOut, uint32_t nOutSize, std::vector<uint8_t> & aIn) {
    aOut.assign(nOutSize + 1, 0xcc);
    return FogNet::CompressPacket((char *)aOut.data(), nOutSize, (char *)aIn.data(), (uint32_t)aIn.size());
}

// Bytes of every kind: short codes (0x00) and long ones, all 256 values.
std::vector<uint8_t> Mixed() {
    std::vector<uint8_t> a;
    for (int i = 0; i < 256; i++) {
        a.push_back((uint8_t)i);
        a.push_back((uint8_t)(i * 37 + 11));
        a.push_back(0);
    }
    return a;
}

}  // namespace

TEST_CASE("fog: CompressPacket spends each byte's code length, rounded up to a byte") {
    EnsureCoder();
    // 0x00 has the 1-bit code of the D2GS table: eight of them are one byte.
    std::vector<uint8_t> aZeros(8, 0);
    std::vector<uint8_t> aOut;
    REQUIRE(SSComp::gabHuffmanCodeLengths[0] == 1);
    CHECK(Compress(aOut, 64, aZeros) == 1u);
    CHECK(aOut[1] == 0xcc);

    std::vector<uint8_t> aMixed = Mixed();
    const uint32_t nBytes = (CodeBits(aMixed) + 7) / 8;
    CHECK(Compress(aOut, 2048, aMixed) == nBytes);
    CHECK(aOut[nBytes] == 0xcc);

    // Nothing in, nothing out.
    std::vector<uint8_t> aNone;
    CHECK(Compress(aOut, 16, aNone) == 0u);
    CHECK(aOut[0] == 0xcc);
}

TEST_CASE("fog: DecompressPacket gives back what CompressPacket coded") {
    EnsureCoder();
    std::vector<uint8_t> aMixed = Mixed();
    std::vector<uint8_t> aCoded;
    const uint32_t nCoded = Compress(aCoded, 2048, aMixed);
    REQUIRE(nCoded > 0u);
    std::vector<uint8_t> aPlain(aMixed.size() + 16, 0xcc);
    const int32_t nPlain = FogNet::DecompressPacket((char *)aPlain.data(), (uint32_t)aPlain.size(), (char *)aCoded.data(), nCoded);
    CHECK(nPlain == (int32_t)aMixed.size());
    CHECK(memcmp(aPlain.data(), aMixed.data(), aMixed.size()) == 0);
    CHECK(aPlain[aMixed.size()] == 0xcc);

    // One packet of each fixed kind the game sends often: a 0x0F player move.
    std::vector<uint8_t> aMove;
    const uint8_t aBytes[] = {0x0f, 0x00, 0x01, 0x00, 0x00, 0x00, 0x01, 0x10, 0x27, 0x14, 0x13, 0x00, 0x10, 0x27, 0x14, 0x13};
    aMove.assign(aBytes, aBytes + sizeof(aBytes));
    const uint32_t nMoveCoded = Compress(aCoded, 64, aMove);
    CHECK(nMoveCoded == (CodeBits(aMove) + 7) / 8);
    std::vector<uint8_t> aBack(64, 0xcc);
    CHECK(FogNet::DecompressPacket((char *)aBack.data(), 64, (char *)aCoded.data(), nMoveCoded) == (int32_t)sizeof(aBytes));
    CHECK(memcmp(aBack.data(), aBytes, sizeof(aBytes)) == 0);
}

TEST_CASE("fog: the Huffman coder fails on an output buffer too small") {
    EnsureCoder();
    std::vector<uint8_t> aOut;
    // A whole number of bytes: the last full byte does not fit.
    std::vector<uint8_t> aZeros(16, 0);
    CHECK(Compress(aOut, 2, aZeros) == 2u);
    CHECK(Compress(aOut, 1, aZeros) == 0u);
    // A part byte left over: the pending bits do not fit.
    std::vector<uint8_t> aNine(9, 0);
    CHECK(Compress(aOut, 2, aNine) == 2u);
    CHECK(Compress(aOut, 1, aNine) == 0u);

    // Decoding stops with 0 when the plain bytes do not fit.
    std::vector<uint8_t> aMixed = Mixed();
    std::vector<uint8_t> aCoded;
    const uint32_t nCoded = Compress(aCoded, 2048, aMixed);
    REQUIRE(nCoded > 0u);
    std::vector<uint8_t> aPlain(aMixed.size(), 0xcc);
    CHECK(FogNet::DecompressPacket((char *)aPlain.data(), (uint32_t)aMixed.size() - 1, (char *)aCoded.data(), nCoded) == 0);
    CHECK(FogNet::DecompressPacket((char *)aPlain.data(), (uint32_t)aMixed.size(), (char *)aCoded.data(), nCoded) == (int32_t)aMixed.size());
}
