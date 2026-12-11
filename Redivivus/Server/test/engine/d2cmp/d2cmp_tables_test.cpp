// Redivivus' own code, not recovered from any Blizzard binary.
//
// D2CMP's lookup tables and small helpers (cases of redivivus_engine_test, engine_test.h): the
// direction tables, the palette shift tables, the item palette bounds, the run counters and the
// bit stream helpers. Expected values are spot checks read from the 1.14d image at the addresses
// the asm indexes, or properties of the tables (each of N directions owns 64/N game directions).
#include "Source/D2CMP/D2CMP.h"
#include "Source/D2CMP/D2CMPRoot.h"
#include "Source/D2CMP/Pallete.h"
#include "Source/D2CMP/Src/CelCmp.h"
#include "Source/D2CMP/Src/Codec.h"
#include "Source/D2Hell/D2Hell.h"
#include "Source/Fog/Fog.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <math.h>
#include <string.h>

#include <cmath>

// Siblings of BitStreamAdvanceBits with no caller and no header declaration (0060b1d0, 0060b1f0).
namespace D2CMP::SRC::CelCmp {
void __fastcall BitStreamAlignToByte(D2CodecBitStateStrc * pBitState);
int __fastcall BitStreamGetBitPosition(D2CodecBitStateStrc * pBitState);
}  // namespace D2CMP::SRC::CelCmp

namespace d2cmp_tables {

namespace CelCmp = D2CMP::SRC::CelCmp;

// How many of the 64 game directions map to each value of a table row.
template <typename Fn>
void CountRow(Fn fn, uint32_t nDirections, int32_t * aCounts, int32_t nCounts) {
    for (int32_t i = 0; i < nCounts; i++) {
        aCounts[i] = 0;
    }
    for (uint32_t g = 0; g < 64; g++) {
        uint32_t v = fn(g, nDirections);
        if (v < (uint32_t)nCounts) {
            aCounts[v]++;
        }
    }
}

}  // namespace d2cmp_tables

using namespace d2cmp_tables;

TEST_CASE("d2cmp: PaletteGetColorShiftIndex reads the 1.14d table by the mask's lowest bit") {
    // 0x6e3a20[lowest*32 + i], D2MemFindLowestSetBit is bit index + 1. Row 6 (mask bit 5) read
    // from the image: 4,5,6,7,0,2,1,3,8..15; row 22 (mask bit 21) starts 1,48,24,49.
    const uint32_t aRow6[16] = {4, 5, 6, 7, 0, 2, 1, 3, 8, 9, 10, 11, 12, 13, 14, 15};
    for (int32_t i = 0; i < 16; i++) {
        CHECK(D2CMP::Pallete::PaletteGetColorShiftIndex(i, 0x20) == aRow6[i]);
        // Only the lowest set bit picks the row.
        CHECK(D2CMP::Pallete::PaletteGetColorShiftIndex(i, 0x7e0) == aRow6[i]);
    }
    CHECK(D2CMP::Pallete::PaletteGetColorShiftIndex(0, 0x200000) == 1);
    CHECK(D2CMP::Pallete::PaletteGetColorShiftIndex(1, 0x200000) == 48);
    CHECK(D2CMP::Pallete::PaletteGetColorShiftIndex(2, 0x200000) == 24);
    CHECK(D2CMP::Pallete::PaletteGetColorShiftIndex(3, 0x200000) == 49);
    CHECK(D2CMP::Pallete::PaletteGetColorShiftIndex(31, 0x200000) == 63);
    // Mask 0 gives row 0, all zero in the image.
    CHECK(D2CMP::Pallete::PaletteGetColorShiftIndex(5, 0) == 0);
    CHECK(D2CMP::Pallete::FindLowestSetBitThunk(0x18) == 4);
}

TEST_CASE("d2cmp: PaletteGetItemPalette accepts sets 1, 2 and 5..8 with rows below 21") {
    // 00600c20: set < 9, row < 0x15, set != 0 and not 3 or 4; base 0x8adbb8, 0x69 rows of 256 per set.
    uint8_t * pBase = D2CMP::Pallete::PaletteGetItemPalette(1, 0);
    REQUIRE(pBase != nullptr);
    CHECK(D2CMP::Pallete::PaletteGetItemPalette(1, 20) == pBase + 20 * 0x100);
    CHECK(D2CMP::Pallete::PaletteGetItemPalette(2, 0) == pBase + 0x69 * 0x100);
    CHECK(D2CMP::Pallete::PaletteGetItemPalette(8, 3) == pBase + (7 * 0x69 + 3) * 0x100);
    CHECK(D2CMP::Pallete::PaletteGetItemPalette(0, 0) == nullptr);
    CHECK(D2CMP::Pallete::PaletteGetItemPalette(3, 0) == nullptr);
    CHECK(D2CMP::Pallete::PaletteGetItemPalette(4, 0) == nullptr);
    CHECK(D2CMP::Pallete::PaletteGetItemPalette(9, 0) == nullptr);
    CHECK(D2CMP::Pallete::PaletteGetItemPalette(1, 21) == nullptr);
    // Out-of-range acts are ignored, in-range ones only set a value nothing returns.
    D2CMP::Pallete::PaletteSetAct(0);
    D2CMP::Pallete::PaletteSetAct(6);
    D2CMP::Pallete::PaletteSetAct(1);
}

TEST_CASE("d2cmp: the item palettes load from Data\\Global\\Items\\Palette") {
    ENGINE_TEST_REQUIRE_DATA();
    D2CMP::Pallete::PaletteInitItemPalettes();
    const char * aNames[] = {"grey", "grey2", "gold", "brown", "greybrown", "invgrey", "invgrey2", "invgreybrown"};
    for (int32_t nSet = 1; nSet <= 8; nSet++) {
        char szPath[128];
        strcpy(szPath, "Data\\Global\\Items\\Palette\\");
        strcat(szPath, aNames[nSet - 1]);
        strcat(szPath, ".dat");
        uint32_t nSize = 0;
        uint8_t * pFile = (uint8_t *)D2Hell::D2FileAllocAndLoadD2File(nullptr, szPath, &nSize, (char *)__FILE__, __LINE__);
        REQUIRE(pFile != nullptr);
        // 21 rows of 256 bytes: the 0x1500 bytes PaletteLoadFromFile reads.
        CHECK(nSize >= 0x1500u);
        uint8_t * pPalette = D2CMP::Pallete::PaletteGetItemPalette(nSet, 0);
        if (pPalette) {
            CHECK(memcmp(pPalette, pFile, 0x1500) == 0);
        } else {
            CHECK((nSet == 3 || nSet == 4));
        }
        Fog::Memory::FreeClientMemory(pFile, (char *)__FILE__, __LINE__, 0);
    }
}

TEST_CASE("d2cmp: GetFrameDecodeHandlerReverse quantises 64 game directions into N sprite directions") {
    // 0x6e55a0[lowest*64 + g]; row 4 (8 directions) from the image: 0,0,0,0,1,1,1,1.
    for (uint32_t g = 0; g < 4; g++) {
        CHECK(CelCmp::GetFrameDecodeHandlerReverse(g, 8) == 0);
        CHECK(CelCmp::GetFrameDecodeHandlerReverse(g + 4, 8) == 1);
    }
    for (uint32_t n = 1; n <= 32; n <<= 1) {
        int32_t aCounts[64];
        CountRow([](uint32_t g, uint32_t d) { return CelCmp::GetFrameDecodeHandlerReverse(g, d); }, n, aCounts, 64);
        for (uint32_t v = 0; v < n; v++) {
            CHECK(aCounts[v] == (int32_t)(64 / n));
        }
    }
    // 64 directions is the identity (the last row).
    for (uint32_t g = 0; g < 64; g++) {
        CHECK(CelCmp::GetFrameDecodeHandlerReverse(g, 64) == g);
    }
}

TEST_CASE("d2cmp: GetFrameDecodeHandlerForward gives each sector's game direction") {
    // 0x6e4da0[lowest*64 + g]; from the image: row 2 [16..19] = 0x20, row 5 starts 4,4,8,8,8,8,12,12.
    for (uint32_t g = 16; g < 20; g++) {
        CHECK(CelCmp::GetFrameDecodeHandlerForward(g, 2) == 0x20);
    }
    const uint32_t aRow5[8] = {4, 4, 8, 8, 8, 8, 12, 12};
    for (uint32_t g = 0; g < 8; g++) {
        CHECK(CelCmp::GetFrameDecodeHandlerForward(g, 16) == aRow5[g]);
    }
    for (uint32_t n = 2; n <= 32; n <<= 1) {
        // Every value is a multiple of the sector width, and each of the N values owns 64/N directions.
        int32_t aCounts[64];
        CountRow([](uint32_t g, uint32_t d) { return CelCmp::GetFrameDecodeHandlerForward(g, d); }, n, aCounts, 64);
        for (uint32_t v = 0; v < 64; v++) {
            if (v % (64 / n)) {
                CHECK(aCounts[v] == 0);
            } else {
                CHECK(aCounts[v] == (int32_t)(64 / n));
            }
        }
    }
}

TEST_CASE("d2cmp: GetDirectionFrameTableIndex orders the file's directions as DC6 stores them") {
    // 0x6e45a0[lowest*64 + g]; row 4 (8 directions) from the image: 4,4,4,4,0 x8,5,5,5,5.
    for (uint32_t g = 0; g < 4; g++) {
        CHECK(CelCmp::GetDirectionFrameTableIndex(g, 8) == 4);
        CHECK(CelCmp::GetDirectionFrameTableIndex(g + 12, 8) == 5);
    }
    for (uint32_t g = 4; g < 12; g++) {
        CHECK(CelCmp::GetDirectionFrameTableIndex(g, 8) == 0);
    }
    for (uint32_t g = 0; g < 64; g++) {
        CHECK(CelCmp::GetDirectionFrameTableIndex(g, 1) == 0);
    }
    for (uint32_t n = 4; n <= 32; n <<= 1) {
        int32_t aCounts[64];
        CountRow([](uint32_t g, uint32_t d) { return CelCmp::GetDirectionFrameTableIndex((int32_t)g, d); }, n, aCounts, 64);
        for (uint32_t v = 0; v < n; v++) {
            CHECK(aCounts[v] == (int32_t)(64 / n));
        }
    }
}

TEST_CASE("d2cmp: GetPaletteShiftValue reads the 4->8 and 8->16 bpp shift tables") {
    // 0x6e5da0..0x6e5dcf from the image: 4->8 low 1,1,3,3,5,5,7,7; 8->16 low 0,0,2,2..14,14;
    // 4->8 high 3,3,5,5,7,7,1,1; 8->16 high 2,2,4,4..14,14,0,0.
    const uint32_t aLow4[8] = {1, 1, 3, 3, 5, 5, 7, 7};
    const uint32_t aHigh4[8] = {3, 3, 5, 5, 7, 7, 1, 1};
    for (uint32_t i = 0; i < 8; i++) {
        CHECK(CelCmp::GetPaletteShiftValue(i, 8, 4, 0) == aLow4[i]);
        CHECK(CelCmp::GetPaletteShiftValue(i, 8, 4, 1) == aHigh4[i]);
        // 8 bpp from anything but 4 has no shift.
        CHECK(CelCmp::GetPaletteShiftValue(i, 8, 8, 0) == 0);
    }
    for (uint32_t i = 0; i < 16; i++) {
        CHECK(CelCmp::GetPaletteShiftValue(i, 16, 8, 0) == (i & ~1u));
        CHECK(CelCmp::GetPaletteShiftValue(i, 16, 8, 1) == (((i & ~1u) + 2) & 0xf));
        CHECK(CelCmp::GetPaletteShiftValue(i, 16, 4, 1) == 0);
        CHECK(CelCmp::GetPaletteShiftValue(i, 32, 8, 1) == 0);
    }
    CHECK(CelCmp::CanConvertFormat(8, 16) == 1);
    CHECK(CelCmp::CanConvertFormat(4, 16) == 0);
    CHECK(CelCmp::CanConvertFormat(8, 8) == 0);
}

TEST_CASE("d2cmp: RoundUpToMultiple rounds up and keeps exact multiples") {
    CHECK(CelCmp::RoundUpToMultiple(0, 4) == 0);
    CHECK(CelCmp::RoundUpToMultiple(1, 4) == 4);
    CHECK(CelCmp::RoundUpToMultiple(8, 4) == 8);
    CHECK(CelCmp::RoundUpToMultiple(9, 4) == 12);
    CHECK(CelCmp::RoundUpToMultiple2(13, 5) == 15);
    CHECK(CelCmp::RoundUpToMultiple2(15, 5) == 15);
}

TEST_CASE("d2cmp: the bit stream helpers advance by bits and round to bytes") {
    uint32_t aWords[8] = {};
    D2CodecBitStateStrc tState = {aWords, aWords, 0, 0};
    CelCmp::BitStreamAdvanceBits(&tState, 5);
    CHECK(tState.pCurWord == aWords);
    CHECK(tState.nBitOffset == 5);
    // Byte offset rounds the bit offset up: 5 bits is the first byte after the word start.
    CHECK(CelCmp::BitStreamGetByteOffset(&tState) == (uint8_t *)aWords + 1);
    CelCmp::BitStreamAdvanceBits(&tState, 30);
    CHECK(tState.pCurWord == aWords + 1);
    CHECK(tState.nBitOffset == 3);
    CHECK(D2CMP::SRC::CelCmp::BitStreamGetBitPosition(&tState) == 35);
    D2CMP::SRC::CelCmp::BitStreamAlignToByte(&tState);
    CHECK(D2CMP::SRC::CelCmp::BitStreamGetBitPosition(&tState) == 40);
    CelCmp::BitStreamAdvanceBits(&tState, 24);
    CHECK(tState.pCurWord == aWords + 2);
    CHECK(tState.nBitOffset == 0);
    CHECK(CelCmp::BitStreamGetByteOffset(&tState) == (uint8_t *)(aWords + 2));
}

TEST_CASE("d2cmp: CountRunLength counts a run of the first byte, capped, and reports the rest") {
    char aData[] = {5, 5, 5, 7, 7};
    BOOL bAtEnd = -1;
    uint32_t bExact = 99;
    CHECK(D2CMP::CountRunLength(aData, aData + 5, 0x7f, &bAtEnd, &bExact) == 3);
    CHECK(bAtEnd == 0);
    CHECK(bExact == 0);
    // A run reaching the end.
    CHECK(D2CMP::CountRunLength(aData + 3, aData + 5, 0x7f, &bAtEnd, &bExact) == 2);
    CHECK(bAtEnd == 1);
    CHECK(bExact == 0);
    // A run cut by the cap whose remainder reaches the end: exact.
    CHECK(D2CMP::CountRunLength(aData, aData + 3, 2, &bAtEnd, &bExact) == 2);
    CHECK(bAtEnd == 0);
    CHECK(bExact == 1);
}

TEST_CASE("d2cmp: SubtileCountRunLengthForByte counts bytes up to the skip byte") {
    char aData[] = {1, 2, 3, 0, 0};
    BOOL bAtEnd = -1;
    uint32_t bExact = 99;
    CHECK(D2CMP::SubtileCountRunLengthForByte(aData, aData + 5, 0, 0x7f, &bAtEnd, &bExact) == 3);
    CHECK(bAtEnd == 0);
    // Only skip bytes follow the run: the rest of the line is transparent.
    CHECK(bExact == 1);
    CHECK(D2CMP::SubtileCountRunLengthForByte(aData, aData + 3, 0, 0x7f, &bAtEnd, &bExact) == 3);
    CHECK(bAtEnd == 1);
    CHECK(D2CMP::SubtileCountRunLengthForByte(aData, aData + 5, 0, 2, &bAtEnd, &bExact) == 2);
    CHECK(bAtEnd == 0);
    CHECK(bExact == 0);
}

TEST_CASE("d2cmp: MaxDouble and MinDouble return the second operand on ties") {
    CHECK(D2CMP::MaxDouble(1.5, 2.5) == 2.5);
    CHECK(D2CMP::MaxDouble(3.5, 2.5) == 3.5);
    CHECK(D2CMP::MinDouble(1.5, 2.5) == 1.5);
    CHECK(D2CMP::MinDouble(3.5, 2.5) == 2.5);
    double fZero = 0.0;
    double fNegZero = -0.0;
    // +0 and -0 compare equal: the second operand comes back, sign included.
    CHECK(std::signbit(D2CMP::MaxDouble(fZero, fNegZero)));
    CHECK(!std::signbit(D2CMP::MinDouble(fNegZero, fZero)));
}
