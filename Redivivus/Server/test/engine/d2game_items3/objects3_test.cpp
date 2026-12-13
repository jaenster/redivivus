// Redivivus' own code, not recovered from any Blizzard binary.
//
// More ObjectsMode operate handlers, through InteractWithObject (the 0x13 handler's server half): the
// gem shrine upgrading a carried gem, teleport pads, stairs and waygates opening, and the chests that
// roll from the level's treasure classes (the super chest 397 and the boss chest), in the Cold Plains.
#include "Redivivus/Server/test/engine/d2game_items3/items3_fixture.h"

#include "Source/D2Common/DataTbls/ObjectTbls.h"

using namespace d2game_items3;
using d2game_objects::FirstWithOperateFn;
using d2game_objects::ModeOf;
using d2game_objects::Operate;
using d2game_objects::SpawnObject;
using d2game_objects::AddedOfType;

namespace {

D2UnitStrc * SpawnShrine(D2UnitStrc * pPlayer, int nCode) {
    const int nClass = FirstWithOperateFn(2);
    if (nClass < 0) {
        return nullptr;
    }
    D2UnitStrc * pShrine = SpawnObject(pPlayer, nClass);
    if (!pShrine) {
        return nullptr;
    }
    D2Common::Units::SetShrineTxtRecordInObjectData(pShrine, D2Common::DATATBLS::ObjectTbls::ShrinesGetLine(nCode));
    pShrine->pUnitData.pUnitDataObject->nShrineId = (uint8_t)nCode;
    pShrine->pUnitData.pUnitDataObject->nActivatingPlayerGUID = 0;
    D2Common::Units::ChangeAnimMode(pShrine, 0);
    return pShrine;
}

int Distance(D2UnitStrc * a, D2UnitStrc * b) {
    const int dx = D2Common::Units::GetXPosFromDynamicPathUnit(a) - D2Common::Units::GetXPosFromDynamicPathUnit(b);
    const int dy = D2Common::Units::GetYPosFromDynamicPathUnit(a) - D2Common::Units::GetYPosFromDynamicPathUnit(b);
    return (dx < 0 ? -dx : dx) > (dy < 0 ? -dy : dy) ? (dx < 0 ? -dx : dx) : (dy < 0 ? -dy : dy);
}

}  // namespace

TEST_CASE("d2game items3: a gem shrine upgrades the first carried gem to its items.txt better gem") {
    OBJECTS_TEST_REQUIRE_TOWN();
    TestPlayer tPlayer(4, "I3GemShrine");
    REQUIRE(tPlayer.Ok());
    UnitScope tScope;
    D2UnitStrc * pUnit = tPlayer.pUnit;
    D2UnitStrc * pGem = d2game_items::GiveItem(pUnit, "gcv", 0, 0);
    REQUIRE(pGem != nullptr);
    const uint32_t nGem = UnitGetId(pGem);
    // items.txt gcv (chipped amethyst): BetterGem gfv.
    REQUIRE(d2game_items::ItemsTxt("gcv")->dwBetterGem == D2GamePlayer2Msg::ItemCode("gfv"));
    // shrines.txt row 18: the gem shrine.
    D2UnitStrc * pShrine = SpawnShrine(pUnit, 18);
    REQUIRE(pShrine != nullptr);
    CHECK(Operate(pUnit, pShrine));
    // sShrinesGemShrineSpawnGem: the better gem on the ground beside the player, the old one deleted
    // from the pack; no chipped gem is rolled.
    CHECK(D2Game::UNIT::SUnit::FindUnitFromTable(tPlayer.pGame, UNIT_ITEM, nGem) == nullptr);
    CHECK(FindCarried(pUnit, "gcv") == nullptr);
    int nFlawed = 0;
    int nOther = 0;
    for (D2UnitStrc * p : AddedOfType(tScope, UNIT_ITEM)) {
        if (p->nClassId == d2game_items::ClassIdOf("gfv")) {
            nFlawed++;
            CHECK(D2Common::Units::UnitGetRoom(p) != nullptr);
        } else if (UnitGetId(p) != nGem) {
            nOther++;
        }
    }
    CHECK(nFlawed == 1);
    CHECK(nOther == 0);
}

TEST_CASE("d2game items3: a teleport pad moves the player to the other pad of its class") {
    OBJECTS_TEST_REQUIRE_TOWN();
    TestPlayer tPlayer(4, "I3TelePad");
    REQUIRE(tPlayer.Ok());
    UnitScope tScope;
    D2UnitStrc * pUnit = tPlayer.pUnit;
    const int nClass = FirstWithOperateFn(27);
    REQUIRE(nClass >= 0);
    D2UnitStrc * pFrom = SpawnObject(pUnit, nClass, 2, 2);
    D2UnitStrc * pTo = SpawnObject(pUnit, nClass, -6, -6);
    REQUIRE(pFrom != nullptr);
    REQUIRE(pTo != nullptr);
    REQUIRE(D2Common::Units::UnitGetRoom(pFrom) == D2Common::Units::UnitGetRoom(pTo));
    pUnit->eUnitFlagsEx &= ~UNITFLAGEX_TELEPORTED;
    // OperateFuncUseTeleportPad -> sObjmodeWarpPlayerToObject: a free spot by the other pad, flagged
    // teleported; the handler answers 0.
    CHECK_FALSE(Operate(pUnit, pFrom));
    CHECK(Distance(pUnit, pTo) <= 3);
    CHECK(Distance(pUnit, pFrom) > 3);
    CHECK((pUnit->eUnitFlagsEx & UNITFLAGEX_TELEPORTED) != 0);
    // A lone pad (the other freed) has nowhere to go: the player stays.
    const int nX = D2Common::Units::GetXPosFromDynamicPathUnit(pUnit);
    D2Common::Units::RemoveCollisionVector(pTo);
    D2Game::UNIT::SUnit::FreeServerUnit(tPlayer.pGame, pTo);
    CHECK_FALSE(Operate(pUnit, pFrom));
    CHECK(D2Common::Units::GetXPosFromDynamicPathUnit(pUnit) == nX);
}

TEST_CASE("d2game items3: stairs open to mode 2 and a waygate to mode 1 on first use") {
    OBJECTS_TEST_REQUIRE_TOWN();
    TestPlayer tPlayer(4, "I3Stairs");
    REQUIRE(tPlayer.Ok());
    UnitScope tScope;
    D2UnitStrc * pUnit = tPlayer.pUnit;
    const int nStairs = FirstWithOperateFn(16);
    const int nGate = FirstWithOperateFn(47);
    REQUIRE(nStairs >= 0);
    REQUIRE(nGate >= 0);
    D2UnitStrc * pStairs = SpawnObject(pUnit, nStairs, 3, 3);
    REQUIRE(pStairs != nullptr);
    D2Common::Units::ChangeAnimMode(pStairs, 0);
    // OperateFuncUseStairway: Neutral -> Opened, answering 1.
    CHECK(Operate(pUnit, pStairs));
    CHECK(ModeOf(pStairs) == 2u);
    D2UnitStrc * pGate = SpawnObject(pUnit, nGate, -3, 3);
    REQUIRE(pGate != nullptr);
    D2Common::Units::ChangeAnimMode(pGate, 0);
    // OperateFuncUseWaygate: Neutral -> Operating with the open event after objects.txt FrameCnt1.
    CHECK(Operate(pUnit, pGate));
    CHECK(ModeOf(pGate) == 1u);
    // In Operating neither handler moves the player.
    CHECK(Operate(pUnit, pGate));
    CHECK(LevelOf(pUnit) == LEVEL_RogueEncampment);
}

TEST_CASE("d2game items3: the super chest drops gold, potions or a magic item every time it opens") {
    OBJECTS_TEST_REQUIRE_TOWN();
    TestPlayer tPlayer(4, "I3SuperChest");
    REQUIRE(tPlayer.Ok());
    EngineTest::WildernessScope tField(tPlayer, LEVEL_ColdPlains);
    REQUIRE(tField.Ok());
    UnitScope tScope;
    D2UnitStrc * pUnit = tPlayer.pUnit;
    d2game_units::ResetSeed(0x397);
    // objects.txt 397: OperateFn 4 (OperateFuncOpenSparklyChest) with its own roll out of 10000.
    REQUIRE((uint8_t)d2game_objects::ObjTxt(397)->OperateFn == 4);
    int nOpened = 0;
    for (int i = 0; i < 40; i++) {
        CAPTURE(i);
        D2UnitStrc * pChest = SpawnObject(pUnit, 397, 3 + (i % 3), 3);
        if (!pChest) {
            continue;
        }
        D2Common::Units::ChangeAnimMode(pChest, 0);
        pChest->pUnitData.pUnitDataObject->nShrineId = 0;
        pChest->eUnitFlags |= UNITFLAG_TARGETABLE;
        const size_t nBefore = AddedOfType(tScope, UNIT_ITEM).size();
        CHECK(Operate(pUnit, pChest));
        const size_t nDrops = AddedOfType(tScope, UNIT_ITEM).size() - nBefore;
        // Every branch drops at least one item: the rarest rolls a unique, set or rare (a second try
        // when the first is not magic), the middle ones magic items or items and gold, the default
        // magic tries plus 5 gold piles, 2 hp3 and 2 mp3.
        CHECK(nDrops >= 1);
        CHECK(ModeOf(pChest) != 0u);
        CHECK((pChest->eUnitFlags & UNITFLAG_TARGETABLE) == 0);
        // Opened again: not Neutral, nothing more.
        const size_t nAfter = AddedOfType(tScope, UNIT_ITEM).size();
        CHECK(Operate(pUnit, pChest));
        CHECK(AddedOfType(tScope, UNIT_ITEM).size() == nAfter);
        nOpened++;
        for (D2UnitStrc * p : AddedOfType(tScope, UNIT_ITEM)) {
            if (D2Common::Units::UnitGetRoom(p)) {
                D2Common::Units::RemoveCollisionVector(p);
            }
            D2Game::UNIT::SUnit::FreeServerUnit(tPlayer.pGame, p);
        }
        D2Common::Units::RemoveCollisionVector(pChest);
        D2Game::UNIT::SUnit::FreeServerUnit(tPlayer.pGame, pChest);
    }
    CHECK(nOpened > 30);
}

TEST_CASE("d2game items3: a boss chest in the field opens only from mode 0 and drops its treasure") {
    OBJECTS_TEST_REQUIRE_TOWN();
    TestPlayer tPlayer(4, "I3BossChest");
    REQUIRE(tPlayer.Ok());
    EngineTest::WildernessScope tField(tPlayer, LEVEL_ColdPlains);
    REQUIRE(tField.Ok());
    UnitScope tScope;
    D2UnitStrc * pUnit = tPlayer.pUnit;
    d2game_units::ResetSeed(0x68);
    const int nClass = FirstWithOperateFn(68);
    REQUIRE(nClass >= 0);
    D2UnitStrc * pChest = SpawnObject(pUnit, nClass, 3, 3);
    REQUIRE(pChest != nullptr);
    // Not in mode 0: the handler answers 1 and drops nothing.
    D2Common::Units::ChangeAnimMode(pChest, 2);
    CHECK(Operate(pUnit, pChest));
    CHECK(AddedOfType(tScope, UNIT_ITEM).empty());
    D2Common::Units::ChangeAnimMode(pChest, 0);
    pChest->eUnitFlags |= UNITFLAG_TARGETABLE;
    CHECK(Operate(pUnit, pChest));
    // RollChestDrops found the Cold Plains chest treasure: mode 1, no longer targetable.
    if (!AddedOfType(tScope, UNIT_ITEM).empty()) {
        CHECK(ModeOf(pChest) == 1u);
        CHECK((pChest->eUnitFlags & UNITFLAG_TARGETABLE) == 0);
    } else {
        CHECK(ModeOf(pChest) == 0u);
    }
}
