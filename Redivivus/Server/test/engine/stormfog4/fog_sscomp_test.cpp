// Redivivus' own code, not recovered from any Blizzard binary.
//
// Fog's Huffman helpers (Source/SSComp.cpp): the heap sort, Moffat and Katajainen's in-place
// minimum-redundancy code lengths over sorted weights, and the canonical decode table builder. The
// expected lengths are those of a Huffman code for the weights; the decode table case works the
// codes out by hand from the builder's rule (longest codes first, counting up, shifting right when
// the length drops). The decode tables are the packet compressor's, shared by the process, so the
// case puts them back as it found them.
#include "Source/Fog/Source/SSComp.h"
#include "Source/Fog/Fog.globals.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <string.h>

#include <algorithm>
#include <vector>

namespace stormfog4 {

namespace SC = Fog::Source::SSComp;

std::vector<int> Lengths(std::vector<int> v) {
    SC::CompressBuildHuffmanTree(v.data(), (int32_t)v.size());
    return v;
}

// Saves the packet compressor's tables and rebuilds them from the saved lengths afterwards (the
// builder is deterministic, so the same pointers into its buffer come back), or copies them back
// when they had never been built.
struct SavedDecodeTables {
    uint8_t aLengths[256];
    uint8_t aNext[256];
    uint8_t * aFast[256];
    SavedDecodeTables() {
        memcpy(aLengths, SC::gabHuffmanCodeLengths, sizeof(aLengths));
        memcpy(aNext, SC::gabHuffmanNextTable, sizeof(aNext));
        memcpy(aFast, SC::gaHuffmanFastDecodeTable, sizeof(aFast));
    }
    ~SavedDecodeTables() {
        memcpy(SC::gabHuffmanCodeLengths, aLengths, sizeof(aLengths));
        if (aFast[0]) {
            SC::CompressBuildHuffmanDecodeTable(aLengths);
        }
        memcpy(SC::gabHuffmanNextTable, aNext, sizeof(aNext));
        memcpy(SC::gaHuffmanFastDecodeTable, aFast, sizeof(aFast));
    }
};

}  // namespace stormfog4

using namespace stormfog4;

TEST_CASE("fog: CompressHeapSort sorts ascending") {
    uint32_t nState = 0x9e3779b9;
    for (int nCount : {1, 2, 3, 7, 64, 257}) {
        CAPTURE(nCount);
        std::vector<int32_t> v(nCount);
        for (int32_t & n : v) {
            nState = nState * 1664525u + 1013904223u;
            n = (int32_t)(nState >> 8) % 1000 - 500;
        }
        std::vector<int32_t> vSorted = v;
        std::sort(vSorted.begin(), vSorted.end());
        SC::CompressHeapSort(v.data(), nCount);
        CHECK(v == vSorted);
    }
    // Sift-down alone restores a heap whose root was replaced.
    int32_t aHeap[] = {1, 9, 8, 4, 5, 7, 6};
    SC::CompressHeapSiftDown(aHeap, 7, 0);
    const int32_t aExpect[] = {9, 5, 8, 4, 1, 7, 6};
    CHECK(memcmp(aHeap, aExpect, sizeof(aHeap)) == 0);
}

TEST_CASE("fog: CompressBuildHuffmanTree turns sorted weights into Huffman code lengths") {
    CHECK(Lengths({1, 1, 2, 4}) == std::vector<int>({3, 3, 2, 1}));
    CHECK(Lengths({1, 2, 3, 4, 5}) == std::vector<int>({3, 3, 2, 2, 2}));
    CHECK(Lengths({1, 1, 2, 3, 5, 8}) == std::vector<int>({5, 5, 4, 3, 2, 1}));
    CHECK(Lengths({5, 5, 5, 5, 5, 5, 5, 5}) == std::vector<int>({3, 3, 3, 3, 3, 3, 3, 3}));
    CHECK(Lengths({3, 7}) == std::vector<int>({1, 1}));
    CHECK(Lengths({42}) == std::vector<int>({0}));
    // Zero symbols: nothing to do.
    SC::CompressBuildHuffmanTree(nullptr, 0);
    // A longer run: the lengths satisfy Kraft's equality and never grow with the weight.
    std::vector<int> v;
    for (int i = 1; i <= 40; i++) {
        v.push_back(i * i);
    }
    const std::vector<int> vLen = Lengths(v);
    double dKraft = 0;
    for (size_t i = 0; i < vLen.size(); i++) {
        dKraft += 1.0 / (double)(1u << vLen[i]);
        if (i) {
            CHECK(vLen[i] <= vLen[i - 1]);
        }
    }
    CHECK(dKraft == doctest::Approx(1.0));
}

TEST_CASE("fog: CompressBuildHuffmanDecodeTable builds canonical codes and the fast table") {
    SavedDecodeTables tSaved;
    uint8_t aLengths[256];
    // Every symbol 8 bits: symbol i is code i and fast entry i decodes it directly.
    memset(aLengths, 8, sizeof(aLengths));
    REQUIRE(SC::CompressBuildHuffmanDecodeTable(aLengths) == TRUE);
    for (int i = 0; i < 256; i++) {
        CAPTURE(i);
        CHECK(SC::gabHuffmanNextTable[i] == i);
        CHECK(SC::gabHuffmanCodeLengths[i] == 8);
        REQUIRE(SC::gaHuffmanFastDecodeTable[i] != nullptr);
        CHECK(SC::gaHuffmanFastDecodeTable[i][0] == 0);
        CHECK(SC::gaHuffmanFastDecodeTable[i][1] == i);
    }

    // Symbol 0 7 bits, 1 and 2 9 bits, the rest 8 (Kraft: 2 + 1 + 253 = 256 of 256). Longest
    // first: 1 -> 0, 2 -> 1; then (1 + 1) >> 1 = 1 for symbol 3, counting up to 253 for 255; then
    // (253 + 1) >> 1 = 127 for symbol 0.
    memset(aLengths, 8, sizeof(aLengths));
    aLengths[0] = 7;
    aLengths[1] = 9;
    aLengths[2] = 9;
    REQUIRE(SC::CompressBuildHuffmanDecodeTable(aLengths) == TRUE);
    CHECK(SC::gabHuffmanNextTable[1] == 0);
    CHECK(SC::gabHuffmanNextTable[2] == 1);
    CHECK(SC::gabHuffmanNextTable[3] == 1);
    CHECK(SC::gabHuffmanNextTable[255] == 253);
    CHECK(SC::gabHuffmanNextTable[0] == 127);
    CHECK(SC::gabHuffmanCodeLengths[0] == 7);
    // The 7-bit code 1111111 fills fast entries 254 and 255.
    CHECK(SC::gaHuffmanFastDecodeTable[254] == SC::gaHuffmanFastDecodeTable[255]);
    CHECK(SC::gaHuffmanFastDecodeTable[254][0] == 0);
    CHECK(SC::gaHuffmanFastDecodeTable[254][1] == 0);
    // An 8-bit code c is symbol c + 2.
    for (int c = 1; c <= 253; c++) {
        CAPTURE(c);
        CHECK(SC::gaHuffmanFastDecodeTable[c][0] == 0);
        CHECK(SC::gaHuffmanFastDecodeTable[c][1] == c + 2);
    }
    // Prefix 00000000 leads to a one-bit sub-table: 0 is symbol 1, 1 is symbol 2.
    CHECK(SC::gaHuffmanFastDecodeTable[0][0] == 1);
    CHECK(SC::gaHuffmanFastDecodeTable[0][1] == 1);
    CHECK(SC::gaHuffmanFastDecodeTable[0][2] == 2);

    // A length of 0 or of 16 and up is refused before anything is written.
    aLengths[5] = 0;
    CHECK(SC::CompressBuildHuffmanDecodeTable(aLengths) == FALSE);
    aLengths[5] = 16;
    CHECK(SC::CompressBuildHuffmanDecodeTable(aLengths) == FALSE);
    CHECK(SC::gabHuffmanCodeLengths[5] == 8);
}
