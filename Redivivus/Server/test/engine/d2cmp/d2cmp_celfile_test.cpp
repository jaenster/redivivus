// Redivivus' own code, not recovered from any Blizzard binary.
//
// D2CMP cel files (cases of redivivus_engine_test, engine_test.h): building one from pixels through
// the cel-list cache (CelCmpAllocCelListKey, AddCelFrameToCache, CreateCelFileFromCache) and drawing
// it back with DrawCelFrame, which must reproduce the pixels; the raw RGB variant and its palette
// conversion; and real DC6 files from the MPQs prepared by FixupPointersAndPrepare, checked against
// the file's own header and frame records.
#include "Source/D2CMP/D2CMP.h"
#include "Source/D2CMP/D2CMP.globals.h"
#include "Source/D2CMP/D2CMPRoot.h"
#include "Source/D2CMP/Src/CelCmp/CELLIST.h"
#include "Source/D2CMP/Src/CelCmp.h"
#include "Source/D2CMP/Src/FastCmp.h"
#include "Source/D2Client/D2GfxDataStrc.h"
#include "Source/D2Hell/D2Hell.h"
#include "Source/D2Win/DC6.h"
#include "Source/D2Win/DC6Block.h"
#include "Source/Fog/Fog.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <string.h>

#include <vector>

namespace d2cmp_celfile {

namespace CelCmp = D2CMP::SRC::CelCmp;

constexpr int32_t kCanvasW = 160;
constexpr int32_t kCanvasH = 120;

void Free(void * p) {
    Fog::Memory::FreeClientMemory(p, (char *)__FILE__, __LINE__, 0);
}

// A cel file built by CreateCelFileFromCache: each frame and the file are separate allocations.
void FreeBuiltCelFile(DC6 * pDC6) {
    for (int32_t i = 0; i < pDC6->nDirections * pDC6->nFrames; i++) {
        Free(pDC6->pBlocks[i]);
    }
    Free(pDC6);
}

// Frame f of an image set: transparent border and holes, opaque values that depend on f.
std::vector<uint8_t> MakeFrame(int32_t nW, int32_t nH, int32_t f) {
    std::vector<uint8_t> a(nW * nH, 0);
    for (int32_t y = 0; y < nH; y++) {
        for (int32_t x = 0; x < nW; x++) {
            bool bHole = ((x + y + f) % 7) == 0 || x == 0 || y == nH - 1;
            a[y * nW + x] = bHole ? 0 : (uint8_t)(1 + (x * 5 + y * 11 + f * 17) % 250);
        }
    }
    return a;
}

std::vector<uint8_t> DrawFrame(DC6 * pDC6, int32_t nDirection, int32_t nFrame, int32_t nX, int32_t nY) {
    D2GfxDataStrc tGfx = {};
    tGfx.pDC6 = pDC6;
    tGfx.nDirection = nDirection;
    tGfx.nFrameNumber = nFrame;
    tGfx.pDC6Block = CelCmp::GetDC6BlockFromGfxData(&tGfx);
    std::vector<uint8_t> aCanvas(kCanvasW * kCanvasH, 0);
    CelCmp::DrawCelFrame(&tGfx, nX, nY, 0, 0, aCanvas.data(), kCanvasH, kCanvasW, nullptr, nullptr, nullptr);
    return aCanvas;
}

// Where a DC6 frame lands: its bottom row at nY + nOffsetY, its left column at nX + nOffsetX, rows
// above the canvas cut off.
std::vector<uint8_t> Expected(const std::vector<uint8_t> & aFrame, int32_t nW, int32_t nH, int32_t nX, int32_t nY) {
    std::vector<uint8_t> aCanvas(kCanvasW * kCanvasH, 0);
    for (int32_t y = 0; y < nH; y++) {
        int32_t nRow = nY - (nH - 1 - y);
        if (nRow < 0 || nRow >= kCanvasH) {
            continue;
        }
        for (int32_t x = 0; x < nW; x++) {
            if (aFrame[y * nW + x]) {
                aCanvas[nRow * kCanvasW + nX + x] = aFrame[y * nW + x];
            }
        }
    }
    return aCanvas;
}

struct Dc6Frame {
    int32_t nFlip, nWidth, nHeight, nOffsetX, nOffsetY, nLength;
    const uint8_t * pData;
};

// The DC6 file layout read straight from the bytes: a 0x18-byte header (version, flags, format,
// terminator, directions, frames per direction), then one dword file offset per frame, each frame
// a 0x20-byte header (flip, width, height, x, y, unknown, next block, length) and its RLE.
bool ParseDc6(const uint8_t * pFile, uint32_t nSize, int32_t * pDirections, int32_t * pFrames, std::vector<Dc6Frame> * pOut) {
    if (nSize < 0x18) {
        return false;
    }
    const int32_t * pHeader = (const int32_t *)pFile;
    *pDirections = pHeader[4];
    *pFrames = pHeader[5];
    int32_t nCount = *pDirections * *pFrames;
    for (int32_t i = 0; i < nCount; i++) {
        uint32_t nOffset = ((const uint32_t *)(pFile + 0x18))[i];
        if (nOffset + 0x20 > nSize) {
            return false;
        }
        const int32_t * p = (const int32_t *)(pFile + nOffset);
        Dc6Frame t = {p[0], p[1], p[2], p[3], p[4], p[7], pFile + nOffset + 0x20};
        pOut->push_back(t);
    }
    return true;
}

// Decodes a DC6 RLE frame to a top-down image (rows are stored bottom-up unless the flip bit is set).
std::vector<uint8_t> DecodeDc6(const Dc6Frame & t) {
    std::vector<uint8_t> a(t.nWidth * t.nHeight, 0);
    const uint8_t * p = t.pData;
    for (int32_t r = 0; r < t.nHeight; r++) {
        int32_t y = (t.nFlip & 1) ? r : t.nHeight - 1 - r;
        int32_t x = 0;
        while (true) {
            uint8_t b = *p++;
            if (b == 0x80) {
                break;
            }
            if (b & 0x80) {
                x += b & 0x7f;
            } else {
                for (int32_t i = 0; i < b; i++, x++) {
                    if (x < t.nWidth) {
                        a[y * t.nWidth + x] = p[i];
                    }
                }
                p += b;
            }
        }
    }
    return a;
}

int32_t gnFreedNodes = 0;
void __fastcall CountFreedNode(int * pPixelData) {
    if (pPixelData) {
        gnFreedNodes++;
    }
}

uint8_t __stdcall RgbToIndex(uint8_t nRed, uint8_t nGreen, uint8_t nBlue) {
    return (uint8_t)((nRed ^ (nGreen << 1) ^ nBlue) | 1);
}

uint32_t gnKeyedPixels = 0;
uint32_t gnKeyedSum = 0;
void __stdcall CountPixel(uint32_t dwPixel) {
    gnKeyedPixels++;
    gnKeyedSum += dwPixel;
}

}  // namespace d2cmp_celfile

using namespace d2cmp_celfile;

TEST_CASE("d2cmp: a cel file built from pixels draws back the same pixels") {
    const int32_t nW = 37;
    const int32_t nH = 23;
    uint32_t nKey = D2CMP::CelCmpAllocCelListKey(0, 1, nullptr, 0);
    // Rows 64 bytes apart in the source: AddCelFrameToCache copies nW of each.
    std::vector<uint8_t> aFrame = MakeFrame(nW, nH, 0);
    std::vector<uint8_t> aSource(64 * nH, 0xee);
    for (int32_t y = 0; y < nH; y++) {
        memcpy(&aSource[y * 64], &aFrame[y * nW], nW);
    }
    CelCmp::AddCelFrameToCache(nKey, (uint32_t *)aSource.data(), 64, nH, nW, 3, -2, 0);
    DC6 * pDC6 = nullptr;
    REQUIRE(CelCmp::CreateCelFileFromCache(nKey, &pDC6) == 0);
    REQUIRE(pDC6 != nullptr);
    CelCmp::FreeCachedCelFrame(nKey);

    CHECK(pDC6->nVersion == 6);
    CHECK(pDC6->nDirections == 1);
    CHECK(CelCmp::ImageGetFramesCount(pDC6) == 1);
    DC6Block * pBlock = pDC6->pBlocks[0];
    CHECK(CelCmp::GetDC6Width(pBlock) == nW);
    CHECK(CelCmp::GetDC6Height(pBlock) == nH);
    CHECK(CelCmp::GetDC6OffsetX(pBlock) == 3);
    CHECK(CelCmp::GetDC6OffsetY(pBlock) == -2);
    CHECK(CelCmp::GetDC6BlockDataPointer((intptr_t)pBlock) == (intptr_t)pBlock + (intptr_t)sizeof(DC6Block));
    CHECK(CelCmp::GetDC6BlockPixelData(pBlock) == nullptr);

    // The frame's own offsets move it: drawn at (50, 60) its bottom-left pixel is at (53, 58).
    CHECK(DrawFrame(pDC6, 0, 0, 50, 60) == Expected(aFrame, nW, nH, 53, 58));
    // Above the top edge only the rows still on the canvas are drawn.
    CHECK(DrawFrame(pDC6, 0, 0, 10, 12) == Expected(aFrame, nW, nH, 13, 10));
    // Below the bottom edge the bottom rows are skipped.
    CHECK(DrawFrame(pDC6, 0, 0, 10, kCanvasH + 5) == Expected(aFrame, nW, nH, 13, kCanvasH + 3));
    // Entirely below: nothing.
    CHECK(DrawFrame(pDC6, 0, 0, 10, kCanvasH + nH + 10) == std::vector<uint8_t>(kCanvasW * kCanvasH, 0));
    FreeBuiltCelFile(pDC6);
}

// GetDC6DirectionCount (006019b0) reads the cel file as int[] and returns [4], the
// 1.14d offset of nDirections. On 64-bit targets DC6's +0x0c slot is a union with a pointer, which
// moves nDirections to +0x14, so [4] reads the pointer's high half: a 64-bit divergence.
TEST_CASE("d2cmp: GetDC6DirectionCount returns the cel file's direction count" * doctest::may_fail()) {
    uint32_t nKey = D2CMP::CelCmpAllocCelListKey(0, 4, nullptr, 0);
    std::vector<uint8_t> aFrame = MakeFrame(5, 5, 0);
    for (int32_t i = 0; i < 4; i++) {
        CelCmp::AddCelFrameToCache(nKey, (uint32_t *)aFrame.data(), 5, 5, 5, 0, 0, 0);
    }
    DC6 * pDC6 = nullptr;
    REQUIRE(CelCmp::CreateCelFileFromCache(nKey, &pDC6) == 0);
    CelCmp::FreeCachedCelFrame(nKey);
    CHECK(pDC6->nDirections == 4);
    CHECK(CelCmp::GetDC6DirectionCount((int *)pDC6) == 4);
    FreeBuiltCelFile(pDC6);
}

TEST_CASE("d2cmp: DrawCelFrameFromGfxData draws the rows between its two clip rows") {
    const int32_t nW = 20;
    const int32_t nH = 16;
    uint32_t nKey = D2CMP::CelCmpAllocCelListKey(0, 1, nullptr, 0);
    std::vector<uint8_t> aFrame = MakeFrame(nW, nH, 3);
    CelCmp::AddCelFrameToCache(nKey, (uint32_t *)aFrame.data(), nW, nH, nW, 0, 0, 0);
    DC6 * pDC6 = nullptr;
    REQUIRE(CelCmp::CreateCelFileFromCache(nKey, &pDC6) == 0);
    CelCmp::FreeCachedCelFrame(nKey);
    D2GfxDataStrc tGfx = {};
    tGfx.pDC6 = pDC6;
    tGfx.pDC6Block = CelCmp::GetDC6BlockFromGfxData(&tGfx);

    // Clip rows 0 and nH: the whole frame, as DrawCelFrame draws it.
    std::vector<uint8_t> aCanvas(kCanvasW * kCanvasH, 0);
    CelCmp::DrawCelFrameFromGfxData(&tGfx, 30, 40, 0, 0, aCanvas.data(), kCanvasH, kCanvasW, nullptr, nullptr, 0, nH, nullptr);
    CHECK(aCanvas == Expected(aFrame, nW, nH, 30, 40));
    // Clip top 2, 10 rows: 00601650 skips the bottom 2 rows of the frame and draws the next 10.
    std::vector<uint8_t> aClipped(kCanvasW * kCanvasH, 0);
    CelCmp::DrawCelFrameFromGfxData(&tGfx, 30, 40, 0, 0, aClipped.data(), kCanvasH, kCanvasW, nullptr, nullptr, 2, 10, nullptr);
    std::vector<uint8_t> aWant = Expected(aFrame, nW, nH, 30, 40);
    for (int32_t nRow = 0; nRow < kCanvasH; nRow++) {
        if (nRow > 38 || nRow <= 28) {
            memset(&aWant[nRow * kCanvasW], 0, kCanvasW);
        }
    }
    CHECK(aClipped == aWant);
    FreeBuiltCelFile(pDC6);
}

TEST_CASE("d2cmp: DrawCelFrameCentered draws the frame's shadow in one colour") {
    const int32_t nW = 12;
    const int32_t nH = 10;
    uint32_t nKey = D2CMP::CelCmpAllocCelListKey(0, 1, nullptr, 0);
    std::vector<uint8_t> aFrame(nW * nH, 9);
    CelCmp::AddCelFrameToCache(nKey, (uint32_t *)aFrame.data(), nW, nH, nW, 0, 0, 0);
    DC6 * pDC6 = nullptr;
    REQUIRE(CelCmp::CreateCelFileFromCache(nKey, &pDC6) == 0);
    CelCmp::FreeCachedCelFrame(nKey);
    D2GfxDataStrc tGfx = {};
    tGfx.pDC6 = pDC6;
    tGfx.pDC6Block = CelCmp::GetDC6BlockFromGfxData(&tGfx);
    std::vector<uint8_t> aCanvas(kCanvasW * kCanvasH, 0);
    CelCmp::DrawCelFrameCentered(&tGfx, 40, 50, 0, 0, aCanvas.data(), kCanvasH, kCanvasW, nullptr, 0x77);
    // A solid frame: nH/2 rows of nW pixels, each row one up and one left of the previous.
    for (int32_t k = 0; k < nH / 2; k++) {
        for (int32_t x = -2; x < nW + 2; x++) {
            uint8_t nWant = (x >= 0 && x < nW) ? 0x77 : 0;
            CHECK(aCanvas[(50 - k) * kCanvasW + 40 - k + x] == nWant);
        }
    }
    int32_t nPainted = 0;
    for (uint8_t b : aCanvas) {
        nPainted += b != 0;
    }
    CHECK(nPainted == nW * (nH / 2));
    FreeBuiltCelFile(pDC6);
}

TEST_CASE("d2cmp: a cel file's directions come back by game direction") {
    const int32_t nW = 9;
    const int32_t nH = 7;
    const int32_t nDirs = 8;
    const int32_t nFrames = 2;
    uint32_t nKey = D2CMP::CelCmpAllocCelListKey(0, nDirs, nullptr, 0);
    std::vector<std::vector<uint8_t>> aFrames;
    for (int32_t i = 0; i < nDirs * nFrames; i++) {
        aFrames.push_back(MakeFrame(nW, nH, i));
        CelCmp::AddCelFrameToCache(nKey, (uint32_t *)aFrames.back().data(), nW, nH, nW, 0, 0, 0);
    }
    DC6 * pDC6 = nullptr;
    REQUIRE(CelCmp::CreateCelFileFromCache(nKey, &pDC6) == 0);
    CelCmp::FreeCachedCelFrame(nKey);
    CHECK(pDC6->nDirections == nDirs);
    CHECK(pDC6->nFrames == nFrames);
    // Direction d was added as game direction d * 64 / 8 and is read back by it.
    for (int32_t d = 0; d < nDirs; d++) {
        for (int32_t f = 0; f < nFrames; f++) {
            CHECK(DrawFrame(pDC6, d * 8, f, 20, 30) == Expected(aFrames[d * nFrames + f], nW, nH, 20, 30));
        }
    }
    // The first direction added is stored in block slot 4 (0x6e49a0: row 4 of the table starts 4).
    D2GfxDataStrc tGfx = {};
    tGfx.pDC6 = pDC6;
    DC6Block * pSlot4 = pDC6->pBlocks[4 * nFrames];
    DC6Block * pSlot4Next = pDC6->pBlocks[4 * nFrames + 1];
    CHECK(CelCmp::GetDC6BlockFromGfxData(&tGfx) == pSlot4);
    tGfx.nFrameNumber = 1;
    CHECK(CelCmp::GetDC6BlockFromGfxData(&tGfx) == pSlot4Next);
    FreeBuiltCelFile(pDC6);
}

TEST_CASE("d2cmp: CreateCelFileFromCache refuses an empty list and a partial direction") {
    uint32_t nKey = D2CMP::CelCmpAllocCelListKey(0, 2, nullptr, 0);
    DC6 * pDC6 = (DC6 *)1;
    // 0x85200001: no frames; 0x85200002: frame count not a multiple of the directions.
    // Both refusals return with the cache lock still held (00603ab9, 00603acf skip the
    // LeaveCriticalSection), so the case releases it for them.
    CHECK(CelCmp::CreateCelFileFromCache(nKey, &pDC6) == 0x85200001u);
    LeaveCriticalSection(&CelCmp::gCelCmpCacheHandler.tSync.m_critsect);
    CHECK(pDC6 == nullptr);
    std::vector<uint8_t> aFrame = MakeFrame(4, 4, 0);
    CelCmp::AddCelFrameToCache(nKey, (uint32_t *)aFrame.data(), 4, 4, 4, 0, 0, 0);
    CHECK(CelCmp::CreateCelFileFromCache(nKey, &pDC6) == 0x85200002u);
    LeaveCriticalSection(&CelCmp::gCelCmpCacheHandler.tSync.m_critsect);
    CelCmp::FreeCachedCelFrame(nKey);
}

TEST_CASE("d2cmp: a raw RGB cel file keeps its pixels and converts to palette indices") {
    const int32_t nW = 11;
    const int32_t nH = 6;
    uint32_t nKey = D2CMP::CelCmpAllocCelListKey(0, 1, nullptr, 1);
    // Colour key 0x00102030: bytes 30 20 10 in pixel order.
    const uint32_t dwKey = 0x00102030;
    std::vector<uint8_t> aRgb(nW * nH * 3);
    std::vector<uint8_t> aIndex(nW * nH);
    for (int32_t i = 0; i < nW * nH; i++) {
        uint8_t * p = &aRgb[i * 3];
        if (i % 5 == 0) {
            p[0] = 0x30;
            p[1] = 0x20;
            p[2] = 0x10;
            aIndex[i] = 0;
        } else {
            p[0] = (uint8_t)(i * 3);
            p[1] = (uint8_t)(i * 7);
            p[2] = (uint8_t)(200 - i);
            aIndex[i] = RgbToIndex(p[0], p[1], p[2]);
        }
    }
    CelCmp::AddCelFrameToCache(nKey, (uint32_t *)aRgb.data(), nW * 3, nH, nW, 1, 2, 0);
    DC6 * pRaw = nullptr;
    REQUIRE(CelCmp::CreateCelFileFromCache(nKey, &pRaw) == 0);
    CelCmp::FreeCachedCelFrame(nKey);
    CHECK(pRaw->nFlags == 4);
    std::vector<uint8_t> aCopy(nW * nH * 3, 0);
    CHECK(CelCmp::CopyCelDataToBuffer(pRaw, 0, 0, aCopy.data()) == 1);
    CHECK(aCopy == aRgb);

    // The colour-key walk reports every pixel but the keyed ones, as 0xRRGGBB of bytes 2,1,0.
    *(uint32_t *)pRaw->nTerm = dwKey;
    gnKeyedPixels = 0;
    gnKeyedSum = 0;
    CelCmp::ApplyPaletteToAllFrames(pRaw, CountPixel);
    uint32_t nWantSum = 0;
    for (int32_t i = 0; i < nW * nH; i++) {
        if (aIndex[i]) {
            nWantSum += ((uint32_t)aRgb[i * 3 + 2] << 16) | ((uint32_t)aRgb[i * 3 + 1] << 8) | aRgb[i * 3];
        }
    }
    CHECK(gnKeyedPixels == (uint32_t)(nW * nH - (nW * nH + 4) / 5));
    CHECK(gnKeyedSum == nWantSum);

    // Converted through the callback, keyed pixels become transparent.
    DC6 * pIndexed = nullptr;
    CHECK(CelCmp::AllocDecodedCelFile(pRaw, &pIndexed, (uint8_t *)&RgbToIndex, dwKey) == 1);
    REQUIRE(pIndexed != nullptr);
    CHECK(pIndexed->nVersion == 6);
    CHECK(pIndexed->nFlags == 0);
    CHECK(pIndexed->nFormat == 0);
    CHECK(DrawFrame(pIndexed, 0, 0, 40, 40) == Expected(aIndex, nW, nH, 41, 42));
    FreeBuiltCelFile(pIndexed);
    FreeBuiltCelFile(pRaw);
}

TEST_CASE("d2cmp: DC6 files from the MPQs prepare and draw as their headers say") {
    ENGINE_TEST_REQUIRE_DATA();
    const char * aFiles[] = {
        "data\\global\\ui\\cursor\\ohand.dc6",
        "data\\global\\ui\\PANEL\\invchar6.dc6",
        "data\\global\\items\\invhaxe.dc6",
        "data\\global\\ui\\FrontEnd\\barbarian\\banu1.dc6",
    };
    int32_t nLoaded = 0;
    for (const char * szFile : aFiles) {
        CAPTURE(szFile);
        uint32_t nSize = 0;
        uint8_t * pFile = (uint8_t *)D2Hell::D2FileAllocAndLoadD2File(nullptr, (char *)szFile, &nSize, (char *)__FILE__, __LINE__);
        if (!pFile) {
            continue;
        }
        nLoaded++;
        // Parse a private copy: FixupPointersAndPrepare may move and free the original.
        std::vector<uint8_t> aCopy(pFile, pFile + nSize);
        int32_t nDirections = 0;
        int32_t nFrames = 0;
        std::vector<Dc6Frame> aFrames;
        REQUIRE(ParseDc6(aCopy.data(), nSize, &nDirections, &nFrames, &aFrames));
        REQUIRE(((const int32_t *)aCopy.data())[0] == 6);

        DC6 * pDC6 = nullptr;
        CelCmp::FixupPointersAndPrepare((DC6 *)pFile, &pDC6, (char *)__FILE__, __LINE__, -1, (char *)szFile);
        REQUIRE(pDC6 != nullptr);
        CHECK((pDC6->nFlags & 3) == 3);
        CHECK(pDC6->nDirections == nDirections);
        CHECK(CelCmp::ImageGetFramesCount(pDC6) == nFrames);
        for (int32_t i = 0; i < nDirections * nFrames; i++) {
            DC6Block * pBlock = pDC6->pBlocks[i];
            CHECK(CelCmp::GetDC6Width(pBlock) == aFrames[i].nWidth);
            CHECK(CelCmp::GetDC6Height(pBlock) == aFrames[i].nHeight);
            CHECK(CelCmp::GetDC6OffsetX(pBlock) == aFrames[i].nOffsetX);
            CHECK(CelCmp::GetDC6OffsetY(pBlock) == aFrames[i].nOffsetY);
            CHECK(pBlock->nLength == aFrames[i].nLength);
            CHECK(memcmp(pBlock->data, aFrames[i].pData, aFrames[i].nLength) == 0);
            // Each frame got its own zeroed renderer record.
            CHECK(CelCmp::GetDC6BlockPixelData(pBlock) != nullptr);
        }
        // Frame 0 drawn where it fits whole equals the file's frame decoded here.
        const Dc6Frame & t = aFrames[0];
        if (t.nWidth > 0 && t.nHeight > 0 && t.nWidth <= kCanvasW && t.nHeight <= kCanvasH && pDC6->nDirections == 1) {
            int32_t nX = (kCanvasW - t.nWidth) / 2 - t.nOffsetX;
            int32_t nY = kCanvasH - 1 - t.nOffsetY;
            CHECK(DrawFrame(pDC6, 0, 0, nX, nY) == Expected(DecodeDc6(t), t.nWidth, t.nHeight, nX + t.nOffsetX, nY + t.nOffsetY));
        }
        // FreeCelFileAndData releases the renderer records through DeleteCellFile, one callback per record.
        pfnCelPixelDataFree pfnOld = CelCmp::GetPixelDataFreeCallback(nullptr);
        CelCmp::SetPixelDataFreeCallback(CountFreedNode);
        gnFreedNodes = 0;
        CelCmp::FreeCelFileAndData(pDC6);
        CelCmp::SetPixelDataFreeCallback(pfnOld);
        CHECK(gnFreedNodes == nDirections * nFrames);
    }
    // CI's trimmed data set carries no sprites: then the case has nothing to check.
    if (nLoaded == 0) {
        MESSAGE("skipped: none of these DC6 files is in the data set");
    }
}
