// Redivivus' own code, not recovered from any Blizzard binary.
//
// The replay log's format 5 (Redivivus/Replay/ReplayLog.h): deltas stored as their changes, the
// records zstd-compressed, and logs of format 4 read and converted. The expected stored bytes are
// assembled by hand from the format description in ReplayLog.h; the round trips expect the records
// as they were given.
#include "Redivivus/Replay/ReplayLog.h"

#include "3rdparty/zstd/zstd.h"
#include "3rdparty/doctest/doctest.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include <string>
#include <vector>

namespace {

std::string TempPath(const char * szName) {
    const char * szDir = nullptr;
    for (const char * szVar : {"TMPDIR", "TEMP", "TMP"}) {
        szDir = getenv(szVar);
        if (szDir && *szDir) {
            break;
        }
    }
    std::string s = szDir && *szDir ? szDir : "/tmp";
    if (s.back() != '/' && s.back() != '\\') {
        s += '/';
    }
    return s + "replay-log-test-" + szName + ".d2rplay";
}

std::vector<uint8_t> ReadFile(const std::string & sPath) {
    std::vector<uint8_t> a;
    FILE * f = fopen(sPath.c_str(), "rb");
    if (!f) {
        return a;
    }
    uint8_t buf[65536];
    size_t n;
    while ((n = fread(buf, 1, sizeof(buf), f)) > 0) {
        a.insert(a.end(), buf, buf + n);
    }
    fclose(f);
    return a;
}

bool WriteFile(const std::string & sPath, const std::vector<uint8_t> & a, size_t n) {
    FILE * f = fopen(sPath.c_str(), "wb");
    if (!f) {
        return false;
    }
    const bool bOk = fwrite(a.data(), 1, n, f) == n;
    fclose(f);
    return bOk;
}

struct Entry {
    uint16_t nRecord;
    uint32_t nCount, nCapacity, nParent, nOffset;
};

void PutTable(Replay::Bytes & b, const std::vector<Entry> & a) {
    b.U32((uint32_t)a.size());
    for (const Entry & e : a) {
        b.U16(e.nRecord);
        b.U32(e.nCount);
        b.U32(e.nCapacity);
        b.U32(e.nParent);
        b.U32(e.nOffset);
    }
}

Replay::LogRecord FrameZero(uint32_t nFrame, const std::vector<Entry> & aTable, const std::vector<std::vector<uint8_t>> & aBlobs) {
    Replay::Bytes b;
    b.U32(nFrame);
    PutTable(b, aTable);
    for (const auto & a : aBlobs) {
        b.U32((uint32_t)a.size());
        b.Raw(a.data(), a.size());
    }
    return Replay::LogRecord{Replay::Tag::FrameZero, b.a};
}

using Writings = std::vector<std::pair<uint32_t, std::vector<uint8_t>>>;

// A delta as format 4 lays it out; pTable: the new table (null: unchanged).
Replay::LogRecord Delta(uint32_t nFrame, const std::vector<Entry> * pTable, const Writings & a) {
    Replay::Bytes b;
    b.U32(nFrame);
    b.U8(pTable ? 1 : 0);
    if (pTable) {
        PutTable(b, *pTable);
    }
    b.U32((uint32_t)a.size());
    for (const auto & w : a) {
        b.U32(w.first);
        b.U32((uint32_t)w.second.size());
        b.Raw(w.second.data(), w.second.size());
    }
    return Replay::LogRecord{Replay::Tag::Delta, b.a};
}

Replay::LogRecord Outside(const Writings & a) {
    Replay::Bytes b;
    b.U32((uint32_t)a.size());
    for (const auto & w : a) {
        b.U32(w.first);
        b.U32((uint32_t)w.second.size());
        b.Raw(w.second.data(), w.second.size());
    }
    return Replay::LogRecord{Replay::Tag::Outside, b.a};
}

Replay::LogRecord Tick(uint32_t nFrame) {
    Replay::Bytes b;
    b.U32(nFrame);
    return Replay::LogRecord{Replay::Tag::Tick, b.a};
}

Replay::LogHeader Header() {
    Replay::LogHeader h;
    h.nSchemaHash = 0x1122334455667788ull;
    h.aRecordNames = {"A", "B"};
    h.aConfig = {{"game_version", "1.14d"}, {"test", "replay_log_test"}};
    h.sSchemaDesc = "record A 4\n";
    return h;
}

// Writes the records in the current format, a flush after each delta as the recorder does.
bool WriteLog(const std::string & sPath, const Replay::LogHeader & h, const std::vector<Replay::LogRecord> & a, bool bEnd = true) {
    Replay::LogWriter w;
    if (!w.Open(sPath, h)) {
        return false;
    }
    for (const Replay::LogRecord & r : a) {
        w.Write(r.eTag, r.aPayload.data(), r.aPayload.size());
        if (r.eTag == Replay::Tag::Delta) {
            w.Flush();
        }
    }
    if (bEnd) {
        w.Close();
    } else {
        w.CloseCut();
    }
    return true;
}

// A log of format 4, as its writer laid it out.
std::vector<uint8_t> Format4(const Replay::LogHeader & h, const std::vector<Replay::LogRecord> & a, bool bEnd) {
    Replay::Bytes b;
    b.Raw("D2RPLAY", 8);
    b.U32(4);
    b.U64(h.nSchemaHash);
    b.U32((uint32_t)h.aRecordNames.size());
    for (const std::string & s : h.aRecordNames) {
        b.Str(s);
    }
    b.U32((uint32_t)h.aConfig.size());
    for (const auto & kv : h.aConfig) {
        b.Str(kv.first);
        b.Str(kv.second);
    }
    b.U32((uint32_t)h.sSchemaDesc.size());
    b.Raw(h.sSchemaDesc.data(), h.sSchemaDesc.size());
    for (const Replay::LogRecord & r : a) {
        b.U8((uint8_t)r.eTag);
        b.U32((uint32_t)r.aPayload.size());
        b.Raw(r.aPayload.data(), r.aPayload.size());
    }
    if (bEnd) {
        b.U8((uint8_t)Replay::Tag::End);
        b.U32(0);
    }
    return b.a;
}

// The records of a format 5 file as stored: the zstd stream after the header, decompressed, split.
std::vector<Replay::LogRecord> Stored(const std::vector<uint8_t> & aFile) {
    Replay::Reader r(aFile);
    r.Raw(8);
    r.U32();
    r.U32();
    r.U64();
    for (uint32_t i = 0, n = r.U32(); i < n; i++) {
        r.Str();
    }
    for (uint32_t i = 0, n = r.U32(); i < n; i++) {
        r.Str();
        r.Str();
    }
    r.Raw(r.U32());
    std::vector<uint8_t> aOut(1 << 20);
    const size_t n = ZSTD_decompress(aOut.data(), aOut.size(), aFile.data() + r.At(), aFile.size() - r.At());
    std::vector<Replay::LogRecord> a;
    if (ZSTD_isError(n)) {
        return a;
    }
    Replay::Reader s(aOut.data(), n);
    while (!s.Done() && !s.Bad()) {
        const Replay::Tag e = (Replay::Tag)s.U8();
        const uint32_t k = s.U32();
        const uint8_t * p = s.Raw(k);
        if (p) {
            a.push_back(Replay::LogRecord{e, std::vector<uint8_t>(p, p + k)});
        }
    }
    return a;
}

void CheckSameRecords(const std::vector<Replay::LogRecord> & a, const std::vector<Replay::LogRecord> & b) {
    REQUIRE(a.size() == b.size());
    for (size_t i = 0; i < a.size(); i++) {
        CAPTURE(i);
        CHECK((int)a[i].eTag == (int)b[i].eTag);
        CHECK(a[i].aPayload == b[i].aPayload);
    }
}

const std::vector<uint8_t> kObj0 = {1, 2, 3, 4, 5, 6, 7, 8};
const std::vector<uint8_t> kObj1 = {9, 9, 9, 9};

}  // namespace

TEST_CASE("replay log: format 5 stores a delta as its changes, as ReplayLog.h lays them out") {
    const std::vector<Entry> t0 = {{3, 1, 1, 0xFFFFFFFFu, 0}, {0xFFFF, 4, 4, 0, 8}};
    // An object inserted in front: the two old ones move to IDs 1 and 2.
    const std::vector<Entry> t1 = {{5, 1, 2, 0xFFFFFFFFu, 0}, t0[0], t0[1]};
    const std::vector<uint8_t> o0b = {1, 2, 3, 4, 5, 6, 7, 0x20};
    const std::vector<uint8_t> o0c = {1, 2, 3, 4, 5, 6, 7, 0x21};
    std::vector<Replay::LogRecord> a = {
        FrameZero(7, t0, {kObj0, kObj1}),
        Tick(8),
        Delta(8, nullptr, {{0, o0b}, {1, kObj1}}),
        Tick(9),
        Delta(9, &t1, {{0, {0xAA}}, {1, o0b}, {2, kObj1}}),
        Outside({{1, o0c}}),
        Tick(10),
        // The outside write is the base: written again unchanged, no run.
        Delta(10, nullptr, {{1, o0c}, {5, {7, 7}}}),
    };
    const std::string sPath = TempPath("spec");
    REQUIRE(WriteLog(sPath, Header(), a));
    const std::vector<Replay::LogRecord> s = Stored(ReadFile(sPath));
    REQUIRE(s.size() == a.size() + 1);
    CHECK((int)s.back().eTag == (int)Replay::Tag::End);
    // Records other than deltas are stored as given.
    CHECK(s[0].aPayload == a[0].aPayload);
    CHECK(s[5].aPayload == a[5].aPayload);
    // Frame 8: byte 7 of object 0 changed (one run: 7 kept, 1 byte), object 1 the same (no run).
    CHECK(s[2].aPayload == std::vector<uint8_t>{8, 0, 0, 0, 0, 2, 0, 1, 8, 1, 7, 1, 0x20, 0, 1, 4, 0});
    // Frame 9: the table by runs (3 objects, 2 runs: 1 new entry, then 2 copied from 0), then the
    // new object whole (its base, object 0's old writing, would cost more), the moved ones unchanged.
    CHECK(s[4].aPayload == std::vector<uint8_t>{9, 0, 0, 0, 2, 3, 2, 3, 5, 1, 2, 0, 0, 4, 0, 3, 0, 0, 1, 0xAA, 0, 1, 8, 0, 0, 1, 4, 0});
    // Frame 10: object 1 against the outside write; ID 5 is past the table: whole.
    CHECK(s[7].aPayload == std::vector<uint8_t>{10, 0, 0, 0, 0, 2, 2, 1, 8, 0, 6, 0, 2, 7, 7});
    // Read back as format 4 lays it out.
    Replay::LogHeader h;
    std::vector<Replay::LogRecord> b;
    std::string sError;
    REQUIRE_MESSAGE(Replay::ReadLog(sPath, &h, &b, &sError), sError);
    CHECK(h.nFormat == 5);
    CHECK(h.nVersion == 5);
    CHECK(h.nSchemaHash == 0x1122334455667788ull);
    CHECK(h.sSchemaDesc == "record A 4\n");
    CHECK(h.aConfig.size() == 2);
    CHECK_FALSE(h.bTruncated);
    CheckSameRecords(a, b);
    remove(sPath.c_str());
}

TEST_CASE("replay log: format 5 reads back every delta as written, whatever the table does") {
    // A deterministic walk: objects inserted, removed and resized, writings changed in a few bytes,
    // grown, cut, replaced, listed unchanged, written by ID out of order and past the table, and
    // outside writes between frames.
    uint32_t nSeed = 12345;
    auto Next = [&](uint32_t n) {
        nSeed = nSeed * 1103515245u + 12345u;
        return (nSeed >> 8) % n;
    };
    std::vector<Entry> t;
    std::vector<std::vector<uint8_t>> blobs;
    for (uint32_t i = 0; i < 60; i++) {
        t.push_back(Entry{(uint16_t)Next(5), 1 + Next(3), 4, i % 7 == 3 ? i - 1 : 0xFFFFFFFFu, i % 7 == 3 ? 4u : 0u});
        std::vector<uint8_t> a(8 + Next(64));
        for (auto & v : a) {
            v = (uint8_t)Next(256);
        }
        blobs.push_back(a);
    }
    std::vector<Replay::LogRecord> a = {FrameZero(1, t, blobs)};
    for (uint32_t f = 2; f < 200; f++) {
        a.push_back(Tick(f));
        if (f % 9 == 0) {
            Writings o;
            const uint32_t k = Next((uint32_t)t.size());
            blobs[k][0] ^= 0x5A;
            o.emplace_back(k, blobs[k]);
            a.push_back(Outside(o));
        }
        const bool bTable = f % 5 == 0;
        if (bTable) {
            const uint32_t nOp = Next(4);
            const uint32_t k = Next((uint32_t)t.size());
            if (nOp == 0) {
                t.insert(t.begin() + k, Entry{(uint16_t)Next(5), 1, 1, 0xFFFFFFFFu, 0});
                blobs.insert(blobs.begin() + k, std::vector<uint8_t>(4 + Next(16), (uint8_t)f));
            } else if (nOp == 1 && t.size() > 10) {
                t.erase(t.begin() + k);
                blobs.erase(blobs.begin() + k);
            } else if (nOp == 2) {
                t[k].nCount++;
                blobs[k].resize(blobs[k].size() + 4, 0x11);
            } else {
                for (uint32_t m = 0; m < 3 && t.size() > 10; m++) {
                    const uint32_t x = Next((uint32_t)t.size());
                    t.erase(t.begin() + x);
                    blobs.erase(blobs.begin() + x);
                }
            }
        }
        Writings w;
        for (uint32_t i = 0; i < t.size(); i++) {
            const uint32_t r = Next(10);
            if (r == 0) {
                blobs[i][Next((uint32_t)blobs[i].size())] ^= (uint8_t)(1 + Next(255));
            } else if (r == 1) {
                blobs[i].resize(blobs[i].size() / 2 + 1);
            } else if (r == 2) {
                for (auto & v : blobs[i]) {
                    v = (uint8_t)Next(256);
                }
            }
            if (bTable || r < 3 || i % 13 == 0) {
                w.emplace_back(i, blobs[i]);
            }
        }
        if (f % 17 == 0 && w.size() > 2) {
            std::swap(w[0], w[1]);
            w.emplace_back((uint32_t)t.size() + 3, std::vector<uint8_t>{1, 2, 3});
        }
        a.push_back(Delta(f, bTable ? &t : nullptr, w));
    }
    const std::string sPath = TempPath("walk");
    REQUIRE(WriteLog(sPath, Header(), a));
    Replay::LogHeader h;
    std::vector<Replay::LogRecord> b;
    std::string sError;
    REQUIRE_MESSAGE(Replay::ReadLog(sPath, &h, &b, &sError), sError);
    CHECK_FALSE(h.bTruncated);
    CheckSameRecords(a, b);
    remove(sPath.c_str());
}

TEST_CASE("replay log: a format 5 log cut after a frame's flush keeps every whole frame") {
    std::vector<Replay::LogRecord> a = {FrameZero(1, {{3, 1, 1, 0xFFFFFFFFu, 0}, {4, 2, 2, 0xFFFFFFFFu, 0}}, {kObj0, kObj1})};
    std::vector<uint8_t> o = kObj0;
    for (uint32_t f = 2; f < 40; f++) {
        o[f % 8] = (uint8_t)f;
        a.push_back(Tick(f));
        a.push_back(Delta(f, nullptr, {{0, o}}));
    }
    // The file's size after each frame's flush.
    const std::string sPath = TempPath("cut");
    std::vector<uint64_t> aFlushed;
    {
        Replay::LogWriter w;
        REQUIRE(w.Open(sPath, Header()));
        for (const Replay::LogRecord & r : a) {
            w.Write(r.eTag, r.aPayload.data(), r.aPayload.size());
            if (r.eTag == Replay::Tag::Delta) {
                w.Flush();
                aFlushed.push_back(w.Size());
            }
        }
        w.Close();
    }
    const std::vector<uint8_t> aFile = ReadFile(sPath);
    REQUIRE(aFlushed.size() == 38);
    CHECK(aFlushed.back() < aFile.size());
    // Cut at the 20th frame's flush, and 3 bytes into the next frame's compressed bytes: both read
    // as frame zero and 20 whole frames (a tick and a delta each), marked cut short.
    const std::string sCut = TempPath("cut-at");
    for (size_t nExtra : {(size_t)0, (size_t)3}) {
        CAPTURE(nExtra);
        REQUIRE(WriteFile(sCut, aFile, (size_t)aFlushed[19] + nExtra));
        Replay::LogHeader h;
        std::vector<Replay::LogRecord> b;
        std::string sError;
        REQUIRE_MESSAGE(Replay::ReadLog(sCut, &h, &b, &sError), sError);
        CHECK(h.bTruncated);
        CHECK_MESSAGE(h.sTruncated.find("cut short") != std::string::npos, h.sTruncated);
        CheckSameRecords(std::vector<Replay::LogRecord>(a.begin(), a.begin() + 41), b);
    }
    // A log closed without its end record (a converted log that was cut short) is cut short too,
    // with nothing left over.
    REQUIRE(WriteLog(sCut, Header(), a, false));
    {
        Replay::LogHeader h;
        std::vector<Replay::LogRecord> b;
        std::string sError;
        REQUIRE_MESSAGE(Replay::ReadLog(sCut, &h, &b, &sError), sError);
        CHECK(h.bTruncated);
        CHECK(h.sTruncated.find("cut short") == std::string::npos);
        CheckSameRecords(a, b);
    }
    remove(sCut.c_str());
    remove(sPath.c_str());
}

TEST_CASE("replay log: a format 4 log reads as written and converts to format 5 keeping its records") {
    const std::vector<Entry> t0 = {{3, 1, 1, 0xFFFFFFFFu, 0}, {0xFFFF, 4, 4, 0, 8}};
    const std::vector<Entry> t1 = {t0[1], t0[0]};
    std::vector<Replay::LogRecord> a = {
        FrameZero(7, t0, {kObj0, kObj1}),
        Tick(8),
        Delta(8, nullptr, {{0, {1, 2, 3, 4, 5, 6, 7, 0x20}}, {1, kObj1}}),
        Tick(9),
        Delta(9, &t1, {{0, kObj1}, {1, kObj0}}),
        Tick(10),
    };
    Replay::LogHeader h4 = Header();
    for (bool bEnd : {true, false}) {
        CAPTURE(bEnd);
        const std::string sFrom = TempPath("format4"), sTo = TempPath("format4-converted");
        const std::vector<uint8_t> aFile = Format4(h4, a, bEnd);
        // Cut inside the last record when there is no end record.
        REQUIRE(WriteFile(sFrom, aFile, bEnd ? aFile.size() : aFile.size() - 2));
        Replay::LogHeader h;
        std::vector<Replay::LogRecord> b;
        std::string sError;
        REQUIRE_MESSAGE(Replay::ReadLog(sFrom, &h, &b, &sError), sError);
        CHECK(h.nFormat == 4);
        CHECK(h.nVersion == 4);
        CHECK(h.bTruncated == !bEnd);
        CheckSameRecords(bEnd ? a : std::vector<Replay::LogRecord>(a.begin(), a.end() - 1), b);
        std::string sReport;
        REQUIRE_MESSAGE(Replay::ConvertLog(sFrom, sTo, &sReport, &sError), sError);
        MESSAGE(sReport);
        Replay::LogHeader g;
        std::vector<Replay::LogRecord> c;
        REQUIRE_MESSAGE(Replay::ReadLog(sTo, &g, &c, &sError), sError);
        CHECK(g.nFormat == 5);
        CHECK(g.nVersion == 4);
        CHECK(g.bTruncated == !bEnd);
        CHECK(g.nSchemaHash == h4.nSchemaHash);
        CHECK(g.aRecordNames == h4.aRecordNames);
        CHECK(g.aConfig == h4.aConfig);
        CHECK(g.sSchemaDesc == h4.sSchemaDesc);
        CheckSameRecords(b, c);
        remove(sFrom.c_str());
        remove(sTo.c_str());
    }
}
