// Redivivus' own code, not recovered from any Blizzard binary.
//
// A3Q7 The Guardian branches the Act III quest cases leave out: Natalya handed the preset map AI by her
// init and by InitDarkWandererMapAi, and the Dark Wanderer's spawn point walking past blocked
// candidates (y-11, x+2, x-2, y-8, y-3). Expected values are the branches of the 1.14d functions
// (A3Q7.cpp.map; monster 0x129 Natalya).
#include "Redivivus/Server/test/engine/d2game_quests3/quests3_fixture.h"
#include "Redivivus/Server/test/engine/d2game_quests/quests_a3_fixture.h"

#include "Source/D2Game/Ai/AiGeneral.h"
#include "Source/D2Game/Quests/A3Q7.h"

using namespace D2GamePlayersQuestTest;
using namespace d2game_quests_a3;

namespace {

namespace A3Q7 = D2Game::Quests::QUESTS::A3Q7;

bool Blocked(D2UnitStrc * pUnit, int32_t nX, int32_t nY) {
    return D2Common::Units::TestCollisionByCoordinates(pUnit, nX, nY, 0x3c01) != 0;
}

// The candidate GetDarkWandererSpawnCoords settles on from (nX, nY), in its probe order:
// 0 y-20, 1 y-11, 2 x+2 y-11, 3 x-2 y-11, 4 y-8, 5 y-3 (stored without a probe).
int32_t Candidate(D2UnitStrc * pUnit, int32_t nX, int32_t nY) {
    const int32_t aDx[5] = {0, 0, 2, -2, 0};
    const int32_t aDy[5] = {-20, -11, -11, -11, -8};
    for (int32_t i = 0; i < 5; i++) {
        if (!Blocked(pUnit, nX + aDx[i], nY + aDy[i])) {
            return i;
        }
    }
    return 5;
}

}  // namespace

TEST_CASE("quests: A3Q7 Natalya takes the preset map AI from her init and from InitDarkWandererMapAi") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "q3a34Natalya");
    REQUIRE(tPlayer.Ok());
    REQUIRE(ToKurast(tPlayer));
    QuestScope tScope(tPlayer.pGame);
    quests3::SpawnScope tSpawn(tPlayer.pGame);
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2QuestDataA3Q6Strc * pBlock = Quest(pGame, QUESTINT_TheGuardian)->pQuestSpecificData.pA3Q6;
    memset(pBlock, 0, sizeof(*pBlock));
    D2PathPosStrc tPos;
    memset(&tPos, 0, sizeof(tPos));
    D2MapAIStrc tMap;
    tMap.nSize = 1;
    tMap.pPosition = &tPos;
    pBlock->pDrlgMap = &tMap;
    D2ObjectInitFnArg tInit = MakeInitArg(tPlayer, nullptr);

    // spawned with a map waiting: TransferMapAI hands it to her
    A3Q7::InitFuncNatalyaStart(&tInit);
    REQUIRE(pBlock->nDarkWandererMapAiState == 1);
    D2UnitStrc * pNatalya = D2Game::UNIT::SUnit::FindUnitFromTable(pGame, UNIT_MONSTER, (uint32_t)pBlock->nDarkWandererGUID);
    REQUIRE(pNatalya);
    CHECK(UnitGetClass(pNatalya) == 0x129);
    D2MapAIStrc ** ppMapAi = D2Game::Ai::AiGeneral::GetMonsterMapAi(pNatalya);
    CHECK(*ppMapAi == &tMap);
    CHECK(pBlock->pDrlgMap == nullptr);
    CHECK(pBlock->bDrlgMapTaken);
    *ppMapAi = nullptr;  // the map is ours, not the pool's

    // InitDarkWandererMapAi: stores the map; taken already -> kept on the block
    D2MapAIStrc tMap2;
    tMap2.nSize = 1;
    tMap2.pPosition = &tPos;
    A3Q7::InitDarkWandererMapAi(pGame, &tMap2);
    CHECK(pBlock->pDrlgMap == &tMap2);
    CHECK(*ppMapAi == nullptr);
    // not taken: moved to Natalya
    pBlock->bDrlgMapTaken = false;
    A3Q7::InitDarkWandererMapAi(pGame, &tMap2);
    CHECK(*ppMapAi == &tMap2);
    CHECK(pBlock->pDrlgMap == nullptr);
    CHECK(pBlock->bDrlgMapTaken);
    *ppMapAi = nullptr;
    memset(pBlock, 0, sizeof(*pBlock));
}

TEST_CASE("quests: A3Q7 the Dark Wanderer's spawn point walks past blocked candidates") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "q3a34WandPt");
    REQUIRE(tPlayer.Ok());
    REQUIRE(ToKurast(tPlayer));
    QuestScope tScope(tPlayer.pGame);
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2QuestDataA3Q7Strc * pBlock = Quest(pGame, QUESTINT_UnknownDuplicate1)->pQuestSpecificData.pA3Q7;
    memset(pBlock, 0, sizeof(*pBlock));
    const int32_t nPx = D2Common::Units::GetXPosFromDynamicPathUnit(tPlayer.pUnit);
    const int32_t nPy = D2Common::Units::GetYPosFromDynamicPathUnit(tPlayer.pUnit);
    const int32_t aDx[5] = {0, 0, 2, -2, 0};
    const int32_t aDy[5] = {-20, -11, -11, -11, -8};

    // one start point per outcome found around the player
    bool aSeen[6] = {false, false, false, false, false, false};
    int32_t nSeen = 0;
    for (int32_t dy = -40; dy <= 60 && nSeen < 6; dy++) {
        for (int32_t dx = -40; dx <= 40 && nSeen < 6; dx++) {
            const int32_t nX = nPx + dx;
            const int32_t nY = nPy + dy;
            const int32_t nWant = Candidate(tPlayer.pUnit, nX, nY);
            if (aSeen[nWant]) {
                continue;
            }
            aSeen[nWant] = true;
            nSeen++;
            pBlock->bHasSpawnCoords = true;
            pBlock->bCoordsAdjusted = false;
            pBlock->tDarkWandererCoords.nX = nX;
            pBlock->tDarkWandererCoords.nY = nY;
            D2CoordStrc tOut = {0, 0};
            CAPTURE(nWant);
            CHECK(A3Q7::GetDarkWandererSpawnCoords(pGame, tPlayer.pUnit, &tOut) == 1);
            const int32_t nExpX = nWant == 5 ? nX : nX + aDx[nWant];
            const int32_t nExpY = nWant == 5 ? nY - 3 : nY + aDy[nWant];
            CHECK(tOut.nX == nExpX);
            CHECK(tOut.nY == nExpY);
            CHECK(pBlock->tDarkWandererCoords.nX == nExpX);
            CHECK(pBlock->tDarkWandererCoords.nY == nExpY);
            CHECK(pBlock->bCoordsAdjusted);
        }
    }
    // the free point and at least one blocked walk exist on the docks
    CHECK(aSeen[0]);
    CHECK(nSeen >= 3);
    memset(pBlock, 0, sizeof(*pBlock));
}
