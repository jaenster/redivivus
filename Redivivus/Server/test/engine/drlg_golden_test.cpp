// Redivivus' own code, not recovered from any Blizzard binary.
//
// Map generation against the 1.14d engine (cases of redivivus_engine_test, engine_test.h).
//
// The golden data is a dump of the retail engine (docs/drlg.md, "The oracle"): per seed, the
// dump set the game's map seed, then per act freed the act, made it again with InitDrlgAct and
// generated every level of the act in level order (GetLevelAndAlloc, then InitLevel when the
// level had no rooms yet). Each level was written as one JSON line from a hook on
// DRLG_ApplyRoomExStateFlags, which InitLevel calls once the level is laid out: the level, and per
// room its coordinates, seed, types, flags, DS1 selection (LvlPrest row and picked file, or the
// maze sub-theme), the near rooms DefineRoomsNear finds (as indices into the level's room list)
// and the number of orthogonal links; for a wilderness level also the vertex chain of each road.
//
// The cases do the same through the tree, on a game made as the realm makes one, write each level
// as the same JSON line, byte for byte, and compare.
//
//   RD_DRLG_GOLDEN=<file>      drlg.golden: per seed and level, the hash of the engine's line
//                              (ctest passes it; drlg_golden.py writes it from a dump)
//   RD_DRLG_JSONL=<file>       compare with an engine dump instead (cross100_roads.jsonl, or the
//                              decompressed cross1000_roads.jsonl for the long run): every seed
//                              in it, and a difference is named down to the room and field
//   RD_DRLG_SEEDS=<n>          only the first n seeds of either file
//   RD_DRLG_OUT=<file>         also write this run's lines there, in the dump's format
#include "Source/globals/globals.h"
#include "Source/D2Client/Game/Game/SGAMEDATA.h"
#include "Source/D2Common/D2Common.h"
#include "Source/D2Common/D2RoomExStrc.h"
#include "Source/D2Common/Drlg/D2DrlgStrc.h"
#include "Source/D2Common/Drlg/D2DrlgActStrc.h"
#include "Source/D2Common/Drlg/D2DrlgVertexStrc.h"
#include "Source/D2Common/Drlg/Drlg.h"
#include "Source/D2Common/Drlg/DrlgRoom.h"
#include "Source/D2Common/Dungeon/Dungeon.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <map>
#include <string>
#include <vector>

namespace {

namespace Dungeon = D2Common::DUNGEON::Dungeon;
namespace Drlg = D2Common::Drlg;

using EngineTest::HostPath;

// The caps of the dump's writer (srvtrace.zig): rooms per level, near rooms written per room,
// orthogonal links counted per room, vertices per road.
constexpr int kRoomCap = 4096;
constexpr int kNearCap = 64;
constexpr int kOrthCap = 256;
constexpr int kVertexCap = 4096;

uint64_t Fnv1a64(const std::string & s) {
    uint64_t h = 0xcbf29ce484222325ull;
    for (unsigned char c : s) {
        h = (h ^ c) * 0x100000001b3ull;
    }
    return h;
}

// ---------------------------------------------------------------------------------------
// One level as the dump wrote it.
// ---------------------------------------------------------------------------------------

struct Line {
    std::string s;
    void Key(const char * szKey, bool bFirst = false) {
        if (!bFirst) {
            s += ',';
        }
        s += '"';
        s += szKey;
        s += "\":";
    }
    void Int(const char * szKey, int32_t n, bool bFirst = false) {
        Key(szKey, bFirst);
        s += std::to_string(n);
    }
    void UInt(const char * szKey, uint32_t n) {
        Key(szKey);
        s += std::to_string(n);
    }
};

// DefineRoomsNear's list for pRoomEx: the rooms of its level within 6 tiles, in the order its
// bubble pass (ReorderNearRoomList) leaves them. The dump called the engine's DefineRoomsNear on
// every room; in the tree both are file-static in DrlgRoom.cpp, so this follows them with the
// distance test they use (DRLGCOORDS_IsWithinDistance).
std::vector<D2RoomExStrc *> NearRooms(D2RoomExStrc * pRoomEx) {
    std::vector<D2RoomExStrc *> aNear;
    for (D2RoomExStrc * p = pRoomEx->pLevel->pRoomExFirst; p; p = p->pRoomExNext) {
        int nX;
        int nY;
        if (!D2Common::Drlg::DrlgRoom::DRLGCOORDS_IsWithinDistance(&pRoomEx->sCoords, &p->sCoords, 6, &nX, &nY)) {
            aNear.push_back(p);
        }
    }
    const int n = (int)aNear.size();
    for (int nPass = n - 1; nPass > 0; nPass--) {
        for (int i = 0; i < n - 1; i++) {
            D2RoomExStrc * pNext = aNear[i + 1];
            D2RoomExStrc * pCur = aNear[i];
            if (pCur->sCoords.WorldPosition.x >= pNext->sCoords.WorldSize.x + pNext->sCoords.WorldPosition.x ||
                pCur->sCoords.WorldPosition.y >= pNext->sCoords.WorldSize.y + pNext->sCoords.WorldPosition.y) {
                aNear[i] = pNext;
                aNear[i + 1] = pCur;
            }
        }
    }
    return aNear;
}

int RoomIndex(D2DrlgLevelStrc * pLevel, D2RoomExStrc * pTarget) {
    int i = 0;
    for (D2RoomExStrc * p = pLevel->pRoomExFirst; p && i < kRoomCap; p = p->pRoomExNext, i++) {
        if (p == pTarget) {
            return i;
        }
    }
    return -1;
}

std::string LevelLine(D2DrlgLevelStrc * pLevel) {
    Line l;
    l.s.reserve(1 << 16);
    l.s += "{\"evt\":\"drlg_level\"";
    l.Int("levelId", pLevel->eD2LevelId);
    l.Int("drlgType", pLevel->eDrlgType);
    // The level's first seed: InitLevel seeds it from dwStartSeed plus the level id.
    l.UInt("seed", pLevel->pDrlg->dwStartSeed + (uint32_t)pLevel->eD2LevelId);
    l.Int("roomCount", pLevel->nRoomExCount);
    l.Key("coords");
    l.s += '{';
    l.Int("x", pLevel->sCoordinatesAndSize.WorldPosition.x, true);
    l.Int("y", pLevel->sCoordinatesAndSize.WorldPosition.y);
    l.Int("w", pLevel->sCoordinatesAndSize.WorldSize.x);
    l.Int("h", pLevel->sCoordinatesAndSize.WorldSize.y);
    l.s += '}';
    l.Key("rooms");
    l.s += '[';
    int nIndex = 0;
    for (D2RoomExStrc * pRoomEx = pLevel->pRoomExFirst; pRoomEx && nIndex < kRoomCap; pRoomEx = pRoomEx->pRoomExNext, nIndex++) {
        if (nIndex) {
            l.s += ',';
        }
        l.s += '{';
        l.Int("x", pRoomEx->sCoords.WorldPosition.x, true);
        l.Int("y", pRoomEx->sCoords.WorldPosition.y);
        l.Int("w", pRoomEx->sCoords.WorldSize.x);
        l.Int("h", pRoomEx->sCoords.WorldSize.y);
        l.UInt("seed", pRoomEx->sSeed.nSeedLow);
        // The dump's "nType" is the dword at 0x10: the activation counts awRoomsInList[2] and [3].
        l.Int("nType", (int32_t)((uint32_t)pRoomEx->awRoomsInList[2] | (uint32_t)pRoomEx->awRoomsInList[3] << 16));
        l.Int("nPresetType", pRoomEx->nPresetType);
        l.Int("flags", pRoomEx->eRoomExFlags);
        // The dump ran before DRLG_ApplyRoomExStateFlags, which sets bit 0 of the rooms the
        // level's state flags name; InitLevel has run it here, so take that bit back out.
        int32_t nOtherFlags = pRoomEx->dwOtherFlags;
        if (pLevel->pRoomExStateFlags && pLevel->pRoomExStateFlags[nIndex]) {
            nOtherFlags &= ~1;
        }
        l.Int("oflags", nOtherFlags);
        l.Int("dt1mask", pRoomEx->nDT1Mask);
        if (pRoomEx->nPresetType == 2 && pRoomEx->pRoomExData.pRoomExDataPreset) {
            const D2DrlgPresetRoomStrc * pData = pRoomEx->pRoomExData.pRoomExDataPreset;
            l.Int("def", pData->nLevelPrest);
            // The dump read the fourth dword, where DRLGROOMEX_AllocRoomExTypePreset stores the
            // picked file (the tree names that slot nFlags).
            l.Int("pickedFile", (int32_t)pData->nFlags);
        } else if (pRoomEx->nPresetType == 1 && pRoomEx->pRoomExData.pRoomExDataOutdoorRoom) {
            const D2DrlgOutdoorRoomStrc * pData = pRoomEx->pRoomExData.pRoomExDataOutdoorRoom;
            l.Int("subType", pData->nSubType);
            l.Int("subTheme", pData->nSubTheme);
            l.Int("subThemePicked", pData->nSubThemePicked);
        }
        const std::vector<D2RoomExStrc *> aNear = NearRooms(pRoomEx);
        l.Int("near", (int32_t)aNear.size());
        if (!aNear.empty()) {
            l.Key("adj");
            l.s += '[';
            for (int i = 0; i < (int)aNear.size() && i < kNearCap; i++) {
                if (i) {
                    l.s += ',';
                }
                l.s += std::to_string(RoomIndex(pLevel, aNear[i]));
            }
            l.s += ']';
        }
        int nOrth = 0;
        for (D2DrlgOrthStrc * pOrth = pRoomEx->pOrth; pOrth && nOrth < kOrthCap; pOrth = pOrth->pNext) {
            nOrth++;
        }
        l.Int("orth", nOrth);
        l.s += '}';
    }
    l.s += ']';
    if (pLevel->eDrlgType == 3 && pLevel->pDrlgLevelData.pDrlgLevelOutdoorsData) {
        const D2DrlgLevelDataWildernessLevel * pData = pLevel->pDrlgLevelData.pDrlgLevelOutdoorsData;
        l.Key("roads");
        l.s += '[';
        bool bFirst = true;
        for (int nExit = 0; nExit < 6; nExit++) {
            const D2DrlgVertexStrc * pVertex = pData->pAdjacentVertices[nExit];
            if (!pVertex) {
                continue;
            }
            if (!bFirst) {
                l.s += ',';
            }
            bFirst = false;
            l.s += '{';
            l.Int("exit", nExit, true);
            l.Key("v");
            l.s += '[';
            for (int i = 0; pVertex && i < kVertexCap; pVertex = pVertex->pNext, i++) {
                if (i) {
                    l.s += ',';
                }
                l.s += '{';
                l.Int("x", pVertex->nPosX, true);
                l.Int("y", pVertex->nPosY);
                l.s += '}';
            }
            l.s += "]}";
        }
        l.s += ']';
    }
    l.s += '}';
    return l.s;
}

// ---------------------------------------------------------------------------------------
// One seed, as the dump generated it.
// ---------------------------------------------------------------------------------------

// The levels of an act: from its town up to the next act's town, or to the end of Levels.txt.
void ActLevelRange(uint8_t nAct, int & nLo, int & nHi) {
    nLo = Dungeon::GetTownLevelIdFromActNo(nAct);
    nHi = nAct < 4 ? (int)Dungeon::GetTownLevelIdFromActNo(nAct + 1) - 1
                   : D2Common::ITEMS::Items::sgptDataTable->nTxtLevelsSize - 1;
}

// Every level of the act that has rooms and has not been written yet. A level InitLevel made
// while it made another is written once the outer call returns.
void TakeNewLevels(D2DrlgStrc * pDrlg, std::map<int, std::string> & tLines) {
    for (D2DrlgLevelStrc * pLevel = pDrlg->pLevel; pLevel; pLevel = pLevel->pLevelNext) {
        if (pLevel->pRoomExFirst && !tLines.count(pLevel->eD2LevelId)) {
            tLines[pLevel->eD2LevelId] = LevelLine(pLevel);
        }
    }
}

// The game's map seed is nSeed; every act is made again and every level generated. Returns the
// lines by level id.
std::map<int, std::string> GenerateSeed(::SGAMEDATA * pGame, uint32_t nSeed) {
    std::map<int, std::string> tLines;
    pGame->pInitSeed.nSeedLow = nSeed;
    for (uint8_t nAct = 0; nAct < 5; nAct++) {
        if (pGame->pAct[nAct]) {
            Dungeon::FreeAct(pGame->pAct[nAct]);
            pGame->pAct[nAct] = nullptr;
        }
        // InitDrlgAct (D2Game Level.cpp), less the quest state it also sets.
        D2DrlgActStrc * pAct = Dungeon::AllocAct(nAct, pGame->pInitSeed.nSeedLow, FALSE, pGame, pGame->nDifficulty,
            pGame->pMemoryPool, Dungeon::GetTownLevelIdFromActNo(nAct), nullptr, nullptr);
        pGame->pAct[nAct] = pAct;
        D2DrlgStrc * pDrlg = pAct->pDrlg;
        TakeNewLevels(pDrlg, tLines);
        int nLo;
        int nHi;
        ActLevelRange(nAct, nLo, nHi);
        for (int nLevel = nLo; nLevel <= nHi; nLevel++) {
            D2DrlgLevelStrc * pLevel = Drlg::GetLevelAndAlloc(pDrlg, nLevel);
            if (pLevel && !pLevel->pRoomExFirst) {
                Drlg::InitLevel(pLevel);
                TakeNewLevels(pDrlg, tLines);
            }
        }
    }
    return tLines;
}

void FreeActs(::SGAMEDATA * pGame) {
    for (int nAct = 0; nAct < 5; nAct++) {
        if (pGame->pAct[nAct]) {
            Dungeon::FreeAct(pGame->pAct[nAct]);
            pGame->pAct[nAct] = nullptr;
        }
    }
}

::SGAMEDATA * DrlgGame() {
    static ::SGAMEDATA * pGame = EngineTest::CreateGame("drlg", 0, true, 1);
    return pGame;
}

// ---------------------------------------------------------------------------------------
// The golden side.
// ---------------------------------------------------------------------------------------

struct GoldenSeed {
    uint32_t nSeed = 0;
    std::map<int, uint64_t> tHashes;      // drlg.golden
    std::map<int, std::string> tLines;    // an engine dump
};

const char kSeedLine[] = "{\"evt\":\"drlg_seed\"";
const char kLevelLine[] = "{\"evt\":\"drlg_level\"";

bool StartsWith(const std::string & s, const char * szPrefix) {
    return s.compare(0, strlen(szPrefix), szPrefix) == 0;
}

int LevelIdOf(const std::string & s) {
    const size_t i = s.find("\"levelId\":");
    return i == std::string::npos ? -1 : atoi(s.c_str() + i + 10);
}

bool ReadLine(FILE * f, std::string & s) {
    s.clear();
    char aBuf[65536];
    while (fgets(aBuf, sizeof(aBuf), f)) {
        s += aBuf;
        if (!s.empty() && s.back() == '\n') {
            break;
        }
    }
    while (!s.empty() && (s.back() == '\n' || s.back() == '\r')) {
        s.pop_back();
    }
    return !s.empty() || !feof(f);
}

// Seeds of drlg.golden.
std::vector<GoldenSeed> ReadGolden(const char * szPath, size_t nMaxSeeds) {
    std::vector<GoldenSeed> aSeeds;
    FILE * f = fopen(HostPath(szPath).c_str(), "r");
    if (!f) {
        return aSeeds;
    }
    std::string s;
    while (ReadLine(f, s)) {
        if (s.empty() || s[0] == '#') {
            continue;
        }
        if (s.compare(0, 5, "seed ") == 0) {
            if (aSeeds.size() == nMaxSeeds) {
                break;
            }
            aSeeds.emplace_back();
            aSeeds.back().nSeed = (uint32_t)strtoul(s.c_str() + 5, nullptr, 10);
        } else if (!aSeeds.empty()) {
            char * pEnd = nullptr;
            const int nLevel = (int)strtol(s.c_str(), &pEnd, 10);
            aSeeds.back().tHashes[nLevel] = strtoull(pEnd, nullptr, 16);
        }
    }
    fclose(f);
    return aSeeds;
}

// The next seed of an engine dump, as drlg_golden.py reads it: a level line before the first
// seed line belongs to that seed, and a seed's first line for a level counts.
struct DumpReader {
    FILE * f = nullptr;
    std::string sPending;
    std::vector<std::string> aEarly;

    bool Next(GoldenSeed & tSeed) {
        std::string s;
        if (sPending.empty()) {
            while (ReadLine(f, s)) {
                if (StartsWith(s, kSeedLine)) {
                    sPending = s;
                    break;
                }
                if (StartsWith(s, kLevelLine)) {
                    aEarly.push_back(s);
                }
            }
            if (sPending.empty()) {
                return false;
            }
        }
        tSeed = GoldenSeed();
        tSeed.nSeed = (uint32_t)strtoul(sPending.c_str() + sPending.find("\"seed\":") + 7, nullptr, 10);
        sPending.clear();
        for (std::string & sEarly : aEarly) {
            tSeed.tLines.emplace(LevelIdOf(sEarly), std::move(sEarly));
        }
        aEarly.clear();
        while (ReadLine(f, s)) {
            if (StartsWith(s, kSeedLine)) {
                sPending = s;
                break;
            }
            if (StartsWith(s, kLevelLine)) {
                tSeed.tLines.emplace(LevelIdOf(s), s);
            }
        }
        return true;
    }
};

// Where two lines of one level part: the room (or road) and the field, with both values.
std::string Explain(const std::string & sWant, const std::string & sGot) {
    size_t p = 0;
    while (p < sWant.size() && p < sGot.size() && sWant[p] == sGot[p]) {
        p++;
    }
    const size_t nRooms = sWant.find("\"rooms\":[");
    const size_t nRoads = sWant.find("\"roads\":[");
    std::string sWhere = "level";
    auto Count = [&](const char * szNeedle, size_t nFrom) {
        int n = -1;
        for (size_t i = sWant.find(szNeedle, nFrom); i != std::string::npos && i < p; i = sWant.find(szNeedle, i + 1)) {
            n++;
        }
        return n;
    };
    if (nRoads != std::string::npos && p > nRoads) {
        sWhere = "road " + std::to_string(Count("{\"exit\":", nRoads)) + " vertex " +
                 std::to_string(Count("{\"x\":", sWant.rfind("\"v\":[", p)));
    } else if (nRooms != std::string::npos && p > nRooms) {
        sWhere = "room " + std::to_string(Count("{\"x\":", nRooms));
    }
    // The field: the last key that starts before the difference.
    std::string sField = "?";
    const size_t nColon = sWant.rfind("\":", p ? p - 1 : 0);
    if (nColon != std::string::npos) {
        const size_t nQuote = sWant.rfind('"', nColon - 1);
        if (nQuote != std::string::npos) {
            sField = sWant.substr(nQuote + 1, nColon - nQuote - 1);
        }
    }
    auto Value = [&](const std::string & s) {
        size_t b = s.rfind("\":", p ? p - 1 : 0);
        b = b == std::string::npos ? p : b + 2;
        size_t e = b;
        int nDepth = 0;
        while (e < s.size()) {
            const char c = s[e];
            if (c == '[' || c == '{') {
                nDepth++;
            } else if (c == ']' || c == '}') {
                if (nDepth-- == 0) {
                    break;
                }
            } else if (c == ',' && nDepth == 0) {
                break;
            }
            e++;
        }
        std::string v = s.substr(b, e - b);
        return v.size() > 160 ? v.substr(0, 160) + "..." : v;
    };
    return sWhere + ", field " + sField + ": engine " + Value(sWant) + ", tree " + Value(sGot);
}

struct Tally {
    int nSeeds = 0;
    int nLevels = 0;
    int nLevelsSame = 0;
    int nDifferent = 0;
    std::string sFirst;

    void Differ(const std::string & sWhat) {
        if (nDifferent++ == 0) {
            sFirst = sWhat;
        }
        if (nDifferent <= 20) {
            fprintf(stderr, "drlg: %s\n", sWhat.c_str());
        }
    }
};

void CompareSeed(::SGAMEDATA * pGame, const GoldenSeed & tSeed, bool bDump, FILE * fOut, Tally & tTally) {
    const std::map<int, std::string> tLines = GenerateSeed(pGame, tSeed.nSeed);
    tTally.nSeeds++;
    if (fOut) {
        fprintf(fOut, "{\"evt\":\"drlg_seed\",\"seed\":%u}\n", tSeed.nSeed);
        for (const auto & t : tLines) {
            fprintf(fOut, "%s\n", t.second.c_str());
        }
    }
    const std::string sSeed = "seed " + std::to_string(tSeed.nSeed) + " level ";
    auto Missing = [&](int nLevel, const char * szSide) {
        tTally.Differ(sSeed + std::to_string(nLevel) + ": only the " + szSide + " generated it");
    };
    if (bDump) {
        for (const auto & t : tSeed.tLines) {
            auto it = tLines.find(t.first);
            tTally.nLevels++;
            if (it == tLines.end()) {
                Missing(t.first, "engine");
            } else if (it->second == t.second) {
                tTally.nLevelsSame++;
            } else {
                tTally.Differ(sSeed + std::to_string(t.first) + ", " + Explain(t.second, it->second));
            }
        }
        for (const auto & t : tLines) {
            if (!tSeed.tLines.count(t.first)) {
                Missing(t.first, "tree");
            }
        }
    } else {
        for (const auto & t : tSeed.tHashes) {
            auto it = tLines.find(t.first);
            tTally.nLevels++;
            if (it == tLines.end()) {
                Missing(t.first, "engine");
            } else if (Fnv1a64(it->second) == t.second) {
                tTally.nLevelsSame++;
            } else {
                char aHash[32];
                snprintf(aHash, sizeof(aHash), "%016llx", (unsigned long long)Fnv1a64(it->second));
                tTally.Differ(sSeed + std::to_string(t.first) + ": hash " + aHash +
                              " (RD_DRLG_JSONL=<the engine dump> names the room and field)");
            }
        }
        for (const auto & t : tLines) {
            if (!tSeed.tHashes.count(t.first)) {
                Missing(t.first, "tree");
            }
        }
    }
}

size_t MaxSeeds() {
    const char * sz = getenv("RD_DRLG_SEEDS");
    return sz && *sz ? (size_t)strtoul(sz, nullptr, 10) : (size_t)-1;
}

}  // namespace

TEST_CASE("drlg: every level of every act generates as the 1.14d engine generated it") {
    ENGINE_TEST_REQUIRE_DATA();
    ::SGAMEDATA * pGame = DrlgGame();
    REQUIRE(pGame);

    const char * szDump = getenv("RD_DRLG_JSONL");
    const char * szGolden = getenv("RD_DRLG_GOLDEN");
    const char * szOut = getenv("RD_DRLG_OUT");
    FILE * fOut = szOut && *szOut ? fopen(HostPath(szOut).c_str(), "w") : nullptr;
    const size_t nMaxSeeds = MaxSeeds();
    Tally tTally;

    if (szDump && *szDump) {
        DumpReader tReader;
        tReader.f = fopen(HostPath(szDump).c_str(), "r");
        REQUIRE_MESSAGE(tReader.f, "cannot read RD_DRLG_JSONL ", szDump);
        GoldenSeed tSeed;
        while ((size_t)tTally.nSeeds < nMaxSeeds && tReader.Next(tSeed)) {
            CompareSeed(pGame, tSeed, true, fOut, tTally);
        }
        fclose(tReader.f);
    } else {
        if (!szGolden || !*szGolden) {
            MESSAGE("skipped: set RD_DRLG_GOLDEN (drlg.golden) or RD_DRLG_JSONL (an engine dump)");
            return;
        }
        const std::vector<GoldenSeed> aSeeds = ReadGolden(szGolden, nMaxSeeds);
        REQUIRE_MESSAGE(!aSeeds.empty(), "cannot read RD_DRLG_GOLDEN ", szGolden);
        for (const GoldenSeed & tSeed : aSeeds) {
            CompareSeed(pGame, tSeed, false, fOut, tTally);
        }
    }
    FreeActs(pGame);
    if (fOut) {
        fclose(fOut);
    }

    MESSAGE("drlg: ", tTally.nSeeds, " seeds, ", tTally.nLevelsSame, " of ", tTally.nLevels, " levels as the engine made them");
    CHECK(tTally.nSeeds > 0);
    CHECK_MESSAGE(tTally.nDifferent == 0, tTally.nDifferent, " differences; the first: ", tTally.sFirst);
}

#if REDIVIVUS_LIBD2_DRLG
#include <dlfcn.h>

#include "d2drlg.h"

namespace {

// libd2's C API, loaded from the library CMake found (REDIVIVUS_LIBD2_DRLG_LIBRARY).
struct Libd2DrlgApi {
    decltype(&d2drlg_ctx_create) create = nullptr;
    decltype(&d2drlg_ctx_destroy) destroy = nullptr;
    decltype(&d2drlg_gen_act) gen_act = nullptr;
    decltype(&d2drlg_act_free) act_free = nullptr;
    decltype(&d2drlg_act_level_count) level_count = nullptr;
    decltype(&d2drlg_act_level_id) level_id = nullptr;
    decltype(&d2drlg_act_level_drlg_type) level_drlg_type = nullptr;
    decltype(&d2drlg_act_level_origin) level_origin = nullptr;
    decltype(&d2drlg_act_level_size) level_size = nullptr;
    decltype(&d2drlg_act_rooms) rooms = nullptr;
};

bool LoadLibd2Drlg(Libd2DrlgApi & api) {
    void * pLib = dlopen(REDIVIVUS_LIBD2_DRLG_LIBRARY, RTLD_NOW | RTLD_LOCAL);
    if (!pLib) {
        MESSAGE("cannot load " << std::string(REDIVIVUS_LIBD2_DRLG_LIBRARY) << ": " << std::string(dlerror()));
        return false;
    }
    api.create = (decltype(api.create))dlsym(pLib, "d2drlg_ctx_create");
    api.destroy = (decltype(api.destroy))dlsym(pLib, "d2drlg_ctx_destroy");
    api.gen_act = (decltype(api.gen_act))dlsym(pLib, "d2drlg_gen_act");
    api.act_free = (decltype(api.act_free))dlsym(pLib, "d2drlg_act_free");
    api.level_count = (decltype(api.level_count))dlsym(pLib, "d2drlg_act_level_count");
    api.level_id = (decltype(api.level_id))dlsym(pLib, "d2drlg_act_level_id");
    api.level_drlg_type = (decltype(api.level_drlg_type))dlsym(pLib, "d2drlg_act_level_drlg_type");
    api.level_origin = (decltype(api.level_origin))dlsym(pLib, "d2drlg_act_level_origin");
    api.level_size = (decltype(api.level_size))dlsym(pLib, "d2drlg_act_level_size");
    api.rooms = (decltype(api.rooms))dlsym(pLib, "d2drlg_act_rooms");
    return api.create && api.destroy && api.gen_act && api.act_free && api.level_count && api.level_id &&
           api.level_drlg_type && api.level_origin && api.level_size && api.rooms;
}

D2DrlgLevelStrc * TreeLevel(::SGAMEDATA * pGame, int nAct, int nLevelId) {
    if (!pGame->pAct[nAct]) {
        return nullptr;
    }
    for (D2DrlgLevelStrc * pLevel = pGame->pAct[nAct]->pDrlg->pLevel; pLevel; pLevel = pLevel->pLevelNext) {
        if (pLevel->eD2LevelId == nLevelId) {
            return pLevel;
        }
    }
    return nullptr;
}

// The first field of one level where libd2 and the tree part, or empty.
std::string Libd2LevelDiff(const Libd2DrlgApi & api, D2DrlgAct * pLibAct, int nIndex, D2DrlgLevelStrc * pLevel) {
    char aBuf[256];
    if (!pLevel || !pLevel->pRoomExFirst) {
        return "the tree did not generate it";
    }
    int32_t nX = 0, nY = 0, nW = 0, nH = 0;
    api.level_origin(pLibAct, nIndex, &nX, &nY);
    api.level_size(pLibAct, nIndex, &nW, &nH);
    const D2DrlgCoordsStrc & c = pLevel->sCoordinatesAndSize;
    if (api.level_drlg_type(pLibAct, nIndex) != pLevel->eDrlgType || nX != c.WorldPosition.x || nY != c.WorldPosition.y ||
        nW != c.WorldSize.x || nH != c.WorldSize.y) {
        snprintf(aBuf, sizeof(aBuf), "level: libd2 type %d at %d,%d size %dx%d, tree type %d at %d,%d size %dx%d",
            api.level_drlg_type(pLibAct, nIndex), nX, nY, nW, nH, pLevel->eDrlgType, (int)c.WorldPosition.x,
            (int)c.WorldPosition.y, (int)c.WorldSize.x, (int)c.WorldSize.y);
        return aBuf;
    }
    std::vector<D2DrlgRoom> aRooms(kRoomCap);
    const int32_t nRooms = api.rooms(pLibAct, nIndex, aRooms.data(), kRoomCap);
    if (nRooms != pLevel->nRoomExCount) {
        snprintf(aBuf, sizeof(aBuf), "room count: libd2 %d, tree %d", nRooms, pLevel->nRoomExCount);
        return aBuf;
    }
    int i = 0;
    for (D2RoomExStrc * pRoomEx = pLevel->pRoomExFirst; pRoomEx && i < nRooms; pRoomEx = pRoomEx->pRoomExNext, i++) {
        const D2DrlgRoom & r = aRooms[i];
        int32_t nPicked = -1;
        if (pRoomEx->nPresetType == 2 && pRoomEx->pRoomExData.pRoomExDataPreset) {
            nPicked = (int32_t)pRoomEx->pRoomExData.pRoomExDataPreset->nFlags;
        } else if (pRoomEx->nPresetType == 1 && pRoomEx->pRoomExData.pRoomExDataOutdoorRoom) {
            nPicked = pRoomEx->pRoomExData.pRoomExDataOutdoorRoom->nSubThemePicked;
        }
        const int32_t nType = (int32_t)((uint32_t)pRoomEx->awRoomsInList[2] | (uint32_t)pRoomEx->awRoomsInList[3] << 16);
        const D2DrlgCoordsStrc & rc = pRoomEx->sCoords;
        if (r.x != rc.WorldPosition.x || r.y != rc.WorldPosition.y || r.w != rc.WorldSize.x || r.h != rc.WorldSize.y ||
            r.n_type != nType || r.n_preset_type != pRoomEx->nPresetType || r.picked_file != nPicked) {
            snprintf(aBuf, sizeof(aBuf),
                "room %d: libd2 %d,%d %dx%d type %d/%d picked %d, tree %d,%d %dx%d type %d/%d picked %d", i, r.x, r.y,
                r.w, r.h, r.n_type, r.n_preset_type, r.picked_file, (int)rc.WorldPosition.x, (int)rc.WorldPosition.y,
                (int)rc.WorldSize.x, (int)rc.WorldSize.y, nType, pRoomEx->nPresetType, nPicked);
            return aBuf;
        }
    }
    return std::string();
}

}  // namespace

// libd2 is the secondary. The case above holds the tree to the engine's own dump on these seeds,
// so where libd2 and the tree part, libd2 is the one that differs from 1.14d. Its differences
// are reported and do not fail the run. It compares what libd2's C API gives: each level's type,
// origin and size, and per room the rectangle, the two type fields and the picked file (or the
// picked sub-theme of a maze or outdoor room).
TEST_CASE("libd2: the clean-room map generator lays out the levels this tree lays out" * doctest::may_fail()) {
    ENGINE_TEST_REQUIRE_DATA();
    ::SGAMEDATA * pGame = DrlgGame();
    REQUIRE(pGame);
    const char * szGolden = getenv("RD_DRLG_GOLDEN");
    if (!szGolden || !*szGolden) {
        MESSAGE("skipped: set RD_DRLG_GOLDEN (drlg.golden) for its seeds");
        return;
    }
    const std::vector<GoldenSeed> aSeeds = ReadGolden(szGolden, MaxSeeds());
    REQUIRE(!aSeeds.empty());
    Libd2DrlgApi api;
    REQUIRE(LoadLibd2Drlg(api));
    D2DrlgCtx * pCtx = api.create();
    REQUIRE_MESSAGE(pCtx, "d2drlg_ctx_create failed");

    int nLevels = 0;
    int nDiffering = 0;
    std::string sFirst;
    for (const GoldenSeed & tSeed : aSeeds) {
        GenerateSeed(pGame, tSeed.nSeed);
        for (int nAct = 0; nAct < 5; nAct++) {
            D2DrlgAct * pLibAct = api.gen_act(pCtx, tSeed.nSeed, pGame->nDifficulty, nAct);
            if (!pLibAct) {
                nDiffering++;
                continue;
            }
            const int nCount = api.level_count(pLibAct);
            for (int i = 0; i < nCount; i++) {
                const int nLevelId = api.level_id(pLibAct, i);
                nLevels++;
                const std::string sDiff = Libd2LevelDiff(api, pLibAct, i, TreeLevel(pGame, nAct, nLevelId));
                if (!sDiff.empty()) {
                    const std::string sWhat = "seed " + std::to_string(tSeed.nSeed) + " level " + std::to_string(nLevelId) + ", " + sDiff;
                    if (nDiffering++ == 0) {
                        sFirst = sWhat;
                    }
                    if (nDiffering <= 10) {
                        fprintf(stderr, "libd2 drlg: %s\n", sWhat.c_str());
                    }
                }
            }
            api.act_free(pLibAct);
        }
    }
    FreeActs(pGame);
    api.destroy(pCtx);
    MESSAGE("libd2 drlg: ", aSeeds.size(), " seeds, ", nLevels - nDiffering, " of ", nLevels, " levels as the tree lays them out");
    CHECK_MESSAGE(nDiffering == 0, nDiffering, " levels differ; the first: ", sFirst);
}
#endif
