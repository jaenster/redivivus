// Redivivus' own code, not recovered from any Blizzard binary.
//
// A log recorded with another schema (Redivivus/Replay/ReplayMigrate.h): the schema descriptions
// round-trip, every compiled-in old schema reads, and a small hand-made schema with a hand-made
// log of a drifted schema (a field renamed in place, one added, one removed, one resized, records
// in another order, a link that is a ref now, a pointer to an own object that is embedded now)
// migrates into writings that compare clean with the live objects, the added field left out.
#include "Redivivus/Replay/ReplayLog.h"
#include "Redivivus/Replay/ReplayMigrate.h"
#include "Redivivus/Replay/ReplaySchema.h"
#include "Redivivus/Replay/ReplaySchemaDesc.h"
#include "Redivivus/Replay/ReplayState.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include <algorithm>
#include <string>
#include <vector>

namespace {

using Replay::FieldDesc;
using Replay::FieldKind;
using Replay::Label;

struct MBox {
    int32_t nW;
    int32_t nH;
};

struct MNode {
    int32_t nValue;
    int32_t nPad;
    MNode * pNext;
};

// This tree's record: nRenamedNow was nOldName (same place), nNew is new, nGrow was one signed byte,
// pFirst was a link (walked), tBox was a pointer to its own MBox.
struct MRoot {
    int32_t nKeep;
    int32_t nRenamedNow;
    int32_t nNew;
    int16_t nGrow;
    int16_t nPad;
    MNode * pFirst;
    MNode * pList;
    MBox tBox;
};

FieldDesc Fd(const char * szName, size_t nOffset, size_t nElem, FieldKind e, Label l, int16_t nTarget = -1, size_t nTargetElem = 0) {
    FieldDesc f{};
    f.szName = szName;
    f.nOffset = (uint32_t)nOffset;
    f.nElemSize = (uint32_t)nElem;
    f.nCount = 1;
    f.eKind = e;
    f.eLabel = l;
    f.nTarget = nTarget;
    f.nTargetElemSize = (uint32_t)nTargetElem;
    f.nRule = -1;
    f.nTxt = -1;
    f.nPolyTarget = -1;
    return f;
}

// Records: 0 MRoot, 1 MNode, 2 MBox.
const FieldDesc kRoot[] = {
    Fd("nKeep", offsetof(MRoot, nKeep), 4, FieldKind::Scalar, Label::None),
    Fd("nRenamedNow", offsetof(MRoot, nRenamedNow), 4, FieldKind::Scalar, Label::None),
    Fd("nNew", offsetof(MRoot, nNew), 4, FieldKind::Scalar, Label::None),
    Fd("nGrow", offsetof(MRoot, nGrow), 2, FieldKind::Scalar, Label::None),
    Fd("nPad", offsetof(MRoot, nPad), 2, FieldKind::Scalar, Label::None),
    Fd("pFirst", offsetof(MRoot, pFirst), sizeof(void *), FieldKind::Pointer, Label::Ref),
    Fd("pList", offsetof(MRoot, pList), sizeof(void *), FieldKind::Pointer, Label::Own, 1, sizeof(MNode)),
    Fd("tBox", offsetof(MRoot, tBox), sizeof(MBox), FieldKind::Struct, Label::None, 2),
};
const FieldDesc kNode[] = {
    Fd("nValue", offsetof(MNode, nValue), 4, FieldKind::Scalar, Label::None),
    Fd("nPad", offsetof(MNode, nPad), 4, FieldKind::Scalar, Label::None),
    Fd("pNext", offsetof(MNode, pNext), sizeof(void *), FieldKind::Pointer, Label::Link, 1, sizeof(MNode)),
};
const FieldDesc kBox[] = {
    Fd("nW", offsetof(MBox, nW), 4, FieldKind::Scalar, Label::None),
    Fd("nH", offsetof(MBox, nH), 4, FieldKind::Scalar, Label::None),
};
// The "i686 layout" is this build's: the log below is of this build's width, which a 32-bit build
// reads through these.
Replay::FieldLayout32 kRoot32[8], kNode32[3], kBox32[2];
const Replay::RecordDesc kRecords[] = {
    {"MRoot", (uint32_t)sizeof(MRoot), kRoot, 8, 0, kRoot32, (uint32_t)sizeof(MRoot)},
    {"MNode", (uint32_t)sizeof(MNode), kNode, 3, 0, kNode32, (uint32_t)sizeof(MNode)},
    {"MBox", (uint32_t)sizeof(MBox), kBox, 2, 0, kBox32, (uint32_t)sizeof(MBox)},
};

void Fill(const FieldDesc * f, Replay::FieldLayout32 * l, int n) {
    for (int i = 0; i < n; i++) {
        l[i] = Replay::FieldLayout32{f[i].nOffset, f[i].nElemSize, f[i].nTargetElemSize, 1};
    }
}

const Replay::Schema & MiniSchema() {
    static const bool bFilled = (Fill(kRoot, kRoot32, 8), Fill(kNode, kNode32, 3), Fill(kBox, kBox32, 2), true);
    (void)bFilled;
    static const Replay::Schema s = {kRecords, 3, nullptr, 0, nullptr, 0, 0, -1, 0x1111222233334444ull, nullptr, nullptr, nullptr, nullptr, 0, 0};
    return s;
}

// The log's schema: records in another order (0 MNode, 1 MBox, 2 MRoot), nOldName where
// nRenamedNow is, nGone that this tree lacks (two bytes where nNew's four are: no match by
// position), nGrow one signed byte, pFirst a link, tBox an own
// pointer to an MBox.
std::string LogDescText() {
    const unsigned p = (unsigned)sizeof(void *);
    std::string s = "d 5555666677778888 " + std::to_string(p * 8) + " 3\n";
    s += "r MNode " + std::to_string(sizeof(MNode)) + " 0 3\n";
    s += "f nValue S none 1 0 4 -1 0 -1 1 0 0\n";
    s += "f nPad S none 1 4 4 -1 0 -1 1 0 0\n";
    s += "f pNext P link 1 8 " + std::to_string(p) + " 0 " + std::to_string(sizeof(MNode)) + " -1 0 0 0\n";
    s += "r MBox 8 0 2\n";
    s += "f nW S none 1 0 4 -1 0 -1 1 0 0\n";
    s += "f nH S none 1 4 4 -1 0 -1 1 0 0\n";
    s += "r MRoot 40 0 8\n";
    s += "f nKeep S none 1 0 4 -1 0 -1 1 0 0\n";
    s += "f nOldName S none 1 4 4 -1 0 -1 1 0 0\n";
    s += "f nGone S none 1 8 2 -1 0 -1 1 0 0\n";
    s += "f nGrow S none 1 12 1 -1 0 -1 1 0 0\n";
    s += "f nPad S none 1 14 2 -1 0 -1 0 0 0\n";
    s += "f pFirst P link 1 16 " + std::to_string(p) + " 0 " + std::to_string(sizeof(MNode)) + " -1 0 0 0\n";
    s += "f pList P own 1 24 " + std::to_string(p) + " 0 " + std::to_string(sizeof(MNode)) + " -1 0 0 0\n";
    s += "f tBox P own 1 32 " + std::to_string(p) + " 1 8 -1 0 0 0\n";
    s += "a 0\n";
    return s;
}

void Ref(Replay::Bytes & b, uint32_t nId) {
    b.U8(1);
    b.U32(nId);
    b.U32(0);
}

struct Obj {
    uint16_t nRecord;
    Replay::Bytes tBytes;
};

void Table(Replay::Bytes & out, const std::vector<Obj> & a) {
    out.U32((uint32_t)a.size());
    for (const Obj & o : a) {
        out.U16(o.nRecord);
        out.U32(1);
        out.U32(1);
        out.U32(Replay::kNoParent);
        out.U32(0);
    }
}

// The log walk found: #0 root, #1 N2 (pFirst, walked then), #2 N1 (pList), #3 the box (tBox).
std::vector<Obj> LogObjects(int32_t nN1) {
    std::vector<Obj> a(4);
    a[0].nRecord = 2;
    a[0].tBytes.U32(7);
    a[0].tBytes.U32(11);
    a[0].tBytes.U16(99);
    a[0].tBytes.U8(0xFE);  // -2
    a[0].tBytes.U16(0);
    Ref(a[0].tBytes, 1);
    Ref(a[0].tBytes, 2);
    Ref(a[0].tBytes, 3);
    a[1].nRecord = 0;
    a[1].tBytes.U32(20);
    a[1].tBytes.U32(0);
    a[1].tBytes.U8(0);
    a[2].nRecord = 0;
    a[2].tBytes.U32((uint32_t)nN1);
    a[2].tBytes.U32(0);
    Ref(a[2].tBytes, 1);
    a[3].nRecord = 1;
    a[3].tBytes.U32(5);
    a[3].tBytes.U32(6);
    return a;
}

std::vector<Replay::LogRecord> MakeLog() {
    std::vector<Replay::LogRecord> v;
    Replay::Bytes z;
    z.U32(10);
    const std::vector<Obj> a = LogObjects(10);
    Table(z, a);
    for (const Obj & o : a) {
        z.U32((uint32_t)o.tBytes.a.size());
        z.Raw(o.tBytes.a.data(), o.tBytes.a.size());
    }
    v.push_back(Replay::LogRecord{Replay::Tag::FrameZero, z.a});
    // Frame 11: N1's value changes (log object #2, no table).
    Replay::Bytes d;
    d.U32(11);
    d.U8(0);
    d.U32(1);
    d.U32(2);
    const std::vector<Obj> b = LogObjects(12);
    d.U32((uint32_t)b[2].tBytes.a.size());
    d.Raw(b[2].tBytes.a.data(), b[2].tBytes.a.size());
    v.push_back(Replay::LogRecord{Replay::Tag::Delta, d.a});
    return v;
}

void ReadTable(Replay::Reader & r, std::vector<Replay::Object> * pa) {
    const uint32_t n = r.U32();
    pa->assign(n, Replay::Object());
    for (Replay::Object & o : *pa) {
        o.nRecord = r.U16();
        o.nCount = r.U32();
        o.nCapacity = r.U32();
        o.nParent = r.U32();
        o.nParentOffset = r.U32();
    }
}

bool HasNote(const Replay::MigrateStats & st, const std::string & s) {
    for (const std::string & n : st.aNotes) {
        if (n.find(s) != std::string::npos) {
            return true;
        }
    }
    return false;
}

}  // namespace

TEST_CASE("replay: a schema description round-trips, and every old schema this tree knows reads") {
    const Replay::Schema & S = Replay::GeneratedSchema();
    for (bool b32 : {true, false}) {
        const Replay::SchemaDesc d = Replay::Describe(S, b32);
        const std::string s = Replay::FormatDesc(d);
        Replay::SchemaDesc e;
        std::string sError;
        REQUIRE_MESSAGE(Replay::ParseDesc(s, &e, &sError), sError);
        CHECK(Replay::FormatDesc(e) == s);
        CHECK(e.aRecords.size() == S.nRecords);
        CHECK(e.nHash == S.nHash);
    }
    uint32_t n = 0;
    const Replay::HistoricalSchema * p = Replay::HistoricalSchemas(&n);
    CHECK(n >= 3);
    for (uint32_t i = 0; i < n; i++) {
        Replay::LogHeader h;
        h.nSchemaHash = p[i].nHash;
        Replay::SchemaDesc d;
        std::string sError;
        CHECK_MESSAGE(Replay::LogSchemaDesc(h, &d, &sError), sError);
        CHECK(d.nHash == p[i].nHash);
        CHECK(d.nBits == 32);
        CHECK(d.aRecords.size() > 100);
    }
    Replay::LogHeader h;
    h.nSchemaHash = 0x0123456789abcdefull;
    Replay::SchemaDesc d;
    std::string sError;
    CHECK_FALSE(Replay::LogSchemaDesc(h, &d, &sError));
    CHECK(sError.find("0123456789abcdef") != std::string::npos);
}

TEST_CASE("replay: an old log's records are found under the names they have now") {
    const Replay::SchemaDesc tNow = Replay::Describe(Replay::GeneratedSchema(), true);
    uint32_t n = 0;
    const Replay::HistoricalSchema * p = Replay::HistoricalSchemas(&n);
    REQUIRE(n > 0);
    for (uint32_t i = 0; i < n; i++) {
        Replay::LogHeader h;
        h.nSchemaHash = p[i].nHash;
        Replay::SchemaDesc d;
        std::string sError;
        REQUIRE_MESSAGE(Replay::LogSchemaDesc(h, &d, &sError), sError);
        for (const Replay::DescRecord & r : d.aRecords) {
            if (r.sName != "ROOM" && r.sName != "D2RoomCollisionGridStrc") {
                continue;
            }
            INFO(r.sName);
            CHECK(std::count_if(r.aFields.begin(), r.aFields.end(), [](const Replay::DescField & f) { return f.sName == "tCoords"; }) == 1);
        }
        // The size was a POINT: its two numbers stand where they stood.
        const int nCoords = d.FindRecord("D2DrlgCoordsStrc");
        REQUIRE(nCoords >= 0);
        const std::vector<Replay::DescField> & aCoords = d.aRecords[nCoords].aFields;
        REQUIRE(aCoords.size() == 3);
        CHECK(aCoords[1].sName == "nSizeTileX");
        CHECK(aCoords[1].nOffset == 8);
        CHECK(aCoords[1].nElemSize == 4);
        CHECK(aCoords[2].sName == "nSizeTileY");
        CHECK(aCoords[2].nOffset == 12);
        CHECK(aCoords[2].nElemSize == 4);
        for (const char * szName : {"ROOM", "UNIT", "SGAMEDATA"}) {
            INFO(szName);
            CHECK(std::count_if(d.aRecords.begin(), d.aRecords.end(), [&](const Replay::DescRecord & r) { return r.sName == szName; }) == 1);
            CHECK(std::count_if(tNow.aRecords.begin(), tNow.aRecords.end(), [&](const Replay::DescRecord & r) { return r.sName == szName; }) == 1);
        }
    }
}

TEST_CASE("replay: a log of a drifted schema migrates by name and compares clean, the added field left out") {
    const Replay::Schema & S = MiniSchema();
    Replay::SchemaDesc tLog;
    std::string sError;
    REQUIRE_MESSAGE(Replay::ParseDesc(LogDescText(), &tLog, &sError), sError);
    std::vector<Replay::LogRecord> v = MakeLog();
    Replay::AbsentFields tAbsent;
    Replay::MigrateStats st;
    REQUIRE_MESSAGE(Replay::Migrate(tLog, S, v, &tAbsent, &st, &sError), sError);
    INFO(st.Text());
    CHECK(st.nRecordsByName == 3);
    CHECK(st.nFieldsByPosition == 1);
    CHECK(st.nFieldsAbsent == 1);
    CHECK(st.nFieldsLogOnly == 1);
    CHECK(st.bRenumbered);
    CHECK(tAbsent[0][2] == 1);  // MRoot.nNew
    CHECK(tAbsent[0][1] == 0);
    CHECK(HasNote(st, "MRoot.nRenamedNow: matched by position to MRoot.nOldName"));
    CHECK(HasNote(st, "MRoot.nNew: not in the log"));
    CHECK(HasNote(st, "MRoot.nGone: in the log, not in this schema"));
    CHECK(HasNote(st, "MRoot.nGrow: 1 bytes in the log, 2 now"));
    CHECK(HasNote(st, "MRoot.pFirst: walked in the log, not now"));
    CHECK(HasNote(st, "MRoot.tBox: embedded now"));

    // The live objects as this schema's walk finds them: root, N1 (pList), N2 (N1's pNext).
    MNode n2 = {20, 0, nullptr};
    MNode n1 = {10, 0, &n2};
    MRoot root = {7, 11, 1234, -2, 0, &n2, &n1, {5, 6}};
    Replay::WalkOptions w;
    w.bPaths = true;
    Replay::Snapshot live = Replay::Take(S, &root, w);
    REQUIRE(live.aObjects.size() == 3);

    Replay::Reader r(v[0].aPayload);
    CHECK(r.U32() == 10);
    std::vector<Replay::Object> aObjects;
    ReadTable(r, &aObjects);
    REQUIRE(aObjects.size() == 3);  // the box is embedded now: its object is dropped
    CHECK(aObjects[0].nRecord == 0);
    CHECK(aObjects[1].nRecord == 1);
    CHECK(aObjects[2].nRecord == 1);
    std::vector<std::vector<uint8_t>> aBlobs(3);
    for (auto & a : aBlobs) {
        const uint32_t n = r.U32();
        const uint8_t * p = r.Raw(n);
        a.assign(p, p + (p ? n : 0));
    }
    CHECK_FALSE(r.Bad());
    CHECK(aBlobs[1] == live.aBlobs[1]);
    CHECK(aBlobs[2] == live.aBlobs[2]);

    Replay::CompareOptions o;
    o.pAbsent = &tAbsent;
    Replay::CompareResult c = Replay::Compare(S, aObjects, aBlobs, live, o);
    INFO(Replay::FormatReport(c, 10, 20));
    CHECK(c.nFields == 0);
    CHECK_FALSE(c.bShape);
    CHECK(c.nAbsent == 1);
    // Without the absent list the added field is a mismatch.
    Replay::CompareResult c2 = Replay::Compare(S, aObjects, aBlobs, live, Replay::CompareOptions());
    CHECK(c2.nFields == 1);

    // The delta of frame 11 names N1 by its new ID.
    Replay::Reader d(v[1].aPayload);
    CHECK(d.U32() == 11);
    CHECK(d.U8() == 0);
    REQUIRE(d.U32() == 1);
    CHECK(d.U32() == 1);
    const uint32_t nLen = d.U32();
    const uint8_t * p = d.Raw(nLen);
    REQUIRE(p);
    n1.nValue = 12;
    live = Replay::Take(S, &root, w);
    CHECK(std::vector<uint8_t>(p, p + nLen) == live.aBlobs[1]);
}

TEST_CASE("replay: a log of this schema walked again keeps its numbering") {
    // The same log, described as this tree describes the mini schema: nothing to rename, and the
    // walk's numbering, forced, is the log's own.
    const Replay::Schema & S = MiniSchema();
    MNode n2 = {20, 0, nullptr};
    MNode n1 = {10, 0, &n2};
    MRoot root = {7, 11, 1234, -2, 0, &n2, &n1, {5, 6}};
    const Replay::Snapshot live = Replay::Take(S, &root);
    Replay::Bytes z;
    z.U32(1);
    z.U32((uint32_t)live.aObjects.size());
    for (const Replay::Object & o : live.aObjects) {
        z.U16(o.nRecord);
        z.U32(o.nCount);
        z.U32(o.nCapacity);
        z.U32(o.nParent);
        z.U32(o.nParentOffset);
    }
    for (const auto & a : live.aBlobs) {
        z.U32((uint32_t)a.size());
        z.Raw(a.data(), a.size());
    }
    std::vector<Replay::LogRecord> v{Replay::LogRecord{Replay::Tag::FrameZero, z.a}};
    const std::vector<uint8_t> aBefore = v[0].aPayload;
    // A description that differs only in pFirst's walk: the root's pFirst a link to N2, which the
    // log, recorded with that schema, would have found first. Here the log is this schema's, so
    // the order must come out unchanged when nothing but a non-walked label differs.
    Replay::SchemaDesc d = Replay::Describe(S, false);
    d.nHash = 0x9999;
    d.aRecords[1].aFields[1].eLabel = Label::Unread;  // MNode.nPad: a label the walk ignores
    Replay::AbsentFields tAbsent;
    Replay::MigrateStats st;
    std::string sError;
    REQUIRE_MESSAGE(Replay::Migrate(d, S, v, &tAbsent, &st, &sError), sError);
    CHECK_FALSE(st.bRenumbered);
    CHECK(v[0].aPayload == aBefore);
    CHECK(st.nFieldsAbsent == 0);
    // pFirst walked in the description: the objects are numbered by this schema's walk, which is
    // the order they already have.
    d.aRecords[0].aFields[5].eLabel = Label::Link;
    Replay::MigrateStats st2;
    REQUIRE_MESSAGE(Replay::Migrate(d, S, v, &tAbsent, &st2, &sError), sError);
    CHECK(st2.bRenumbered);
    CHECK(v[0].aPayload == aBefore);
}
