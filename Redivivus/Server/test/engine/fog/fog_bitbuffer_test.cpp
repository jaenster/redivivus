// Redivivus' own code, not recovered from any Blizzard binary.
//
// Fog's bit buffer (BitBuffer.cpp), which the save files and packets are written with: values go in
// least significant bit first, a byte filled from bit 0 up. Write/read round trips at odd widths
// and offsets, sign extension, the end-of-buffer bounds, the single-bit and whole-buffer helpers
// and the Huffman reader. Pure: no tables.
#include "Source/Fog/BitBuffer.h"
#include "Source/D2Common/D2BitBufferStrc.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <string.h>

namespace {

namespace BitBuffer = Fog::BitBuffer;

struct Field {
    int32_t nValue;
    int32_t nBits;
};

uint32_t Mask(int32_t nBits) {
    return nBits >= 32 ? 0xffffffffu : (1u << nBits) - 1;
}

}  // namespace

TEST_CASE("fog: bit buffer init starts at bit 0 of the given bytes") {
    uint8_t aBytes[6];
    D2BitBufferStrc tBuf;
    memset(&tBuf, 0xcc, sizeof(tBuf));
    BitBuffer::InitBitBuffer(&tBuf, aBytes, sizeof(aBytes));
    CHECK(tBuf.pBuffer == aBytes);
    CHECK(tBuf.nBitsInBuffer == 48u);
    CHECK(tBuf.nCurrentPos == 0u);
    CHECK(tBuf.nBitsAtPos == 0u);
    CHECK(tBuf.bEnd == 0);
    CHECK(BitBuffer::GetNextPositon(&tBuf) == 0);
}

TEST_CASE("fog: bit buffer packs values from the low bit up") {
    uint8_t aBytes[4];
    memset(aBytes, 0xee, sizeof(aBytes));
    D2BitBufferStrc tBuf;
    BitBuffer::InitBitBuffer(&tBuf, aBytes, sizeof(aBytes));
    BitBuffer::WriteValueToBitBuffer(&tBuf, 5, 3);       // 101
    BitBuffer::WriteValueToBitBuffer(&tBuf, 0x1f, 5);    // 11111 above it
    CHECK(aBytes[0] == 0xfd);
    CHECK(tBuf.nCurrentPos == 1u);
    CHECK(tBuf.nBitsAtPos == 0u);
    BitBuffer::WriteValueToBitBuffer(&tBuf, 0x2ab, 12);  // low byte, then 4 bits
    CHECK(aBytes[1] == 0xab);
    CHECK(aBytes[2] == 0x02);
    CHECK(tBuf.nCurrentPos == 2u);
    CHECK(tBuf.nBitsAtPos == 4u);
    // A partial byte counts as the next position.
    CHECK(BitBuffer::GetNextPositon(&tBuf) == 3);
    // Bits above the width are not written.
    BitBuffer::WriteValueToBitBuffer(&tBuf, -1, 2);
    CHECK(aBytes[2] == 0x32);
}

TEST_CASE("fog: bit buffer round-trips odd widths at odd offsets") {
    const Field aFields[] = {{1, 1}, {0, 1}, {5, 3}, {0x7f, 7}, {0x1234, 13}, {0x2a, 6},  {0x1ffff, 17},
                             {3, 2}, {0x5a5a5a, 23}, {0x12345678, 31}, {0, 9}, {0x0badf00d, 32}, {1, 1}};
    uint8_t aBytes[32];
    memset(aBytes, 0, sizeof(aBytes));
    D2BitBufferStrc tWrite;
    BitBuffer::InitBitBuffer(&tWrite, aBytes, sizeof(aBytes));
    int32_t nTotal = 0;
    for (const Field & f : aFields) {
        BitBuffer::WriteValueToBitBuffer(&tWrite, f.nValue, f.nBits);
        nTotal += f.nBits;
    }
    CHECK(tWrite.bEnd == 0);
    CHECK((int32_t)(tWrite.nCurrentPos * 8 + tWrite.nBitsAtPos) == nTotal);

    D2BitBufferStrc tRead;
    BitBuffer::InitBitBuffer(&tRead, aBytes, sizeof(aBytes));
    for (const Field & f : aFields) {
        CHECK(BitBuffer::ReadUnsigned(&tRead, f.nBits) == ((uint32_t)f.nValue & Mask(f.nBits)));
    }
    CHECK(tRead.bEnd == 0);
    CHECK((uint32_t)tRead.nCurrentPos == (uint32_t)tWrite.nCurrentPos);
    CHECK((uint32_t)tRead.nBitsAtPos == (uint32_t)tWrite.nBitsAtPos);
}

TEST_CASE("fog: bit buffer signed reads extend the top bit") {
    uint8_t aBytes[16];
    memset(aBytes, 0, sizeof(aBytes));
    D2BitBufferStrc tBuf;
    BitBuffer::InitBitBuffer(&tBuf, aBytes, sizeof(aBytes));
    BitBuffer::WriteValueToBitBuffer(&tBuf, -3, 4);
    BitBuffer::WriteValueToBitBuffer(&tBuf, 3, 4);
    BitBuffer::WriteValueToBitBuffer(&tBuf, -1000, 11);
    BitBuffer::WriteValueToBitBuffer(&tBuf, 1000, 11);
    BitBuffer::WriteValueToBitBuffer(&tBuf, -2, 32);
    BitBuffer::WriteValueToBitBuffer(&tBuf, 1, 1);

    D2BitBufferStrc tRead;
    BitBuffer::InitBitBuffer(&tRead, aBytes, sizeof(aBytes));
    CHECK(BitBuffer::ReadSigned(&tRead, 4) == -3);
    CHECK(BitBuffer::ReadSigned(&tRead, 4) == 3);
    CHECK(BitBuffer::ReadSigned(&tRead, 11) == -1000);
    CHECK(BitBuffer::ReadSigned(&tRead, 11) == 1000);
    CHECK(BitBuffer::ReadSigned(&tRead, 32) == -2);
    // A one-bit field reads as -1 when set.
    CHECK(BitBuffer::ReadSigned(&tRead, 1) == -1);

    // The same bits unsigned.
    BitBuffer::InitBitBuffer(&tRead, aBytes, sizeof(aBytes));
    CHECK(BitBuffer::ReadUnsigned(&tRead, 4) == 13u);
}

TEST_CASE("fog: bit buffer stops at its end") {
    uint8_t aBytes[3] = {0, 0, 0};
    D2BitBufferStrc tBuf;
    BitBuffer::InitBitBuffer(&tBuf, aBytes, 2);
    aBytes[2] = 0x99;
    BitBuffer::WriteValueToBitBuffer(&tBuf, 0x3ff, 10);
    CHECK(tBuf.bEnd == 0);
    // 10 + 7 > 16: nothing is written and the position goes to the end.
    BitBuffer::WriteValueToBitBuffer(&tBuf, 0x7f, 7);
    CHECK(tBuf.bEnd == 1);
    CHECK(tBuf.nCurrentPos == 2u);
    CHECK(tBuf.nBitsAtPos == 0u);
    CHECK(aBytes[0] == 0xff);
    CHECK(aBytes[1] == 0x03);
    CHECK(aBytes[2] == 0x99);

    // Exactly filling it is not the end.
    uint8_t aFull[2] = {0, 0};
    BitBuffer::InitBitBuffer(&tBuf, aFull, 2);
    BitBuffer::WriteValueToBitBuffer(&tBuf, 0xbeef, 16);
    CHECK(tBuf.bEnd == 0);
    CHECK(aFull[0] == 0xef);
    CHECK(aFull[1] == 0xbe);

    // A read past the end returns the bits that are there and marks the end.
    BitBuffer::InitBitBuffer(&tBuf, aFull, 2);
    CHECK(BitBuffer::ReadUnsigned(&tBuf, 12) == 0xeefu);
    CHECK(tBuf.bEnd == 0);
    CHECK(BitBuffer::ReadUnsigned(&tBuf, 8) == 0xbu);
    CHECK(tBuf.bEnd == 1);
    CHECK(tBuf.nCurrentPos == 2u);
}

TEST_CASE("fog: bit buffer end-of-byte moves to the next whole byte") {
    uint8_t aBytes[4] = {0xaa, 0xaa, 0xaa, 0xaa};
    D2BitBufferStrc tBuf;
    BitBuffer::InitBitBuffer(&tBuf, aBytes, sizeof(aBytes));
    // At a byte boundary it does nothing.
    BitBuffer::BitBufferEndCurrentByte(&tBuf);
    CHECK(tBuf.nCurrentPos == 0u);
    BitBuffer::WriteValueToBitBuffer(&tBuf, 1, 3);
    BitBuffer::BitBufferEndCurrentByte(&tBuf);
    CHECK(tBuf.nCurrentPos == 1u);
    CHECK(tBuf.nBitsAtPos == 0u);
    // The next byte is cleared for the writer.
    CHECK(aBytes[1] == 0);
    BitBuffer::WriteValueToBitBuffer(&tBuf, 0x5, 4);
    CHECK(aBytes[0] == 0x01);
    CHECK(aBytes[1] == 0x05);
    CHECK(aBytes[2] == 0xaa);
}

TEST_CASE("fog: bit buffer dword-pair write takes the value and width of entry n") {
    int32_t aPairs[] = {0x11, 5, 0x6, 3, 0x1ff, 9};
    uint8_t aBytes[4];
    memset(aBytes, 0, sizeof(aBytes));
    D2BitBufferStrc tBuf;
    BitBuffer::InitBitBuffer(&tBuf, aBytes, sizeof(aBytes));
    BitBuffer::WriteDwordPair(&tBuf, aPairs, 1);
    BitBuffer::WriteDwordPair(&tBuf, aPairs, 2);
    CHECK(tBuf.nCurrentPos * 8 + tBuf.nBitsAtPos == 12u);
    BitBuffer::InitBitBuffer(&tBuf, aBytes, sizeof(aBytes));
    CHECK(BitBuffer::ReadUnsigned(&tBuf, 3) == 6u);
    CHECK(BitBuffer::ReadUnsigned(&tBuf, 9) == 0x1ffu);
}

TEST_CASE("fog: single bits set, test, clear and flip within their byte") {
    char aBits[4] = {0, 0, 0, 0};
    BitBuffer::SetBitAtOffset(aBits, 0);
    BitBuffer::SetBitAtOffset(aBits, 9);
    BitBuffer::SetBitAtOffset(aBits, 31);
    CHECK((uint8_t)aBits[0] == 0x01);
    CHECK((uint8_t)aBits[1] == 0x02);
    CHECK((uint8_t)aBits[3] == 0x80);
    CHECK(BitBuffer::CheckBitAtOffset(aBits, 9));
    CHECK(!BitBuffer::CheckBitAtOffset(aBits, 10));
    CHECK(BitBuffer::CheckBitAtOffset(aBits, 31));
    BitBuffer::UnsetBitAtOffset(aBits, 9);
    CHECK(!BitBuffer::CheckBitAtOffset(aBits, 9));
    CHECK((uint8_t)aBits[1] == 0);
    BitBuffer::XorBitAtOffset(aBits, 20);
    CHECK((uint8_t)aBits[2] == 0x10);
    BitBuffer::XorBitAtOffset(aBits, 20);
    CHECK((uint8_t)aBits[2] == 0);
    BitBuffer::XorBitAtOffset(aBits, 0);
    CHECK((uint8_t)aBits[0] == 0);
}

TEST_CASE("fog: whole-buffer and, or, xor and not cover the bytes of the bit count") {
    // 4-byte steps, then 1 to 3 trailing bytes; nothing past (nBitCount + 7) / 8 changes.
    const int32_t aCounts[] = {1, 8, 9, 17, 24, 25, 32, 50, 57, 64};
    for (int32_t nBits : aCounts) {
        const int nBytes = (nBits + 7) / 8;
        uint32_t aA[4], aB[4], aDest[4];
        uint8_t * pA = (uint8_t *)aA;
        uint8_t * pB = (uint8_t *)aB;
        uint8_t * pDest = (uint8_t *)aDest;
        for (int i = 0; i < 16; i++) {
            pA[i] = (uint8_t)(0x3c + i * 17);
            pB[i] = (uint8_t)(0xa5 ^ (i * 29));
        }

        memset(aDest, 0x5e, sizeof(aDest));
        BitBuffer::AndBuffers(aA, aB, aDest, nBits);
        for (int i = 0; i < 16; i++) {
            CHECK(pDest[i] == (i < nBytes ? (uint8_t)(pA[i] & pB[i]) : 0x5e));
        }

        memset(aDest, 0x5e, sizeof(aDest));
        BitBuffer::OrBuffers(pA, aB, pDest, nBits);
        for (int i = 0; i < 16; i++) {
            CHECK(pDest[i] == (i < nBytes ? (uint8_t)(pA[i] | pB[i]) : 0x5e));
        }

        memset(aDest, 0x5e, sizeof(aDest));
        BitBuffer::XorBuffers(pA, aB, pDest, nBits);
        for (int i = 0; i < 16; i++) {
            CHECK(pDest[i] == (i < nBytes ? (uint8_t)(pA[i] ^ pB[i]) : 0x5e));
        }

        memset(aDest, 0x5e, sizeof(aDest));
        BitBuffer::NotBuffer(pA, aDest, nBits);
        for (int i = 0; i < 16; i++) {
            CHECK(pDest[i] == (i < nBytes ? (uint8_t)~pA[i] : 0x5e));
        }
    }
}

TEST_CASE("fog: Huffman reader walks the tree one bit at a time") {
    // Node pair at base b: tree[b] for a 0 bit, tree[b + 1] for a 1 bit; a negative entry at
    // index i continues at base 2 * i + 2. Codes: 1 -> 7, 00 -> 3, 01 -> 4.
    int32_t aTree[] = {-1, 7, 3, 4};
    // Bits (low first): 1 | 0 0 | 0 1 | 1 -> 0b0001_0001 then 1 at bit 5.
    uint8_t aBytes[2] = {0x31, 0x00};
    D2BitBufferStrc tBuf;
    BitBuffer::InitBitBuffer(&tBuf, aBytes, sizeof(aBytes));
    CHECK(BitBuffer::ReadHuffmanValue(&tBuf, aTree) == 7);
    CHECK(BitBuffer::ReadHuffmanValue(&tBuf, aTree) == 3);
    CHECK(BitBuffer::ReadHuffmanValue(&tBuf, aTree) == 4);
    CHECK(BitBuffer::ReadHuffmanValue(&tBuf, aTree) == 7);
    CHECK(tBuf.nBitsAtPos == 6u);
    // Crossing into the next byte.
    aBytes[0] = 0x00;
    aBytes[1] = 0x01;
    BitBuffer::InitBitBuffer(&tBuf, aBytes, sizeof(aBytes));
    for (int i = 0; i < 4; i++) {
        CHECK(BitBuffer::ReadHuffmanValue(&tBuf, aTree) == 3);
    }
    CHECK(tBuf.nCurrentPos == 1u);
    CHECK(BitBuffer::ReadHuffmanValue(&tBuf, aTree) == 7);
}
