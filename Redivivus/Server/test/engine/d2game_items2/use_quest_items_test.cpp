// Redivivus' own code, not recovered from any Blizzard binary.
//
// Using items from the pack and the belt (D2Game ItemMode SpecialItemsBonuses, UseItemAtCoords,
// EquipStoredItem, Transmorgify): the quest items SpecialItemsBonuses handles by code (Book of Skill,
// Potion of Life, Malah's scroll, Token of Absolution), a rejuvenation potion drunk from the belt,
// equipping from the pack, and the transmogrify columns of misc.txt. Expected values come from the
// decompiled branches (addresses in the comments), the .txt tables and game facts.
#include "Redivivus/Server/test/engine/d2game_items/items_fixture.h"
#include "Redivivus/Server/test/engine/d2game_players/player_fixture.h"

#include "Source/D2Common/D2CharStatsTxt.h"
#include "Source/D2Common/QuestRecord/QuestRecord.h"
#include "Source/D2Common/Skills/Skills.h"
#include "Source/D2Game/Quests/QUESTS.h"
#include "Source/D2Game/Skills/SkillsServer.h"

using namespace d2game_items;
using D2GamePlayersTest::TestPlayer;

namespace d2game_items2_use {

bool Exists(uint32_t nGuid) {
    return D2Game::UNIT::SUnit::FindUnitFromTable(Town().pGame, UNIT_ITEM, nGuid) != nullptr;
}

// SpecialItemsBonuses as the 0x20 use-item handler calls it; *pbBad its bad-request out value.
BOOL UseFromPack(D2UnitStrc * pPlayer, D2UnitStrc * pItem, BOOL * pbBad) {
    *pbBad = 0;
    return IMode::SpecialItemsBonuses(Town().pGame, pPlayer, UnitGetId(pItem), GridX(pPlayer), GridY(pPlayer), pbBad);
}

D2BitBufferStrc * QuestRecord(D2UnitStrc * pPlayer) {
    return D2Game::Quests::QUESTS::GetQuestBitBuffer(Town().pGame, pPlayer);
}

D2CharStatsTxt * CharStats(int nClass) {
    return D2Common::ITEMS::Items::sgptDataTable->pTxtCharStats + nClass;
}

D2UnitStrc * BeltSlot(D2UnitStrc * pPlayer, int nSlot) {
    return Inv::GetItemInBeltSlot(InvOf(pPlayer), nSlot);
}

// A new item of the class picked up and put into the belt slot.
D2UnitStrc * ToBelt(D2UnitStrc * pPlayer, const char * szCode, int nSlot) {
    D2UnitStrc * pItem = GroundItem(szCode);
    if (!pItem) {
        return nullptr;
    }
    if (!PickUp(pPlayer, pItem)) {
        FreeGround(pItem);
        return nullptr;
    }
    BOOL bBad = 0;
    if (!IMode::TryPlaceInBelt(Town().pGame, pPlayer, UnitGetId(pItem), (uint32_t)nSlot, 0, &bBad)) {
        Inv::SetCursorItem(InvOf(pPlayer), nullptr);
        FreeItem(pItem);
        return nullptr;
    }
    return pItem;
}

}  // namespace d2game_items2_use

using namespace d2game_items2_use;

TEST_CASE("d2game items2: a Book of Skill is picked and read only while Radament's reward is pending") {
    ITEMS_TEST_REQUIRE_TOWN();
    TestPlayer tPlayer(0, "BookSkill");
    REQUIRE(tPlayer.Ok());
    D2UnitStrc * pPlayer = tPlayer.pUnit;
    D2BitBufferStrc * pRecord = QuestRecord(pPlayer);
    REQUIRE(pRecord != nullptr);
    // CheckIfPickable: 'ass ' (0x20737361) only with QUEST_RadamentsLair step 5 in the record.
    D2UnitStrc * pLoose = GroundItem("ass");
    REQUIRE(pLoose != nullptr);
    CHECK(IMode::CheckIfPickable(Town().pGame, pPlayer, pLoose) == 0);
    FreeGround(pLoose);
    D2Common::QuestRecord::SetQuestState(pRecord, QUEST_RadamentsLair, QUESTSTATE_Step0x05);
    D2UnitStrc * pBook = GiveItem(pPlayer, "ass", 0, 0);
    REQUIRE(pBook != nullptr);
    const uint32_t nGuid = UnitGetId(pBook);
    const int32_t nSkills = Stat(pPlayer, UNITSTAT_newskills);

    // SpecialItemsBonuses without step 5: handled (1), nothing used up.
    D2Common::QuestRecord::UnsetQuestState(pRecord, QUEST_RadamentsLair, QUESTSTATE_Step0x05);
    BOOL bBad = 0;
    CHECK(UseFromPack(pPlayer, pBook, &bBad) == 1);
    CHECK(bBad == 0);
    CHECK(Exists(nGuid));
    CHECK(Stat(pPlayer, UNITSTAT_newskills) == nSkills);

    // With step 5: the step is cleared, newskills + 1 and the book is consumed.
    D2Common::QuestRecord::SetQuestState(pRecord, QUEST_RadamentsLair, QUESTSTATE_Step0x05);
    CHECK(UseFromPack(pPlayer, pBook, &bBad) == 1);
    CHECK(Stat(pPlayer, UNITSTAT_newskills) == nSkills + 1);
    CHECK_FALSE(D2Common::QuestRecord::GetQuestState(pRecord, QUEST_RadamentsLair, QUESTSTATE_Step0x05));
    CHECK_FALSE(Exists(nGuid));
}

TEST_CASE("d2game items2: a Potion of Life adds 20 maximum life once the Golden Bird reward is pending") {
    ITEMS_TEST_REQUIRE_TOWN();
    TestPlayer tPlayer(1, "PotLife");
    REQUIRE(tPlayer.Ok());
    D2UnitStrc * pPlayer = tPlayer.pUnit;
    D2BitBufferStrc * pRecord = QuestRecord(pPlayer);
    REQUIRE(pRecord != nullptr);
    // CheckIfPickable: 'xyz ' only with QUEST_TheGoldenBird step 5.
    D2UnitStrc * pLoose = GroundItem("xyz");
    REQUIRE(pLoose != nullptr);
    CHECK(IMode::CheckIfPickable(Town().pGame, pPlayer, pLoose) == 0);
    FreeGround(pLoose);
    D2Common::QuestRecord::SetQuestState(pRecord, QUEST_TheGoldenBird, QUESTSTATE_Step0x05);
    D2UnitStrc * pPotion = GiveItem(pPlayer, "xyz", 0, 0);
    REQUIRE(pPotion != nullptr);
    const uint32_t nGuid = UnitGetId(pPotion);
    const int32_t nMax = D2Common::Stats::StatsEx::GetUnitStat(pPlayer, UNITSTAT_maxhp, 0);

    D2Common::QuestRecord::UnsetQuestState(pRecord, QUEST_TheGoldenBird, QUESTSTATE_Step0x05);
    BOOL bBad = 0;
    CHECK(UseFromPack(pPlayer, pPotion, &bBad) == 1);
    CHECK(Exists(nGuid));
    CHECK(D2Common::Stats::StatsEx::GetUnitStat(pPlayer, UNITSTAT_maxhp, 0) == nMax);

    // 'xyz ' (0x207a7978) with step 5: maxhp + 0x1400, 20 life in 8.8 fixed point (the game's
    // +20 life from Alkor's potion).
    D2Common::QuestRecord::SetQuestState(pRecord, QUEST_TheGoldenBird, QUESTSTATE_Step0x05);
    CHECK(UseFromPack(pPlayer, pPotion, &bBad) == 1);
    CHECK(D2Common::Stats::StatsEx::GetUnitStat(pPlayer, UNITSTAT_maxhp, 0) == nMax + 0x1400);
    CHECK_FALSE(D2Common::QuestRecord::GetQuestState(pRecord, QUEST_TheGoldenBird, QUESTSTATE_Step0x05));
    CHECK_FALSE(Exists(nGuid));
}

TEST_CASE("d2game items2: Malah's scroll is read once and adds 10 to every resistance in normal") {
    ITEMS_TEST_REQUIRE_TOWN();
    TestPlayer tPlayer(2, "Malah");
    REQUIRE(tPlayer.Ok());
    D2UnitStrc * pPlayer = tPlayer.pUnit;
    D2BitBufferStrc * pRecord = QuestRecord(pPlayer);
    REQUIRE(pRecord != nullptr);
    // CheckIfPickable: 'tr2 ' needs QUEST_PrisonOfIce step 8 and not step 7.
    D2UnitStrc * pLoose = GroundItem("tr2");
    REQUIRE(pLoose != nullptr);
    CHECK(IMode::CheckIfPickable(Town().pGame, pPlayer, pLoose) == 0);
    D2Common::QuestRecord::SetQuestState(pRecord, QUEST_PrisonOfIce, QUESTSTATE_Step0x08);
    D2Common::QuestRecord::SetQuestState(pRecord, QUEST_PrisonOfIce, QUESTSTATE_Step0x07);
    CHECK(IMode::CheckIfPickable(Town().pGame, pPlayer, pLoose) == 0);
    FreeGround(pLoose);
    D2Common::QuestRecord::UnsetQuestState(pRecord, QUEST_PrisonOfIce, QUESTSTATE_Step0x07);
    D2UnitStrc * pScroll = GiveItem(pPlayer, "tr2", 0, 0);
    REQUIRE(pScroll != nullptr);
    const uint32_t nGuid = UnitGetId(pScroll);
    const int32_t nFire = Stat(pPlayer, UNITSTAT_fireresist);
    const int32_t nCold = Stat(pPlayer, UNITSTAT_coldresist);

    // Read with step 7 already set: handled, nothing used up.
    D2Common::QuestRecord::SetQuestState(pRecord, QUEST_PrisonOfIce, QUESTSTATE_Step0x07);
    BOOL bBad = 0;
    CHECK(UseFromPack(pPlayer, pScroll, &bBad) == 1);
    CHECK(Exists(nGuid));

    D2Common::QuestRecord::UnsetQuestState(pRecord, QUEST_PrisonOfIce, QUESTSTATE_Step0x07);
    CHECK(UseFromPack(pPlayer, pScroll, &bBad) == 1);
    CHECK(D2Common::QuestRecord::GetQuestState(pRecord, QUEST_PrisonOfIce, QUESTSTATE_Step0x07));
    CHECK_FALSE(Exists(nGuid));
    // A5Q3 CalcBonusResistances: 10 per difficulty whose record has step 7; the shared game is
    // normal, so +10 (the game's +10 all resistances from the scroll).
    CHECK(Stat(pPlayer, UNITSTAT_fireresist) == nFire + 10);
    CHECK(Stat(pPlayer, UNITSTAT_coldresist) == nCold + 10);
}

TEST_CASE("d2game items2: a Token of Absolution refunds every stat and skill point") {
    ITEMS_TEST_REQUIRE_TOWN();
    TestPlayer tPlayer(4, "Token");
    REQUIRE(tPlayer.Ok());
    D2UnitStrc * pPlayer = tPlayer.pUnit;
    D2CharStatsTxt * pBase = CharStats(4);
    // Five points into strength and three into vitality, two skill points into Bash (barbarian).
    SetStat(pPlayer, UNITSTAT_strength, pBase->str + 5);
    SetStat(pPlayer, UNITSTAT_vitality, pBase->vit + 3);
    SetStat(pPlayer, UNITSTAT_statpts, 1);
    SetStat(pPlayer, UNITSTAT_newskills, 0);
    D2Game::SKILLS::SkillsServer::SetSkill(pPlayer, SKILL_Bash, 2, 1);
    REQUIRE(D2Common::Skills::GetSkillByIdAndOwner(pPlayer, SKILL_Bash, -1) != nullptr);

    D2UnitStrc * pToken = GiveItem(pPlayer, "toa", 0, 0);
    REQUIRE(pToken != nullptr);
    const uint32_t nGuid = UnitGetId(pToken);
    BOOL bBad = 0;
    // 'toa ': ClearSkills then ClearStats, the token consumed (no quest state needed).
    CHECK(UseFromPack(pPlayer, pToken, &bBad) == 1);
    CHECK_FALSE(Exists(nGuid));
    // ClearStats spends (charstats base - current) points on each stat: back to the base, the
    // difference into statpts.
    CHECK(Stat(pPlayer, UNITSTAT_strength) == pBase->str);
    CHECK(Stat(pPlayer, UNITSTAT_vitality) == pBase->vit);
    CHECK(Stat(pPlayer, UNITSTAT_dexterity) == pBase->dex);
    CHECK(Stat(pPlayer, UNITSTAT_energy) == pBase->_int);
    CHECK(Stat(pPlayer, UNITSTAT_statpts) == 1 + 5 + 3);
    // ClearSkills adds every class skill's level to newskills and sets it to 0.
    CHECK(Stat(pPlayer, UNITSTAT_newskills) == 2);
    D2SkillStrc * pBash = D2Common::Skills::GetSkillByIdAndOwner(pPlayer, SKILL_Bash, -1);
    if (pBash) {
        CHECK(D2Common::Skills::GetSkillLevel(pPlayer, pBash, 0) == 0);
    }
}

TEST_CASE("d2game items2: SpecialItemsBonuses refuses an unknown GUID, a ground item and a held cursor") {
    ITEMS_TEST_REQUIRE_TOWN();
    Hero tHero(0, "useref");
    REQUIRE(tHero.pPlayer != nullptr);
    BOOL bBad = 0;
    // No unit: *bResult = 1, returns 0.
    CHECK(IMode::SpecialItemsBonuses(Town().pGame, tHero.pPlayer, 0x7ffffff0, 0, 0, &bBad) == 0);
    CHECK(bBad == 1);
    // On the ground (mode 3, not Container): *bResult = 1, returns 0.
    D2UnitStrc * pGround = GroundItem("toa");
    REQUIRE(pGround != nullptr);
    CHECK(UseFromPack(tHero.pPlayer, pGround, &bBad) == 0);
    CHECK(bBad == 1);
    CHECK(Exists(UnitGetId(pGround)));
    FreeGround(pGround);
    // A pack item that is not useable (a cap): bad request.
    D2UnitStrc * pCap = GiveItem(tHero.pPlayer, "cap", 0, 0);
    REQUIRE(pCap != nullptr);
    CHECK(UseFromPack(tHero.pPlayer, pCap, &bBad) == 0);
    CHECK(bBad == 1);
    // Something on the cursor: refused without the bad flag.
    D2UnitStrc * pToken = GiveItem(tHero.pPlayer, "toa", 4, 0);
    REQUIRE(pToken != nullptr);
    D2UnitStrc * pHeld = GroundItem("hp1");
    REQUIRE(PickUp(tHero.pPlayer, pHeld));
    CHECK(UseFromPack(tHero.pPlayer, pToken, &bBad) == 0);
    CHECK(bBad == 0);
    CHECK(Exists(UnitGetId(pToken)));
    Inv::SetCursorItem(InvOf(tHero.pPlayer), nullptr);
    FreeItem(pHeld);
}

TEST_CASE("d2game items2: a rejuvenation potion drunk from the belt restores 35 percent and the column drops") {
    ITEMS_TEST_REQUIRE_TOWN();
    Hero tHero(3, "rejuv");
    REQUIRE(tHero.pPlayer != nullptr);
    D2UnitStrc * pPlayer = tHero.pPlayer;
    SetStat(pPlayer, UNITSTAT_strength, 250);
    SetStat(pPlayer, UNITSTAT_level, 99);
    // A sash (lbl): belts.txt gives it two rows, slots 0..7; slot 4 sits above slot 0.
    REQUIRE(WearItem(pPlayer, "lbl", BODYLOC_BELT) != nullptr);
    D2UnitStrc * pLow = ToBelt(pPlayer, "rvs", 0);
    D2UnitStrc * pHigh = ToBelt(pPlayer, "rvs", 4);
    REQUIRE(pLow != nullptr);
    REQUIRE(pHigh != nullptr);
    REQUIRE(BeltSlot(pPlayer, 0) == pLow);
    REQUIRE(BeltSlot(pPlayer, 4) == pHigh);

    const int32_t nMaxHp = Stat(pPlayer, UNITSTAT_maxhp);
    const int32_t nMaxMana = Stat(pPlayer, UNITSTAT_maxmana);
    SetStat(pPlayer, UNITSTAT_hitpoints, 256);
    SetStat(pPlayer, UNITSTAT_mana, 0);
    const uint32_t nLowGuid = UnitGetId(pLow);
    int32_t bBad = 0;
    // A belt item that is not in Belt mode is refused as bad: a pack item.
    D2UnitStrc * pPack = GiveItem(pPlayer, "rvs", 0, 0);
    REQUIRE(pPack != nullptr);
    CHECK(IMode::UseItemAtCoords(Town().pGame, pPlayer, UnitGetId(pPack), 0, 0, &bBad, 0) == 0);
    CHECK(bBad == 1);

    REQUIRE(IMode::UseItemAtCoords(Town().pGame, pPlayer, nLowGuid, 0, 0, &bBad, 0) == 1);
    CHECK(bBad == 0);
    CHECK_FALSE(Exists(nLowGuid));
    // misc.txt rvs: pSpell 5 (ItemApplyPercentRestoration), hitpoints 35 and mana 35 percent of the
    // maximum, D2ApplyPercent = max * 35 / 100 for values this small.
    const int32_t nHpWant = 256 + nMaxHp * 35 / 100;
    CHECK(Stat(pPlayer, UNITSTAT_hitpoints) == (nHpWant < nMaxHp ? nHpWant : nMaxHp));
    CHECK(Stat(pPlayer, UNITSTAT_mana) == nMaxMana * 35 / 100);
    // SortBeltColumn (mac 001beb16 area): the potion above moves down into the emptied slot.
    CHECK(BeltSlot(pPlayer, 0) == pHigh);
    CHECK(BeltSlot(pPlayer, 4) == nullptr);
}

TEST_CASE("d2game items2: EquipStoredItem moves a pack item onto the body when the requirements are met") {
    ITEMS_TEST_REQUIRE_TOWN();
    Hero tHero(0, "eqstore");
    REQUIRE(tHero.pPlayer != nullptr);
    D2UnitStrc * pPlayer = tHero.pPlayer;
    // The amazon's charstats.txt start: CreateUnit gives a client-less player no stats.
    SetStat(pPlayer, UNITSTAT_strength, CharStats(0)->str);
    SetStat(pPlayer, UNITSTAT_dexterity, CharStats(0)->dex);
    SetStat(pPlayer, UNITSTAT_level, 1);
    D2UnitStrc * pCap = GiveItem(pPlayer, "cap", 0, 0);
    REQUIRE(pCap != nullptr);
    // An unknown GUID or an item not in Container mode is refused.
    CHECK(IMode::EquipStoredItem(Town().pGame, pPlayer, 0x7ffffff1, BODYLOC_HEAD) == 0);
    D2UnitStrc * pGround = GroundItem("cap");
    REQUIRE(pGround != nullptr);
    CHECK(IMode::EquipStoredItem(Town().pGame, pPlayer, (int32_t)UnitGetId(pGround), BODYLOC_HEAD) == 0);
    CHECK(ModeOf(pGround) == eD2ItemAnimMode_ns::Ground);
    FreeGround(pGround);

    // Plate mail (plt): items.txt reqstr 65, above the amazon's charstats.txt strength of 20.
    D2UnitStrc * pPlate = GiveItem(pPlayer, "plt", 2, 0);
    REQUIRE(pPlate != nullptr);
    REQUIRE(ItemsTxt("plt")->nReqStr > Stat(pPlayer, UNITSTAT_strength));
    CHECK(IMode::EquipStoredItem(Town().pGame, pPlayer, (int32_t)UnitGetId(pPlate), BODYLOC_TORSO) == 0);
    CHECK(ModeOf(pPlate) == eD2ItemAnimMode_ns::Container);

    REQUIRE(IMode::EquipStoredItem(Town().pGame, pPlayer, (int32_t)UnitGetId(pCap), BODYLOC_HEAD) == 1);
    CHECK(ModeOf(pCap) == eD2ItemAnimMode_ns::Equipment);
    CHECK(CItems::GetBodyLocation(pCap) == BODYLOC_HEAD);
    CHECK(Inv::GetItemByGridOffset(InvOf(pPlayer), BODYLOC_HEAD) == pCap);
    // The cap's armor class counts on the player now.
    CHECK(Stat(pPlayer, UNITSTAT_armorclass) >= Stat(pCap, UNITSTAT_armorclass));
}

TEST_CASE("d2game items2: a transmogrified pack item becomes its misc.txt TMogType within TMogMin..TMogMax") {
    ITEMS_TEST_REQUIRE_TOWN();
    Hero tHero(5, "tmog");
    REQUIRE(tHero.pPlayer != nullptr);
    D2UnitStrc * pPlayer = tHero.pPlayer;
    const int nRows = Drop::GetItemsTxtCount();
    int nDone = 0;
    for (int nClass = 0; nClass < nRows; nClass++) {
        D2ItemsTxt * pTxt = D2Common::DATATBLS::ItemTbls::ItemsGetLine((uint32_t)nClass);
        if (!pTxt || !pTxt->bTransmogrify) {
            continue;
        }
        const int nMin = pTxt->bTMogMin;
        const int nMax = pTxt->bTMogMax;
        int nTarget = -1;
        REQUIRE(D2Common::DATATBLS::ItemTbls::ConvertItemCodeToClassIdAndGetItemsTxtLine((uint32_t)pTxt->dwTMogType, &nTarget));
        CAPTURE(nClass);
        D2UnitStrc * pItem = Drop::CreateFromTemplate(nullptr, nClass, Town().pGame, 0, QUALITY_NORMAL, FALSE, FALSE, 10, 1, 0x1234, 0x5678);
        REQUIRE(pItem != nullptr);
        OnGround(pItem);
        REQUIRE(PickUp(pPlayer, pItem));
        // On the cursor (not Container mode) nothing happens.
        CHECK(IMode::Transmorgify(Town().pGame, pPlayer, pItem) == 0);
        REQUIRE(ToGrid(pPlayer, pItem, 0, 0));
        const uint32_t nGuid = UnitGetId(pItem);
        D2Common::Seed::InitSeedParam666(&pPlayer->sSeed, 0x4d00 + nClass);
        CHECK(IMode::Transmorgify(Town().pGame, pPlayer, pItem) == 1);
        CHECK_FALSE(Exists(nGuid));
        D2UnitStrc * pNew = nullptr;
        for (D2UnitStrc * p = Inv::GetFirstItem(InvOf(pPlayer)); p; p = Inv::GetNextItem(p)) {
            if ((int)p->nClassId == nTarget) {
                pNew = p;
            }
        }
        REQUIRE(pNew != nullptr);
        CHECK(ModeOf(pNew) == eD2ItemAnimMode_ns::Container);
        const int32_t nQuantity = Stat(pNew, UNITSTAT_quantity);
        if (nMin > 0 && nMax > 0) {
            // RandomRandomNumberSelector(max - min) + min.
            CHECK(nQuantity >= nMin);
            CHECK(nQuantity <= nMax);
        } else {
            CHECK(nQuantity == 0);
        }
        IMode::DeleteItemFromInventory(Town().pGame, pPlayer, pNew, 0);
        nDone++;
    }
    CHECK(nDone > 0);
    // A row without Transmogrify: 0.
    D2UnitStrc * pCap = GiveItem(pPlayer, "cap", 0, 0);
    REQUIRE(pCap != nullptr);
    CHECK(IMode::Transmorgify(Town().pGame, pPlayer, pCap) == 0);
}
