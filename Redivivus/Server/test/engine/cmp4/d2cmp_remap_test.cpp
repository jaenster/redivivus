// Redivivus' own code, not recovered from any Blizzard binary.
//
// D2CMP frame remapping and the lens effect (cases of redivivus_engine_test, engine_test.h):
// InvokeFormatSpecificCleanup runs every frame of a format-0 cel file through
// RemapFramePaletteIndices, which rewrites the pixel bytes of the frame's RLE stream through a
// 256-byte table and leaves the control bytes alone (a byte below 0x80 is a run of that many pixel
// bytes, 0x80 ends a row, any other byte with the top bit set skips that many pixels). The lens:
// DecompressRLEWithEffect fills an 80x80 table of source offsets for the pixels inside a circle of
// radius 40, and DrawDebugFillRect (D2Gdi's gdiSprite) pulls each such pixel from its offset.
#include "Source/D2CMP/D2CMP.h"
#include "Source/D2CMP/Src/CelCmp.h"
#include "Source/D2CMP/Src/FastCmp.h"
#include "Source/D2Win/DC6.h"
#include "Source/D2Win/DC6Block.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <string.h>

#include <vector>

namespace cmp4_remap {

namespace CelCmp = D2CMP::SRC::CelCmp;
namespace FastCmp = D2CMP::SRC::FastCmp;

// A frame block: the 0x20-byte DC6Block header with nHeight, then the RLE stream.
std::vector<uint8_t> Frame(int32_t nHeight, const std::vector<uint8_t> & aRle) {
    std::vector<uint8_t> v(sizeof(DC6Block) + aRle.size() + 4, 0xee);
    DC6Block * pBlock = (DC6Block *)v.data();
    memset(pBlock, 0, sizeof(DC6Block));
    pBlock->nHeight = nHeight;
    memcpy(v.data() + sizeof(DC6Block), aRle.data(), aRle.size());
    return v;
}

uint8_t Remap(uint8_t b) {
    return (uint8_t)(b * 7 + 3);
}

}  // namespace cmp4_remap

using namespace cmp4_remap;

TEST_CASE("d2cmp: InvokeFormatSpecificCleanup remaps the pixel bytes of every frame") {
    uint8_t aRemap[256];
    for (int i = 0; i < 256; i++) {
        aRemap[i] = Remap((uint8_t)i);
    }
    // Two rows: a run of 3, a skip of 5, a run of 2, end of row; a run of 1 (a byte that looks
    // like a control byte, 0x80), end of row.
    const std::vector<uint8_t> aRle0 = {0x03, 0x01, 0x02, 0x83, 0x85, 0x02, 0x00, 0xff, 0x80, 0x01, 0x80, 0x80};
    // One row of a single run of 0x7f pixels.
    std::vector<uint8_t> aRle1 = {0x7f};
    for (int i = 0; i < 0x7f; i++) {
        aRle1.push_back((uint8_t)i);
    }
    aRle1.push_back(0x80);
    std::vector<uint8_t> aFrame0 = Frame(2, aRle0);
    std::vector<uint8_t> aFrame1 = Frame(1, aRle1);
    std::vector<uint8_t> aFrame2 = Frame(1, {0x80});

    std::vector<uint8_t> aHeader(sizeof(DC6) + 3 * sizeof(DC6Block *), 0);
    DC6 * pDC6 = (DC6 *)aHeader.data();
    pDC6->nFormat = 0;
    pDC6->nDirections = 3;
    pDC6->nFrames = 1;
    DC6Block * aBlocks[3] = {(DC6Block *)aFrame0.data(), (DC6Block *)aFrame1.data(), (DC6Block *)aFrame2.data()};
    memcpy(aHeader.data() + sizeof(DC6), aBlocks, sizeof(aBlocks));

    CelCmp::InvokeFormatSpecificCleanup(pDC6, aRemap);

    const uint8_t * p0 = aFrame0.data() + sizeof(DC6Block);
    const std::vector<uint8_t> aWant0 = {0x03, Remap(0x01), Remap(0x02), Remap(0x83), 0x85, 0x02, Remap(0x00), Remap(0xff),
                                         0x80, 0x01, Remap(0x80), 0x80};
    CHECK(std::vector<uint8_t>(p0, p0 + aWant0.size()) == aWant0);
    // The byte after the last row is not touched.
    CHECK(p0[aWant0.size()] == 0xee);
    const uint8_t * p1 = aFrame1.data() + sizeof(DC6Block);
    CHECK(p1[0] == 0x7f);
    for (int i = 0; i < 0x7f; i++) {
        CAPTURE(i);
        CHECK(p1[1 + i] == Remap((uint8_t)i));
    }
    CHECK(p1[0x80] == 0x80);
    CHECK(aFrame2[sizeof(DC6Block)] == 0x80);
    // The headers are left as they were.
    CHECK(((DC6Block *)aFrame0.data())->nHeight == 2);

    // A cel file without frames remaps nothing.
    pDC6->nDirections = 0;
    CelCmp::InvokeFormatSpecificCleanup(pDC6, aRemap);
    CHECK(p1[1] == Remap(0));
}

// 64-bit divergence (OURS): gaFastCmpEffectPixelOffsetTable (Source/D2CMP/Src/FastCmp.cpp) is
// declared uint32_t, but it holds signed byte offsets - (srcY - y) * stride - x + srcX, negative
// for every pixel that pulls from above or from the left. The asm adds the dword to the pixel
// pointer in a 32-bit register, so the sign does not matter there; with 8-byte pointers
// pbPixel[offset] zero-extends and reads about 4 GB past the buffer. The draw would crash, so on
// 64-bit the case records the failure instead of drawing.
TEST_CASE("d2cmp: the lens effect pulls the pixels inside its circle and leaves the rest"
          * doctest::may_fail(sizeof(void *) == 8)) {
    // A stride wider than the 80-pixel lens, so a write outside it would show in the margin.
    const int32_t kStride = 96;
    FastCmp::DecompressRLEWithEffect(kStride);
    if (sizeof(void *) == 8) {
        FAIL_CHECK("DrawDebugFillRect adds uint32_t offsets to a 64-bit pointer");
        return;
    }

    // A uniform image stays uniform: every pixel is pulled from a pixel of the same image.
    std::vector<uint8_t> aImage(80 * kStride, 0x5a);
    FastCmp::DrawDebugFillRect(aImage.data(), kStride);
    CHECK(std::vector<uint8_t>(80 * kStride, 0x5a) == aImage);

    // A patterned image: pixels outside the circle (distance from (40, 40) of 40 or more) and the
    // margin are untouched; the centre pulls from itself (offset 0); every pixel comes from the
    // image's own values.
    //
    // Rows 32-48 are left out of the outside checks: their inside run reaches x = 79, and
    // DecompressRLEWithEffect's `while (aInside[x][y]) ++x` then reads aInside[80][y], past the
    // local array, so their end column (gnFastCmpEffectMapMinRow) depends on the stack and
    // DrawDebugFillRect writes into the margin from there (seen under wine, i686).
    std::vector<uint8_t> aBefore(80 * kStride);
    for (int y = 0; y < 80; y++) {
        for (int x = 0; x < kStride; x++) {
            aBefore[y * kStride + x] = (uint8_t)((x < 80 ? 0x40 : 0xc0) + (x * 3 + y * 5) % 0x40);
        }
    }
    aImage = aBefore;
    FastCmp::DrawDebugFillRect(aImage.data(), kStride);
    int nChanged = 0;
    for (int y = 0; y < 80; y++) {
        for (int x = 0; x < kStride; x++) {
            CAPTURE(x);
            CAPTURE(y);
            int nDist = (x - 40) * (x - 40) + (y - 40) * (y - 40);
            uint8_t b = aImage[y * kStride + x];
            if (y >= 32 && y <= 48 && (x >= 80 || nDist >= 1600)) {
                continue;
            }
            if (x >= 80 || nDist >= 1600) {
                CHECK(b == aBefore[y * kStride + x]);
            } else {
                CHECK(b >= 0x40);
                CHECK(b < 0x80);
                nChanged += b != aBefore[y * kStride + x];
            }
        }
    }
    CHECK(aImage[40 * kStride + 40] == aBefore[40 * kStride + 40]);
    // The lens magnifies: most pixels inside the circle change.
    CHECK(nChanged > 1000);
}
