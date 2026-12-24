// Redivivus' own code, not recovered from any Blizzard binary.
//
// D2CMP sprite cache (cases of redivivus_engine_test, engine_test.h): sprites requested by unit tokens
// or file name through GetOrLoadSprite and PrecacheSpriteSync, read from the MPQs, cut into frame
// groups and handed back as DC6 frame blocks that must equal the file's own frame records; the LRU of
// sprite cache entries and the path rules of sFindOrLoad/sLoadDC6.
#include "Source/D2CMP/D2CMP.h"
#include "Source/D2CMP/Src/SpriteCache.h"
#include "Source/D2CMP/Src/CelCmp.h"
#include "Source/D2Client/D2GfxDataStrc.h"
#include "Source/D2Client/D2GfxMemoryStrc.h"
#include "Source/D2Hell/D2Hell.h"
#include "Source/D2Win/DC6Block.h"
#include "Source/Fog/Fog.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <string.h>

#include <vector>

namespace d2cmp_spritecache {

namespace SpriteCache = D2CMP::SRC::SpriteCache;
namespace CelCmp = D2CMP::SRC::CelCmp;

constexpr uint32_t Token(const char * sz) {
    return (uint32_t)(uint8_t)sz[0] | (uint32_t)(uint8_t)sz[1] << 8 | (uint32_t)(uint8_t)sz[2] << 16 | (uint32_t)(uint8_t)sz[3] << 24;
}

// The cache as D2GFX sets it up (0x800000 sprite bytes, 0x7d000 cel header bytes), with the memory
// override above 0x4000000 so the converted-direction loads stay off; torn down with Shutdown(1),
// which evicts every entry through ReleaseHashEntry and frees the cel header LRU.
struct CacheScope {
    explicit CacheScope(uint32_t dwCacheBytes = 0x800000) {
        SpriteCache::GfxInitCelDataCache(nullptr, dwCacheBytes, 0x7d000, 0x8000000);
    }
    ~CacheScope() {
        SpriteCache::Shutdown(1);
    }
};

void Free(void * p) {
    Fog::Memory::FreeClientMemory(p, (char *)__FILE__, __LINE__, 0);
}

struct Dc6Frame {
    int32_t nFlip, nWidth, nHeight, nOffsetX, nOffsetY, nAllocSize, nLength;
    std::vector<uint8_t> aData;
};

struct Dc6File {
    int32_t nVersion = 0, nDirections = 0, nFrames = 0;
    std::vector<Dc6Frame> aFrames;
};

// The DC6 layout read straight from the bytes: a 0x18-byte header (version, flags, format, terminator,
// directions, frames per direction), one dword file offset per frame, each frame a 0x20-byte header
// (flip, width, height, x, y, alloc size, next block, length) and its RLE data.
bool LoadDc6(const char * szFile, Dc6File * pOut) {
    uint32_t nSize = 0;
    uint8_t * pFile = (uint8_t *)D2Hell::D2FileAllocAndLoadD2File(nullptr, (char *)szFile, &nSize, (char *)__FILE__, __LINE__);
    if (!pFile) {
        return false;
    }
    bool bOk = nSize >= 0x18;
    if (bOk) {
        const int32_t * pHeader = (const int32_t *)pFile;
        pOut->nVersion = pHeader[0];
        pOut->nDirections = pHeader[4];
        pOut->nFrames = pHeader[5];
        for (int32_t i = 0; bOk && i < pOut->nDirections * pOut->nFrames; i++) {
            uint32_t nOffset = ((const uint32_t *)(pFile + 0x18))[i];
            const int32_t * p = (const int32_t *)(pFile + nOffset);
            bOk = nOffset + 0x20 <= nSize && nOffset + 0x20 + (uint32_t)p[7] <= nSize;
            if (bOk) {
                Dc6Frame t = {p[0], p[1], p[2], p[3], p[4], p[5], p[7], std::vector<uint8_t>(pFile + nOffset + 0x20, pFile + nOffset + 0x20 + p[7])};
                pOut->aFrames.push_back(t);
            }
        }
    }
    Free(pFile);
    return bOk;
}

// A frame block handed back by the cache against the file's frame record.
void CheckBlock(const DC6Block * pBlock, const Dc6Frame & t) {
    REQUIRE(pBlock != nullptr);
    CHECK(pBlock->nFlip == t.nFlip);
    CHECK(pBlock->nWidth == t.nWidth);
    CHECK(pBlock->nHeight == t.nHeight);
    CHECK(pBlock->nOffsetX == t.nOffsetX);
    CHECK(pBlock->nOffsetY == t.nOffsetY);
    CHECK(pBlock->dwControlSize == t.nLength);
    CHECK(memcmp(pBlock->bControlData, t.aData.data(), t.aData.size()) == 0);
}

// gaCelCmpDirectionLookupByDirectionAndFrame (006e45a0), the row GetDirectionFrameTableIndex picks
// for 8 directions (006e49a0): game direction (1/64 turn) to the file's direction.
const uint8_t kDir8[64] = {
    4, 4, 4, 4, 0, 0, 0, 0, 0, 0, 0, 0, 5, 5, 5, 5, 5, 5, 5, 5, 1, 1, 1, 1, 1, 1, 1, 1, 6, 6, 6, 6,
    6, 6, 6, 6, 2, 2, 2, 2, 2, 2, 2, 2, 7, 7, 7, 7, 7, 7, 7, 7, 3, 3, 3, 3, 3, 3, 3, 3, 4, 4, 4, 4,
};

const char kOyFile[] = "data\\global\\monsters\\OY\\TR\\OYTRLITTNHTH.dc6";

D2GfxDataStrc MonsterOy(int32_t nDirection, int32_t nFrame) {
    D2GfxDataStrc t = {};
    t.tUnitInfo.eUnitType = UNIT_MONSTER;
    t.tUnitInfo.nClassId = 0;
    t.tUnitInfo.nMode = 0;
    t.tUnitInfo.dwUnitToken = Token("OY  ");
    t.tUnitInfo.dwComponentToken = Token("TR  ");
    t.tUnitInfo.nArmorToken = Token("LIT ");
    t.tUnitInfo.nModeToken = Token("TN  ");
    t.tUnitInfo.dwWClassToken = Token("HTH ");
    t.nDirection = nDirection;
    t.dwCel = nFrame;
    return t;
}

D2GfxDataStrc Item(const char * szName, int32_t nMode) {
    D2GfxDataStrc t = {};
    t.tUnitInfo.eUnitType = UNIT_ITEM;
    t.tUnitInfo.nMode = nMode;
    t.tUnitInfo.pszFileName = (char *)szName;
    return t;
}

// The DCC layout, read with an LSB-first bit reader: a 15-byte header (signature 0x74, version,
// directions, frames per direction, tag, final size), one dword file offset per direction; a
// direction starts with its size (32 bits), compression flags (2), seven 4-bit field widths coded
// through {0,1,2,4,6,8,10,12,14,16,20,24,26,28,30,32}, then per frame variable0, width, height,
// x and y (signed), optional bytes, coded bytes and a bottom-up bit; after the frames (and their
// optional bytes, byte aligned) the stream sizes and the 256-bit mask of the colours it uses.
struct BitReader {
    const uint8_t * p;
    uint32_t nBit;
    uint32_t Read(int nBits) {
        uint32_t v = 0;
        for (int i = 0; i < nBits; i++, nBit++) {
            v |= (uint32_t)((p[nBit >> 3] >> (nBit & 7)) & 1) << i;
        }
        return v;
    }
    int32_t ReadSigned(int nBits) {
        uint32_t v = Read(nBits);
        if (nBits && nBits < 32 && (v >> (nBits - 1)) & 1) {
            v |= ~0u << nBits;
        }
        return (int32_t)v;
    }
};

const int kDccWidths[16] = {0, 1, 2, 4, 6, 8, 10, 12, 14, 16, 20, 24, 26, 28, 30, 32};

struct DccFrame {
    int32_t nVariable0, nWidth, nHeight, nOffsetX, nOffsetY;
};

struct DccFile {
    int32_t nDirections = 0, nFrames = 0;
    std::vector<std::vector<DccFrame>> aDirs;
    std::vector<std::vector<bool>> aColours;
};

bool LoadDcc(const char * szFile, DccFile * pOut) {
    uint32_t nSize = 0;
    uint8_t * pFile = (uint8_t *)D2Hell::D2FileAllocAndLoadD2File(nullptr, (char *)szFile, &nSize, (char *)__FILE__, __LINE__);
    if (!pFile) {
        return false;
    }
    bool bOk = nSize > 15 && pFile[0] == 0x74;
    if (bOk) {
        pOut->nDirections = pFile[2];
        memcpy(&pOut->nFrames, pFile + 3, 4);
        for (int32_t d = 0; d < pOut->nDirections; d++) {
            uint32_t nOffset = 0;
            memcpy(&nOffset, pFile + 15 + d * 4, 4);
            BitReader r = {pFile + nOffset, 0};
            r.Read(32);
            uint32_t nFlags = r.Read(2);
            int w[7];
            for (int &x : w) {
                x = kDccWidths[r.Read(4)];
            }
            std::vector<DccFrame> aFrames;
            uint32_t nOptional = 0;
            for (int32_t f = 0; f < pOut->nFrames; f++) {
                DccFrame t;
                t.nVariable0 = (int32_t)r.Read(w[0]);
                t.nWidth = (int32_t)r.Read(w[1]);
                t.nHeight = (int32_t)r.Read(w[2]);
                t.nOffsetX = r.ReadSigned(w[3]);
                t.nOffsetY = r.ReadSigned(w[4]);
                nOptional += r.Read(w[5]);
                r.Read(w[6]);
                r.Read(1);
                aFrames.push_back(t);
            }
            if (nOptional) {
                r.nBit = (r.nBit + 7) & ~7u;
                r.nBit += nOptional * 8;
            }
            if (nFlags & 2) {
                r.Read(20);
            }
            r.Read(20);
            if (nFlags & 1) {
                r.Read(20);
                r.Read(20);
            }
            std::vector<bool> aUsed(256);
            for (int c = 0; c < 256; c++) {
                aUsed[c] = r.Read(1) != 0;
            }
            pOut->aDirs.push_back(aFrames);
            pOut->aColours.push_back(aUsed);
        }
    }
    Free(pFile);
    return bOk;
}

// Walks a DC6 RLE frame: each row ends at 0x80, a byte with the top bit set skips (b & 0x7f)
// pixels, any other byte b copies the next b pixels. Returns false when a row runs past nWidth, the
// rows are not nHeight or the stream is not nLength bytes; counts the opaque pixels and checks each
// against the used-colour mask.
bool WalkRle(const DC6Block * pBlock, const std::vector<bool> & aUsed, int32_t * pOpaque) {
    const uint8_t * p = (const uint8_t *)pBlock->bControlData;
    const uint8_t * pEnd = p + pBlock->dwControlSize;
    int32_t nRows = 0;
    *pOpaque = 0;
    int32_t x = 0;
    while (p < pEnd) {
        uint8_t b = *p++;
        if (b == 0x80) {
            nRows++;
            x = 0;
        } else if (b & 0x80) {
            x += b & 0x7f;
        } else {
            for (int i = 0; i < b; i++) {
                if (!aUsed[p[i]]) {
                    return false;
                }
            }
            x += b;
            *pOpaque += b;
            p += b;
        }
        if (x > pBlock->nWidth) {
            return false;
        }
    }
    return p == pEnd && nRows == pBlock->nHeight;
}

// sLoadCelAndCache reads with bAsync 1, so with Fog's async reader running a precached sprite is
// pending for a while: wait on the check-only request (IsComplete), at most about five seconds.
bool WaitLoaded(const D2GfxDataStrc & tGfx) {
    for (int i = 0; i < 5000; i++) {
        D2GfxDataStrc t = tGfx;
        if (SpriteCache::GetOrLoadSprite(&t, 1, 0)) {
            return true;
        }
        Sleep(1);
    }
    return false;
}

// Every read on the priority list completes (CountPendingLoads polls IsComplete), within about five seconds.
bool WaitNonePending() {
    for (int i = 0; i < 5000; i++) {
        if (!SpriteCache::CountPendingLoads()) {
            return true;
        }
        Sleep(1);
    }
    return false;
}

}  // namespace d2cmp_spritecache

using namespace d2cmp_spritecache;


TEST_CASE("d2cmp: the sprite cache keeps the sizes it was set up with and starts empty") {
    CacheScope tScope(0x123400);
    CHECK(SpriteCache::GetCacheSize() == 0x123400u);
    CHECK(SpriteCache::GetMemUsage() == 0u);
    CHECK(SpriteCache::CelDataCacheGetMemLimit() == 0x7d000u);
    CHECK(SpriteCache::CelDataCacheGetMemUsage() == 0);
    CHECK(SpriteCache::CountPendingLoads() == 0u);
    CHECK(SpriteCache::IsLoadPending(UNIT_MONSTER, 0, 0) == 0);
}

// ImageReturnImageExtension and BuildPath (005fe1c0, 005fe1f0): .dcc only while compressed data is
// on (the default, gbUseCompressedData 1), .dc6 otherwise.
TEST_CASE("d2cmp: sprite paths take .dcc only when compressed data is asked for") {
    CHECK(strcmp(SpriteCache::ImageReturnImageExtension(0), ".dc6") == 0);
    CHECK(strcmp(SpriteCache::ImageReturnImageExtension(1), ".dcc") == 0);
}

// A missing sprite: sLoadDCC marks its cel header unloadable (byCacheFlags 1), sLoadDCCAndCache
// still files a hash entry with decode flag 1, and every later request is refused from it.
// PrecacheSpriteSync reports it found by setting render flag 4 (005ffc5f).
TEST_CASE("d2cmp: a sprite missing from the MPQs is cached as unloadable") {
    ENGINE_TEST_REQUIRE_DATA();
    CacheScope tScope;
    D2GfxDataStrc t = MonsterOy(0, 0);
    t.tUnitInfo.dwUnitToken = Token("QQ  ");
    CHECK(SpriteCache::GetOrLoadSprite(&t, 0, 0) == 0);
    CHECK(t.hCel == nullptr);
    // The monster path is compressed by default, so the render flag asks for the codec.
    CHECK((t.dwRenderFlags & 1) == 1u);
    CHECK(SpriteCache::GetMemUsage() == (uint32_t)sizeof(D2CelCacheBlockStrc));
    CHECK(SpriteCache::GetOrLoadSprite(&t, 0, 0) == 0);
    CHECK(SpriteCache::GetOrLoadSprite(&t, 1, 0) == 0);
    D2GfxDataStrc t2 = MonsterOy(0, 0);
    t2.tUnitInfo.dwUnitToken = Token("QQ  ");
    CHECK(SpriteCache::PrecacheSpriteSync(&t2) == 1);
    CHECK((t2.dwRenderFlags & 4) == 4u);
}

// OYTRLITTNHTH is the one monster sprite sLoadDC6 (005fe610) keeps uncompressed by name: its render
// flag 1 is cleared again and the .dc6 is read (the header records no palette, so it decodes as DC6). One direction, so every game direction is file
// direction 0 and each frame comes back as the file's own frame record.
TEST_CASE("d2cmp: GetOrLoadSprite hands back the frames of a monster DC6") {
    ENGINE_TEST_REQUIRE_DATA();
    Dc6File tFile;
    if (!LoadDc6(kOyFile, &tFile)) {
        MESSAGE("skipped: OYTRLITTNHTH.dc6 is not in the data set");
        return;
    }
    REQUIRE(tFile.nVersion == 6);
    REQUIRE(tFile.nDirections == 1);
    CacheScope tScope;
    for (int32_t f = 0; f < tFile.nFrames; f++) {
        CAPTURE(f);
        D2GfxDataStrc t = MonsterOy(f * 5 % 64, f);
        CHECK(SpriteCache::GetOrLoadSprite(&t, 0, 0) == 1);
        // sFindOrLoad sets render flag 1 on every request; only sLoadDC6, reached while the cel
        // header is not yet cached, clears it for this name.
        CHECK(t.dwRenderFlags == (f == 0 ? 0u : 1u));
        CHECK(t.dwCelsPerDirection == (uint32_t)tFile.nFrames);
        CheckBlock(t.hCel, tFile.aFrames[f]);
        // A loaded sprite answers the check-only request with 1.
        D2GfxDataStrc tCheck = MonsterOy(0, f);
        CHECK(SpriteCache::GetOrLoadSprite(&tCheck, 1, 0) == 1);
    }
    // A frame past the last: sFindFrameBlock refuses it.
    D2GfxDataStrc tPast = MonsterOy(0, tFile.nFrames);
    CHECK(SpriteCache::GetOrLoadSprite(&tPast, 0, 0) == 0);
    CHECK(tPast.hCel == nullptr);
    // Loaded synchronously: nothing is pending, and the cel header is in its own LRU.
    CHECK(SpriteCache::CountPendingLoads() == 0u);
    CHECK(SpriteCache::IsLoadPending(UNIT_MONSTER, 0, 0) == 0);
    CHECK(SpriteCache::CelDataCacheGetMemUsage() == (int)sizeof(D2CelFileCacheEntryStrc));
    SpriteCache::CancelPendingLoads();
    D2GfxDataStrc tAgain = MonsterOy(0, 3);
    CHECK(SpriteCache::GetOrLoadSprite(&tAgain, 0, 0) == 1);
    CheckBlock(tAgain.hCel, tFile.aFrames[3]);
}

// PrecacheSpriteSync (005ffbd0) loads through sLoadCelAndCache: the frame group's bytes are charged
// to the entry (SpriteCacheFreeMemory) and no frame block is fetched yet; the next GetOrLoadSprite
// builds the frame records and hands back the frame.
TEST_CASE("d2cmp: PrecacheSpriteSync loads a sprite that GetOrLoadSprite then serves") {
    ENGINE_TEST_REQUIRE_DATA();
    Dc6File tFile;
    if (!LoadDc6(kOyFile, &tFile)) {
        MESSAGE("skipped: OYTRLITTNHTH.dc6 is not in the data set");
        return;
    }
    CacheScope tScope;
    D2GfxDataStrc t = MonsterOy(0, 0);
    CHECK(SpriteCache::PrecacheSpriteSync(&t) == 1);
    CHECK(t.hCel == nullptr);
    CHECK(SpriteCache::GetMemUsage() > (uint32_t)sizeof(D2CelCacheBlockStrc));
    // Found in the hash the second time.
    CHECK(SpriteCache::PrecacheSpriteSync(&t) == 1);
    CHECK((t.dwRenderFlags & 4) == 0u);
    REQUIRE(WaitLoaded(MonsterOy(0, 0)));
    for (int32_t f = 0; f < tFile.nFrames; f += 4) {
        D2GfxDataStrc tGet = MonsterOy(0, f);
        CHECK(SpriteCache::GetOrLoadSprite(&tGet, 0, 1) == 1);
        CheckBlock(tGet.hCel, tFile.aFrames[f]);
    }
    CHECK(WaitNonePending());
    CHECK(SpriteCache::IsLoadPending(UNIT_PLAYER, 0, 0) == 0);
}

// Items are looked up by file name: sLoadDC6 builds DATA\GLOBAL\items\<name>.dc6 for mode 4
// (inventory) and mode 3, and no path for any other mode; the item's direction is its frame.
TEST_CASE("d2cmp: item sprites load by file name in the inventory and ground modes") {
    ENGINE_TEST_REQUIRE_DATA();
    Dc6File tFile;
    if (!LoadDc6("data\\global\\items\\invbet.dc6", &tFile)) {
        MESSAGE("skipped: invbet.dc6 is not in the data set");
        return;
    }
    REQUIRE(tFile.nDirections == 1);
    CacheScope tScope;
    D2GfxDataStrc t = Item("invbet", 4);
    CHECK(SpriteCache::GetOrLoadSprite(&t, 0, 0) == 1);
    CheckBlock(t.hCel, tFile.aFrames[0]);
    CHECK(t.dwRenderFlags == 0u);
    D2GfxDataStrc tFlag = Item("invbet", 4);
    tFlag.dwFlags = 2;
    CHECK(SpriteCache::GetOrLoadSprite(&tFlag, 0, 0) == 1);
    CheckBlock(tFlag.hCel, tFile.aFrames[0]);
    D2GfxDataStrc tGround = Item("invbet", 3);
    CHECK(SpriteCache::GetOrLoadSprite(&tGround, 0, 0) == 1);
    CheckBlock(tGround.hCel, tFile.aFrames[0]);
    // Mode 1 has no item path, but the cel header is found by name and the frame by its key first.
    D2GfxDataStrc tOther = Item("invbet", 1);
    CHECK(SpriteCache::GetOrLoadSprite(&tOther, 0, 0) == 1);
    D2GfxDataStrc tMissing = Item("invzzzz", 1);
    CHECK(SpriteCache::GetOrLoadSprite(&tMissing, 0, 0) == 0);
    CHECK(SpriteCache::PrecacheSpriteSync(&tMissing) == 0);
    CHECK(SpriteCache::GetOrLoadSprite(nullptr, 0, 0) == 0);
}

namespace d2cmp_spritecache {

// A decoded DCC frame block against the frame header DecompressAllFrames (0060bdc0) copies into
// it: variable0 lands in the flip slot, then width, height and the two offsets; its RLE must cover
// the frame box exactly and use only the direction's colours.
void CheckDccBlock(const DC6Block * pBlock, const DccFile & tFile, int32_t nFileDir, int32_t nFrame) {
    REQUIRE(pBlock != nullptr);
    const DccFrame & t = tFile.aDirs[nFileDir][nFrame];
    CHECK(pBlock->nFlip == t.nVariable0);
    CHECK(pBlock->nWidth == t.nWidth);
    CHECK(pBlock->nHeight == t.nHeight);
    CHECK(pBlock->nOffsetX == t.nOffsetX);
    CHECK(pBlock->nOffsetY == t.nOffsetY);
    int32_t nOpaque = 0;
    CHECK(WalkRle(pBlock, tFile.aColours[nFileDir], &nOpaque));
    CHECK(nOpaque <= t.nWidth * t.nHeight);
}

}  // namespace d2cmp_spritecache

// ZMTRLITNUHTH: 8 directions, which GfxHash keys in groups of 4 (CalcDirectionIndex 0060a9b0). The
// first request (game direction 0 = file direction 4, group 1) finds nothing cached, so
// GetOrLoadSprite moves it through GetPaletteShiftValue (4-to-8 low row: 0 -> 1, game direction 8 =
// file direction 0) and loads group 0; sLoadSpriteWithConversion then sets the direction back to
// (CanConvertFormat(4, 8) = 0) << 6 / 8 = 0 and loads group 1, whose frame is the one handed back. From then on every game direction comes back as its own file direction (006e49a0).
TEST_CASE("d2cmp: a monster DCC decodes into the frames its headers describe") {
    ENGINE_TEST_REQUIRE_DATA();
    const char * szFile = "data\\global\\monsters\\ZM\\TR\\ZMTRLITNUHTH.dcc";
    DccFile tFile;
    if (!LoadDcc(szFile, &tFile)) {
        MESSAGE("skipped: ZMTRLITNUHTH.dcc is not in the data set");
        return;
    }
    REQUIRE(tFile.nDirections == 8);
    CacheScope tScope;
    D2GfxDataStrc tFirst = MonsterOy(0, 0);
    tFirst.tUnitInfo.dwUnitToken = Token("ZM  ");
    tFirst.tUnitInfo.nModeToken = Token("NU  ");
    tFirst.tUnitInfo.nMode = 1;
    CHECK(SpriteCache::GetOrLoadSprite(&tFirst, 0, 0) == 1);
    CHECK((tFirst.dwRenderFlags & 1) == 1u);
    CHECK(tFirst.dwCelsPerDirection == (uint32_t)tFile.nFrames);
    // The group 1 load by the conversion step fetched the frame last, for game direction 0 again.
    CHECK(tFirst.nDirection == 0);
    CheckDccBlock(tFirst.hCel, tFile, 4, 0);
    for (int32_t d = 0; d < 64; d += 2) {
        for (int32_t f = 0; f < tFile.nFrames; f += 3) {
            CAPTURE(d);
            CAPTURE(f);
            D2GfxDataStrc t = tFirst;
            t.nDirection = d;
            t.dwCel = f;
            t.hCel = nullptr;
            CHECK(SpriteCache::GetOrLoadSprite(&t, 0, 0) == 1);
            CheckDccBlock(t.hCel, tFile, kDir8[d], f);
        }
    }
    CHECK(SpriteCache::CountPendingLoads() == 0u);
}

// The same sprite through PrecacheSpriteSync: sLoadCelAndCache loads group 0 (file directions 0-3,
// game direction 8) onto the priority list, a second precache in that group is a hash hit, and the
// first GetOrLoadSprite of each direction in the group builds the frame records over the decoded data.
TEST_CASE("d2cmp: a precached monster DCC serves the directions of its group") {
    ENGINE_TEST_REQUIRE_DATA();
    const char * szFile = "data\\global\\monsters\\ZM\\TR\\ZMTRLITNUHTH.dcc";
    DccFile tFile;
    if (!LoadDcc(szFile, &tFile)) {
        MESSAGE("skipped: ZMTRLITNUHTH.dcc is not in the data set");
        return;
    }
    REQUIRE(tFile.nDirections == 8);
    CacheScope tScope;
    D2GfxDataStrc tBase = MonsterOy(8, 0);
    tBase.tUnitInfo.dwUnitToken = Token("ZM  ");
    tBase.tUnitInfo.nModeToken = Token("NU  ");
    tBase.tUnitInfo.nMode = 1;
    D2GfxDataStrc tPre = tBase;
    CHECK(SpriteCache::PrecacheSpriteSync(&tPre) == 1);
    CHECK(tPre.hCel == nullptr);
    D2GfxDataStrc tPre2 = tBase;
    tPre2.nDirection = 40;
    CHECK(SpriteCache::PrecacheSpriteSync(&tPre2) == 1);
    REQUIRE(WaitLoaded(tBase));
    int32_t nServed = 0;
    for (int32_t d = 0; d < 64; d++) {
        if (kDir8[d] >= 4) {
            continue;
        }
        CAPTURE(d);
        D2GfxDataStrc t = tBase;
        t.nDirection = d;
        t.dwCel = d % tFile.nFrames;
        CHECK(SpriteCache::GetOrLoadSprite(&t, 0, 1) == 1);
        CheckDccBlock(t.hCel, tFile, kDir8[d], d % tFile.nFrames);
        nServed++;
    }
    CHECK(nServed == 32);
    // A group-0 hit never sets bAsyncDone (only the group > 0 branch polls), so the first one ran
    // sLoadSpriteWithConversion, which queued group 1 through sLoadCelAndCache: game direction 0
    // (file direction 4) becomes available without being asked for; every queued read completes.
    // sLoadCelAndCache leaves the block's unit type 0 (only the DCC path writes it), so
    // IsLoadPending matches it under type 0.
    D2GfxDataStrc tGroup1 = tBase;
    tGroup1.nDirection = 0;
    CHECK(WaitLoaded(tGroup1));
    CHECK(WaitNonePending());
    CHECK(SpriteCache::IsLoadPending(UNIT_PLAYER, 1, 0) == 0);
}

// Missiles and overlays are looked up by file name under DATA\GLOBAL\MISSILES and \OVERLAYS, one
// direction per load (sLoadCelFileAndCache). With a single direction every frame is file direction 0.
TEST_CASE("d2cmp: missile and overlay DCCs load by file name") {
    ENGINE_TEST_REQUIRE_DATA();
    struct Case {
        const char * szPath;
        const char * szName;
        UNIT_TYPE eType;
    };
    const Case aCases[] = {
        {"data\\global\\missiles\\Bigheadlightningexplosion.dcc", "Bigheadlightningexplosion", UNIT_MISSILE},
        {"data\\global\\missiles\\Blizzard.dcc", "Blizzard", UNIT_MISSILE},
        {"data\\global\\overlays\\AmazonHealSpell.dcc", "AmazonHealSpell", NUM_UNITTYPE},
    };
    int32_t nChecked = 0;
    for (const Case & c : aCases) {
        CAPTURE(c.szName);
        DccFile tFile;
        if (!LoadDcc(c.szPath, &tFile) || (tFile.nDirections != 1 && tFile.nDirections != 8)) {
            continue;
        }
        nChecked++;
        CacheScope tScope;
        for (int32_t d = 0; d < 64; d += (tFile.nDirections == 1 ? 64 : 4)) {
            for (int32_t f = 0; f < tFile.nFrames; f += 2) {
                CAPTURE(d);
                CAPTURE(f);
                D2GfxDataStrc t = {};
                t.tUnitInfo.eUnitType = c.eType;
                t.dwFlags = 2;
                t.tUnitInfo.pszFileName = (char *)c.szName;
                t.nDirection = d;
                t.dwCel = f;
                CHECK(SpriteCache::GetOrLoadSprite(&t, 0, 0) == 1);
                CHECK((t.dwRenderFlags & 1) == 1u);
                CheckDccBlock(t.hCel, tFile, tFile.nDirections == 1 ? 0 : kDir8[d], f);
            }
        }
    }
    if (!nChecked) {
        MESSAGE("skipped: none of these DCC files is in the data set");
    }
}
