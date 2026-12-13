// Redivivus' own code, not recovered from any Blizzard binary.
//
// The level placement callbacks of Drlg/OutPlace.cpp and Drlg/Drlg.cpp called on a placement of the
// case's own: the directions the real act layouts never reach (second and third tries, the
// two-direction and mirrored variants), the overlap checks of the one-level lists, and the Act IV
// level lists as 1.14d holds them. Those lists are packed records holding a function pointer, so on
// 64-bit every record is 20 bytes and every other pointer sits off its 8-byte boundary (the arm64
// "pointer not aligned" link warning); the cases call through them to show they still read right.
#include "Source/globals/globals.h"
#include "Source/D2Common/D2Common.h"
#include "Source/D2Common/DataTbls/LvlTbls.h"
#include "Source/D2Common/Drlg/Drlg.h"
#include "Source/D2Common/Drlg/OutPlace.data.h"
#include "Source/D2Common/Drlg/OutPlace.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <stddef.h>
#include <stdint.h>
#include <string.h>

namespace c6outplace {

namespace Drlg = D2Common::Drlg;

// D2_SeedRoll as 1.14d inlines it (e.g. 00676c00): low * 0x6AC690C5 + high, the new low is the roll.
inline uint32_t Roll(uint32_t nLow, uint32_t nHigh, uint32_t * pHigh) {
    const uint64_t v = (uint64_t)nLow * 0x6AC690C5ull + nHigh;
    if (pHigh) {
        *pHigh = (uint32_t)(v >> 32);
    }
    return (uint32_t)v;
}

// A seed whose next roll has the wanted low bit.
inline void SeedWithBit(D2DrlgLevelPlacementStrc * p, uint32_t nBit) {
    for (uint32_t nLow = 1;; ++nLow) {
        if ((Roll(nLow, 7, nullptr) & 1) == nBit) {
            p->sSeed.nSeedLow = nLow;
            p->sSeed.nSeedHigh = 7;
            return;
        }
    }
}

// A placement as sParseLevelData starts one: every direction and step at -1.
inline void Reset(D2DrlgLevelPlacementStrc * p, D2DrlgLevelDataList * pList, int nNode) {
    memset(p, 0, sizeof(*p));
    for (int i = 0; i < 15; ++i) {
        p->aCurrentDir[i] = -1;
        p->aInitialDir[i] = -1;
        p->aStepCounter[i] = -1;
        p->aFlipState[i] = -1;
    }
    p->pLevelData = pList;
    p->nCurrentNode = nNode;
}

inline void SetCoords(D2DrlgCoordsStrc * c, int nX, int nY, int nW, int nH) {
    c->WorldPosition.x = nX;
    c->WorldPosition.y = nY;
    c->WorldSize.x = nW;
    c->WorldSize.y = nH;
}

// A list of the case's own: node 0, then nodes that follow node 0.
inline void ChainList(D2DrlgLevelDataList * pList) {
    memset(pList, 0, sizeof(*pList));
    for (int i = 0; i < 4; ++i) {
        pList->aEntry[i].neD2LevelId = (eD2LevelId)(i + 1);
        pList->aEntry[i].nNodeLevelEntryIdPrev = i == 0 ? -1 : 0;
        pList->aEntry[i].nNodeLevelEntryIdNext = -1;
    }
}

struct Want {
    fpLevelDataEntry pfn;
    int nLevel;
    int nPrev;
    int nNext;
};

void CheckList(D2DrlgLevelDataList & tList, const Want * pWant, int nWant) {
    for (int i = 0; i < nWant; ++i) {
        CAPTURE(i);
        CHECK(tList.aEntry[i].nfpLevelDataEntry == pWant[i].pfn);
        CHECK((int)tList.aEntry[i].neD2LevelId == pWant[i].nLevel);
        CHECK(tList.aEntry[i].nNodeLevelEntryIdPrev == pWant[i].nPrev);
        CHECK(tList.aEntry[i].nNodeLevelEntryIdNext == pWant[i].nNext);
    }
}

}  // namespace c6outplace

using namespace c6outplace;

TEST_CASE("d2common: c6 drlg the Act IV level lists hold 1.14d's entries and run through their pointers") {
    // Packed: the record is the pointer and three ints, nothing between, on every target.
    CHECK(sizeof(D2DrlgLevelDataEntry) == sizeof(void *) + 12);
    CHECK(offsetof(D2DrlgLevelDataEntry, neD2LevelId) == sizeof(void *));
    CHECK(sizeof(D2DrlgLevelDataList) == 15 * sizeof(D2DrlgLevelDataEntry));
    CHECK(sizeof(D2DrlgCoordsStrc) == 16);

    // 1.14d 006f0c00 (ACT4_D2DrlgLevelData1), 16-byte records: 006760f0 LDE1 / 103 / -1 / -1,
    // 00676c00 Adjacent4DirMirrored / 104 / 0 / -1, 00676150 LDE2 / 105 / 1 / -1, LDE2 / 106 / 2 / -1,
    // then a null record 0 / 0 / -1 / -1.
    const Want aAct4[5] = {
        {&Drlg::LDE1, 103, -1, -1},
        {&Drlg::Adjacent4DirMirrored, 104, 0, -1},
        {&Drlg::LDE2, 105, 1, -1},
        {&Drlg::LDE2, 106, 2, -1},
        {nullptr, 0, -1, -1},
    };
    CheckList(ACT4_D2DrlgLevelData1, aAct4, 5);
    // 006f0cf0 (ACT4_D2DrlgLevelData2): LDE1 / 108 (Chaos Sanctuary), then the null record.
    const Want aAct4b[2] = {{&Drlg::LDE1, 108, -1, -1}, {nullptr, 0, -1, -1}};
    CheckList(ACT4_D2DrlgLevelData2, aAct4b, 2);
    // 006f0a20 (ACT2_D2DrlgLevelData2): LDE1 / 46 (Canyon of the Magi), then the null record.
    const Want aAct2b[2] = {{&Drlg::LDE1, 46, -1, -1}, {nullptr, 0, -1, -1}};
    CheckList(ACT2_D2DrlgLevelData2, aAct2b, 2);

    // Called through the table: record 1 (20 bytes in on 64-bit) places the Outer Steppes east of
    // the fortress, mirrored or not by the roll's low bit (00676c00, direction 3): odd puts its bottom
    // 8 below the fortress's bottom, even puts its top 8 above the fortress's top.
    for (uint32_t nBit = 0; nBit < 2; ++nBit) {
        CAPTURE(nBit);
        D2DrlgLevelPlacementStrc t;
        Reset(&t, &ACT4_D2DrlgLevelData1, 1);
        SeedWithBit(&t, nBit);
        SetCoords(&t.aCoordsAndSize[0], 100, 200, 56, 40);
        SetCoords(&t.aCoordsAndSize[1], 0, 0, 80, 64);
        REQUIRE(ACT4_D2DrlgLevelData1.aEntry[1].nfpLevelDataEntry(&t) == 1);
        CHECK(t.aInitialDir[1] == 3);
        CHECK(t.aCurrentDir[1] == 3);
        CHECK(t.aCoordsAndSize[1].WorldPosition.x == 156);
        CHECK(t.aCoordsAndSize[1].WorldPosition.y == (nBit ? 40 - 64 + 8 + 200 : 200 - 8));
    }
}

TEST_CASE("d2common: c6 drlg LDE1 through the Chaos Sanctuary record puts it at its levels.txt offset") {
    ENGINE_TEST_REQUIRE_DATA();
    D2DrlgLevelPlacementStrc t;
    Reset(&t, &ACT4_D2DrlgLevelData2, 0);
    t.neD2LevelId = LEVEL_ChaosSanctuary;
    REQUIRE(ACT4_D2DrlgLevelData2.aEntry[0].nfpLevelDataEntry(&t) == 1);
    D2LevelDefsTxt * pDefs = D2Common::DATATBLS::LvlTbls::LevelDefsGetLine(LEVEL_ChaosSanctuary);
    CHECK(t.aCoordsAndSize[0].WorldPosition.x == (int)pDefs->OffsetX);
    CHECK(t.aCoordsAndSize[0].WorldPosition.y == (int)pDefs->OffsetY);
}

TEST_CASE("d2common: c6 drlg the two-direction placement tries west then north or north then west, then gives up") {
    D2DrlgLevelDataList tList;
    ChainList(&tList);
    for (uint32_t nBit = 0; nBit < 2; ++nBit) {
        CAPTURE(nBit);
        D2DrlgLevelPlacementStrc t;
        Reset(&t, &tList, 1);
        SeedWithBit(&t, nBit);
        SetCoords(&t.aCoordsAndSize[0], 1000, 2000, 64, 48);
        SetCoords(&t.aCoordsAndSize[1], 0, 0, 40, 30);
        // 006769a0: the first try is direction (bit + 1).
        REQUIRE(Drlg::Adjacent2DirRandom(&t) == 1);
        const int nFirst = (int)nBit + 1;
        CHECK(t.aInitialDir[1] == nFirst);
        for (int nTry = 0; nTry < 2; ++nTry) {
            CAPTURE(nTry);
            const int nDir = nTry == 0 ? nFirst : 3 - nFirst;
            CHECK(t.aCurrentDir[1] == nDir);
            if (nDir == 1) {
                // west, tops aligned
                CHECK(t.aCoordsAndSize[1].WorldPosition.x == 1000 - 40);
                CHECK(t.aCoordsAndSize[1].WorldPosition.y == 2000);
            } else {
                // north, lefts aligned
                CHECK(t.aCoordsAndSize[1].WorldPosition.x == 1000);
                CHECK(t.aCoordsAndSize[1].WorldPosition.y == 2000 - 30);
            }
            if (nTry == 0) {
                REQUIRE(Drlg::Adjacent2DirRandom(&t) == 1);
            }
        }
        // Both tried: the third call reports the node exhausted and leaves the direction.
        CHECK(Drlg::Adjacent2DirRandom(&t) == 0);
        CHECK(t.aCurrentDir[1] == 3 - nFirst);
    }
}

TEST_CASE("d2common: c6 drlg the oriented table placement flips once with the 1.14d offsets, then gives up") {
    D2DrlgLevelDataList tList;
    ChainList(&tList);
    // 1.14d gnDrlgLevelGenerationState (006f1f7c): {0,-160}, {-96,-64}, {-64,-96}, {-160,0}, indexed by
    // this node's orientation plus twice the previous node's.
    const int aOffsets[4][2] = {{0, -160}, {-96, -64}, {-64, -96}, {-160, 0}};
    for (int nPrevDir = 0; nPrevDir < 2; ++nPrevDir) {
        for (uint32_t nBit = 0; nBit < 2; ++nBit) {
            CAPTURE(nPrevDir);
            CAPTURE(nBit);
            D2DrlgLevelPlacementStrc t;
            Reset(&t, &tList, 2);
            SeedWithBit(&t, nBit);
            t.aCurrentDir[0] = nPrevDir;
            SetCoords(&t.aCoordsAndSize[0], 500, 700, 64, 160);
            // 0067d980: orientation 0 is 0x40 x 0xa0, 1 is 0xa0 x 0x40.
            for (int nTry = 0; nTry < 2; ++nTry) {
                CAPTURE(nTry);
                REQUIRE(Drlg::OrientedTableLookup(&t) == 1);
                const int nDir = nTry == 0 ? (int)nBit : 1 - (int)nBit;
                CHECK(t.aInitialDir[2] == (int)nBit);
                CHECK(t.aCurrentDir[2] == nDir);
                CHECK(t.aCoordsAndSize[2].WorldSize.x == (nDir ? 0xa0 : 0x40));
                CHECK(t.aCoordsAndSize[2].WorldSize.y == (nDir ? 0x40 : 0xa0));
                const int nRow = nDir + nPrevDir * 2;
                CHECK(t.aCoordsAndSize[2].WorldPosition.x == 500 + aOffsets[nRow][0]);
                CHECK(t.aCoordsAndSize[2].WorldPosition.y == 700 + aOffsets[nRow][1]);
            }
            CHECK(Drlg::OrientedTableLookup(&t) == 0);
        }
    }
}

TEST_CASE("d2common: c6 drlg LDE5 always places the node south of its predecessor") {
    D2DrlgLevelDataList tList;
    ChainList(&tList);
    D2DrlgLevelPlacementStrc t;
    Reset(&t, &tList, 3);
    t.aInitialDir[3] = 2;
    SetCoords(&t.aCoordsAndSize[0], -40, 90, 24, 36);
    SetCoords(&t.aCoordsAndSize[3], 0, 0, 10, 10);
    // 006768c0: direction forced to 0, the node's top-left at the predecessor's bottom-left.
    CHECK(Drlg::LDE5(&t) == 1);
    CHECK(t.aInitialDir[3] == 0);
    CHECK(t.aCurrentDir[3] == 0);
    CHECK(t.aCoordsAndSize[3].WorldPosition.x == -40);
    CHECK(t.aCoordsAndSize[3].WorldPosition.y == 126);
}

TEST_CASE("d2common: c6 drlg the one-level list checks reject a node overlapping an earlier one") {
    // 00676fc0 / 00677110: node nIndexMax must not overlap any earlier node but its predecessor,
    // read from record nIndexMax of ACT2_D2DrlgLevelData2 / ACT4_D2DrlgLevelData2 (both -1 at 1).
    typedef int(__fastcall * fpCheck)(D2DrlgLevelPlacementStrc *, int32_t);
    const fpCheck aChecks[2] = {&Drlg::CheckPlacementList2, &Drlg::CheckPlacementList2B};
    D2DrlgLevelDataList * aLists[2] = {&ACT2_D2DrlgLevelData2, &ACT4_D2DrlgLevelData2};
    for (int k = 0; k < 2; ++k) {
        CAPTURE(k);
        D2DrlgLevelPlacementStrc t;
        Reset(&t, aLists[k], 1);
        SetCoords(&t.aCoordsAndSize[0], 0, 0, 100, 100);
        // The first node has nothing to overlap.
        CHECK(aChecks[k](&t, 0) == 1);
        // Overlapping by one tile on both axes.
        SetCoords(&t.aCoordsAndSize[1], 99, 99, 50, 50);
        CHECK(aChecks[k](&t, 1) == 0);
        // Touching edges is not overlapping (gap 0 is not below distance 0).
        SetCoords(&t.aCoordsAndSize[1], 100, 0, 50, 50);
        CHECK(aChecks[k](&t, 1) == 1);
        // Overlapping on one axis only is apart.
        SetCoords(&t.aCoordsAndSize[1], 50, 120, 50, 50);
        CHECK(aChecks[k](&t, 1) == 1);
        // A third node is checked against both earlier ones.
        SetCoords(&t.aCoordsAndSize[1], 200, 0, 50, 50);
        SetCoords(&t.aCoordsAndSize[2], 210, 10, 5, 5);
        CHECK(aChecks[k](&t, 2) == 0);
        SetCoords(&t.aCoordsAndSize[2], 400, 400, 5, 5);
        CHECK(aChecks[k](&t, 2) == 1);
        // Record 2 of both lists is all zero in 1.14d, so node 0 counts as node 2's predecessor and
        // overlapping it alone is allowed.
        SetCoords(&t.aCoordsAndSize[2], 10, 10, 5, 5);
        CHECK(aChecks[k](&t, 2) == 1);
    }
}

TEST_CASE("d2common: c6 drlg the adjacent road index holds 1.14d's table and a no-move pair has no preset") {
    // 1.14d gaOutPlaceAdjacentRoadIndex (006f0fe8), 81 ints.
    const int aWant[81] = {1,  9,  9,  -1, -1, 1,  8,  -1, -1, 12, -1, -1, -1, -1, 12, 4,  -1, -1, 5,  2,  2,
                           10, -1, -1, -1, -1, 10, 1,  9,  9,  -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
                           -1, -1, -1, -1, -1, -1, -1, -1, -1, 11, 11, 3,  12, -1, -1, -1, -1, 12, 4,  4,  7,
                           -1, -1, 2,  10, -1, -1, -1, -1, 10, -1, -1, 6,  3,  -1, -1, 11, 11, 3};
    for (int i = 0; i < 81; ++i) {
        CAPTURE(i);
        CHECK(gaOutPlaceAdjacentRoadIndex[i] == aWant[i]);
    }
    // 1.14d 00158441 (mac): x deltas grow by 2 away from 0, the cell is x + (prevX + prevY) * 9 + y + 40;
    // a -1 cell gives preset 0. Cells 40 and 41 (no move, or straight down after no move) are -1.
    for (int nRoad = 0; nRoad < 6; ++nRoad) {
        CAPTURE(nRoad);
        CHECK(D2Common::Drlg::OutPlace::GetAdjacentRoadPresetId(0, 0, 0, 0, nRoad) == 0);
        CHECK(D2Common::Drlg::OutPlace::GetAdjacentRoadPresetId(0, 1, 0, 0, nRoad) == 0);
    }
}
