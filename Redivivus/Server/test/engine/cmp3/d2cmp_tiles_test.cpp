// Redivivus' own code, not recovered from any Blizzard binary.
//
// D2CMP tile libraries (cases of redivivus_engine_test, engine_test.h): DT1 files from the MPQs
// fixed up in their minimal form, registered for lookup and paged into the sprite cache's tile LRU
// (SpriteCache AllocEntry), checked against the file's own records; the tile-set builder (AddTileToSet,
// CacheTileData, InitTileSetFromDT1); and the RGB-to-indexed recompression of DeepCopyWithRecompression
// and CelCmpCompressAllFramesWithColorKey, decoded back by the DT1 subtile formats.
#include "Source/D2CMP/D2CMP.h"
#include "Source/D2CMP/Src/FindTiles.h"
#include "Source/D2CMP/Src/SpriteCache.h"
#include "Source/D2CMP/Src/SubTile.h"
#include "Source/D2CMP/Src/Tilecmp.h"
#include "Source/D2Common/D2TileLibraryEntryStrc.h"
#include "Source/D2Hell/D2Hell.h"
#include "Source/Fog/Fog.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <string.h>

#include <vector>

namespace d2cmp_tiles {

namespace SpriteCache = D2CMP::SRC::SpriteCache;
namespace Tilecmp = D2CMP::SRC::Tilecmp;
namespace FindTiles = D2CMP::SRC::FindTiles;
namespace SubTile = D2CMP::SRC::SubTile;

void * Alloc(size_t n) {
    void * p = Fog::Memory::AllocClientMemory(n, (char *)__FILE__, __LINE__, 0);
    memset(p, 0, n);
    return p;
}

void Free(void * p) {
    Fog::Memory::FreeClientMemory(p, (char *)__FILE__, __LINE__, 0);
}

int32_t Int(const uint8_t * p) {
    int32_t v;
    memcpy(&v, p, 4);
    return v;
}

int32_t Short(const uint8_t * p) {
    int16_t v;
    memcpy(&v, p, 2);
    return v;
}

// A DT1 file: a 0x114-byte header (version, flags, name, tile count at 0x10c, first tile record at
// 0x110), 0x60-byte tile records (direction, roof height, flags, height, width, orientation, index,
// subindex, rarity, colour key, 25 subtile flags at 0x28, block offset 0x48, block size 0x4c,
// subtile count 0x50), and per tile a block of 0x14-byte subtile records (x, y, grid x/y at 6/7,
// format 8, length 0xa, pixel offset from the block at 0x10) followed by the pixel data.
struct Dt1 {
    std::vector<uint8_t> aFile;
    int32_t Tiles() const { return Int(&aFile[0x10c]); }
    const uint8_t * Tile(int32_t i) const { return &aFile[Int(&aFile[0x110]) + i * 0x60]; }
    const uint8_t * SubTile(int32_t nTile, int32_t i) const { return &aFile[Int(Tile(nTile) + 0x48) + i * 0x14]; }
};

bool LoadDt1(const char * szFile, Dt1 * pOut, uint8_t ** ppRaw) {
    uint32_t nSize = 0;
    uint8_t * pFile = (uint8_t *)D2Hell::D2FileAllocAndLoadD2File(nullptr, (char *)szFile, &nSize, (char *)__FILE__, __LINE__);
    if (!pFile) {
        return false;
    }
    pOut->aFile.assign(pFile, pFile + nSize);
    *ppRaw = pFile;
    return true;
}

const char * const kDt1Files[] = {
    "data\\global\\tiles\\Act1\\BARRACKS\\floor.dt1",
    "data\\global\\tiles\\Act1\\BARRACKS\\basewall.dt1",
};

// The colour key and the palette callback of the RGB cases: any non-key colour maps to a non-zero
// index (ConvertToIndexed halts on 0).
constexpr uint8_t kKeyR = 0x10, kKeyG = 0x20, kKeyB = 0x30;
constexpr uint32_t kKey = kKeyR | kKeyG << 8 | kKeyB << 16;

uint8_t Index(uint8_t r, uint8_t g, uint8_t b) {
    return (uint8_t)((r * 3 + g * 5 + b * 7) % 251 + 1);
}

uint8_t __stdcall RgbToIndex(uint8_t r, uint8_t g, uint8_t b) {
    return Index(r, g, b);
}

void SetRgb(uint8_t * p, uint8_t r, uint8_t g, uint8_t b) {
    p[0] = r;
    p[1] = g;
    p[2] = b;
}

// The isometric subtile shape: 15 rows, row r starting at x 14 - 2r and 4 + 4r wide up to row 7,
// then narrowing back (the diamond every DT1 floor block fills).
int32_t IsoStart(int32_t r) {
    return r < 8 ? 14 - 2 * r : 2 * (r - 7);
}
int32_t IsoWidth(int32_t r) {
    return r < 8 ? 4 + 4 * r : 32 - 4 * (r - 7);
}

// The subtile RLE of format 0x1000 and the isometric-shape RLE: per row (skip, count, count bytes)
// pairs ending at (0, 0); decodes nRows rows of 32 into a top-down buffer.
bool DecodeRle(const uint8_t * p, int32_t nLength, int32_t nRows, std::vector<uint8_t> * pOut) {
    pOut->assign(32 * nRows, 0);
    const uint8_t * pEnd = p + nLength;
    int32_t y = 0;
    int32_t x = 0;
    while (p + 1 < pEnd + 1 && p < pEnd) {
        uint8_t nSkip = p[0];
        uint8_t nCount = p[1];
        p += 2;
        if (!nSkip && !nCount) {
            y++;
            x = 0;
            continue;
        }
        x += nSkip;
        if (y >= nRows || x + nCount > 32 || p + nCount > pEnd) {
            return false;
        }
        memcpy(&(*pOut)[y * 32 + x], p, nCount);
        x += nCount;
        p += nCount;
    }
    return y == nRows && p == pEnd;
}

uint32_t gnPixels = 0;
uint32_t gnPixelSum = 0;
void __stdcall CountPixel(uint32_t dwPixel) {
    gnPixels++;
    gnPixelSum += dwPixel;
}

}  // namespace d2cmp_tiles

using namespace d2cmp_tiles;

// LoadFromFile (005fdf80) sizes the minimal form from the header: tiles * 0x60 + 0x114.
// FixupMinimalPointers (0060a3a0) names the library, points every tile at the name, clears flag 2
// and sets 4; RegisterTilesForLookup files every tile by (orientation, index, subindex).
TEST_CASE("d2cmp: a DT1 in its minimal form keeps the file's tile records and finds them") {
    ENGINE_TEST_REQUIRE_DATA();
    int32_t nLoaded = 0;
    for (const char * szFile : kDt1Files) {
        CAPTURE(szFile);
        Dt1 tFile;
        uint8_t * pRaw = nullptr;
        if (!LoadDt1(szFile, &tFile, &pRaw)) {
            continue;
        }
        nLoaded++;
        REQUIRE(Int(&tFile.aFile[0]) == 7);
        CHECK(SpriteCache::LoadFromFile((char *)szFile) == tFile.Tiles() * 0x60 + 0x114);
        int32_t nFlags = Int(&tFile.aFile[4]);
        REQUIRE((nFlags & 2) != 0);

        D2TileLibraryHeaderStrc * pLib = nullptr;
        Tilecmp::FixupMinimalPointers((D2TileLibraryHeaderStrc *)pRaw, &pLib, (char *)szFile);
        REQUIRE(pLib != nullptr);
        CHECK(pLib->dwVersion == 7);
        CHECK(pLib->dwFlags == ((nFlags & ~2) | 4));
        CHECK(strcmp(pLib->szLibraryName, szFile) == 0);
        REQUIRE(pLib->nNumTiles == tFile.Tiles());
        for (int32_t i = 0; i < pLib->nNumTiles; i++) {
            const D2TileLibraryEntryStrc * pTile = &pLib->ptTileArray[i];
            const uint8_t * pRec = tFile.Tile(i);
            CHECK(pTile->nDirection == Int(pRec));
            CHECK(pTile->nHeight == Int(pRec + 8));
            CHECK(pTile->nWidth == Int(pRec + 0xc));
            CHECK(pTile->nOrientation == Int(pRec + 0x14));
            CHECK(pTile->nIndex == Int(pRec + 0x18));
            CHECK(pTile->nSubIndex == Int(pRec + 0x1c));
            CHECK(pTile->nFrame_Rarity == Int(pRec + 0x20));
            CHECK(memcmp((const uint8_t *)pTile + 0x28, pRec + 0x28, 25) == 0);
            CHECK(pTile->dwBlockDataOffset == Int(pRec + 0x48));
            CHECK(pTile->nBlockDataSize == Int(pRec + 0x4c));
            CHECK(pTile->nCompCount == Int(pRec + 0x50));
            CHECK(pTile->ptCompArray == nullptr);
            CHECK(pTile->ptLRUCache == nullptr);
            CHECK(pTile->szFilePath == pLib->szLibraryName);
        }

        D2TileLibraryHashStrc * pHash = Tilecmp::RegisterTilesForLookup(pLib);
        REQUIRE(pHash != nullptr);
        for (int32_t i = 0; i < pLib->nNumTiles; i++) {
            D2TileLibraryEntryStrc * pTile = &pLib->ptTileArray[i];
            D2TileLibraryEntryStrc * aFound[64] = {};
            int32_t nFound = FindTiles::Find(pHash, aFound, 64, pTile->nOrientation, pTile->nIndex, pTile->nSubIndex);
            CHECK(nFound >= 1);
            bool bListed = false;
            for (int32_t k = 0; k < nFound && k < 64; k++) {
                bListed |= aFound[k] == pTile;
                CHECK(aFound[k]->nOrientation == (int32_t)pTile->nOrientation);
                CHECK(aFound[k]->nIndex == (int32_t)pTile->nIndex);
                CHECK(aFound[k]->nSubIndex == (int32_t)pTile->nSubIndex);
            }
            CHECK(bListed);
        }
        D2TileLibraryEntryStrc * aNone[4] = {};
        CHECK(FindTiles::Find(pHash, aNone, 4, 31, 999, 999) == 0);
        FindTiles::FreeHashTable(pHash);

        // ShallowCopyZeroPointers (0060aa90): header and records in one block, subtiles dropped,
        // only flag 4 kept.
        void * pCopy = nullptr;
        size_t nCopySize = 0;
        Tilecmp::ShallowCopyZeroPointers(pLib, &pCopy, &nCopySize);
        REQUIRE(pCopy != nullptr);
        CHECK(nCopySize == sizeof(D2TileLibraryHeaderStrc) + pLib->nNumTiles * sizeof(D2TileLibraryEntryStrc));
        D2TileLibraryHeaderStrc * pShallow = (D2TileLibraryHeaderStrc *)pCopy;
        CHECK(pShallow->dwFlags == (pLib->dwFlags & 4));
        CHECK(pShallow->nNumTiles == pLib->nNumTiles);
        CHECK((void *)pShallow->ptTileArray == (void *)(pShallow + 1));
        for (int32_t i = 0; i < pShallow->nNumTiles; i++) {
            CHECK(pShallow->ptTileArray[i].nCompCount == 0);
            CHECK(pShallow->ptTileArray[i].ptCompArray == nullptr);
            CHECK(pShallow->ptTileArray[i].nIndex == (int32_t)pLib->ptTileArray[i].nIndex);
        }
        Free(pCopy);
        Tilecmp::FreeTileCache(pLib, 0);
    }
    if (!nLoaded) {
        MESSAGE("skipped: none of these DT1 files is in the data set");
    }
}

// SpriteCache AllocEntry (005fdea0) pages a tile's subtile block into the tile LRU and
// RelocateSubTilePixelData turns each pixel offset into a pointer into that block. GetStats reports
// the pool argument, the LRU's miss and hit counts (GetOrAlloc counts both, MoveToFront a hit) and
// the bytes used as a percentage.
TEST_CASE("d2cmp: tiles page their subtile blocks into the tile LRU as the file stores them") {
    ENGINE_TEST_REQUIRE_DATA();
    int32_t nLoaded = 0;
    for (const char * szFile : kDt1Files) {
        CAPTURE(szFile);
        Dt1 tFile;
        uint8_t * pRaw = nullptr;
        if (!LoadDt1(szFile, &tFile, &pRaw)) {
            continue;
        }
        nLoaded++;
        D2TileLibraryHeaderStrc * pLib = nullptr;
        Tilecmp::FixupMinimalPointers((D2TileLibraryHeaderStrc *)pRaw, &pLib, (char *)szFile);
        REQUIRE(pLib != nullptr);
        SpriteCache::GfxInitLRUCache(nullptr, 0x600000);
        SpriteCache::Lock();
        uint32_t nHits = 0;
        uint32_t nMisses = 0;
        for (int32_t i = 0; i < pLib->nNumTiles; i++) {
            CAPTURE(i);
            D2TileLibraryEntryStrc * pTile = &pLib->ptTileArray[i];
            if (!pTile->nCompCount) {
                CHECK(SpriteCache::AllocEntry(pTile, 0, 0) == 0);
                continue;
            }
            REQUIRE(SpriteCache::AllocEntry(pTile, 0, 0) == 1);
            nHits++;
            nMisses++;
            REQUIRE(pTile->ptCompArray != nullptr);
            CHECK(pTile->ptLRUCache != nullptr);
            const uint8_t * pBlock = &tFile.aFile[pTile->dwBlockDataOffset];
            for (int32_t s = 0; s < pTile->nCompCount; s++) {
                const D2GroundSubTileStrc * pSub = &pTile->ptCompArray[s];
                const uint8_t * pRec = tFile.SubTile(i, s);
                CHECK(pSub->nOffsetX == Short(pRec));
                CHECK(pSub->nOffsetY == Short(pRec + 2));
                CHECK(pSub->nSubIdxLo == pRec[6]);
                CHECK(pSub->nSubIdxHi == pRec[7]);
                CHECK(pSub->wFormat == (uint16_t)Short(pRec + 8));
                CHECK(pSub->wDataLength == (uint16_t)Short(pRec + 0xa));
                CHECK(memcmp(pSub->ptData, pBlock + Int(pRec + 0x10), pSub->wDataLength) == 0);
            }
            // Already paged in: moved to the front, counted as a hit.
            D2GroundSubTileStrc * pBefore = pTile->ptCompArray;
            CHECK(SpriteCache::AllocEntry(pTile, 0, 0) == 1);
            nHits++;
            CHECK(pTile->ptCompArray == pBefore);
        }
        size_t nPool = 0;
        int nMissCount = 0;
        ULONG_PTR nHitCount = 0;
        uint32_t nPercent = 0;
        SpriteCache::GetStats(&nPool, &nMissCount, &nHitCount, &nPercent);
        CHECK(nPool == 0x600000u);
        CHECK((uint32_t)nMissCount == nMisses);
        CHECK((uint32_t)nHitCount == nHits);
        CHECK(nPercent < 100u);
        // FreeEntry drops one tile's block; TouchEntry every remaining one.
        if (pLib->nNumTiles && pLib->ptTileArray[0].ptLRUCache) {
            SpriteCache::FreeEntry(&pLib->ptTileArray[0]);
            CHECK(pLib->ptTileArray[0].ptCompArray == nullptr);
            CHECK(pLib->ptTileArray[0].ptLRUCache == nullptr);
        }
        SpriteCache::TouchEntry(pLib);
        for (int32_t i = 0; i < pLib->nNumTiles; i++) {
            CHECK(pLib->ptTileArray[i].ptLRUCache == nullptr);
            CHECK(pLib->ptTileArray[i].ptCompArray == nullptr);
        }
        SpriteCache::GetStats(&nPool, &nMissCount, &nHitCount, &nPercent);
        CHECK(nPercent == 0u);
        SpriteCache::Unlock();
        Tilecmp::FreeTileCache(pLib, 0);
    }
    if (!nLoaded) {
        MESSAGE("skipped: none of these DT1 files is in the data set");
    }
}

// AddTileToSet (006095b0) pushes a tile set carrying its arguments, the list's colour key and pixel
// format 2 (RGB). CacheTileData (00609700) skips a 32x32 block of nothing but the key and otherwise
// keeps a 0xc00-byte copy as node format 0x1001, widening the set's bounds.
TEST_CASE("d2cmp: the tile-set builder keeps non-empty 32x32 blocks and their bounds") {
    D2TileCmpTileSetListStrc * pList = (D2TileCmpTileSetListStrc *)Alloc(sizeof(D2TileCmpTileSetListStrc));
    pList->dwColorKey = kKey;
    uint8_t abFlags[28] = {};
    for (int i = 0; i < 25; i++) {
        abFlags[i] = (uint8_t)(i * 3 + 1);
    }
    Tilecmp::AddTileToSet(pList, 0x11, 0x22, 3, 7, 9, 5, 2, (uint32_t *)abFlags);
    Tilecmp::AddTileToSet(pList, 0x33, 0x44, 4, 8, 10, 6, 1, (uint32_t *)abFlags);
    CHECK(pList->nTileSetCount == 2);
    D2TileCmpTileSetStrc * pSet = pList->pTileSetHead;
    REQUIRE(pSet != nullptr);
    CHECK(pSet->wFlags == 0x33);
    CHECK(pSet->wRoofHeight == 0x44);
    CHECK(pSet->nOrientation == 4);
    CHECK(pSet->nMainIndex == 8);
    CHECK(pSet->nSubIndex == 10);
    CHECK(pSet->nRarity == 6);
    CHECK(pSet->nDirection == 1);
    CHECK((uint32_t)pSet->sTransparentColor == kKey);
    CHECK(pSet->nPixelFormatFlags == 2);
    CHECK(memcmp(pSet->abSubTileFlags, abFlags, 25) == 0);
    REQUIRE(pSet->pTileSetChain != nullptr);
    CHECK(pSet->pTileSetChain->nMainIndex == 7);
    CHECK(pSet->pTileSetChain->pTileSetChain == nullptr);

    // A 64x40 RGB image, pitch 64 * 3 + 8: the left 32 columns are the key, the right ones colour.
    const int32_t nPitch = 64 * 3 + 8;
    std::vector<uint8_t> aImage(nPitch * 40, 0);
    for (int32_t y = 0; y < 40; y++) {
        for (int32_t x = 0; x < 64; x++) {
            uint8_t * p = &aImage[y * nPitch + x * 3];
            if (x < 32) {
                SetRgb(p, kKeyR, kKeyG, kKeyB);
            } else {
                SetRgb(p, (uint8_t)(x * 7), (uint8_t)(y * 5), (uint8_t)(x + y));
            }
        }
    }
    Tilecmp::CacheTileData(pSet, (uint32_t *)&aImage[0], nPitch, 0, 0);
    CHECK(pSet->nNodeCount == 0);
    CHECK(pSet->pNodeHead == nullptr);
    Tilecmp::CacheTileData(pSet, (uint32_t *)&aImage[32 * 3], nPitch, 40, 50);
    Tilecmp::CacheTileData(pSet, (uint32_t *)&aImage[8 * nPitch + 32 * 3], nPitch, -20, 90);
    CHECK(pSet->nNodeCount == 2);
    D2TileCmpTileNodeStrc * pNode = pSet->pNodeHead;
    REQUIRE(pNode != nullptr);
    CHECK(pNode->wOffsetX == -20);
    CHECK(pNode->wOffsetY == 90);
    CHECK(pNode->wFlags == 0x1001);
    CHECK(pNode->wPixelSize == 0xc00);
    for (int32_t y = 0; y < 32; y++) {
        CHECK(memcmp(pNode->pPixelBuf + y * 0x60, &aImage[(8 + y) * nPitch + 32 * 3], 0x60) == 0);
    }
    REQUIRE(pNode->pNext != nullptr);
    CHECK(pNode->pNext->wOffsetX == 40);
    CHECK(memcmp(pNode->pNext->pPixelBuf, &aImage[32 * 3], 0x60) == 0);
    // Bounds: min x the smallest offset, max x the largest offset + 32, "min" y the largest offset
    // and max y the smallest offset - 32 (y grows upward on screen).
    CHECK(pSet->nMinX == -20);
    CHECK(pSet->nMaxX == 72);
    CHECK(pSet->nMinY == 90);
    CHECK(pSet->nMaxY == 0);
    Tilecmp::FreeTileSetChain(pList);
}

// InitTileSetFromDT1 (00609b70) cuts a 160-pixel-wide RGB floor image into the 25 isometric
// subtiles of 0060a8xx's offset table (column, row) = (0x40,0),(0x50,8),...: each a 32x16 RGB block,
// key outside the diamond, kept (format 0x2001, 0x600 bytes) only when some diamond pixel is not
// the key; then sets the floor bounds 0, -0x80, 0, 0xa0.
TEST_CASE("d2cmp: InitTileSetFromDT1 cuts a floor image into its non-empty isometric subtiles") {
    static const int32_t aOffsets[25][2] = {
        {0x40, 0x00}, {0x50, 0x08}, {0x60, 0x10}, {0x70, 0x18}, {0x80, 0x20},
        {0x30, 0x08}, {0x40, 0x10}, {0x50, 0x18}, {0x60, 0x20}, {0x70, 0x28},
        {0x20, 0x10}, {0x30, 0x18}, {0x40, 0x20}, {0x50, 0x28}, {0x60, 0x30},
        {0x10, 0x18}, {0x20, 0x20}, {0x30, 0x28}, {0x40, 0x30}, {0x50, 0x38},
        {0x00, 0x20}, {0x10, 0x28}, {0x20, 0x30}, {0x30, 0x38}, {0x40, 0x40},
    };
    // 160 x 96 RGB: the key left of x 0x40, colour from there on.
    std::vector<uint8_t> aImage(0xa0 * 96 * 3);
    for (int32_t y = 0; y < 96; y++) {
        for (int32_t x = 0; x < 0xa0; x++) {
            uint8_t * p = &aImage[(y * 0xa0 + x) * 3];
            if (x < 0x40) {
                SetRgb(p, kKeyR, kKeyG, kKeyB);
            } else {
                SetRgb(p, (uint8_t)(x * 3 + 1), (uint8_t)(y * 9), (uint8_t)(x ^ y));
            }
        }
    }
    D2TileCmpTileSetListStrc * pList = (D2TileCmpTileSetListStrc *)Alloc(sizeof(D2TileCmpTileSetListStrc));
    pList->dwColorKey = kKey;
    uint8_t abFlags[28] = {};
    Tilecmp::AddTileToSet(pList, 0, 0, 0, 0, 0, 0, 0, (uint32_t *)abFlags);
    D2TileCmpTileSetStrc * pSet = pList->pTileSetHead;
    Tilecmp::InitTileSetFromDT1(pSet, aImage.data());
    CHECK(pSet->nMinX == 0);
    CHECK(pSet->nMinY == 0);
    CHECK(pSet->nMaxX == 0xa0);
    CHECK(pSet->nMaxY == -0x80);
    // Subtiles whose diamond lies left of x 0x40 (column + 32 <= 0x40) are all key and dropped.
    std::vector<int32_t> aKept;
    for (int32_t i = 0; i < 25; i++) {
        if (aOffsets[i][0] + 32 > 0x40) {
            aKept.push_back(i);
        }
    }
    CHECK(pSet->nNodeCount == (int32_t)aKept.size());
    // Nodes are pushed at the head: the last kept subtile comes first.
    D2TileCmpTileNodeStrc * pNode = pSet->pNodeHead;
    for (size_t k = aKept.size(); k-- > 0;) {
        REQUIRE(pNode != nullptr);
        int32_t i = aKept[k];
        CAPTURE(i);
        CHECK(pNode->wOffsetX == aOffsets[i][0]);
        CHECK(pNode->wOffsetY == aOffsets[i][1]);
        CHECK(pNode->nSubIdxLo == i % 5);
        CHECK(pNode->nSubIdxHi == i / 5);
        CHECK(pNode->wFlags == 0x2001);
        CHECK(pNode->wPixelSize == 0x600);
        for (int32_t r = 0; r < 16; r++) {
            for (int32_t x = 0; x < 32; x++) {
                const uint8_t * pGot = pNode->pPixelBuf + r * 0x60 + x * 3;
                bool bIn = r < 15 && x >= IsoStart(r) && x < IsoStart(r) + IsoWidth(r);
                const uint8_t * pWant = &aImage[((aOffsets[i][1] + r) * 0xa0 + aOffsets[i][0] + x) * 3];
                if (bIn) {
                    CHECK(memcmp(pGot, pWant, 3) == 0);
                } else {
                    CHECK(pGot[0] == kKeyR);
                    CHECK(pGot[1] == kKeyG);
                    CHECK(pGot[2] == kKeyB);
                }
            }
        }
        pNode = pNode->pNext;
    }
    CHECK(pNode == nullptr);
    Tilecmp::FreeTileSetChain(pList);
}

namespace d2cmp_tiles {

// An RGB tile library (flag 1) of one tile, built in client memory as the tile-set builder lays it out.
struct RgbLibrary {
    D2TileLibraryHeaderStrc * pLib;
    explicit RgbLibrary(int32_t nSubTiles) {
        pLib = (D2TileLibraryHeaderStrc *)Alloc(sizeof(D2TileLibraryHeaderStrc));
        pLib->dwVersion = 7;
        pLib->dwFlags = 1;
        pLib->nNumTiles = 1;
        pLib->ptTileArray = (D2TileLibraryEntryStrc *)Alloc(sizeof(D2TileLibraryEntryStrc));
        pLib->ptTileArray->transparentColorRGB24 = (int)kKey;
        pLib->ptTileArray->nCompCount = nSubTiles;
        pLib->ptTileArray->ptCompArray = (D2GroundSubTileStrc *)Alloc(nSubTiles * sizeof(D2GroundSubTileStrc));
    }
    D2GroundSubTileStrc * Sub(int32_t i) {
        return &pLib->ptTileArray->ptCompArray[i];
    }
    uint8_t * SetPixels(int32_t i, uint16_t wFormat, int32_t nBytes) {
        D2GroundSubTileStrc * p = Sub(i);
        p->wFormat = wFormat;
        p->wDataLength = (uint16_t)nBytes;
        p->nOffsetX = (short)(i * 32);
        p->nOffsetY = (short)(-i);
        p->ptData = (uint8_t *)Alloc(nBytes);
        return p->ptData;
    }
};

// The indexed value the recompression must produce for an RGB pixel.
uint8_t Expect(const uint8_t * p) {
    if (p[0] == kKeyR && p[1] == kKeyG && p[2] == kKeyB) {
        return 0;
    }
    return Index(p[0], p[1], p[2]);
}

void FillBlock(uint8_t * pRgb, int32_t nRows, int32_t nSeed, bool (*pfnKey)(int32_t x, int32_t y)) {
    for (int32_t y = 0; y < nRows; y++) {
        for (int32_t x = 0; x < 32; x++) {
            uint8_t * p = pRgb + (y * 32 + x) * 3;
            if (pfnKey(x, y)) {
                SetRgb(p, kKeyR, kKeyG, kKeyB);
            } else {
                SetRgb(p, (uint8_t)(x * 5 + nSeed), (uint8_t)(y * 11), (uint8_t)(x * y + 3));
            }
        }
    }
}

bool KeyNone(int32_t, int32_t) {
    return false;
}
bool KeyAll(int32_t, int32_t) {
    return true;
}
// A full block with transparent runs: rows 0-1 empty, a 6-pixel hole mid-row elsewhere, the right
// quarter empty.
bool KeyRuns(int32_t x, int32_t y) {
    return y < 2 || (x >= 10 && x < 16 && y % 3 == 0) || x >= 24;
}
// An isometric block whose diamond has a hole at (16, 7).
bool KeyHole(int32_t x, int32_t y) {
    return x == 16 && y == 7;
}

std::vector<uint8_t> ExpectIndexed(const uint8_t * pRgb, int32_t nPixels) {
    std::vector<uint8_t> a(nPixels);
    for (int32_t i = 0; i < nPixels; i++) {
        a[i] = Expect(pRgb + i * 3);
    }
    return a;
}

// The 256 bytes of a full isometric subtile: its 15 diamond rows, back to back.
std::vector<uint8_t> Diamond(const std::vector<uint8_t> & aIndexed) {
    std::vector<uint8_t> a;
    for (int32_t r = 0; r < 15; r++) {
        for (int32_t x = IsoStart(r); x < IsoStart(r) + IsoWidth(r); x++) {
            a.push_back(aIndexed[r * 32 + x]);
        }
    }
    return a;
}

}  // namespace d2cmp_tiles

// ProcessAllTilePixels (0060a520) hands every 3-byte pixel of every subtile of an RGB library to the
// callback as 0xBBGGRR.
TEST_CASE("d2cmp: ProcessAllTilePixels visits every RGB pixel of a library") {
    RgbLibrary t(2);
    uint8_t * pA = t.SetPixels(0, 0x1000, 0xc00);
    uint8_t * pB = t.SetPixels(1, 0x2000, 0x600);
    FillBlock(pA, 32, 1, KeyRuns);
    FillBlock(pB, 16, 2, KeyNone);
    uint32_t nWantSum = 0;
    for (int32_t i = 0; i < 0x400; i++) {
        nWantSum += pA[i * 3] | pA[i * 3 + 1] << 8 | pA[i * 3 + 2] << 16;
    }
    for (int32_t i = 0; i < 0x200; i++) {
        nWantSum += pB[i * 3] | pB[i * 3 + 1] << 8 | pB[i * 3 + 2] << 16;
    }
    gnPixels = 0;
    gnPixelSum = 0;
    Tilecmp::ProcessAllTilePixels(t.pLib, (void *)&CountPixel);
    CHECK(gnPixels == 0x600u);
    CHECK(gnPixelSum == nWantSum);
    Tilecmp::FreeTileCache(t.pLib, 0);
}

// DeepCopyWithRecompression (0060a6f0) copies an RGB library into an indexed one (flag 1 cleared),
// each subtile through ConvertToIndexed: the key becomes 0, any other colour the palette callback's
// index. Then a block format 0x1000 is RLE-packed (CompressToRLE), a 0x2000 block becomes a 256-byte
// diamond when it is full (ExtractIsometricPixels, format 1) or the isometric RLE (format |= 5) when
// the diamond has a hole; an all-key block and a block without pixels come out empty.
TEST_CASE("d2cmp: DeepCopyWithRecompression indexes and packs every subtile format") {
    RgbLibrary t(5);
    FillBlock(t.SetPixels(0, 0x1000, 0xc00), 32, 4, KeyRuns);
    FillBlock(t.SetPixels(1, 0x2000, 0x600), 16, 5, KeyNone);
    FillBlock(t.SetPixels(2, 0x2000, 0x600), 16, 6, KeyHole);
    FillBlock(t.SetPixels(3, 0x1000, 0xc00), 32, 7, KeyAll);
    t.Sub(4)->wFormat = 0x1001;
    D2TileLibraryHeaderStrc * pDst = nullptr;
    Tilecmp::DeepCopyWithRecompression(t.pLib, &pDst, (void *)&RgbToIndex);
    REQUIRE(pDst != nullptr);
    CHECK(pDst->dwFlags == 0);
    CHECK(pDst->dwVersion == 7);
    REQUIRE(pDst->nNumTiles == 1);
    D2TileLibraryEntryStrc * pTile = pDst->ptTileArray;
    REQUIRE(pTile->nCompCount == 5);
    CHECK(pTile->transparentColorRGB24 == (int)kKey);
    // The pixel-less block skips ConvertToIndexed, so only its format, length and pointer are written.
    for (int32_t i = 0; i < 4; i++) {
        CHECK(pTile->ptCompArray[i].nOffsetX == i * 32);
        CHECK(pTile->ptCompArray[i].nOffsetY == -i);
    }

    // Block 0: RLE of the indexed 32x32 block.
    {
        D2GroundSubTileStrc * pSub = &pTile->ptCompArray[0];
        CHECK(pSub->wFormat == 0x1001);
        std::vector<uint8_t> aWant = ExpectIndexed(t.Sub(0)->ptData, 0x400);
        std::vector<uint8_t> aGot;
        CHECK(DecodeRle(pSub->ptData, pSub->wDataLength, 32, &aGot));
        CHECK(aGot == aWant);
        // Rows 0 and 1 are empty: each is the bare (0, 0) end of row. Row 2 has no leading run and
        // ends in the transparent right quarter: (0, 24, 24 indices, 0, 0).
        const uint8_t * p = pSub->ptData;
        CHECK(p[0] == 0);
        CHECK(p[1] == 0);
        CHECK(p[2] == 0);
        CHECK(p[3] == 0);
        CHECK(p[4] == 0);
        CHECK(p[5] == 24);
        CHECK(memcmp(p + 6, &aWant[2 * 32], 24) == 0);
        CHECK(p[30] == 0);
        CHECK(p[31] == 0);
        // Row 3 has the hole: (0, 10, ...), (6, 8, ...), then the end.
        CHECK(p[32] == 0);
        CHECK(p[33] == 10);
        CHECK(p[44] == 6);
        CHECK(p[45] == 8);
        CHECK(p[54] == 0);
        CHECK(p[55] == 0);
    }
    // Block 1: a full diamond, 256 bytes.
    {
        D2GroundSubTileStrc * pSub = &pTile->ptCompArray[1];
        CHECK(pSub->wFormat == 1);
        CHECK(pSub->wDataLength == 0x100);
        std::vector<uint8_t> aWant = Diamond(ExpectIndexed(t.Sub(1)->ptData, 0x200));
        REQUIRE(aWant.size() == 0x100u);
        CHECK(memcmp(pSub->ptData, aWant.data(), 0x100) == 0);
    }
    // Block 2: the diamond has a hole, so the isometric RLE over 15 rows of the indexed block.
    {
        D2GroundSubTileStrc * pSub = &pTile->ptCompArray[2];
        CHECK(pSub->wFormat == 0x2005);
        std::vector<uint8_t> aWant = ExpectIndexed(t.Sub(2)->ptData, 15 * 32);
        std::vector<uint8_t> aGot;
        CHECK(DecodeRle(pSub->ptData, pSub->wDataLength, 15, &aGot));
        CHECK(aGot == aWant);
    }
    // Blocks 3 and 4: empty.
    for (int32_t i = 3; i < 5; i++) {
        CHECK((pTile->ptCompArray[i].wFormat & 1) == 0);
        CHECK(pTile->ptCompArray[i].wDataLength == 0);
        CHECK(pTile->ptCompArray[i].ptData == nullptr);
    }
    Tilecmp::FreeTileCache(pDst, 0);
    Tilecmp::FreeTileCache(t.pLib, 0);
}

// CelCmpCompressAllFramesWithColorKey (0060c390) needs flag 8 in byte 2 of the source tile's +0x44
// word; each 0x600-byte RGB block is indexed (ConvertRGBToIndexed), dropped when all 0x200 indices
// are 0, packed as the isometric RLE when the diamond has a hole (and the destination's flag 0x10
// raised), else cut to its 256-byte diamond.
TEST_CASE("d2cmp: CelCmpCompressAllFramesWithColorKey packs isometric RGB blocks") {
    RgbLibrary tSrc(3);
    FillBlock(tSrc.SetPixels(0, 0x2000, 0x600), 16, 8, KeyNone);
    FillBlock(tSrc.SetPixels(1, 0x2000, 0x600), 16, 9, KeyHole);
    FillBlock(tSrc.SetPixels(2, 0x2000, 0x600), 16, 10, KeyAll);
    D2TileLibraryEntryStrc * pSrcTile = tSrc.pLib->ptTileArray;
    pSrcTile->field14_0x44 = 8 << 16;
    D2TileLibraryEntryStrc * pDstTile = (D2TileLibraryEntryStrc *)Alloc(sizeof(D2TileLibraryEntryStrc));
    pDstTile->nCompCount = 3;
    pDstTile->ptCompArray = (D2GroundSubTileStrc *)Alloc(3 * sizeof(D2GroundSubTileStrc));
    SubTile::CelCmpCompressAllFramesWithColorKey(pSrcTile, pDstTile, kKey, (uint8_t *)&RgbToIndex);

    D2GroundSubTileStrc * pFull = &pDstTile->ptCompArray[0];
    CHECK(pFull->wFormat == 1);
    CHECK(pFull->wDataLength == 0x100);
    std::vector<uint8_t> aDiamond = Diamond(ExpectIndexed(tSrc.Sub(0)->ptData, 0x200));
    CHECK(memcmp(pFull->ptData, aDiamond.data(), 0x100) == 0);
    CHECK(pFull->nOffsetX == 0);

    D2GroundSubTileStrc * pHole = &pDstTile->ptCompArray[1];
    CHECK(pHole->wFormat == 0x2005);
    std::vector<uint8_t> aGot;
    CHECK(DecodeRle(pHole->ptData, pHole->wDataLength, 15, &aGot));
    CHECK(aGot == ExpectIndexed(tSrc.Sub(1)->ptData, 15 * 32));
    CHECK(pHole->nOffsetX == 32);

    D2GroundSubTileStrc * pEmpty = &pDstTile->ptCompArray[2];
    CHECK(pEmpty->wFormat == 0);
    CHECK(pEmpty->wDataLength == 0);
    CHECK(pEmpty->ptData == nullptr);
    CHECK((pDstTile->field14_0x44 >> 16 & 0x10) == 0x10);

    Free(pFull->ptData);
    Free(pHole->ptData);
    Free(pDstTile->ptCompArray);
    Free(pDstTile);
    Tilecmp::FreeTileCache(tSrc.pLib, 0);
}

// CountRunLength (0060be50) counts up to nMaxRunLen bytes equal to the run value and reports whether
// the run reached the end and whether everything after it matches too.
TEST_CASE("d2cmp: CountRunLength measures a run and what follows it") {
    char a[8] = {0, 0, 0, 5, 0, 0, 0, 0};
    BOOL bAtEnd = 0;
    uint32_t bExact = 0;
    CHECK(SubTile::CountRunLength(0, a, a + 8, 0x7f, &bAtEnd, &bExact) == 3);
    CHECK(bAtEnd == 0);
    CHECK(bExact == 0);
    CHECK(SubTile::CountRunLength(0, a + 4, a + 8, 0x7f, &bAtEnd, &bExact) == 4);
    CHECK(bAtEnd == 1);
    CHECK(bExact == 0);
    // Capped at two: not at the end, but the rest is all the run value.
    CHECK(SubTile::CountRunLength(0, a + 4, a + 8, 2, &bAtEnd, &bExact) == 2);
    CHECK(bAtEnd == 0);
    CHECK(bExact == 1);
    CHECK(SubTile::CountRunLength(5, a, a + 8, 0x7f, &bAtEnd, &bExact) == 0);
    CHECK(bAtEnd == 0);
    CHECK(bExact == 0);
}

// DeserializeAndFixup (0060a0f0) copies a library into one block: the header, the tile records,
// then per tile its subtile records and pixel data, every pointer an offset from the block. It is
// sized by CalcCacheSize (00609fd0): tiles * 0x60 + 0x114 plus 0x14 and the length per subtile on
// i686. FixupPointersInPlace (0060a290) turns the offsets back into pointers, names the library,
// points every tile at the name, clears flag 2 and sets 4.
TEST_CASE("d2cmp: a tile library serialised into one block reads back in place") {
    const uint16_t aLen[3] = {3, 5, 4};
    uint8_t aPixels[3][5];
    D2GroundSubTileStrc aSub[3] = {};
    for (int i = 0; i < (int)_countof(aPixels); i++) {
        for (int j = 0; j < (int)_countof(aPixels[0]); j++) {
            aPixels[i][j] = (uint8_t)(0x10 * (i + 1) + j);
        }
        aSub[i].nOffsetX = (short)(32 * i);
        aSub[i].nOffsetY = (short)(-8 * i);
        aSub[i].wFormat = (uint16_t)(1 + i);
        aSub[i].wDataLength = aLen[i];
        aSub[i].ptData = aPixels[i];
    }
    D2TileLibraryEntryStrc aTiles[2] = {};
    aTiles[0].nOrientation = 3;
    aTiles[0].nIndex = 7;
    aTiles[0].nCompCount = 2;
    aTiles[0].ptCompArray = &aSub[0];
    aTiles[1].nOrientation = 0;
    aTiles[1].nIndex = 9;
    aTiles[1].nCompCount = 1;
    aTiles[1].ptCompArray = &aSub[2];
    D2TileLibraryHeaderStrc tLib = {};
    tLib.dwVersion = 7;
    tLib.nNumTiles = 2;
    tLib.ptTileArray = aTiles;

    void * pBlock = nullptr;
    size_t nSize = 0;
    Tilecmp::DeserializeAndFixup(0, &tLib, &pBlock, &nSize);
    REQUIRE(pBlock != nullptr);
    CHECK(nSize == sizeof(D2TileLibraryHeaderStrc) + 2 * sizeof(D2TileLibraryEntryStrc) + 3 * sizeof(D2GroundSubTileStrc) + 12);
    if (sizeof(void *) == 4) {
        CHECK(nSize == 0x114 + 2 * 0x60 + 3 * 0x14 + 12);
    }
    CHECK((tLib.dwFlags & 2) == 2);
    D2TileLibraryHeaderStrc * pHdr = (D2TileLibraryHeaderStrc *)pBlock;
    CHECK((pHdr->dwFlags & 6) == 6);
    CHECK((uintptr_t)pHdr->ptTileArray == sizeof(D2TileLibraryHeaderStrc));

    D2TileLibraryHeaderStrc * pOut = nullptr;
    char szName[] = "tileblock";
    Tilecmp::FixupPointersInPlace(pHdr, &pOut, szName);
    REQUIRE(pOut == pHdr);
    CHECK((pHdr->dwFlags & 6) == 4);
    CHECK(strcmp(pHdr->szLibraryName, "tileblock") == 0);
    CHECK((uint8_t *)pHdr->ptTileArray == (uint8_t *)pBlock + sizeof(D2TileLibraryHeaderStrc));
    const uint8_t * pEnd = (const uint8_t *)pBlock + nSize;
    int nSub = 0;
    for (int t = 0; t < (int)_countof(aTiles); t++) {
        CAPTURE(t);
        D2TileLibraryEntryStrc * pTile = &pHdr->ptTileArray[t];
        CHECK((int)pTile->nOrientation == (int)aTiles[t].nOrientation);
        CHECK((int)pTile->nIndex == (int)aTiles[t].nIndex);
        CHECK((int)pTile->nCompCount == (int)aTiles[t].nCompCount);
        CHECK(pTile->szFilePath == pHdr->szLibraryName);
        REQUIRE((uint8_t *)pTile->ptCompArray > (uint8_t *)pBlock);
        REQUIRE((uint8_t *)pTile->ptCompArray < pEnd);
        for (int i = 0; i < pTile->nCompCount; i++, nSub++) {
            CAPTURE(i);
            D2GroundSubTileStrc * p = &pTile->ptCompArray[i];
            CHECK(p->nOffsetX == aSub[nSub].nOffsetX);
            CHECK(p->nOffsetY == aSub[nSub].nOffsetY);
            CHECK(p->wFormat == aSub[nSub].wFormat);
            REQUIRE(p->wDataLength == aLen[nSub]);
            REQUIRE(p->ptData + p->wDataLength <= pEnd);
            CHECK(memcmp(p->ptData, aPixels[nSub], aLen[nSub]) == 0);
        }
    }
    CHECK(nSub == 3);
    Free(pBlock);
}
