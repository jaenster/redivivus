// Redivivus' own code, not recovered from any Blizzard binary.
//
// A3Q5 The Blackened Temple branches the Act III quest cases leave out: the Compelling Orb's second
// blow with its guardian alive (the guardian fires the orb mist at the orb object), the council-kill
// credit in the council member's own room, Khalim's Will completed without the council, the party
// guards, gossip with no npc and the sequence filter's dead end. Expected values are the branches of
// the 1.14d functions (A3Q5.cpp.map).
#include "Redivivus/Server/test/engine/d2game_quests3/quests3_fixture.h"
#include "Redivivus/Server/test/engine/d2game_quests/quests_a3_fixture.h"

#include "Source/D2Common/DataTbls/ItemTbls.h"
#include "Source/D2Common/Inventory/Inventory.h"
#include "Source/D2Common/Items/Items.h"
#include "Source/D2Game/Items/ItemMode.h"
#include "Source/D2Common/Units/Missile.h"
#include "Source/D2Game/Quests/A3Q5.h"

using namespace D2GamePlayersQuestTest;
using namespace d2game_quests_a3;

namespace {

namespace A3Q5 = D2Game::Quests::QUESTS::A3Q5;

D2QuestDataStrc * Temple(TestPlayer & tPlayer) {
    return Quest(tPlayer.pGame, QUESTINT_TheBlackenedTemple);
}

// A new item of the code dropped at the player's feet, picked up and equipped in the right hand, as
// the 0x16 / 0x1A handlers would (the starting weapon removed first); null when any step refused it.
D2UnitStrc * Wield(TestPlayer & tPlayer, uint32_t dwCode) {
    D2UnitStrc * pOld = D2Common::INVENTORY::Inventory::GetEquipedWeapon(tPlayer.pUnit->pInventory);
    if (pOld) {
        Q::RemoveQuestItemFromPlayer(tPlayer.pGame, tPlayer.pUnit, D2Common::ITEMS::Items::GetItemsTxtCode(pOld));
    }
    const int32_t nClass = D2Common::DATATBLS::ItemTbls::ItemsConvertItemCodeToItemClassId(dwCode);
    D2UnitStrc * pItem = D2Game::ITEMS::Items::Drop::CreateFromTemplate(nullptr, nClass, tPlayer.pGame, 0, QUALITY_NORMAL, FALSE,
                                                                        FALSE, 30, 1, 0x1234, 0x5678);
    if (!pItem) {
        return nullptr;
    }
    D2Game::ITEMS::Items::Drop::DropItem(tPlayer.pGame, nullptr, pItem, D2Common::Units::UnitGetRoom(tPlayer.pUnit),
                                         D2Common::Units::GetXPosFromDynamicPathUnit(tPlayer.pUnit),
                                         D2Common::Units::GetYPosFromDynamicPathUnit(tPlayer.pUnit));
    uint32_t nResult = 0;
    D2Game::ITEMS::ItemMode::PickToCursor(tPlayer.pGame, tPlayer.pUnit, UnitGetId(pItem), &nResult);
    if (D2Common::INVENTORY::Inventory::INVENTORYGetHandItem(tPlayer.pUnit->pInventory) != pItem) {
        return nullptr;
    }
    BOOL bBad = 0;
    if (!D2Game::ITEMS::ItemMode::EquipItemToBodyLoc(tPlayer.pGame, tPlayer.pUnit, UnitGetId(pItem), BODYLOC_R_ARM, 1, &bBad)) {
        return nullptr;
    }
    return pItem;
}

}  // namespace

TEST_CASE("quests: A3Q5 the orb's second blow makes its guardian launch the orb mist at the orb object") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "q3a34Orb");
    REQUIRE(tPlayer.Ok());
    quests3::UnitsKeep tKeepUnits(tPlayer.pGame);  // frees what the case leaves (objects, loose items)
    REQUIRE(ToKurast(tPlayer));
    QuestScope tScope(tPlayer.pGame);
    quests3::SpawnScope tSpawn(tPlayer.pGame);
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2QuestDataStrc * pQuest = Temple(tPlayer);
    D2QuestDataA3Q5Strc * pBlock = pQuest->pQuestSpecificData.pA3Q5;
    D2BitBufferStrc * pRecord = Record(tPlayer);
    ClearSlot(pRecord, QUEST_KhalimsWill);
    ClearSlot(pRecord, QUEST_TheBlackenedTemple);

    ScopedObject tOrb(tPlayer, 404);  // objects.txt 404 compelling orb
    REQUIRE(tOrb.Get());
    // BossLaunchOrbAtObject halts without an object 0x182 in the guardian's rooms: one beside it
    ScopedObject tTarget(tPlayer, 0x182, 2, 2);
    REQUIRE(tTarget.Get());
    D2UnitStrc * pGuardian = quests3::MonsterBeside(tPlayer, MonsterUnitSkeleton1, 3, 3);
    REQUIRE(pGuardian);
    memset(pBlock, 0, sizeof(*pBlock));
    pBlock->nCompellingOrbGUID = (int32_t)UnitGetId(pGuardian);
    pBlock->nCompellingOrbUseCount = 1;
    pQuest->bIsNotIntroduction = 1;
    pQuest->nStateFlag = 6;
    REQUIRE(Wield(tPlayer, kWill));

    D2ObjectOperateFnArg tOp = MakeOperateArg(tPlayer, tOrb.Get());
    A3Q5::OperateFuncSmashCompellingOrb(&tOp);
    CHECK(pBlock->nCompellingOrbUseCount == 2);
    CHECK(Has(pRecord, QUEST_KhalimsWill, QUESTSTATE_Completed));
    // no Step0x04: the temple is not completed by the blow
    CHECK_FALSE(Has(pRecord, QUEST_TheBlackenedTemple, QUESTSTATE_Completed));
    CHECK_FALSE(Holds(tPlayer, kWill));
    // BossLaunchOrbAtObject: an Orbmist missile aimed at the 0x182 object
    D2UnitStrc * pMist = quests3::AddedOfClass(pGame, tSpawn, UNIT_MISSILE, MISSILE_Orbmist);
    REQUIRE(pMist);
    CHECK((uint32_t)D2Common::Units::Missile::GetTargetX(pMist) == UnitGetId(tTarget.Get()));
    CHECK(UnitGetMode(tOrb.Get()) == 1);
}

TEST_CASE("quests: A3Q5 the council kill credits a player in the council member's room") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "q3a34Trav");
    REQUIRE(tPlayer.Ok());
    REQUIRE(ToKurast(tPlayer));
    QuestScope tScope(tPlayer.pGame);
    quests3::SpawnScope tSpawn(tPlayer.pGame);
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2QuestDataA3Q5Strc * pBlock = Temple(tPlayer)->pQuestSpecificData.pA3Q5;
    D2BitBufferStrc * pRecord = Record(tPlayer);
    // a council member one tile off: the same room or an adjacent one, both credit
    D2UnitStrc * pCouncil = quests3::MonsterBeside(tPlayer, MonsterUnitSkeleton1, 1, 1);
    REQUIRE(pCouncil);
    pBlock->nLastKilledCouncilGUID = (int32_t)UnitGetId(pCouncil);

    // Completed already: nothing
    ClearSlot(pRecord, QUEST_KhalimsWill);
    ClearSlot(pRecord, QUEST_TheBlackenedTemple);
    Set(pRecord, QUEST_TheBlackenedTemple, QUESTSTATE_Completed);
    CHECK(A3Q5::PlayerCheckNearTravincal(pGame, tPlayer.pUnit, nullptr) == 0);
    CHECK_FALSE(Has(pRecord, QUEST_TheBlackenedTemple, QUESTSTATE_JustCompleted));

    // same room, Khalim's Will open: Step0x04 + JustCompleted
    ClearSlot(pRecord, QUEST_TheBlackenedTemple);
    CHECK(A3Q5::PlayerCheckNearTravincal(pGame, tPlayer.pUnit, nullptr) == 0);
    CHECK(Has(pRecord, QUEST_TheBlackenedTemple, QUESTSTATE_Step0x04));
    CHECK(Has(pRecord, QUEST_TheBlackenedTemple, QUESTSTATE_JustCompleted));
    CHECK_FALSE(Has(pRecord, QUEST_TheBlackenedTemple, QUESTSTATE_Completed));

    // same room, Khalim's Will done: straight to Completed
    ClearSlot(pRecord, QUEST_TheBlackenedTemple);
    Set(pRecord, QUEST_KhalimsWill, QUESTSTATE_Completed);
    A3Q5::PlayerCheckNearTravincal(pGame, tPlayer.pUnit, nullptr);
    CHECK(Has(pRecord, QUEST_TheBlackenedTemple, QUESTSTATE_Completed));

    // PartyMemberSetCompleted on a Completed player: untouched
    Unset(pRecord, QUEST_TheBlackenedTemple, QUESTSTATE_JustCompleted);
    A3Q5::PartyMemberSetCompleted(pGame, tPlayer.pUnit, pGame);
    CHECK_FALSE(Has(pRecord, QUEST_TheBlackenedTemple, QUESTSTATE_JustCompleted));
}

TEST_CASE("quests: A3Q5 Khalim's Will completed before the council leaves the temple open") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "q3a34Will");
    REQUIRE(tPlayer.Ok());
    REQUIRE(ToKurast(tPlayer));
    QuestScope tScope(tPlayer.pGame);
    ::SGAMEDATA * pGame = tPlayer.pGame;
    D2QuestDataStrc * pQuest = Temple(tPlayer);
    D2BitBufferStrc * pRecord = Record(tPlayer);
    ClearSlot(pRecord, QUEST_KhalimsWill);
    ClearSlot(pRecord, QUEST_TheBlackenedTemple);
    REQUIRE(GiveQuestItem(tPlayer, kHeart));
    A3Q5::PlayerCompleteKhalimsWill(pGame, tPlayer.pUnit, nullptr);
    CHECK(Has(pRecord, QUEST_KhalimsWill, QUESTSTATE_Completed));
    CHECK(Has(pRecord, QUEST_KhalimsWill, QUESTSTATE_JustCompleted));
    CHECK_FALSE(Holds(tPlayer, kHeart));
    // no Step0x04: the temple stays open
    CHECK_FALSE(Has(pRecord, QUEST_TheBlackenedTemple, QUESTSTATE_Completed));

    ClearSlot(pRecord, QUEST_KhalimsWill);
    CHECK(Gossip(A3Q5::NpcActivateCallback, pQuest, tPlayer, nullptr).empty());
    pQuest->nStateFlag = 5;
    pQuest->bIsNotIntroduction = 0;
    pQuest->nSequenceQuestId = (eD2Quests)77;
    CHECK_FALSE(A3Q5::SequenceFilter(pQuest));
}
