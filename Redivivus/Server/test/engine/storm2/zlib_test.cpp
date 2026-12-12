// Redivivus' own code, not recovered from any Blizzard binary.
//
// Storm's copy of zlib 1.2.8 driven through its own API: every level and strategy, the zlib,
// raw and gzip wrappers, preset dictionaries, deflateParams/Copy/Prime/Pending/Bound/Tune,
// inflateSync/Copy/Prime/Mark, the combine functions and the error strings. Expected values
// are zlib's documented behaviour (zlib.h 1.2.8, RFC 1950/1951/1952) or round trips. No tables.
#include "Source/Storm/Storm.h"
#include "Source/Storm/3rdparty/zlib/adler32.h"
#include "Source/Storm/3rdparty/zlib/crc32.h"
#include "Source/Storm/3rdparty/zlib/deflate.h"
#include "Source/Storm/3rdparty/zlib/inflate.h"
#include "Source/Storm/3rdparty/zlib/uncompr.h"
#include "Source/Storm/3rdparty/zlib/zutil.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <string.h>

#include <vector>

namespace storm2_zlib {

namespace D = Storm::_3rdparty::zlib::deflate;
namespace I = Storm::_3rdparty::zlib::inflate;
namespace A = Storm::_3rdparty::zlib::adler32;
namespace C = Storm::_3rdparty::zlib::crc32;
namespace U = Storm::_3rdparty::zlib::zutil;

// zlib.h return codes and flush values.
const int Z_OK = 0, Z_STREAM_END = 1, Z_NEED_DICT = 2, Z_STREAM_ERROR = -2, Z_DATA_ERROR = -3,
          Z_BUF_ERROR = -5, Z_VERSION_ERROR = -6;
const int Z_NO_FLUSH = 0, Z_SYNC_FLUSH = 2, Z_FULL_FLUSH = 3, Z_FINISH = 4, Z_BLOCK = 5;

char gszVersion[] = "1.2.8";

// Text runs, long zero runs and xorshift noise: every match length and literal class.
std::vector<uint8_t> Mixed(size_t nSize, uint32_t nState) {
    static const char szLine[] = "Name\tlevel\tmindam\tmaxdam\r\nShort Sword\t1\t2\t7\r\nGreat Axe\t22\t9\t30\r\n";
    std::vector<uint8_t> v(nSize);
    for (size_t i = 0; i < nSize; i++) {
        nState ^= nState << 13;
        nState ^= nState >> 17;
        nState ^= nState << 5;
        size_t nZone = (i / 3000) % 4;
        if (nZone == 0) {
            v[i] = (uint8_t)szLine[i % (sizeof(szLine) - 1)];
        } else if (nZone == 1) {
            v[i] = 0;
        } else if (nZone == 2) {
            v[i] = (uint8_t)nState;
        } else {
            v[i] = (uint8_t)('a' + (nState % 7));
        }
    }
    return v;
}

void StreamInit(z_stream & z) { memset(&z, 0, sizeof(z)); }

// Whole-buffer deflate with the given parameters, output in chunks of nChunk bytes.
std::vector<uint8_t> Deflate(const std::vector<uint8_t> & vSrc, int nLevel, int nWindowBits, int nStrategy,
                             size_t nChunk = 1 << 20) {
    z_stream z;
    StreamInit(z);
    REQUIRE(D::deflateInit2_(&z, (uint32_t)nLevel, 8, nWindowBits, 8, (uint32_t)nStrategy, gszVersion, (int)sizeof(z_stream)) == Z_OK);
    std::vector<uint8_t> vOut;
    std::vector<uint8_t> vChunk(nChunk);
    z.next_in = (uint8_t *)vSrc.data();
    z.avail_in = (uint32_t)vSrc.size();
    int nRet;
    do {
        z.next_out = vChunk.data();
        z.avail_out = (uint32_t)nChunk;
        nRet = (int)D::deflate(&z, Z_FINISH);
        REQUIRE((nRet == Z_OK || nRet == Z_STREAM_END || nRet == Z_BUF_ERROR));
        vOut.insert(vOut.end(), vChunk.begin(), vChunk.begin() + (nChunk - z.avail_out));
    } while (nRet != Z_STREAM_END);
    CHECK(z.total_in == vSrc.size());
    CHECK(z.total_out == vOut.size());
    CHECK(D::deflateEnd(&z) == Z_OK);
    return vOut;
}

// Inflates, feeding nInChunk input bytes and taking nOutChunk output bytes at a time.
int Inflate(const std::vector<uint8_t> & vSrc, int nWindowBits, std::vector<uint8_t> & vOut, size_t nInChunk = 1 << 20,
            size_t nOutChunk = 1 << 20) {
    z_stream z;
    StreamInit(z);
    REQUIRE(I::inflateInit2_(&z, (uint32_t)nWindowBits, gszVersion, (int)sizeof(z_stream)) == Z_OK);
    vOut.clear();
    std::vector<uint8_t> vChunk(nOutChunk);
    size_t nFed = 0;
    int nRet = Z_OK;
    for (int nGuard = 0; nGuard < 10000000; nGuard++) {
        if (z.avail_in == 0 && nFed < vSrc.size()) {
            size_t n = vSrc.size() - nFed < nInChunk ? vSrc.size() - nFed : nInChunk;
            z.next_in = (uint8_t *)vSrc.data() + nFed;
            z.avail_in = (uint32_t)n;
            nFed += n;
        }
        z.next_out = vChunk.data();
        z.avail_out = (uint32_t)nOutChunk;
        nRet = I::inflate(&z, Z_NO_FLUSH);
        vOut.insert(vOut.end(), vChunk.begin(), vChunk.begin() + (nOutChunk - z.avail_out));
        if (nRet == Z_STREAM_END || (nRet != Z_OK && nRet != Z_BUF_ERROR)) {
            break;
        }
        if (nRet == Z_BUF_ERROR && nFed >= vSrc.size() && z.avail_in == 0) {
            break;
        }
    }
    I::inflateEnd(&z);
    return nRet;
}

uint32_t ReadBE32(const uint8_t * p) { return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3]; }
uint32_t ReadLE32(const uint8_t * p) { return ((uint32_t)p[3] << 24) | ((uint32_t)p[2] << 16) | ((uint32_t)p[1] << 8) | p[0]; }

}  // namespace storm2_zlib

using namespace storm2_zlib;

TEST_CASE("storm: zlib round trips every level and strategy over mixed data") {
    std::vector<uint8_t> vSrc = Mixed(70000, 0x1234567u);
    for (int nStrategy = 0; nStrategy <= 4; nStrategy++) {
        for (int nLevel = 0; nLevel <= 9; nLevel++) {
            CAPTURE(nStrategy);
            CAPTURE(nLevel);
            std::vector<uint8_t> vPacked = Deflate(vSrc, nLevel, 15, nStrategy);
            // RFC 1950: CM 8 with a 32K window is 0x78 and the 16-bit header is a multiple of 31.
            CHECK(vPacked[0] == 0x78);
            CHECK(((vPacked[0] << 8) | vPacked[1]) % 31 == 0);
            // The trailer is the big-endian Adler-32 of the input.
            CHECK(ReadBE32(&vPacked[vPacked.size() - 4]) == A::adler32(1, vSrc.data(), (uint32_t)vSrc.size()));
            std::vector<uint8_t> vOut;
            CHECK(Inflate(vPacked, 15, vOut) == Z_STREAM_END);
            CHECK(vOut == vSrc);
        }
    }
}

TEST_CASE("storm: zlib header FLEVEL follows the level and the window size") {
    std::vector<uint8_t> vSrc = Mixed(5000, 7);
    // zlib 1.2.8 deflate.c: level 0-1 FLEVEL 0, 2-5 FLEVEL 1, 6 FLEVEL 2, 7-9 FLEVEL 3.
    CHECK(Deflate(vSrc, 1, 15, 0)[1] == 0x01);
    CHECK(Deflate(vSrc, 6, 15, 0)[1] == 0x9c);
    CHECK(Deflate(vSrc, 9, 15, 0)[1] == 0xda);
    // CINFO is windowBits - 8 (windowBits 9 for a request of 9; 8 is bumped to 9 in 1.2.8).
    CHECK(Deflate(vSrc, 6, 9, 0)[0] == 0x18);
    CHECK(Deflate(vSrc, 6, 12, 0)[0] == 0x48);
    std::vector<uint8_t> vOut;
    CHECK(Inflate(Deflate(vSrc, 6, 9, 0), 9, vOut) == Z_STREAM_END);
    CHECK(vOut == vSrc);
    // A window smaller than the stream's is a data error ("invalid window size").
    CHECK(Inflate(Deflate(vSrc, 6, 15, 0), 9, vOut) == Z_DATA_ERROR);
}

TEST_CASE("storm: zlib streams through one-byte input and output buffers") {
    std::vector<uint8_t> vSrc = Mixed(13000, 99);
    for (int nLevel : {0, 1, 6, 9}) {
        std::vector<uint8_t> vPacked = Deflate(vSrc, nLevel, 15, 0, 7);
        std::vector<uint8_t> vOut;
        CHECK(Inflate(vPacked, 15, vOut, 1, 1) == Z_STREAM_END);
        CHECK(vOut == vSrc);
        CHECK(Inflate(vPacked, 15, vOut, 3, 5) == Z_STREAM_END);
        CHECK(vOut == vSrc);
    }
}

TEST_CASE("storm: zlib raw deflate has no wrapper and still round trips") {
    std::vector<uint8_t> vSrc = Mixed(20000, 5);
    std::vector<uint8_t> vRaw = Deflate(vSrc, 6, -15, 0);
    std::vector<uint8_t> vWrapped = Deflate(vSrc, 6, 15, 0);
    // The raw stream is the zlib stream without its 2-byte header and 4-byte trailer.
    REQUIRE(vWrapped.size() == vRaw.size() + 6);
    CHECK(memcmp(vWrapped.data() + 2, vRaw.data(), vRaw.size()) == 0);
    std::vector<uint8_t> vOut;
    CHECK(Inflate(vRaw, -15, vOut) == Z_STREAM_END);
    CHECK(vOut == vSrc);
    // inflateInit2 with windowBits 47 (32 + 15) detects the zlib header automatically.
    CHECK(Inflate(vWrapped, 47, vOut) == Z_STREAM_END);
    CHECK(vOut == vSrc);
}

TEST_CASE("storm: zlib gzip wrapper writes and reads the RFC 1952 header and trailer") {
    std::vector<uint8_t> vSrc = Mixed(9000, 11);
    uint8_t aExtra[] = {'R', 'D', 4, 0, 1, 2, 3, 4};
    char szName[] = "d2data.txt";
    char szComment[] = "redivivus";
    gz_header head;
    memset(&head, 0, sizeof(head));
    head.text = 1;
    head.time = 0x5f5e100;
    head.os = 3;
    head.extra = aExtra;
    head.extra_len = sizeof(aExtra);
    head.name = (uint8_t *)szName;
    head.comment = (uint8_t *)szComment;
    head.hcrc = 1;

    z_stream z;
    StreamInit(z);
    REQUIRE(D::deflateInit2_(&z, 6, 8, 31, 8, 0, gszVersion, (int)sizeof(z_stream)) == Z_OK);
    REQUIRE(D::deflateSetHeader(&z, &head) == Z_OK);
    std::vector<uint8_t> vPacked(D::deflateBound(&z, (uint32_t)vSrc.size()) + 64);
    z.next_in = vSrc.data();
    z.avail_in = (uint32_t)vSrc.size();
    z.next_out = vPacked.data();
    z.avail_out = (uint32_t)vPacked.size();
    REQUIRE(D::deflate(&z, Z_FINISH) == (uint32_t)Z_STREAM_END);
    vPacked.resize(z.total_out);
    D::deflateEnd(&z);

    // ID1 ID2 CM, FLG = FTEXT|FHCRC|FEXTRA|FNAME|FCOMMENT, MTIME little-endian, OS.
    CHECK(vPacked[0] == 0x1f);
    CHECK(vPacked[1] == 0x8b);
    CHECK(vPacked[2] == 8);
    CHECK(vPacked[3] == 0x1f);
    CHECK(ReadLE32(&vPacked[4]) == 0x5f5e100u);
    CHECK(vPacked[9] == 3);
    // Trailer: CRC-32 then ISIZE, both little-endian.
    CHECK(ReadLE32(&vPacked[vPacked.size() - 8]) == C::crc32(0, vSrc.data(), (uint32_t)vSrc.size()));
    CHECK(ReadLE32(&vPacked[vPacked.size() - 4]) == vSrc.size());

    gz_header got;
    memset(&got, 0, sizeof(got));
    uint8_t aGotExtra[16] = {0};
    char aGotName[32] = {0};
    char aGotComment[32] = {0};
    got.extra = aGotExtra;
    got.extra_max = sizeof(aGotExtra);
    got.name = (uint8_t *)aGotName;
    got.name_max = sizeof(aGotName);
    got.comment = (uint8_t *)aGotComment;
    got.comm_max = sizeof(aGotComment);
    StreamInit(z);
    REQUIRE(I::inflateInit2_(&z, 31, gszVersion, (int)sizeof(z_stream)) == Z_OK);
    REQUIRE(I::inflateGetHeader(&z, &got) == Z_OK);
    std::vector<uint8_t> vOut(vSrc.size() + 16);
    z.next_in = vPacked.data();
    z.avail_in = (uint32_t)vPacked.size();
    z.next_out = vOut.data();
    z.avail_out = (uint32_t)vOut.size();
    CHECK(I::inflate(&z, Z_FINISH) == Z_STREAM_END);
    CHECK(z.total_out == vSrc.size());
    CHECK(memcmp(vOut.data(), vSrc.data(), vSrc.size()) == 0);
    CHECK(got.done == 1);
    CHECK(got.text == 1);
    CHECK(got.time == 0x5f5e100u);
    CHECK(got.os == 3);
    CHECK(got.hcrc == 1);
    CHECK(got.extra_len == sizeof(aExtra));
    CHECK(memcmp(aGotExtra, aExtra, sizeof(aExtra)) == 0);
    CHECK(strcmp(aGotName, szName) == 0);
    CHECK(strcmp(aGotComment, szComment) == 0);
    I::inflateEnd(&z);

    // A gzip stream is also accepted by automatic detection (windowBits 47).
    std::vector<uint8_t> vAuto;
    CHECK(Inflate(vPacked, 47, vAuto) == Z_STREAM_END);
    CHECK(vAuto == vSrc);
    // A flipped header byte breaks the header CRC.
    vPacked[12] ^= 0x40;
    CHECK(Inflate(vPacked, 31, vAuto) == Z_DATA_ERROR);
}

TEST_CASE("storm: zlib preset dictionary is asked for by its Adler-32 and restores the data") {
    std::vector<uint8_t> vDict = Mixed(3000, 1);
    std::vector<uint8_t> vSrc(vDict.begin() + 100, vDict.begin() + 2900);
    z_stream z;
    StreamInit(z);
    REQUIRE(D::deflateInit2_(&z, 9, 8, 15, 9, 0, gszVersion, (int)sizeof(z_stream)) == Z_OK);
    REQUIRE(D::deflateSetDictionary(&z, vDict.data(), (uint32_t)vDict.size()) == Z_OK);
    // deflateSetDictionary leaves the dictionary's Adler-32 in strm->adler.
    uint32_t nDictId = A::adler32(1, vDict.data(), (uint32_t)vDict.size());
    CHECK(z.adler == nDictId);
    std::vector<uint8_t> vPacked(8192);
    z.next_in = vSrc.data();
    z.avail_in = (uint32_t)vSrc.size();
    z.next_out = vPacked.data();
    z.avail_out = (uint32_t)vPacked.size();
    REQUIRE(D::deflate(&z, Z_FINISH) == (uint32_t)Z_STREAM_END);
    vPacked.resize(z.total_out);
    D::deflateEnd(&z);
    // The source is a slice of the dictionary, so it costs far less than its own size.
    CHECK(vPacked.size() < vSrc.size() / 10);
    // FDICT set, DICTID big-endian after the header.
    CHECK((vPacked[1] & 0x20) == 0x20);
    CHECK(ReadBE32(&vPacked[2]) == nDictId);

    StreamInit(z);
    REQUIRE(I::inflateInit2_(&z, 15, gszVersion, (int)sizeof(z_stream)) == Z_OK);
    std::vector<uint8_t> vOut(vSrc.size());
    z.next_in = vPacked.data();
    z.avail_in = (uint32_t)vPacked.size();
    z.next_out = vOut.data();
    z.avail_out = (uint32_t)vOut.size();
    CHECK(I::inflate(&z, Z_NO_FLUSH) == Z_NEED_DICT);
    CHECK(z.adler == nDictId);
    // The wrong dictionary is refused.
    CHECK(I::inflateSetDictionary(&z, vDict.data(), 10) == Z_DATA_ERROR);
    REQUIRE(I::inflateSetDictionary(&z, vDict.data(), (uint32_t)vDict.size()) == Z_OK);
    CHECK(I::inflate(&z, Z_FINISH) == Z_STREAM_END);
    CHECK(vOut == vSrc);
    // 1.2.8 inflate.c: the CHECK state resets `out`, so a finished zlib stream leaves only the
    // dictionary in the window.
    std::vector<uint8_t> vWindow(40000);
    uint32_t nWindow = 0;
    CHECK(I::inflateGetDictionary(&z, vWindow.data(), &nWindow) == Z_OK);
    CHECK(nWindow == vDict.size());
    CHECK(memcmp(vWindow.data(), vDict.data(), vDict.size()) == 0);
    I::inflateEnd(&z);

    // A raw stream takes the dictionary before any input.
    StreamInit(z);
    REQUIRE(D::deflateInit2_(&z, 6, 8, -15, 8, 0, gszVersion, (int)sizeof(z_stream)) == Z_OK);
    REQUIRE(D::deflateSetDictionary(&z, vDict.data(), (uint32_t)vDict.size()) == Z_OK);
    std::vector<uint8_t> vRaw(8192);
    z.next_in = vSrc.data();
    z.avail_in = (uint32_t)vSrc.size();
    z.next_out = vRaw.data();
    z.avail_out = (uint32_t)vRaw.size();
    REQUIRE(D::deflate(&z, Z_FINISH) == (uint32_t)Z_STREAM_END);
    vRaw.resize(z.total_out);
    D::deflateEnd(&z);
    StreamInit(z);
    REQUIRE(I::inflateInit2_(&z, (uint32_t)-15, gszVersion, (int)sizeof(z_stream)) == Z_OK);
    REQUIRE(I::inflateSetDictionary(&z, vDict.data(), (uint32_t)vDict.size()) == Z_OK);
    std::vector<uint8_t> vOut2(vSrc.size());
    z.next_in = vRaw.data();
    z.avail_in = (uint32_t)vRaw.size();
    z.next_out = vOut2.data();
    z.avail_out = (uint32_t)vOut2.size();
    CHECK(I::inflate(&z, Z_FINISH) == Z_STREAM_END);
    CHECK(vOut2 == vSrc);
    // A raw stream has no CHECK state: the window is dictionary then output.
    nWindow = 0;
    CHECK(I::inflateGetDictionary(&z, vWindow.data(), &nWindow) == Z_OK);
    CHECK(nWindow == vDict.size() + vSrc.size());
    CHECK(memcmp(vWindow.data(), vDict.data(), vDict.size()) == 0);
    CHECK(memcmp(vWindow.data() + vDict.size(), vSrc.data(), vSrc.size()) == 0);
    I::inflateEnd(&z);
}

TEST_CASE("storm: zlib deflateParams, deflateTune and deflateCopy keep a valid stream") {
    std::vector<uint8_t> vSrc = Mixed(60000, 3);
    z_stream z;
    StreamInit(z);
    REQUIRE(D::deflateInit2_(&z, 1, 8, 15, 8, 0, gszVersion, (int)sizeof(z_stream)) == Z_OK);
    CHECK(D::deflateTune(&z, 8, 16, 128, 256) == Z_OK);
    std::vector<uint8_t> vPacked(D::deflateBound(&z, (uint32_t)vSrc.size()));
    z.next_out = vPacked.data();
    z.avail_out = (uint32_t)vPacked.size();
    // First third at level 1, then level 9, then Huffman only, then RLE.
    const int aLevel[] = {1, 9, 6, 4};
    const uint32_t aStrategy[] = {0, 0, 2, 3};
    size_t nPart = vSrc.size() / 4;
    for (int i = 0; i < 4; i++) {
        if (i > 0) {
            CHECK(D::deflateParams(&z, aLevel[i], aStrategy[i]) == Z_OK);
        }
        z.next_in = vSrc.data() + nPart * i;
        z.avail_in = (uint32_t)(i == 3 ? vSrc.size() - nPart * 3 : nPart);
        CHECK(D::deflate(&z, Z_NO_FLUSH) == (uint32_t)Z_OK);
        CHECK(z.avail_in == 0);
    }
    // deflateCopy mid-stream: both copies must finish to the same bytes.
    z_stream zCopy;
    StreamInit(zCopy);
    REQUIRE(D::deflateCopy(&zCopy, &z) == Z_OK);
    std::vector<uint8_t> vPacked2(vPacked);
    size_t nSoFar = z.total_out;
    zCopy.next_out = vPacked2.data() + nSoFar;
    REQUIRE(D::deflate(&z, Z_FINISH) == (uint32_t)Z_STREAM_END);
    REQUIRE(D::deflate(&zCopy, Z_FINISH) == (uint32_t)Z_STREAM_END);
    CHECK(z.total_out == zCopy.total_out);
    // deflateBound is an upper bound on the compressed size.
    CHECK(z.total_out <= vPacked.size());
    vPacked.resize(z.total_out);
    vPacked2.resize(zCopy.total_out);
    CHECK(vPacked == vPacked2);
    D::deflateEnd(&z);
    D::deflateEnd(&zCopy);
    std::vector<uint8_t> vOut;
    CHECK(Inflate(vPacked, 15, vOut) == Z_STREAM_END);
    CHECK(vOut == vSrc);
}

TEST_CASE("storm: zlib deflatePrime and inflatePrime insert bits ahead of the stream") {
    std::vector<uint8_t> vSrc = Mixed(4000, 21);
    z_stream z;
    StreamInit(z);
    REQUIRE(D::deflateInit2_(&z, 6, 8, -15, 8, 0, gszVersion, (int)sizeof(z_stream)) == Z_OK);
    CHECK(D::deflatePrime(&z, 5, 0x15) == Z_OK);
    uint32_t nPending = 99;
    int nBits = 99;
    CHECK(D::deflatePending(&z, &nPending, &nBits) == Z_OK);
    CHECK(nPending == 0);
    CHECK(nBits == 5);
    // A whole byte of bits moves to the pending output (deflatePrime calls _tr_flush_bits).
    CHECK(D::deflatePrime(&z, 3, 0x5) == Z_OK);
    CHECK(D::deflatePending(&z, &nPending, &nBits) == Z_OK);
    CHECK(nPending == 1);
    CHECK(nBits == 0);
    std::vector<uint8_t> vPacked(8192);
    z.next_in = vSrc.data();
    z.avail_in = (uint32_t)vSrc.size();
    z.next_out = vPacked.data();
    z.avail_out = (uint32_t)vPacked.size();
    REQUIRE(D::deflate(&z, Z_FINISH) == (uint32_t)Z_STREAM_END);
    vPacked.resize(z.total_out);
    D::deflateEnd(&z);
    // Deflate packs bits LSB first: 0x15 in the low five bits, then 0x5 above them.
    CHECK(vPacked[0] == (0x15 | (0x5 << 5)));
    std::vector<uint8_t> vOut;
    CHECK(Inflate(std::vector<uint8_t>(vPacked.begin() + 1, vPacked.end()), -15, vOut) == Z_STREAM_END);
    CHECK(vOut == vSrc);

    // inflatePrime the first deflate byte by hand, then feed the rest.
    std::vector<uint8_t> vRaw = Deflate(vSrc, 6, -15, 0);
    StreamInit(z);
    REQUIRE(I::inflateInit2_(&z, (uint32_t)-15, gszVersion, (int)sizeof(z_stream)) == Z_OK);
    CHECK(I::inflatePrime(&z, 3, vRaw[0] & 7) == Z_OK);
    CHECK(I::inflatePrime(&z, 5, vRaw[0] >> 3) == Z_OK);
    std::vector<uint8_t> vOut2(vSrc.size());
    z.next_in = vRaw.data() + 1;
    z.avail_in = (uint32_t)vRaw.size() - 1;
    z.next_out = vOut2.data();
    z.avail_out = (uint32_t)vOut2.size();
    CHECK(I::inflate(&z, Z_FINISH) == Z_STREAM_END);
    CHECK(vOut2 == vSrc);
    I::inflateEnd(&z);
}

TEST_CASE("storm: zlib inflateSync skips damage to the next full-flush point") {
    std::vector<uint8_t> vA = Mixed(6000, 31);
    std::vector<uint8_t> vB = Mixed(6000, 77);
    z_stream z;
    StreamInit(z);
    REQUIRE(D::deflateInit2_(&z, 6, 8, -15, 8, 0, gszVersion, (int)sizeof(z_stream)) == Z_OK);
    std::vector<uint8_t> vPacked(32768);
    z.next_out = vPacked.data();
    z.avail_out = (uint32_t)vPacked.size();
    z.next_in = vA.data();
    z.avail_in = (uint32_t)vA.size();
    REQUIRE(D::deflate(&z, Z_FULL_FLUSH) == (uint32_t)Z_OK);
    size_t nFlush = z.total_out;
    // A full flush ends with an empty stored block: 00 00 ff ff.
    CHECK(vPacked[nFlush - 4] == 0x00);
    CHECK(vPacked[nFlush - 3] == 0x00);
    CHECK(vPacked[nFlush - 2] == 0xff);
    CHECK(vPacked[nFlush - 1] == 0xff);
    z.next_in = vB.data();
    z.avail_in = (uint32_t)vB.size();
    REQUIRE(D::deflate(&z, Z_FINISH) == (uint32_t)Z_STREAM_END);
    vPacked.resize(z.total_out);
    D::deflateEnd(&z);

    // Garbage at the start: the first block header is invalid (BTYPE 3).
    for (size_t i = 0; i < 8; i++) {
        vPacked[i] = 0xff;
    }
    StreamInit(z);
    REQUIRE(I::inflateInit2_(&z, (uint32_t)-15, gszVersion, (int)sizeof(z_stream)) == Z_OK);
    std::vector<uint8_t> vOut(vA.size() + vB.size());
    z.next_in = vPacked.data();
    z.avail_in = (uint32_t)vPacked.size();
    z.next_out = vOut.data();
    z.avail_out = (uint32_t)vOut.size();
    CHECK(I::inflate(&z, Z_NO_FLUSH) == Z_DATA_ERROR);
    CHECK(z.msg != nullptr);
    CHECK(I::inflateSync(&z) == Z_OK);
    // Sync consumed input up to just after the 00 00 ff ff marker.
    CHECK(z.next_in == vPacked.data() + nFlush);
    z.next_out = vOut.data();
    z.avail_out = (uint32_t)vOut.size();
    size_t nBefore = z.total_out;
    CHECK(I::inflate(&z, Z_FINISH) == Z_STREAM_END);
    REQUIRE(z.total_out - nBefore == vB.size());
    CHECK(memcmp(vOut.data(), vB.data(), vB.size()) == 0);
    I::inflateEnd(&z);
}

TEST_CASE("storm: zlib inflateCopy, inflateReset2, inflateMark and Z_BLOCK") {
    std::vector<uint8_t> vSrc = Mixed(70000, 41);
    std::vector<uint8_t> vPacked = Deflate(vSrc, 9, 15, 0);
    z_stream z;
    StreamInit(z);
    REQUIRE(I::inflateInit2_(&z, 15, gszVersion, (int)sizeof(z_stream)) == Z_OK);
    // zlib.h: inflateMark returns -65536 (back = -1) when no block is being decoded.
    CHECK(I::inflateMark(&z) == -65536);
    std::vector<uint8_t> vOut(vSrc.size());
    z.next_in = vPacked.data();
    z.avail_in = (uint32_t)vPacked.size() / 2;
    z.next_out = vOut.data();
    z.avail_out = (uint32_t)vOut.size();
    CHECK(I::inflate(&z, Z_NO_FLUSH) == Z_OK);
    z_stream zCopy;
    StreamInit(zCopy);
    REQUIRE(I::inflateCopy(&zCopy, &z) == Z_OK);
    std::vector<uint8_t> vOut2(vOut);
    zCopy.next_out = vOut2.data() + z.total_out;
    z.avail_in = (uint32_t)(vPacked.size() - (z.next_in - vPacked.data()));
    zCopy.next_in = z.next_in;
    zCopy.avail_in = z.avail_in;
    CHECK(I::inflate(&z, Z_FINISH) == Z_STREAM_END);
    CHECK(I::inflate(&zCopy, Z_FINISH) == Z_STREAM_END);
    CHECK(vOut == vSrc);
    CHECK(vOut2 == vSrc);
    I::inflateEnd(&zCopy);
    // inflateUndermine is compiled out: it reports Z_DATA_ERROR.
    CHECK(I::inflateUndermine(&z, 1) == Z_DATA_ERROR);
    // inflateReset2 to raw mode, then decode the stream's deflate body with Z_BLOCK.
    CHECK(I::inflateReset2(&z, 3) == Z_STREAM_ERROR);
    REQUIRE(I::inflateReset2(&z, -15) == Z_OK);
    z.next_in = vPacked.data() + 2;
    z.avail_in = (uint32_t)vPacked.size() - 6;
    z.next_out = vOut2.data();
    z.avail_out = (uint32_t)vOut2.size();
    // Z_BLOCK stops at the end of the first block; data_type bit 7 marks a block boundary (zlib.h).
    CHECK(I::inflate(&z, Z_BLOCK) == Z_OK);
    CHECK((z.data_type & 128) == 128);
    CHECK((z.data_type & 64) == 0);
    uint32_t nFirst = z.total_out;
    CHECK(nFirst > 0);
    CHECK(nFirst < vSrc.size());
    // Each further call decodes one more block (inflate turns TYPE into TYPEDO on entry); the
    // last block's boundary also sets bit 6.
    int nBlocks = 1;
    while (z.total_out < vSrc.size() && nBlocks < 100) {
        CHECK(I::inflate(&z, Z_BLOCK) == Z_OK);
        CHECK((z.data_type & 128) == 128);
        nBlocks++;
    }
    CHECK(nBlocks >= 2);
    CHECK((z.data_type & 64) == 64);
    CHECK(I::inflate(&z, Z_FINISH) == Z_STREAM_END);
    CHECK(vOut2 == vSrc);
    CHECK(I::inflateReset(&z) == Z_OK);
    CHECK(I::inflateSyncPoint(&z) == 0);
    I::inflateEnd(&z);
}

TEST_CASE("storm: zlib refuses bad versions, bad parameters and corrupt streams") {
    z_stream z;
    StreamInit(z);
    char szOld[] = "0.9";
    CHECK(D::deflateInit2_(&z, 6, 8, 15, 8, 0, szOld, (int)sizeof(z_stream)) == Z_VERSION_ERROR);
    CHECK(D::deflateInit2_(&z, 6, 8, 15, 8, 0, gszVersion, 4) == Z_VERSION_ERROR);
    CHECK(I::inflateInit2_(&z, 15, szOld, (int)sizeof(z_stream)) == Z_VERSION_ERROR);
    CHECK(D::deflateInit2_(&z, 10, 8, 15, 8, 0, gszVersion, (int)sizeof(z_stream)) == Z_STREAM_ERROR);
    CHECK(D::deflateInit2_(&z, 6, 7, 15, 8, 0, gszVersion, (int)sizeof(z_stream)) == Z_STREAM_ERROR);
    CHECK(D::deflateInit2_(&z, 6, 8, 16 + 16, 8, 0, gszVersion, (int)sizeof(z_stream)) == Z_STREAM_ERROR);
    CHECK(D::deflateInit2_(&z, 6, 8, 15, 10, 0, gszVersion, (int)sizeof(z_stream)) == Z_STREAM_ERROR);
    CHECK(D::deflateInit2_(&z, 6, 8, 15, 8, 5, gszVersion, (int)sizeof(z_stream)) == Z_STREAM_ERROR);
    CHECK(I::inflateInit2_(&z, 7, gszVersion, (int)sizeof(z_stream)) == Z_STREAM_ERROR);
    CHECK(D::deflateEnd(nullptr) == (uint32_t)Z_STREAM_ERROR);
    CHECK(I::inflateEnd(nullptr) == Z_STREAM_ERROR);
    CHECK(I::inflateSync(nullptr) == Z_STREAM_ERROR);

    std::vector<uint8_t> vOut;
    // Header check: 0x78 0x9d is not a multiple of 31.
    const uint8_t aBadCheck[] = {0x78, 0x9d, 0x03, 0x00};
    CHECK(Inflate(std::vector<uint8_t>(aBadCheck, aBadCheck + 4), 15, vOut) == Z_DATA_ERROR);
    // CM 7 is an unknown compression method (0x77 0x09 passes the header check).
    const uint8_t aBadMethod[] = {0x77, 0x09, 0x03, 0x00};
    CHECK((0x7709 % 31) == 0);
    CHECK(Inflate(std::vector<uint8_t>(aBadMethod, aBadMethod + 4), 15, vOut) == Z_DATA_ERROR);
    // A stored block whose LEN and NLEN are not complements.
    const uint8_t aBadStored[] = {0x01, 0x05, 0x00, 0x00, 0x00};
    CHECK(Inflate(std::vector<uint8_t>(aBadStored, aBadStored + 5), -15, vOut) == Z_DATA_ERROR);
    // A good stored block: BFINAL, LEN 3, NLEN ~3, "abc".
    const uint8_t aStored[] = {0x01, 0x03, 0x00, 0xfc, 0xff, 'a', 'b', 'c'};
    CHECK(Inflate(std::vector<uint8_t>(aStored, aStored + 8), -15, vOut) == Z_STREAM_END);
    CHECK(vOut == std::vector<uint8_t>({'a', 'b', 'c'}));
    // The fixed-Huffman encoding of "a" (RFC 1951 3.2.6): 4b 04 00.
    const uint8_t aFixed[] = {0x4b, 0x04, 0x00};
    CHECK(Inflate(std::vector<uint8_t>(aFixed, aFixed + 3), -15, vOut) == Z_STREAM_END);
    CHECK(vOut == std::vector<uint8_t>({'a'}));
    // A correct zlib stream with a damaged Adler-32 trailer.
    std::vector<uint8_t> vSrc = Mixed(1000, 2);
    std::vector<uint8_t> vPacked = Deflate(vSrc, 6, 15, 0);
    vPacked.back() ^= 1;
    CHECK(Inflate(vPacked, 15, vOut) == Z_DATA_ERROR);
    CHECK(vOut == vSrc);
    // Damage in the middle of a dynamic block.
    vPacked = Deflate(vSrc, 6, 15, 0);
    for (size_t i = 3; i < 12; i++) {
        vPacked[i] ^= 0xa5;
    }
    CHECK(Inflate(vPacked, 15, vOut) != Z_STREAM_END);
}

TEST_CASE("storm: zlib uncompress inverts a zlib stream and reports a short buffer") {
    std::vector<uint8_t> vSrc = Mixed(12000, 8);
    std::vector<uint8_t> vPacked = Deflate(vSrc, 6, 15, 0);
    std::vector<uint8_t> vOut(vSrc.size());
    int nOut = (int)vOut.size();
    CHECK(Storm::_3rdparty::zlib::uncompr::uncompress(vOut.data(), &nOut, vPacked.data(), (int)vPacked.size()) == Z_OK);
    CHECK(nOut == (int)vSrc.size());
    CHECK(vOut == vSrc);
    nOut = 100;
    CHECK(Storm::_3rdparty::zlib::uncompr::uncompress(vOut.data(), &nOut, vPacked.data(), (int)vPacked.size()) == Z_BUF_ERROR);
    nOut = (int)vOut.size();
    // Truncated input: 1.2.8 uncompress turns Z_BUF_ERROR with no input left into Z_DATA_ERROR.
    CHECK(Storm::_3rdparty::zlib::uncompr::uncompress(vOut.data(), &nOut, vPacked.data(), 10) == Z_DATA_ERROR);
}

TEST_CASE("storm: crc32_combine and adler32_combine join the checks of two halves") {
    std::vector<uint8_t> vSrc = Mixed(50000, 13);
    for (uint32_t nSplit : {0u, 1u, 5551u, 5552u, 20000u, 49999u}) {
        uint32_t nLen2 = (uint32_t)vSrc.size() - nSplit;
        uint32_t nCrc = C::crc32(0, vSrc.data(), (uint32_t)vSrc.size());
        uint32_t nCrc1 = C::crc32(0, vSrc.data(), nSplit);
        uint32_t nCrc2 = C::crc32(0, vSrc.data() + nSplit, nLen2);
        CHECK(C::crc32_combine(nCrc1, nCrc2, (int32_t)nLen2) == nCrc);
        CHECK(C::crc32_combine64(nCrc1, nCrc2, nLen2) == nCrc);
        uint32_t nAd = A::adler32(1, vSrc.data(), (uint32_t)vSrc.size());
        uint32_t nAd1 = A::adler32(1, vSrc.data(), nSplit);
        uint32_t nAd2 = A::adler32(1, vSrc.data() + nSplit, nLen2);
        CHECK(A::adler32_combine(nAd1, nAd2, nLen2) == nAd);
        CHECK(A::adler32_combine64(nAd1, nAd2, nLen2) == nAd);
        // Running the check in two calls equals one call.
        CHECK(A::adler32(nAd1, vSrc.data() + nSplit, nLen2) == nAd);
        CHECK(C::crc32(nCrc1, vSrc.data() + nSplit, nLen2) == nCrc);
    }
    // A null buffer returns the initial value (1 for Adler-32, 0 for CRC-32).
    CHECK(A::adler32(0x12345678, nullptr, 10) == 1);
    CHECK(C::crc32(0x12345678, nullptr, 10) == 0);
    // 0xff * 5552 bytes: the largest run before the modulo, s1 and s2 by the definition.
    std::vector<uint8_t> vFF(5553, 0xff);
    uint32_t s1 = 1, s2 = 0;
    for (uint8_t b : vFF) {
        s1 = (s1 + b) % 65521;
        s2 = (s2 + s1) % 65521;
    }
    CHECK(A::adler32(1, vFF.data(), (uint32_t)vFF.size()) == ((s2 << 16) | s1));
}

TEST_CASE("storm: zlibVersion, zlibCompileFlags and zError") {
    CHECK(strcmp(U::zlibVersion(), "1.2.8") == 0);
    uint32_t nFlags = U::zlibCompileFlags();
    // zlib.h: two bits each for sizeof(uInt), sizeof(uLong), sizeof(voidpf), sizeof(z_off_t): 1 = 32 bit, 2 = 64.
    CHECK((nFlags & 3) == 1);
    CHECK(((nFlags >> 2) & 3) == 1);
    CHECK(((nFlags >> 4) & 3) == (sizeof(void *) == 8 ? 2u : 1u));
    CHECK(((nFlags >> 6) & 3) == (sizeof(long) == 8 ? 2u : 1u));
    CHECK(strcmp(U::zError(Z_OK), "") == 0);
    CHECK(strcmp(U::zError(Z_STREAM_END), "stream end") == 0);
    CHECK(strcmp(U::zError(Z_NEED_DICT), "need dictionary") == 0);
    CHECK(strcmp(U::zError(Z_STREAM_ERROR), "stream error") == 0);
    CHECK(strcmp(U::zError(Z_DATA_ERROR), "data error") == 0);
    CHECK(strcmp(U::zError(Z_BUF_ERROR), "buffer error") == 0);
    CHECK(strcmp(U::zError(Z_VERSION_ERROR), "incompatible version") == 0);
    void * p = U::zcalloc(nullptr, 4, 8);
    REQUIRE(p != nullptr);
    memset(p, 0xab, 32);
    U::zcfree(nullptr, p);
}

TEST_CASE("storm: zlib sync flush emits a byte-aligned prefix that inflates on its own") {
    std::vector<uint8_t> vSrc = Mixed(9000, 17);
    z_stream z;
    StreamInit(z);
    REQUIRE(D::deflateInit2_(&z, 6, 8, 15, 8, 0, gszVersion, (int)sizeof(z_stream)) == Z_OK);
    std::vector<uint8_t> vPacked(16384);
    z.next_in = vSrc.data();
    z.avail_in = (uint32_t)vSrc.size();
    z.next_out = vPacked.data();
    z.avail_out = (uint32_t)vPacked.size();
    REQUIRE(D::deflate(&z, Z_SYNC_FLUSH) == (uint32_t)Z_OK);
    size_t nPrefix = z.total_out;
    // 1.2.8 refuses a flush that ranks no higher than the last one with no new input.
    CHECK(D::deflate(&z, Z_BLOCK) == (uint32_t)Z_BUF_ERROR);
    REQUIRE(D::deflate(&z, Z_FINISH) == (uint32_t)Z_STREAM_END);
    // Once finished, further deflate calls only report the end.
    CHECK(D::deflate(&z, Z_FINISH) == (uint32_t)Z_STREAM_END);
    D::deflateEnd(&z);

    StreamInit(z);
    REQUIRE(I::inflateInit2_(&z, 15, gszVersion, (int)sizeof(z_stream)) == Z_OK);
    std::vector<uint8_t> vOut(vSrc.size());
    z.next_in = vPacked.data();
    z.avail_in = (uint32_t)nPrefix;
    z.next_out = vOut.data();
    z.avail_out = (uint32_t)vOut.size();
    // The prefix holds all of the input; inflate wants more only for the end of stream.
    int nRet = I::inflate(&z, Z_SYNC_FLUSH);
    CHECK((nRet == Z_OK || nRet == Z_BUF_ERROR));
    CHECK(z.total_out == vSrc.size());
    CHECK(vOut == vSrc);
    I::inflateEnd(&z);
}
