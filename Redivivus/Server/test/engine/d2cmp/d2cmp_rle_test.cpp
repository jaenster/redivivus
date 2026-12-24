// Redivivus' own code, not recovered from any Blizzard binary.
//
// D2CMP's DC6 RLE blitters (FastCmp, cases of redivivus_engine_test, engine_test.h). Each variant is
// checked against a small reference decoder of the DC6 stream (0x80 ends a row, 0x81..0xff skip
// n-0x80 pixels, 1..0x7f copy that many) applying the per-pixel formula the asm uses, with and
// without the horizontal clip window [nClipLeft, nClipRight).
#include "Source/D2CMP/D2CMP.h"
#include "Source/D2CMP/Src/FastCmp.h"
#include "Source/D2Win/DC6.h"
#include "Source/D2Win/DC6Block.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <string.h>

#include <functional>
#include <vector>

namespace d2cmp_rle {

namespace FastCmp = D2CMP::SRC::FastCmp;

constexpr int32_t kW = 150;   // wider than one 0x7f run
constexpr int32_t kH = 9;
constexpr int32_t kPitch = 200;
constexpr int32_t kRows = 24;

// A test image: transparent (0) gaps and opaque runs of every length 1..20, plus one long run.
std::vector<uint8_t> MakeImage() {
    std::vector<uint8_t> aImage(kW * kH, 0);
    for (int32_t y = 0; y < kH; y++) {
        int32_t x = y;
        int32_t nRun = 1 + y;
        while (x < kW) {
            for (int32_t i = 0; i < nRun && x < kW; i++, x++) {
                aImage[y * kW + x] = (uint8_t)(1 + ((x * 7 + y * 13) % 254));
            }
            x += 1 + (nRun % 5);
            nRun = nRun % 20 + 1;
        }
    }
    // Row 4: one opaque run longer than 0x7f.
    for (int32_t x = 2; x < 140; x++) {
        aImage[4 * kW + x] = (uint8_t)(1 + x % 200);
    }
    return aImage;
}

// The DC6 stream of the image's rows in the order given.
std::vector<uint8_t> Encode(const std::vector<uint8_t> & aImage, int32_t nW, int32_t nH) {
    std::vector<uint8_t> aOut;
    for (int32_t y = 0; y < nH; y++) {
        const uint8_t * pRow = &aImage[y * nW];
        int32_t nEnd = nW;
        while (nEnd > 0 && !pRow[nEnd - 1]) {
            nEnd--;
        }
        int32_t x = 0;
        while (x < nEnd) {
            if (!pRow[x]) {
                int32_t n = 0;
                while (x < nEnd && !pRow[x] && n < 0x7f) {
                    x++;
                    n++;
                }
                aOut.push_back((uint8_t)(0x80 | n));
            } else {
                int32_t n = 0;
                while (x + n < nEnd && pRow[x + n] && n < 0x7f) {
                    n++;
                }
                aOut.push_back((uint8_t)n);
                aOut.insert(aOut.end(), pRow + x, pRow + x + n);
                x += n;
            }
        }
        aOut.push_back(0x80);
    }
    return aOut;
}

typedef std::function<uint8_t(uint8_t nSrc, uint8_t nDst)> PixelFn;

// The reference: row r of the stream lands at pOrigin + r * nPitch; pixel x of the row is at draw
// column nDrawX + x and is written only inside the clip window when bClip.
void Reference(const uint8_t * pStream, uint8_t * pOrigin, int32_t nRows, int32_t nPitch, int32_t nDrawX, bool bClip,
               int32_t nClipLeft, int32_t nClipRight, const PixelFn & fn) {
    for (int32_t r = 0; r < nRows; r++) {
        uint8_t * pRow = pOrigin + r * nPitch;
        int32_t x = 0;
        while (true) {
            uint8_t b = *pStream++;
            if (b == 0x80) {
                break;
            }
            if (b & 0x80) {
                x += b & 0x7f;
                continue;
            }
            for (int32_t i = 0; i < b; i++) {
                int32_t nCol = nDrawX + x + i;
                if (!bClip || (nCol >= nClipLeft && nCol < nClipRight)) {
                    pRow[x + i] = fn(pStream[i], pRow[x + i]);
                }
            }
            pStream += b;
            x += b;
        }
    }
}

struct Tables {
    std::vector<uint8_t> aLut1, aLut2, aBlend;
    Tables() : aLut1(256), aLut2(256), aBlend(65536) {
        for (int32_t i = 0; i < 256; i++) {
            aLut1[i] = (uint8_t)(i * 3 + 1);
            aLut2[i] = (uint8_t)(i ^ 0x5a);
        }
        for (int32_t i = 0; i < 65536; i++) {
            aBlend[i] = (uint8_t)((i >> 8) * 7 + (i & 0xff) * 13 + 5);
        }
    }
};

// A canvas pre-filled with a pattern, so blend formulas see varied destination bytes.
std::vector<uint8_t> Canvas() {
    std::vector<uint8_t> a(kPitch * kRows);
    for (size_t i = 0; i < a.size(); i++) {
        a[i] = (uint8_t)(i * 31 + 7);
    }
    return a;
}

// Runs one decoder on a fresh canvas and the reference on another and compares them. Rows go up
// from row 18 (negative pitch) as the dispatcher draws a DC6, or down from row 2.
template <typename Call>
void Compare(bool bUp, int32_t nDrawX, bool bClip, int32_t nClipLeft, int32_t nClipRight, const PixelFn & fn, Call call) {
    std::vector<uint8_t> aImage = MakeImage();
    std::vector<uint8_t> aStream = Encode(aImage, kW, kH);
    int32_t nPitch = bUp ? -kPitch : kPitch;
    int32_t nRow = bUp ? 18 : 2;
    std::vector<uint8_t> aGot = Canvas();
    std::vector<uint8_t> aWant = Canvas();
    call(aStream.data(), aGot.data() + nRow * kPitch + 10, kH, nPitch);
    Reference(aStream.data(), aWant.data() + nRow * kPitch + 10, kH, nPitch, nDrawX, bClip, nClipLeft, nClipRight, fn);
    CHECK(aGot == aWant);
}

// A DC6 frame block holding the test image's stream.
std::vector<uint8_t> MakeBlock(int32_t nFlip) {
    std::vector<uint8_t> aImage = MakeImage();
    std::vector<uint8_t> aStream = Encode(aImage, kW, kH);
    std::vector<uint8_t> aBlock(sizeof(DC6Block) + aStream.size() + 3, 0);
    DC6Block * pBlock = (DC6Block *)aBlock.data();
    pBlock->nFlip = nFlip;
    pBlock->nWidth = kW;
    pBlock->nHeight = kH;
    pBlock->dwControlSize = (int)aStream.size();
    memcpy(aBlock.data() + sizeof(DC6Block), aStream.data(), aStream.size());
    return aBlock;
}

}  // namespace d2cmp_rle

using namespace d2cmp_rle;

TEST_CASE("d2cmp: DecompressRLE copies opaque runs and skips transparent ones") {
    Compare(false, 0, false, 0, 0, [](uint8_t s, uint8_t) { return s; },
            [](uint8_t * p, uint8_t * d, int32_t n, int32_t pitch) { FastCmp::DecompressRLE(p, d, n, pitch); });
    Compare(true, 0, false, 0, 0, [](uint8_t s, uint8_t) { return s; },
            [](uint8_t * p, uint8_t * d, int32_t n, int32_t pitch) { FastCmp::DecompressRLE(p, d, n, pitch); });
}

TEST_CASE("d2cmp: DecompressRLEWithClip writes only columns inside the clip window") {
    // Draw column 10; the window cuts runs on both sides.
    Compare(false, 10, true, 23, 131, [](uint8_t s, uint8_t) { return s; },
            [](uint8_t * p, uint8_t * d, int32_t n, int32_t pitch) { FastCmp::DecompressRLEWithClip(p, d, n, pitch, 10, 23, 131); });
    // A window left of the sprite draws nothing.
    Compare(true, 300, true, 0, 50, [](uint8_t s, uint8_t) { return s; },
            [](uint8_t * p, uint8_t * d, int32_t n, int32_t pitch) { FastCmp::DecompressRLEWithClip(p, d, n, pitch, 300, 0, 50); });
}

TEST_CASE("d2cmp: the lookup blitters map each source pixel through their tables") {
    static Tables t;
    Compare(false, 0, false, 0, 0, [](uint8_t s, uint8_t) { return t.aLut1[s]; },
            [](uint8_t * p, uint8_t * d, int32_t n, int32_t pitch) { FastCmp::DecompressRLEWithLookup1(p, d, n, pitch, t.aLut1.data()); });
    Compare(true, 0, false, 0, 0, [](uint8_t s, uint8_t) { return t.aLut2[s]; },
            [](uint8_t * p, uint8_t * d, int32_t n, int32_t pitch) { FastCmp::DecompressRLEWithLookup1V2(p, d, n, pitch, t.aLut2.data()); });
    // 006072f0: pLookupTable1[pLookupTable2[src]].
    Compare(false, 0, false, 0, 0, [](uint8_t s, uint8_t) { return t.aLut1[t.aLut2[s]]; },
            [](uint8_t * p, uint8_t * d, int32_t n, int32_t pitch) {
                FastCmp::DecompressRLEWithLookup2(p, d, n, pitch, t.aLut1.data(), t.aLut2.data());
            });
}

TEST_CASE("d2cmp: the clipped lookup blitters clip like DecompressRLEWithClip") {
    static Tables t;
    Compare(false, 5, true, 17, 99, [](uint8_t s, uint8_t) { return t.aLut1[s]; },
            [](uint8_t * p, uint8_t * d, int32_t n, int32_t pitch) {
                FastCmp::DecompressRLEWithLookup1AndClip(p, d, n, pitch, 5, 17, 99, t.aLut1.data());
            });
    Compare(true, -20, true, 0, 61, [](uint8_t s, uint8_t) { return t.aLut2[s]; },
            [](uint8_t * p, uint8_t * d, int32_t n, int32_t pitch) {
                FastCmp::DecompressRLEWithLookup1AndClipV2(p, d, n, pitch, -20, 0, 61, t.aLut2.data());
            });
    Compare(false, 0, true, 3, 120, [](uint8_t s, uint8_t) { return t.aLut1[t.aLut2[s]]; },
            [](uint8_t * p, uint8_t * d, int32_t n, int32_t pitch) {
                FastCmp::DecompressRLEWithLookup2AndClip(p, d, n, pitch, 0, 3, 120, t.aLut1.data(), t.aLut2.data());
            });
}

TEST_CASE("d2cmp: the blend blitters index the blend table by destination row and source column") {
    static Tables t;
    // 00606e40: off[(dst << 8) + base[src]]; 00607970 the same with (lut, blend); 00608110: blend[(dst << 8) + src].
    Compare(false, 0, false, 0, 0, [](uint8_t s, uint8_t d) { return t.aBlend[(d << 8) + t.aLut1[s]]; },
            [](uint8_t * p, uint8_t * d, int32_t n, int32_t pitch) {
                FastCmp::DecompressRLEWithBlend(p, d, n, pitch, t.aLut1.data(), t.aBlend.data());
            });
    Compare(true, 0, false, 0, 0, [](uint8_t s, uint8_t d) { return t.aBlend[(d << 8) + t.aLut2[s]]; },
            [](uint8_t * p, uint8_t * d, int32_t n, int32_t pitch) {
                FastCmp::DecompressRLEWithBlend2(p, d, n, pitch, t.aLut2.data(), t.aBlend.data());
            });
    Compare(false, 0, false, 0, 0, [](uint8_t s, uint8_t d) { return t.aBlend[(d << 8) + s]; },
            [](uint8_t * p, uint8_t * d, int32_t n, int32_t pitch) { FastCmp::DecompressRLEWithBlend3(p, d, n, pitch, t.aBlend.data()); });
}

TEST_CASE("d2cmp: the clipped blend blitters blend only inside the clip window") {
    static Tables t;
    Compare(false, 7, true, 30, 101, [](uint8_t s, uint8_t d) { return t.aBlend[(d << 8) + t.aLut1[s]]; },
            [](uint8_t * p, uint8_t * d, int32_t n, int32_t pitch) {
                FastCmp::DecompressRLEWithBlendAndClip(p, d, n, pitch, 7, 30, 101, t.aLut1.data(), t.aBlend.data());
            });
    Compare(true, 0, true, 11, 77, [](uint8_t s, uint8_t d) { return t.aBlend[(d << 8) + t.aLut2[s]]; },
            [](uint8_t * p, uint8_t * d, int32_t n, int32_t pitch) {
                FastCmp::DecompressRLEWithBlend2AndClip(p, d, n, pitch, 0, 11, 77, t.aLut2.data(), t.aBlend.data());
            });
    Compare(false, 40, true, 41, 160, [](uint8_t s, uint8_t d) { return t.aBlend[(d << 8) + s]; },
            [](uint8_t * p, uint8_t * d, int32_t n, int32_t pitch) {
                FastCmp::DecompressRLEWithBlend3AndClip(p, d, n, pitch, 40, 41, 160, t.aBlend.data());
            });
}

TEST_CASE("d2cmp: DecompressRLEDispatcher picks the formula for each table combination") {
    static Tables t;
    std::vector<uint8_t> aBlockUp = MakeBlock(0);
    std::vector<uint8_t> aBlockDown = MakeBlock(1);
    struct Combo {
        bool bLut1, bBlend, bLut2;
    };
    const Combo aCombos[] = {{false, false, false}, {true, false, false}, {true, true, false}, {true, false, true},
                             {false, true, true},   {false, false, true}, {false, true, false}};
    // Both the unrolled blitters and the fallback loop (ToggleLowQuality) follow the same formulas.
    for (int32_t nPass = 0; nPass < 2; nPass++) {
        for (const Combo & c : aCombos) {
            uint8_t * pLut1 = c.bLut1 ? t.aLut1.data() : nullptr;
            uint8_t * pBlend = c.bBlend ? t.aBlend.data() : nullptr;
            uint8_t * pLut2 = c.bLut2 ? t.aLut2.data() : nullptr;
            PixelFn fn = [=](uint8_t s, uint8_t d) -> uint8_t {
                if (pLut1) {
                    if (pBlend) {
                        return pBlend[(d << 8) + pLut1[s]];
                    }
                    return pLut2 ? pLut1[pLut2[s]] : pLut1[s];
                }
                if (pLut2) {
                    return pBlend ? pBlend[(d << 8) + pLut2[s]] : pLut2[s];
                }
                return pBlend ? pBlend[(d << 8) + s] : s;
            };
            // Unclipped, drawing up (flip bit clear) from row 18.
            Compare(true, 10, false, 0, 0, fn, [&](uint8_t *, uint8_t * d, int32_t n, int32_t) {
                FastCmp::DecompressRLEDispatcher(aBlockUp.data(), d, 10, 0, 0, kPitch, 0, n, pLut1, pBlend, pLut2);
            });
            // Clipped, drawing down (flip bit set).
            Compare(false, 10, true, 25, 90, fn, [&](uint8_t *, uint8_t * d, int32_t n, int32_t) {
                FastCmp::DecompressRLEDispatcher(aBlockDown.data(), d, 10, 25, 90, kPitch, 0, n, pLut1, pBlend, pLut2);
            });
            // A clip window holding the whole sprite takes the unclipped path with the same result.
            Compare(true, 10, false, 0, 0, fn, [&](uint8_t *, uint8_t * d, int32_t n, int32_t) {
                FastCmp::DecompressRLEDispatcher(aBlockUp.data(), d, 10, 5, 190, kPitch, 0, n, pLut1, pBlend, pLut2);
            });
        }
        BOOL bFallback = FastCmp::ToggleLowQuality();
        CHECK(bFallback == (nPass == 0 ? TRUE : FALSE));
    }
}

TEST_CASE("d2cmp: DecompressRLEDispatcher skips the first rows of the stream") {
    std::vector<uint8_t> aImage = MakeImage();
    std::vector<uint8_t> aStream = Encode(aImage, kW, kH);
    std::vector<uint8_t> aBlock = MakeBlock(1);
    std::vector<uint8_t> aGot = Canvas();
    std::vector<uint8_t> aWant = Canvas();
    FastCmp::DecompressRLEDispatcher(aBlock.data(), aGot.data() + 2 * kPitch, 0, 0, 0, kPitch, 3, kH - 3, nullptr, nullptr, nullptr);
    // Rows 3.. of the image, from row 2 of the canvas.
    std::vector<uint8_t> aTail(aImage.begin() + 3 * kW, aImage.end());
    std::vector<uint8_t> aTailStream = Encode(aTail, kW, kH - 3);
    Reference(aTailStream.data(), aWant.data() + 2 * kPitch, kH - 3, kPitch, 0, false, 0, 0, [](uint8_t s, uint8_t) { return s; });
    CHECK(aGot == aWant);
}

TEST_CASE("d2cmp: RemapFramePaletteIndices remaps every opaque pixel in place") {
    static Tables t;
    std::vector<uint8_t> aBlock = MakeBlock(0);
    std::vector<uint8_t> aImage = MakeImage();
    FastCmp::RemapFramePaletteIndices((DC6Block *)aBlock.data(), t.aLut1.data());
    // The control bytes stay, each copied byte goes through the table.
    std::vector<uint8_t> aWant = Encode(aImage, kW, kH);
    for (size_t i = 0; i < aWant.size();) {
        uint8_t b = aWant[i++];
        if (!(b & 0x80)) {
            for (int32_t j = 0; j < b; j++, i++) {
                aWant[i] = t.aLut1[aWant[i]];
            }
        }
    }
    CHECK(memcmp(aBlock.data() + sizeof(DC6Block), aWant.data(), aWant.size()) == 0);
}

TEST_CASE("d2cmp: DecompressRLEWithAlpha draws a sheared half-height shadow") {
    static Tables t;
    std::vector<uint8_t> aImage = MakeImage();
    std::vector<uint8_t> aBlock = MakeBlock(0);
    const int32_t nRows = 4;
    const uint8_t nColor = 0x33;
    for (int32_t nPass = 0; nPass < 3; nPass++) {
        uint8_t * pBlend = nPass == 1 ? t.aBlend.data() : nullptr;
        int32_t nClipLeft = nPass == 2 ? 30 : 0;
        int32_t nClipRight = nPass == 2 ? 90 : 0;
        std::vector<uint8_t> aGot = Canvas();
        std::vector<uint8_t> aWant = Canvas();
        uint8_t * pStart = aGot.data() + 20 * kPitch + 20;
        FastCmp::DecompressRLEWithAlpha((DC6Block *)aBlock.data(), pStart, 20, nClipLeft, nClipRight, kPitch, 0, nRows, pBlend, nColor);
        // 00608d60: output row k is source row 2k, drawn one row up and one column left per row;
        // each opaque pixel becomes the colour (or blend[(dst << 8) + colour]).
        for (int32_t k = 0; k < nRows; k++) {
            int32_t nSrcRow = 2 * k;
            int32_t nX0 = 20 - k;
            uint8_t * pRow = aWant.data() + (20 - k) * kPitch + nX0;
            for (int32_t x = 0; x < kW; x++) {
                if (!aImage[nSrcRow * kW + x]) {
                    continue;
                }
                int32_t nCol = nX0 + x;
                if ((nClipLeft || nClipRight) && (nCol < nClipLeft || nCol >= nClipRight)) {
                    continue;
                }
                pRow[x] = pBlend ? pBlend[(pRow[x] << 8) + nColor] : nColor;
            }
        }
        CHECK(aGot == aWant);
    }
}
