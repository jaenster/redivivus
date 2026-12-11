// Redivivus' own code, not recovered from any Blizzard binary.
//
// Town services other than the store (D2Game SUNITNPC): Deckard Cain's identify and the
// mercenary hire checks. Expected values follow the decompiled conditions (HandleIdentify,
// ProcessMercHire) and the quest rules they encode.
#include "Redivivus/Server/test/engine/d2game_items/npc_fixture.h"

#include "Source/D2Common/QuestRecord/QuestRecord.h"
#include "Source/D2Game/Player/PlayerPets.h"

using namespace d2game_items;

namespace {

// The town Cains HandleIdentify serves (monstats rows 0xf4, 0xf5, 0xf6, 0x109, 0x208).
constexpr int32_t kTownCain = 0x109;

D2BitBufferStrc * QuestsOf(D2UnitStrc * pPlayer) {
    return D2Game::Quests::QUESTS::GetQuestBitBuffer(Town().pGame, pPlayer);
}

bool Identified(D2UnitStrc * pItem) {
    return CItems::CheckItemFlag(pItem, ITEMFLAG_IDENTIFIED, __LINE__, (char *)__FILE__) != 0;
}

// A magic ring and amulet in the pack, unidentified as a monster drop is (the identified flag clear;
// CreateFromTemplate makes them identified).
void GiveUnidentified(D2UnitStrc * pPlayer, D2UnitStrc ** ppA, D2UnitStrc ** ppB) {
    *ppA = GiveItem(pPlayer, "rin", 0, 0, false, QUALITY_MAGIC);
    *ppB = GiveItem(pPlayer, "amu", 1, 0, false, QUALITY_MAGIC);
    for (D2UnitStrc * p : {*ppA, *ppB}) {
        if (p) {
            CItems::EditItemDataItemFlag(p, ITEMFLAG_IDENTIFIED, 0);
        }
    }
}

// A free (not hired) slot of the NPC's hire list, or null.
D2MercForHire * FreeHireSlot(Npc & tNpc) {
    D2GameNpcStrc * pData = tNpc.Data();
    if (!pData || !pData->pHirelingSlots) {
        return nullptr;
    }
    int nFirst = 0;
    int nLast = 0;
    int nClass = 0;
    const int32_t nCount = D2Game::PLAYER::PlayerPets::GetHirelingNamesAndSize(Town().pGame, UnitGetClass(tNpc.pNpc), &nFirst, &nLast, &nClass);
    for (int i = 0; i < nCount; i++) {
        D2MercForHire & tSlot = pData->pHirelingSlots[i];
        if (tSlot.field5_0xc && !tSlot.bActive && tSlot.nNameStringId == nFirst + i) {
            return &tSlot;
        }
    }
    return nullptr;
}

bool HasMerc(D2UnitStrc * pPlayer) {
    return D2Game::PLAYER::PlayerPets::PetsHasMercenary(Town().pGame, pPlayer) != 0;
}

}  // namespace

TEST_CASE("d2game items: before his quest is done Cain charges 100 gold per unidentified item") {
    ITEMS_TEST_REQUIRE_TOWN();
    // HandleIdentify: without The Search for Cain completed (or its reward waiting), the cost is
    // 100 x the unidentified count, taken from the pack first, then the stash
    // (CheckIfPlayerCanAffordCost).
    Npc tCain(kTownCain);
    REQUIRE(tCain.pNpc != nullptr);
    {
        Hero tHero(0);
        SetStat(tHero.pPlayer, UNITSTAT_level, 10);
        SetStat(tHero.pPlayer, UNITSTAT_gold, 5000);
        D2UnitStrc * pA = nullptr;
        D2UnitStrc * pB = nullptr;
        GiveUnidentified(tHero.pPlayer, &pA, &pB);
        REQUIRE(pA != nullptr);
        REQUIRE(pB != nullptr);
        REQUIRE_FALSE(Identified(pA));
        REQUIRE_FALSE(Identified(pB));
        tCain.Talk(tHero.pPlayer);
        NPC::HandleIdentify(Town().pGame, tHero.pPlayer, tCain.Guid());
        CHECK(Identified(pA));
        CHECK(Identified(pB));
        CHECK(Stat(tHero.pPlayer, UNITSTAT_gold) == 5000 - 200);
        tCain.Close(tHero.pPlayer);
    }
    {
        // 150 in the pack and 100 in the stash: 200 is paid as 150 + 50.
        Hero tHero(0);
        SetStat(tHero.pPlayer, UNITSTAT_gold, 150);
        SetStat(tHero.pPlayer, UNITSTAT_goldbank, 100);
        D2UnitStrc * pA = nullptr;
        D2UnitStrc * pB = nullptr;
        GiveUnidentified(tHero.pPlayer, &pA, &pB);
        REQUIRE(pA != nullptr);
        tCain.Talk(tHero.pPlayer);
        NPC::HandleIdentify(Town().pGame, tHero.pPlayer, tCain.Guid());
        CHECK(Identified(pA));
        CHECK(Stat(tHero.pPlayer, UNITSTAT_gold) == 0);
        CHECK(Stat(tHero.pPlayer, UNITSTAT_goldbank) == 50);
        tCain.Close(tHero.pPlayer);
    }
    {
        // 199 gold for two items: nothing is identified and nothing paid.
        Hero tHero(0);
        SetStat(tHero.pPlayer, UNITSTAT_gold, 199);
        D2UnitStrc * pA = nullptr;
        D2UnitStrc * pB = nullptr;
        GiveUnidentified(tHero.pPlayer, &pA, &pB);
        REQUIRE(pA != nullptr);
        REQUIRE(pB != nullptr);
        tCain.Talk(tHero.pPlayer);
        NPC::HandleIdentify(Town().pGame, tHero.pPlayer, tCain.Guid());
        CHECK_FALSE(Identified(pA));
        CHECK_FALSE(Identified(pB));
        CHECK(Stat(tHero.pPlayer, UNITSTAT_gold) == 199);
        tCain.Close(tHero.pPlayer);
    }
}

TEST_CASE("d2game items: after The Search for Cain he identifies the whole pack for free") {
    ITEMS_TEST_REQUIRE_TOWN();
    Hero tHero(0);
    SetStat(tHero.pPlayer, UNITSTAT_gold, 5000);
    D2UnitStrc * pA = nullptr;
    D2UnitStrc * pB = nullptr;
    GiveUnidentified(tHero.pPlayer, &pA, &pB);
    REQUIRE(pA != nullptr);
    REQUIRE(pB != nullptr);
    Npc tCain(kTownCain);
    REQUIRE(tCain.pNpc != nullptr);
    tCain.Talk(tHero.pPlayer);
    D2Common::QuestRecord::SetQuestState(QuestsOf(tHero.pPlayer), QUEST_TheSearchForCain, QUESTSTATE_Completed);
    SetStat(tHero.pPlayer, UNITSTAT_gold, 0);  // even with an empty purse
    NPC::HandleIdentify(Town().pGame, tHero.pPlayer, tCain.Guid());
    CHECK(Identified(pA));
    CHECK(Identified(pB));
    CHECK(Stat(tHero.pPlayer, UNITSTAT_gold) == 0);
    tCain.Close(tHero.pPlayer);
}

TEST_CASE("d2game items: identify is refused by a non-Cain NPC or one not being talked to") {
    ITEMS_TEST_REQUIRE_TOWN();
    Hero tHero(0);
    D2UnitStrc * pA = nullptr;
    D2UnitStrc * pB = nullptr;
    GiveUnidentified(tHero.pPlayer, &pA, &pB);
    REQUIRE(pA != nullptr);
    D2Common::QuestRecord::SetQuestState(QuestsOf(tHero.pPlayer), QUEST_TheSearchForCain, QUESTSTATE_Completed);
    Npc tCain(kTownCain);
    Npc tAkara(kAkara, -2, 0);
    REQUIRE(tCain.pNpc != nullptr);
    REQUIRE(tAkara.pNpc != nullptr);
    // Cain, but the player is not talking to him.
    NPC::HandleIdentify(Town().pGame, tHero.pPlayer, tCain.Guid());
    CHECK_FALSE(Identified(pA));
    // Talking to Akara: she is not in HandleIdentify's class list.
    tAkara.Talk(tHero.pPlayer);
    NPC::HandleIdentify(Town().pGame, tHero.pPlayer, tAkara.Guid());
    CHECK_FALSE(Identified(pA));
    tAkara.Close(tHero.pPlayer);
}

TEST_CASE("d2game items: Kashya refuses to hire to a low player before Sisters' Burial Grounds") {
    ITEMS_TEST_REQUIRE_TOWN();
    Hero tHero(0);
    SetStat(tHero.pPlayer, UNITSTAT_level, 5);
    SetStat(tHero.pPlayer, UNITSTAT_gold, 9000);
    Npc tKashya(kKashya);
    REQUIRE(tKashya.pNpc != nullptr);
    tKashya.Talk(tHero.pPlayer);
    tKashya.Menu(tHero.pPlayer, 3);
    D2MercForHire * pSlot = FreeHireSlot(tKashya);
    REQUIRE(pSlot != nullptr);
    // ProcessMercHire: Kashya below level 8 needs the quest completed.
    NPC::CheckAndProcessMercHire(Town().pGame, tHero.pPlayer, (int32_t)tKashya.Guid(), pSlot->nNameStringId);
    CHECK_FALSE(pSlot->bActive);
    CHECK_FALSE(HasMerc(tHero.pPlayer));
    CHECK(Stat(tHero.pPlayer, UNITSTAT_gold) == 9000);
    tKashya.Close(tHero.pPlayer);
}

TEST_CASE("d2game items: a hire with no gold or a bad name id is refused") {
    ITEMS_TEST_REQUIRE_TOWN();
    Hero tHero(0);
    SetStat(tHero.pPlayer, UNITSTAT_level, 20);
    Npc tKashya(kKashya);
    REQUIRE(tKashya.pNpc != nullptr);
    tKashya.Talk(tHero.pPlayer);
    tKashya.Menu(tHero.pPlayer, 3);
    D2MercForHire * pSlot = FreeHireSlot(tKashya);
    REQUIRE(pSlot != nullptr);
    // hireling.txt costs are positive, so an empty purse cannot pay.
    NPC::CheckAndProcessMercHire(Town().pGame, tHero.pPlayer, (int32_t)tKashya.Guid(), pSlot->nNameStringId);
    CHECK_FALSE(pSlot->bActive);
    CHECK_FALSE(HasMerc(tHero.pPlayer));
    // A name id outside Kashya's range.
    SetStat(tHero.pPlayer, UNITSTAT_gold, 100000);
    NPC::CheckAndProcessMercHire(Town().pGame, tHero.pPlayer, (int32_t)tKashya.Guid(), 0xfff0);
    CHECK_FALSE(HasMerc(tHero.pPlayer));
    CHECK(Stat(tHero.pPlayer, UNITSTAT_gold) == 100000);
    // The right id for an NPC the player is not talking to.
    tKashya.Close(tHero.pPlayer);
    NPC::CheckAndProcessMercHire(Town().pGame, tHero.pPlayer, (int32_t)tKashya.Guid(), pSlot->nNameStringId);
    CHECK_FALSE(pSlot->bActive);
    CHECK_FALSE(HasMerc(tHero.pPlayer));
}
