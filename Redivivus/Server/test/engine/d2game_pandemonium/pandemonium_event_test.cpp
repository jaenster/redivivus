// Redivivus' own code, not recovered from any Blizzard binary.
//
// The Pandemonium Event around its bosses (Redivivus/Server/PandemoniumEvent.cpp) on the engine: the
// cube's keys and organs from Harrogath, the bosses the levels are made with, the reward of the third
// death, two games at once, and 1.14d's behaviour while the event is off.
#include "Redivivus/Server/test/engine/d2game_quests/quests_a4_fixture.h"
#include "Redivivus/Server/test/engine/engine_world.h"

#include "Redivivus/Server/PandemoniumEvent.h"
#include "Source/D2Common/D2RoomExStrc.h"
#include "Source/D2Common/D2RoomStrc.h"
#include "Source/D2Common/Drlg/D2DrlgLevelStrc.h"
#include "Source/D2Common/Drlg/Preset.h"
#include "Source/D2Game/Game/Server.h"
#include "Source/D2Game/Monster/Monsters.h"
#include "Source/D2Game/Objects/Objects.h"
#include "Source/D2Game/Objects/ObjectsMode.h"
#include "Source/D2Game/Player/PlayerTrade.h"
#include "Source/D2Game/Skills/SkillItem.h"
#include "Source/D2Game/Skills/SkillsServer.h"
#include "Source/D2Game/Unit/SUnitDmg.h"

#include <algorithm>
#include <cstdlib>

using namespace d2game_quests_a4;

namespace {

namespace PE = Redivivus::PandemoniumEvent;
namespace PT = D2Game::PLAYER::PlayerTrade;

constexpr int kRedPortal = 0x3c;
constexpr int kCannotDoThat = 0x14;

// The event on or off and the game in a difficulty, with none of its portals open; all as before after.
struct EventScope {
    ::SGAMEDATA * pGame;
    uint8_t nDifficulty;
    int32_t aFlags[4];
    EventScope(::SGAMEDATA * p, bool bOn, uint8_t nDiff)
        : pGame(p), nDifficulty(p->nDifficulty),
          aFlags{p->bUberBaal, p->bUberDiablo, p->nUberQuestObjectIndex, p->nUberQuestObjectCount} {
        PE::ForgetGame(p);
        PE::SetEnabled(bOn);
        p->nDifficulty = nDiff;
        p->bUberBaal = p->bUberDiablo = p->nUberQuestObjectIndex = p->nUberQuestObjectCount = 0;
    }
    ~EventScope() {
        PE::SetEnabled(false);
        PE::ForgetGame(pGame);
        pGame->nDifficulty = nDifficulty;
        pGame->bUberBaal = aFlags[0];
        pGame->bUberDiablo = aFlags[1];
        pGame->nUberQuestObjectIndex = aFlags[2];
        pGame->nUberQuestObjectCount = aFlags[3];
    }
};

int LevelOf(D2UnitStrc * p) {
    D2RoomStrc * pRoom = D2Common::Units::UnitGetRoom(p);
    return pRoom ? (int)D2Common::DUNGEON::Dungeon::DrlgRoomGetLevelIdFromRoom(pRoom) : 0;
}

// The levels the scope's new red portals in Harrogath are named after, sorted.
std::vector<int> PortalNames(const UnitScope & tUnits) {
    std::vector<int> a;
    for (D2UnitStrc * p : tUnits.AddedOfClass(UNIT_OBJECT, kRedPortal)) {
        if (LevelOf(p) == LEVEL_Harrogath) {
            a.push_back(p->pUnitData.pUnitDataObject->nShrineId);
        }
    }
    std::sort(a.begin(), a.end());
    return a;
}

// The one red portal of the scope that stands in nLevel and leads to nTo.
D2UnitStrc * Portal(const UnitScope & tUnits, int nLevel, int nTo) {
    D2UnitStrc * pFound = nullptr;
    int nFound = 0;
    for (D2UnitStrc * p : tUnits.AddedOfClass(UNIT_OBJECT, kRedPortal)) {
        if (LevelOf(p) == nLevel && p->pUnitData.pUnitDataObject->nShrineId == nTo) {
            pFound = p;
            nFound++;
        }
    }
    return nFound == 1 ? pFound : nullptr;
}

void Enter(::SGAMEDATA * pGame, D2UnitStrc * pPlayer, D2UnitStrc * pPortal) {
    int nFlags = 0;
    D2Game::Objects::ObjectsMode::InteractWithObject(pGame, pPlayer, UNIT_OBJECT, pPortal->nUnitGUID, &nFlags);
}

bool SameSeed(const D2SeedStrc & a, const D2SeedStrc & b) {
    return a.nSeedLow == b.nSeedLow && a.nSeedHigh == b.nSeedHigh;
}

// The object presets of a level in the order its rooms were populated in.
struct Preset {
    int nClass;
    D2RoomStrc * pRoom;
};

// Every room of the level pUnit stands in, made as the DRLG activates one for a client (InitRoomEx)
// and populated as the frame loop does it (SetSomeRoomFlags): once a game.
std::vector<Preset> MakeLevel(::SGAMEDATA * pGame, D2UnitStrc * pUnit) {
    std::vector<Preset> aPresets;
    D2DrlgLevelStrc * pLevel = D2Common::Units::UnitGetRoom(pUnit)->pRoomEx->pLevel;
    for (D2RoomExStrc * rx = pLevel->pRoomExFirst; rx; rx = rx->pRoomExNext) {
        D2RoomStrc * pRoom = D2Common::DUNGEON::Dungeon::InitRoomEx(rx);
        if (pRoom && !(pRoom->eFlags & 1)) {
            for (D2PresetUnitStrc * p = rx->pPresetUnit; p; p = p->pPresetUnitNext) {
                if (p->eType == UNIT_OBJECT && !(p->nFlags & 1)) {
                    aPresets.push_back({p->nClassId, pRoom});
                }
            }
            D2Game::GAME::Server::SetSomeRoomFlags(pGame, pRoom);
        }
    }
    return aPresets;
}

std::vector<int> Umods(D2UnitStrc * p) {
    std::vector<int> a;
    const uint8_t * pList = D2Game::Monsters::GetMonUModList(p);
    for (int i = 0; pList && i < 9 && pList[i]; i++) {
        a.push_back(pList[i]);
    }
    return a;
}

struct Boss {
    int nClass;
    std::vector<int> aUmods;  // OnCreateAttachQuests 0x005b1cf0, in its order; Duriel's row has two more before
};

}  // namespace

TEST_CASE("pandemonium engine: each level is made with its bosses and their unique mods, none while the event is off") {
    ENGINE_TEST_REQUIRE_DATA();
    struct Case {
        eD2LevelId eLevel;
        std::vector<Boss> aBosses;
    };
    const Case aCases[] = {
        {LEVEL_MatronsDen, {{707, {0x17, 6, 0x1d}}}},
        {LEVEL_FogottenSands, {{708, {0xb, 0x16, 6, 0x12}}}},
        {LEVEL_FurnaceofPain, {{706, {6, 0x12}}}},
        {LEVEL_UberTristram, {{704, {0x16, 0x1e, 0x11, 8, 6}}, {709, {0x16, 0x12, 8, 6}}, {705, {0x16, 8, 6}}}},
    };
    int nGame = 0;
    for (bool bOn : {false, true}) {
        // a game of its own: a level is made once a game
        ::SGAMEDATA * pGame = EngineTest::CreateGame(bOn ? "pe-on" : "pe-off", 2, true, 1);
        REQUIRE(pGame != nullptr);
        {
            ActPlayer tPlayer(4, 1, bOn ? "peOn" : "peOff", pGame);
            REQUIRE(tPlayer.Ok());
            EventScope tEvent(pGame, bOn, 2);
            for (const Case & c : aCases) {
                CAPTURE(bOn);
                CAPTURE((int)c.eLevel);
                D2Game::GAME::Level::InitLevel(pGame, tPlayer.pUnit, c.eLevel, 0);
                REQUIRE(LevelOf(tPlayer.pUnit) == c.eLevel);
                MakeLevel(pGame, tPlayer.pUnit);
                tPlayer.Drain();
                for (const Boss & b : c.aBosses) {
                    CAPTURE(b.nClass);
                    std::vector<D2UnitStrc *> aFound;
                    for (const auto & k : AllUnits(pGame)) {
                        D2UnitStrc * p = k.first == UNIT_MONSTER ? SUnit::FindUnitFromTable(pGame, UNIT_MONSTER, k.second) : nullptr;
                        if (p && (int)UnitGetClass(p) == b.nClass) {
                            aFound.push_back(p);
                        }
                    }
                    REQUIRE(aFound.size() == (bOn ? 1u : 0u));
                    if (bOn) {
                        CHECK(Umods(aFound[0]) == b.aUmods);
                    }
                }
            }
        }
        CHECK(EngineTest::CloseGame(pGame));
        nGame++;
    }
    CHECK(nGame == 2);
}

TEST_CASE("pandemonium engine: the third of Uber Tristram's deaths drops one Torch and one Standard a player") {
    ENGINE_TEST_REQUIRE_DATA();
    // a game of its own: a game drops a unique item once
    ::SGAMEDATA * pGame = EngineTest::CreateGame("pe-torch", 2, true, 1);
    REQUIRE(pGame != nullptr);
    {
        ActPlayer tPlayer(4, 1, "peTorch", pGame);
        ActPlayer tOther(4, 2, "peTorchB", pGame);
        REQUIRE(tPlayer.Ok());
        REQUIRE(tOther.Ok());
        REQUIRE(pGame->nClientsCount >= 2);
        EventScope tEvent(pGame, true, 2);
        UnitScope tUnits(pGame);
        // the bosses as the event makes them, at Cain's cage of an Uber Tristram room
        EngineTest::FrameScope tFrames(pGame);
        REQUIRE(tFrames.Ok());
        D2Game::GAME::Level::InitLevel(pGame, tPlayer.pUnit, LEVEL_UberTristram, 0);
        REQUIRE(LevelOf(tPlayer.pUnit) == LEVEL_UberTristram);
        D2RoomStrc * pRoom = D2Common::Units::UnitGetRoom(tPlayer.pUnit);
        D2DrlgRoomCoordsStrc tRoom;
        D2Common::DUNGEON::Dungeon::DrlgRoomGetRoomCoordinates(pRoom, &tRoom);
        POINT tAt;
        D2Common::Units::GetCoords(tPlayer.pUnit, &tAt);
        D2PresetUnitStrc tCage = {};
        tCage.eType = UNIT_OBJECT;
        tCage.nClassId = 0x1a;
        tCage.nPosX = tAt.x - tRoom.dwXStart;
        tCage.nPosY = tAt.y - tRoom.dwYStart;
        REQUIRE(PE::HoldsBoss(pGame, pRoom, &tCage));
        PE::SpawnBosses(pGame, pRoom, &tCage);

        const int nTorch = D2Common::DATATBLS::ItemTbls::ItemsConvertItemCodeToItemClassId(Code("cm2"));
        const int nStandard = D2Common::DATATBLS::ItemTbls::ItemsConvertItemCodeToItemClassId(Code("std"));
        int nDead = 0;
        for (int nClass : {704, 709, 705}) {
            CAPTURE(nClass);
            CHECK(tUnits.AddedOfClass(UNIT_ITEM, nTorch).empty());
            CHECK(tUnits.AddedOfClass(UNIT_ITEM, nStandard).empty());
            const std::vector<D2UnitStrc *> a = tUnits.AddedOfClass(UNIT_MONSTER, nClass);
            REQUIRE(a.size() == 1);
            D2Game::UNIT::SUnitDmg::KillMonster(pGame, a[0], tPlayer.pUnit, 1);
            nDead++;
        }
        CHECK(nDead == 3);
        const std::vector<D2UnitStrc *> aTorch = tUnits.AddedOfClass(UNIT_ITEM, nTorch);
        REQUIRE(aTorch.size() == 1);
        CHECK(D2Common::ITEMS::Items::GetItemQuality(aTorch[0]) == QUALITY_UNIQUE);
        CHECK((int)tUnits.AddedOfClass(UNIT_ITEM, nStandard).size() == pGame->nClientsCount);
        tUnits.FreeAdded();
    }
    CHECK(EngineTest::CloseGame(pGame));
}

TEST_CASE("pandemonium engine: off, the cube makes nothing of keys and organs, and no preset makes a boss") {
    ENGINE_TEST_REQUIRE_DATA();
    ActPlayer tPlayer(4, 1, "peStub");
    REQUIRE(tPlayer.Ok());
    EventScope tEvent(tPlayer.pGame, false, 2);
    UnitScope tUnits(tPlayer.pGame);
    const D2SeedStrc tSeed = tPlayer.pUnit->sSeed;
    CHECK(PT::CubeSpecialOutput(tPlayer.pGame, tPlayer.pUnit) == 0);
    CHECK(PT::CubeSpecialOutput2(tPlayer.pGame, tPlayer.pUnit) == 0);
    CHECK(tPlayer.pUnit->sSeed.nSeedLow == tSeed.nSeedLow);
    CHECK(tUnits.Added(UNIT_OBJECT).empty());
    CHECK(PE::OpenedPortals(tPlayer.pGame) == 0);
}

TEST_CASE("pandemonium engine: three sets of keys open the three levels, the seed naming the first, a fourth is refused") {
    ENGINE_TEST_REQUIRE_DATA();
    for (uint32_t nSeed : {1u, 2u, 3u, 4u}) {
        CAPTURE(nSeed);
        ActPlayer tPlayer(4, 1, "peKeys");
        REQUIRE(tPlayer.Ok());
        REQUIRE(LevelOf(tPlayer.pUnit) == LEVEL_Harrogath);
        EventScope tEvent(tPlayer.pGame, true, 2);
        UnitScope tUnits(tPlayer.pGame);
        D2Common::Seed::InitSeedParam666(&tPlayer.pUnit->sSeed, (int32_t)nSeed);
        D2SeedStrc tCopy = tPlayer.pUnit->sSeed;
        uint32_t nOpened = 0;
        for (int nSet = 0; nSet < 3; nSet++) {
            CAPTURE(nSet);
            // the roll names the level tried first; the next ones follow, wrapping round
            uint32_t nLevel = D2Common::Seed::RandomRandomNumberSelector(&tCopy, 3);
            while (nOpened & 1u << nLevel) {
                nLevel = (nLevel + 1) % 3;
            }
            nOpened |= 1u << nLevel;
            CHECK(PT::CubeSpecialOutput(tPlayer.pGame, tPlayer.pUnit) == 1);
            CHECK(PE::OpenedPortals(tPlayer.pGame) == nOpened);
            CHECK(Portal(tUnits, LEVEL_Harrogath, 133 + (int)nLevel) != nullptr);
            CHECK(SameSeed(tPlayer.pUnit->sSeed, tCopy));
        }
        CHECK(PortalNames(tUnits) == std::vector<int>{133, 134, 135});
        // with nothing left to open the player's seed stays, and the refusal is heard
        tPlayer.pUnit->uSideData.pServerSide.nEventSound = 0;
        CHECK(PT::CubeSpecialOutput(tPlayer.pGame, tPlayer.pUnit) == 0);
        CHECK(SameSeed(tPlayer.pUnit->sSeed, tCopy));
        CHECK(tPlayer.pUnit->uSideData.pServerSide.nEventSound == kCannotDoThat);
        CHECK(PortalNames(tUnits).size() == 3);
        CHECK(PE::OpenedPortals(tPlayer.pGame) == 7);
    }
}

// Whether a wall stands on the straight line between two points, looked at cell by cell.
bool WallBetween(D2RoomStrc * pRoom, const POINT & tFrom, const POINT & tTo) {
    const int nDx = tTo.x - tFrom.x, nDy = tTo.y - tFrom.y, nSteps = std::max(std::abs(nDx), std::abs(nDy));
    for (int i = 1; i <= nSteps; i++) {
        const int x = tFrom.x + nDx * i / nSteps, y = tFrom.y + nDy * i / nSteps;
        D2RoomStrc * pAt = D2Common::Collision::DungeonFindRoomGame(pRoom, x, y);
        if (!pAt || D2Common::Collision::CheckCollisionVector(pAt, x, y, 1, 1, 1)) {
            return true;
        }
    }
    return false;
}

TEST_CASE("pandemonium engine: portals opened from one spot do not cover each other") {
    ENGINE_TEST_REQUIRE_DATA();
    ActPlayer tPlayer(4, 1, "peSpot");
    REQUIRE(tPlayer.Ok());
    EventScope tEvent(tPlayer.pGame, true, 2);
    UnitScope tUnits(tPlayer.pGame);
    POINT tAt;
    D2Common::Units::GetCoords(tPlayer.pUnit, &tAt);
    for (int n = 0; n < 3; n++) {
        CHECK(PT::CubeSpecialOutput(tPlayer.pGame, tPlayer.pUnit) == 1);
    }
    CHECK(PT::CubeSpecialOutput2(tPlayer.pGame, tPlayer.pUnit) == 1);
    CHECK(PortalNames(tUnits) == std::vector<int>{133, 134, 135, 136});
    std::vector<POINT> aAt;
    for (int nTo = 133; nTo <= 136; nTo++) {
        CAPTURE(nTo);
        D2UnitStrc * p = Portal(tUnits, LEVEL_Harrogath, nTo);
        REQUIRE(p != nullptr);
        const POINT t = {D2Common::Units::GetXPosFromDynamicPathUnit(p), D2Common::Units::GetYPosFromDynamicPathUnit(p)};
        CHECK(std::max(std::abs(t.x - tAt.x), std::abs(t.y - tAt.y)) < 25);
        CHECK_FALSE(WallBetween(D2Common::Units::UnitGetRoom(tPlayer.pUnit), tAt, t));
        for (const POINT & o : aAt) {
            CHECK(std::max(std::abs(t.x - o.x), std::abs(t.y - o.y)) >= 5);
        }
        aAt.push_back(t);
    }
}

TEST_CASE("pandemonium engine: 1.14d's own search puts two portals from one spot on one place") {
    ENGINE_TEST_REQUIRE_DATA();
    ActPlayer tPlayer(4, 1, "peSame");
    REQUIRE(tPlayer.Ok());
    UnitScope tUnits(tPlayer.pGame);
    for (int nClass : {0x3b, kRedPortal}) {
        CAPTURE(nClass);
        POINT aAt[2];
        for (POINT & t : aAt) {
            D2Common::Units::GetCoords(tPlayer.pUnit, &t);
            D2RoomStrc * pRoom = nullptr;
            D2Game::Quests::QUESTS::FindSpawnableLocation(D2Common::Units::UnitGetRoom(tPlayer.pUnit), &t, 3, 0x400, &pRoom, 4, 100);
            REQUIRE(pRoom != nullptr);
            D2UnitStrc * pPortal = nullptr;
            // No caster: 1.14d opens no town portal for a player who is in town.
            REQUIRE(D2Game::SKILLS::SkillsServer::SpawnPortal(tPlayer.pGame, nullptr, pRoom, t.x, t.y, LEVEL_BloodyFoothills, &pPortal,
                                                              nClass, 0));
            REQUIRE(pPortal != nullptr);
            t = {D2Common::Units::GetXPosFromDynamicPathUnit(pPortal), D2Common::Units::GetYPosFromDynamicPathUnit(pPortal)};
        }
        CHECK(aAt[0].x == aAt[1].x);
        CHECK(aAt[0].y == aAt[1].y);
    }
}

TEST_CASE("pandemonium engine: a set with no free place for its portal is refused and can be used later") {
    ENGINE_TEST_REQUIRE_DATA();
    ActPlayer tPlayer(4, 1, "peFull");
    REQUIRE(tPlayer.Ok());
    EventScope tEvent(tPlayer.pGame, true, 2);
    UnitScope tUnits(tPlayer.pGame);
    REQUIRE(PT::CubeSpecialOutput(tPlayer.pGame, tPlayer.pUnit) == 1);

    // A wall on every cell around him but his own; what was free is put back after.
    POINT tAt;
    D2Common::Units::GetCoords(tPlayer.pUnit, &tAt);
    D2RoomStrc * pRoom = D2Common::Units::UnitGetRoom(tPlayer.pUnit);
    std::vector<POINT> aWalled;
    for (int y = tAt.y - 30; y <= tAt.y + 30; y++) {
        for (int x = tAt.x - 30; x <= tAt.x + 30; x++) {
            D2RoomStrc * pAt = D2Common::Collision::DungeonFindRoomGame(pRoom, x, y);
            if (pAt && (x != tAt.x || y != tAt.y) && !D2Common::Collision::CheckCollisionVector(pAt, x, y, 1, 1, 1)) {
                D2Common::Collision::AddCollisionVector(pAt, x, y, 1, 1, 1);
                aWalled.push_back({x, y});
            }
        }
    }
    CHECK(PT::CubeSpecialOutput(tPlayer.pGame, tPlayer.pUnit) == 0);
    CHECK(PT::CubeSpecialOutput2(tPlayer.pGame, tPlayer.pUnit) == 0);
    CHECK(PortalNames(tUnits).size() == 1);
    for (const POINT & t : aWalled) {
        D2Common::Collision::RemoveCollisionVector(D2Common::Collision::DungeonFindRoomGame(pRoom, t.x, t.y), t.x, t.y, 1, 1, 1);
    }

    CHECK(PT::CubeSpecialOutput(tPlayer.pGame, tPlayer.pUnit) == 1);
    CHECK(PT::CubeSpecialOutput(tPlayer.pGame, tPlayer.pUnit) == 1);
    CHECK(PT::CubeSpecialOutput2(tPlayer.pGame, tPlayer.pUnit) == 1);
    CHECK(PortalNames(tUnits) == std::vector<int>{133, 134, 135, 136});
}

TEST_CASE("pandemonium engine: the organs open Uber Tristram once a game") {
    ENGINE_TEST_REQUIRE_DATA();
    ActPlayer tPlayer(4, 1, "peOrgans");
    REQUIRE(tPlayer.Ok());
    EventScope tEvent(tPlayer.pGame, true, 2);
    UnitScope tUnits(tPlayer.pGame);
    const D2SeedStrc tSeed = tPlayer.pUnit->sSeed;
    CHECK(PT::CubeSpecialOutput2(tPlayer.pGame, tPlayer.pUnit) == 1);
    CHECK(SameSeed(tPlayer.pUnit->sSeed, tSeed));
    CHECK(PE::OpenedPortals(tPlayer.pGame) == 8);
    CHECK(PortalNames(tUnits) == std::vector<int>{136});
    tPlayer.pUnit->uSideData.pServerSide.nEventSound = 0;
    CHECK(PT::CubeSpecialOutput2(tPlayer.pGame, tPlayer.pUnit) == 0);
    CHECK(tPlayer.pUnit->uSideData.pServerSide.nEventSound == kCannotDoThat);
    CHECK(PortalNames(tUnits).size() == 1);
}

TEST_CASE("pandemonium engine: the portals belong to nobody, stay when the opener leaves, and carry anyone both ways") {
    ENGINE_TEST_REQUIRE_DATA();
    for (bool bOrgans : {false, true}) {
        CAPTURE(bOrgans);
        ActPlayer tOther(4, 2, "peGuest");
        REQUIRE(tOther.Ok());
        ::SGAMEDATA * pGame = tOther.pGame;
        EventScope tEvent(pGame, true, 2);
        UnitScope tUnits(pGame);
        int nLevel = LEVEL_UberTristram;
        {
            ActPlayer tOpener(4, 1, "peHost");
            REQUIRE(tOpener.Ok());
            REQUIRE((bOrgans ? PT::CubeSpecialOutput2(pGame, tOpener.pUnit) : PT::CubeSpecialOutput(pGame, tOpener.pUnit)) == 1);
            for (int n = 0; !bOrgans && n < 3; n++) {
                nLevel = PE::OpenedPortals(pGame) & 1u << n ? 133 + n : nLevel;
            }
            D2UnitStrc * pNear = Portal(tUnits, LEVEL_Harrogath, nLevel);
            REQUIRE(pNear != nullptr);
            CHECK(std::abs(D2Common::Units::GetXPosFromDynamicPathUnit(pNear) - D2Common::Units::GetXPosFromDynamicPathUnit(tOpener.pUnit)) < 25);
            CHECK(std::abs(D2Common::Units::GetYPosFromDynamicPathUnit(pNear) - D2Common::Units::GetYPosFromDynamicPathUnit(tOpener.pUnit)) < 25);
            CHECK(UnitGetMode(pNear) == 1);
        }
        // the opener is gone, the pair is not: one in town named after the level, one there named after the town
        D2UnitStrc * pNear = Portal(tUnits, LEVEL_Harrogath, nLevel);
        D2UnitStrc * pFar = Portal(tUnits, nLevel, LEVEL_Harrogath);
        REQUIRE(pNear != nullptr);
        REQUIRE(pFar != nullptr);
        CHECK(tUnits.Added(UNIT_OBJECT).size() >= 2);
        for (D2UnitStrc * p : {pNear, pFar}) {
            CHECK(D2Game::Objects::GetUnitGUIDFromUnitTimerArg(p) == -1);
        }
        CHECK((D2Common::Units::GetObjectPortalFlags(pFar) & 3) == 3);
        CHECK(UnitGetMode(pFar) == 2);
        // a player of no party goes in, comes back, and goes in again
        REQUIRE(SUnit::GetPartyId(tOther.pUnit) == 0xffff);
        const uint32_t nNear = UnitGetId(pNear);
        const uint32_t nFar = UnitGetId(pFar);
        for (int n = 0; n < 2; n++) {
            Enter(pGame, tOther.pUnit, pNear);
            CHECK(LevelOf(tOther.pUnit) == nLevel);
            Enter(pGame, tOther.pUnit, pFar);
            CHECK(LevelOf(tOther.pUnit) == LEVEL_Harrogath);
            REQUIRE(SUnit::FindUnitFromTable(pGame, UNIT_OBJECT, nNear) == pNear);
            REQUIRE(SUnit::FindUnitFromTable(pGame, UNIT_OBJECT, nFar) == pFar);
        }
        tOther.Drain();
    }
}

TEST_CASE("pandemonium engine: Uber Duriel comes at the corner of the room whose object the game's seed picks") {
    ENGINE_TEST_REQUIRE_DATA();
    for (uint32_t nPick : {0u, 1u, 2u}) {
        CAPTURE(nPick);
        ::SGAMEDATA * pGame = EngineTest::CreateGame("pe-sands", 2, true, 1);
        REQUIRE(pGame != nullptr);
        {
            ActPlayer tPlayer(4, 1, "peSands", pGame);
            REQUIRE(tPlayer.Ok());
            EventScope tEvent(pGame, true, 2);
            while (pGame->pInitSeed.nSeedLow % 3 != nPick) {
                pGame->pInitSeed.nSeedLow++;
            }
            D2Game::GAME::Level::InitLevel(pGame, tPlayer.pUnit, LEVEL_FogottenSands, 0);
            REQUIRE(LevelOf(tPlayer.pUnit) == LEVEL_FogottenSands);
            const int nBefore = pGame->nUberQuestObjectCount;
            const std::vector<Preset> aPresets = MakeLevel(pGame, tPlayer.pUnit);
            D2RoomStrc * pPicked = nullptr;
            int nCount = nBefore;
            for (const Preset & p : aPresets) {
                if (p.nClass != 0x192 && ++nCount == (int)nPick + 3) {
                    pPicked = p.pRoom;
                }
            }
            CHECK(pGame->nUberQuestObjectCount == nCount);
            REQUIRE(pPicked != nullptr);
            D2DrlgRoomCoordsStrc tRoom;
            D2Common::DUNGEON::Dungeon::DrlgRoomGetRoomCoordinates(pPicked, &tRoom);
            int nFound = 0;
            for (const auto & k : AllUnits(pGame)) {
                D2UnitStrc * p = k.first == UNIT_MONSTER ? SUnit::FindUnitFromTable(pGame, UNIT_MONSTER, k.second) : nullptr;
                if (p && UnitGetClass(p) == 708) {
                    nFound++;
                    CHECK(std::abs(D2Common::Units::GetXPosFromDynamicPathUnit(p) - (int)tRoom.dwXStart) <= 5);
                    CHECK(std::abs(D2Common::Units::GetYPosFromDynamicPathUnit(p) - (int)tRoom.dwYStart) <= 5);
                }
            }
            CHECK(nFound == 1);
            tPlayer.Drain();
        }
        CHECK(EngineTest::CloseGame(pGame));
    }
}

TEST_CASE("pandemonium engine: Uber Tristram holds its three bosses alone and takes no town portal") {
    ENGINE_TEST_REQUIRE_DATA();
    ::SGAMEDATA * pGame = EngineTest::CreateGame("pe-tristram", 2, true, 1);
    REQUIRE(pGame != nullptr);
    {
        ActPlayer tPlayer(4, 1, "peTristram", pGame);
        REQUIRE(tPlayer.Ok());
        EventScope tEvent(pGame, true, 2);
        D2Game::GAME::Level::InitLevel(pGame, tPlayer.pUnit, LEVEL_UberTristram, 0);
        REQUIRE(LevelOf(tPlayer.pUnit) == LEVEL_UberTristram);
        // populating the rooms again makes nothing more
        for (int n = 0; n < 2; n++) {
            MakeLevel(pGame, tPlayer.pUnit);
            std::vector<int> aClasses;
            for (const auto & k : AllUnits(pGame)) {
                D2UnitStrc * p = k.first == UNIT_MONSTER ? SUnit::FindUnitFromTable(pGame, UNIT_MONSTER, k.second) : nullptr;
                if (p && LevelOf(p) == LEVEL_UberTristram) {
                    aClasses.push_back((int)UnitGetClass(p));
                }
            }
            std::sort(aClasses.begin(), aClasses.end());
            CHECK(aClasses == std::vector<int>{704, 705, 709});
        }
        UnitScope tUnits(pGame);
        CHECK(D2Game::SKILLS::SkillItem::TownPortalScrollSpell(pGame, tPlayer.pUnit, nullptr, nullptr, 0, 0, (eD2Skills)0) == 0);
        CHECK(tUnits.Added(UNIT_OBJECT).empty());
        tPlayer.Drain();
    }
    CHECK(EngineTest::CloseGame(pGame));
}

TEST_CASE("pandemonium engine: keys and organs are refused below Hell and outside Harrogath, a refused key set still rolls") {
    ENGINE_TEST_REQUIRE_DATA();
    struct Case {
        uint8_t nAct;
        uint8_t nDifficulty;
    };
    for (const Case & c : {Case{4, 0}, Case{4, 1}, Case{0, 2}}) {
        CAPTURE((int)c.nAct);
        CAPTURE((int)c.nDifficulty);
        ActPlayer tPlayer(c.nAct, 1, "peRefuse");
        REQUIRE(tPlayer.Ok());
        EventScope tEvent(tPlayer.pGame, true, c.nDifficulty);
        UnitScope tUnits(tPlayer.pGame);
        D2SeedStrc tExpected = tPlayer.pUnit->sSeed;
        D2Common::Seed::RandomRandomNumberSelector(&tExpected, 3);
        CHECK(PT::CubeSpecialOutput(tPlayer.pGame, tPlayer.pUnit) == 0);
        CHECK(tPlayer.pUnit->sSeed.nSeedLow == tExpected.nSeedLow);
        CHECK(tPlayer.pUnit->sSeed.nSeedHigh == tExpected.nSeedHigh);
        CHECK(PT::CubeSpecialOutput2(tPlayer.pGame, tPlayer.pUnit) == 0);
        CHECK(tPlayer.pUnit->sSeed.nSeedLow == tExpected.nSeedLow);
        CHECK(tUnits.Added(UNIT_OBJECT).empty());
        CHECK(PE::OpenedPortals(tPlayer.pGame) == 0);
    }
}

TEST_CASE("pandemonium engine: two games keep their portals apart, and a closed game's are forgotten") {
    ENGINE_TEST_REQUIRE_DATA();
    ActPlayer tPlayer(4, 1, "peOne");
    REQUIRE(tPlayer.Ok());
    EventScope tEvent(tPlayer.pGame, true, 2);
    UnitScope tUnits(tPlayer.pGame);
    ::SGAMEDATA * pSecond = EngineTest::CreateGame("pe-second", 2, true, 1);
    REQUIRE(pSecond != nullptr);
    {
        ActPlayer tOther(4, 1, "peTwo", pSecond);
        REQUIRE(tOther.Ok());
        CHECK(PT::CubeSpecialOutput2(tPlayer.pGame, tPlayer.pUnit) == 1);
        CHECK(PE::OpenedPortals(pSecond) == 0);
        CHECK(PT::CubeSpecialOutput(pSecond, tOther.pUnit) == 1);
        CHECK(PT::CubeSpecialOutput2(pSecond, tOther.pUnit) == 1);
        CHECK(PE::OpenedPortals(tPlayer.pGame) == 8);
        CHECK(PT::CubeSpecialOutput(tPlayer.pGame, tPlayer.pUnit) == 1);
    }
    CHECK(EngineTest::CloseGame(pSecond));
    CHECK(PE::OpenedPortals(pSecond) == 0);
    CHECK(PE::OpenedPortals(tPlayer.pGame) > 8);
}
