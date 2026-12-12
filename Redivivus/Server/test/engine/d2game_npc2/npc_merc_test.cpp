// Redivivus' own code, not recovered from any Blizzard binary.
//
// A mercenary's life through the client packets: Kashya's hire list (0x38 menu 3, SendMercForHireList),
// the hire (0x36, SUNITNPC ProcessMercHire), the revive (0x62, ResurrectMerc and ResurrectHireling),
// Akara healing the merc with the player, and handing the merc items (0x61, PlayerMsg
// ReceiveMercEquipItem and its sMercCanEquipItem / sMercSwapEquippedItem / sEquipOrUnequipMercItem).
#include "Redivivus/Server/test/engine/d2game_players/player_fixture.h"
#include "Redivivus/Server/test/engine/d2game_players/quests_test_scope.h"
#include "Redivivus/Server/test/engine/d2game_items/npc_fixture.h"

#include "Source/D2Common/Merc.h"
#include "Source/D2Common/Collision.h"
#include "Source/D2Game/Player/PlayerMsg.h"
#include "Source/D2Game/Player/PlayerPets.h"

#include <string.h>

#include <vector>

using namespace D2GamePlayersTest;

namespace npc2_merc {

namespace QT = D2GamePlayersQuestTest;
namespace It = d2game_items;
namespace Pets = D2Game::PLAYER::PlayerPets;
namespace SX = D2Common::Stats::StatsEx;

constexpr uint32_t kKashya = 0x96;
constexpr uint32_t kAkara = 0x94;
constexpr int32_t kHireable = 7;  // PetType.txt "hireable"
constexpr int32_t kOk = 0;

int32_t Send(TestPlayer & tPlayer, const std::vector<uint8_t> & a) {
    std::vector<char> aBytes(a.begin(), a.end());
    return (int32_t)D2Game::PLAYER::PlayerMsg::HandleIncomingPacketAfterClientCheck(tPlayer.pGame, tPlayer.pUnit, aBytes.data(),
                                                                                    (uint32_t)aBytes.size());
}

void PutU32(std::vector<uint8_t> & a, uint32_t n) {
    for (int i = 0; i < 4; i++) {
        a.push_back((uint8_t)(n >> (8 * i)));
    }
}

std::vector<uint8_t> Pkt3(uint8_t nOp, uint32_t a, uint32_t b) {
    std::vector<uint8_t> v(1, nOp);
    PutU32(v, a);
    PutU32(v, b);
    return v;
}

// The 15-byte 0x2A NPC transaction answer: [0x2a][trade type][result][4 pad][unit guid][gold].
struct Txn {
    bool bFound = false;
    int nResult = -1;
    uint32_t nGuid = 0;
    int32_t nGold = 0;
};

Txn FindTxn(const std::vector<uint8_t> & aStream) {
    Txn t;
    const std::vector<uint8_t> p = FindFramedPacket(aStream, 0x2a, 15);
    if (!p.empty()) {
        t.bFound = true;
        t.nResult = p[2];
        t.nGuid = ReadU32(&p[7]);
        t.nGold = (int32_t)ReadU32(&p[11]);
    }
    return t;
}

// The 0x4E entries of a hire list: name string id and seed.
std::vector<std::pair<uint16_t, uint32_t>> HireList(const std::vector<uint8_t> & aStream) {
    std::vector<std::pair<uint16_t, uint32_t>> a;
    for (const std::vector<uint8_t> & p : SplitPackets(aStream)) {
        if (p.size() == 7 && p[0] == 0x4e) {
            a.push_back(std::make_pair(ReadU16(&p[1]), ReadU32(&p[3])));
        }
    }
    return a;
}

// Kashya's shared hire slots, saved and put back: a hire marks a slot taken for every later player.
struct SlotScope {
    D2GameNpcStrc * pData = nullptr;
    D2MercForHire * pSlots = nullptr;
    std::vector<D2MercForHire> aSaved;
    int32_t nInit = 0;
    explicit SlotScope(D2GameNpcStrc * p) : pData(p) {}
    void Save() {
        if (pData && pData->pHirelingSlots) {
            pSlots = pData->pHirelingSlots;
            aSaved.assign(pSlots, pSlots + 0x45);
        }
    }
    ~SlotScope() {
        if (pData && pSlots && pData->pHirelingSlots == pSlots) {
            memcpy(pSlots, aSaved.data(), sizeof(D2MercForHire) * aSaved.size());
        }
    }
};

D2GameNpcStrc * NpcData(::SGAMEDATA * pGame, D2UnitStrc * pNpc) {
    int nIndex = 0;
    return D2Game::UNIT::sunitproxy::GetGameNpcByUnit(pGame, pNpc, &nIndex);
}

// Frees the player's mercenary the way the pet lists go (FreePets frees the hireling's unit).
void DropMerc(TestPlayer & tPlayer) {
    if (D2UnitStrc * pMerc = Pets::GetUnitPetByTypeId(tPlayer.pGame, tPlayer.pUnit, kHireable, 1)) {
        ClearUnitCollision(pMerc);
    }
    Pets::FreePets(tPlayer.pGame, tPlayer.pUnit);
    Pets::AllocPets(tPlayer.pGame, tPlayer.pUnit);
}

// Talks to Kashya (0x13), opens her hire list (0x38 menu 3) and hires its first entry (0x36).
// Returns the merc, null when any step failed.
struct Hire {
    TestPlayer & tPlayer;
    QT::ScopedNpc tKashya;
    SlotScope tSlots;
    std::vector<std::pair<uint16_t, uint32_t>> aList;
    Txn tTxn;
    D2UnitStrc * pMerc = nullptr;
    int32_t nGoldBefore = 0;

    explicit Hire(TestPlayer & t) : tPlayer(t), tKashya(t, kKashya), tSlots(nullptr) {
        if (!tKashya.Get()) {
            return;
        }
        tSlots.pData = NpcData(tPlayer.pGame, tKashya.Get());
        const uint32_t nNpc = UnitGetId(tKashya.Get());
        D2Game::Quests::QUESTS::OnPlayerJoinGame(tPlayer.pGame, tPlayer.pUnit, 0);
        if (Send(tPlayer, Pkt3(0x13, UNIT_MONSTER, nNpc)) != kOk) {
            return;
        }
        tPlayer.Drain();
        std::vector<uint8_t> aMenu = Pkt3(0x38, 3, nNpc);
        PutU32(aMenu, 0);
        Send(tPlayer, aMenu);
        tSlots.Save();
        aList = HireList(tPlayer.Drain());
        if (aList.empty()) {
            return;
        }
        nGoldBefore = SX::GetUnitStat(tPlayer.pUnit, UNITSTAT_gold, 0);
        Send(tPlayer, Pkt3(0x36, nNpc, aList[0].first));
        tTxn = FindTxn(tPlayer.Drain());
        pMerc = Pets::GetUnitPetByTypeId(tPlayer.pGame, tPlayer.pUnit, kHireable, 0);
    }
    ~Hire() {
        DropMerc(tPlayer);
        if (tKashya.Get()) {
            It::NPC::CloseNpcInteraction(tPlayer.pGame, tPlayer.pUnit, tKashya.Get());
        }
    }
    Hire(const Hire &) = delete;
    Hire & operator=(const Hire &) = delete;
};

void Prepare(TestPlayer & tPlayer, int32_t nGold) {
    SX::SetUnitStat(tPlayer.pUnit, UNITSTAT_level, 30, 0);
    SX::SetUnitStat(tPlayer.pUnit, UNITSTAT_gold, nGold, 0);
    SX::SetUnitStat(tPlayer.pUnit, UNITSTAT_goldbank, 0, 0);
}

}  // namespace npc2_merc

using namespace npc2_merc;

TEST_CASE("npc2: Kashya's hire list and a hire at the hireling.txt price") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(0, "Npc2Hire");
    REQUIRE(tPlayer.Ok());
    Prepare(tPlayer, 100000);
    Hire tHire(tPlayer);
    REQUIRE(tHire.tSlots.pData != nullptr);
    REQUIRE(tHire.tSlots.pSlots != nullptr);

    // SendMercForHireList sends one 0x4E per slot that InitNpcInventory picked (field5_0xc) and no
    // player hired; InitNpcInventory picks 10 of hireling.txt's name range.
    int nOpen = 0;
    for (int i = 0; i < 0x45; i++) {
        if (tHire.tSlots.aSaved[i].field5_0xc && !tHire.tSlots.aSaved[i].bActive) {
            nOpen++;
        }
    }
    CHECK(nOpen <= 10);
    CHECK((int)tHire.aList.size() == nOpen);
    D2HirelingTxt * pTxt = D2Common::DATATBLS::MonsterTbls::GetHirelingEntry(1, kKashya, 0, nullptr);
    REQUIRE(pTxt != nullptr);
    const int nFirst = pTxt->nNameFirst;
    const int nLast = pTxt->nNameLast;
    for (const auto & e : tHire.aList) {
        CHECK((int)e.first >= nFirst);
        CHECK((int)e.first <= nLast);
    }

    // The hire: 0x2A result 5 naming the new hireling, the slot taken.
    REQUIRE(tHire.pMerc != nullptr);
    CHECK(tHire.tTxn.nResult == 5);
    CHECK(tHire.tTxn.nGuid == UnitGetId(tHire.pMerc));
    const int32_t nGold = SX::GetUnitStat(tPlayer.pUnit, UNITSTAT_gold, 0);
    CHECK(tHire.tTxn.nGold == nGold);
    CHECK(tHire.tSlots.pSlots[tHire.aList[0].first - nFirst].bActive == 1);
    // RollMercStats (006637f0): level = buyer level - 5 + (roll % 5), price = max(gold,
    // (diff * 15 + 100) * gold / 100) with diff = level - level of the hireling.txt row it picked (the
    // pet's type; the act 1 normal rows differ in gold).
    const int32_t nLevel = SX::StatsGetCurrentStat(tHire.pMerc, UNITSTAT_level, 0);
    CHECK(nLevel >= 25);
    CHECK(nLevel <= 29);
    D2PetDataStrc * pPet = Pets::GetPlayersPetData(tPlayer.pUnit, UnitGetId(tHire.pMerc));
    REQUIRE(pPet != nullptr);
    D2HirelingTxt * pRow = nullptr;
    for (D2HirelingTxt * p = D2Common::DATATBLS::MonsterTbls::GetHirelingDataTable(1, 0, 0, nullptr); p;
         p = D2Common::DATATBLS::MonsterTbls::GetHirelingDataTable(1, 0, 0, p)) {
        if (p->id == pPet->nType) {
            pRow = p;
        }
    }
    REQUIRE(pRow != nullptr);
    const int nTxtGold = pRow->gold;
    const int nTxtLevel = pRow->level;
    int32_t nCost = ((nLevel - nTxtLevel) * 15 + 100) * nTxtGold / 100;
    if (nCost < nTxtGold) {
        nCost = nTxtGold;
    }
    CHECK(tHire.nGoldBefore - nGold == nCost);
}

TEST_CASE("npc2: Kashya revives a dead hireling for 15 x level squared / 2 gold") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(0, "Npc2Revive");
    REQUIRE(tPlayer.Ok());
    Prepare(tPlayer, 100000);
    Hire tHire(tPlayer);
    REQUIRE(tHire.pMerc != nullptr);
    D2UnitStrc * pMerc = tHire.pMerc;
    const uint32_t nNpc = UnitGetId(tHire.tKashya.Get());
    std::vector<uint8_t> aRevive(1, 0x62);
    PutU32(aRevive, nNpc);

    // An NPC that is not the interacted one: result 9.
    std::vector<uint8_t> aBad(1, 0x62);
    PutU32(aBad, 0x7fffff00);
    tPlayer.Drain();
    CHECK(Send(tPlayer, aBad) == kOk);
    CHECK(FindTxn(tPlayer.Drain()).nResult == 9);

    // The hireling dies (ServerUnitRemovePetFromUnit keeps it, flagged dead).
    ClearUnitCollision(pMerc);
    Pets::ServerUnitRemovePetFromUnit(tPlayer.pGame, tPlayer.pUnit, pMerc);
    REQUIRE(Pets::GetUnitPetByTypeId(tPlayer.pGame, tPlayer.pUnit, kHireable, 0) == nullptr);
    REQUIRE(Pets::GetUnitPetByTypeId(tPlayer.pGame, tPlayer.pUnit, kHireable, 1) == pMerc);

    // GetReviveCost (006637b0): level * level / 2 * 15, at most 50000.
    const int32_t nLevel = SX::StatsGetCurrentStat(pMerc, UNITSTAT_level, 0);
    int32_t nCost = nLevel * nLevel / 2 * 15;
    if (nCost > 50000) {
        nCost = 50000;
    }
    CHECK(D2Common::Merc::GetReviveCost(pMerc) == (uint32_t)nCost);

    // Without the gold: result 0xC and the hireling stays dead.
    SX::SetUnitStat(tPlayer.pUnit, UNITSTAT_gold, nCost - 1, 0);
    tPlayer.Drain();
    CHECK(Send(tPlayer, aRevive) == kOk);
    CHECK(FindTxn(tPlayer.Drain()).nResult == 0xc);
    CHECK(Pets::GetUnitPetByTypeId(tPlayer.pGame, tPlayer.pUnit, kHireable, 0) == nullptr);

    // With it: result 5 naming the hireling, the price paid, alive at full life.
    SX::SetUnitStat(tPlayer.pUnit, UNITSTAT_gold, nCost + 1000, 0);
    tPlayer.Drain();
    CHECK(Send(tPlayer, aRevive) == kOk);
    const std::vector<uint8_t> aStream = tPlayer.Drain();
    const Txn t = FindTxn(aStream);
    CHECK(t.nResult == 5);
    CHECK(t.nGuid == UnitGetId(pMerc));
    CHECK(SX::GetUnitStat(tPlayer.pUnit, UNITSTAT_gold, 0) == 1000);
    CHECK(Pets::GetUnitPetByTypeId(tPlayer.pGame, tPlayer.pUnit, kHireable, 0) == pMerc);
    CHECK(SX::StatsGetCurrentStat(pMerc, UNITSTAT_hitpoints, 0) == SX::GetMaxLifeFromUnit(pMerc));
    CHECK((pMerc->eUnitFlags & UNITFLAG_ISDEAD) == 0);
}

TEST_CASE("npc2: Akara heals the hireling with the player") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(0, "Npc2Heal");
    REQUIRE(tPlayer.Ok());
    Prepare(tPlayer, 100000);
    Hire tHire(tPlayer);
    REQUIRE(tHire.pMerc != nullptr);
    It::NPC::CloseNpcInteraction(tPlayer.pGame, tPlayer.pUnit, tHire.tKashya.Get());
    QT::ScopedNpc tAkara(tPlayer, kAkara);
    REQUIRE(tAkara.Get() != nullptr);
    // The interact's server half straight (the 0x13 range check depends on where the shared town's
    // spawn lands Akara next to the hireling).
    D2UnitStrc * pAkara = tAkara.Get();
    D2Game::Monster::MonsterAI::NPCBeginInteractionFromUnit(tPlayer.pGame, tPlayer.pUnit, pAkara,
                                                            pAkara->pUnitData.pUnitDataMonster->pMonsterAi, 0);
    REQUIRE(D2Game::UNIT::SUnit::GetInteractedNpc(tPlayer.pGame, tPlayer.pUnit) == pAkara);

    D2UnitStrc * pMerc = tHire.pMerc;
    const int32_t nMax = SX::GetMaxLifeFromUnit(pMerc);
    REQUIRE(nMax > 512);
    SX::SetUnitStat(pMerc, UNITSTAT_hitpoints, 256, 0);
    // OnInteractHeal heals for Akara (0x94); HealByPlayerByNPC runs HealByPlayerPetsByNPC over the
    // pets, which sets each to its maximum life.
    It::NPC::OnInteractHeal(tPlayer.pGame, tPlayer.pUnit, tAkara.Get());
    CHECK(SX::StatsGetCurrentStat(pMerc, UNITSTAT_hitpoints, 0) == nMax);
    It::NPC::CloseNpcInteraction(tPlayer.pGame, tPlayer.pUnit, pAkara);
}

TEST_CASE("npc2: 0x61 gives the rogue hireling a bow and takes it back") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(0, "Npc2Equip");
    REQUIRE(tPlayer.Ok());
    Prepare(tPlayer, 100000);
    SX::SetUnitStat(tPlayer.pUnit, UNITSTAT_strength, 200, 0);
    SX::SetUnitStat(tPlayer.pUnit, UNITSTAT_dexterity, 200, 0);
    const std::vector<uint32_t> aGround = UnitGuids(tPlayer.pGame, UNIT_ITEM);
    Hire tHire(tPlayer);
    REQUIRE(tHire.pMerc != nullptr);
    D2UnitStrc * pMerc = tHire.pMerc;
    // hireling.txt: Kashya's rogues are monstats row 0x10f (sMercCanEquipItem allows them bows).
    REQUIRE(UnitGetClass(pMerc) == 0x10f);
    It::NPC::CloseNpcInteraction(tPlayer.pGame, tPlayer.pUnit, tHire.tKashya.Get());
    const std::vector<uint8_t> aGive = {0x61, 0, 0};
    // 0x61 [op][body loc u16].

    // An axe is not a rogue's weapon: refused, it stays on the cursor.
    D2UnitStrc * pAxe = It::GroundItem("hax");
    REQUIRE(pAxe != nullptr);
    REQUIRE(It::PickUp(tPlayer.pUnit, pAxe));
    CHECK(Send(tPlayer, aGive) == kOk);
    CHECK(It::Inv::INVENTORYGetHandItem(tPlayer.pUnit->pInventory) == pAxe);
    It::Inv::SetCursorItem(tPlayer.pUnit->pInventory, nullptr);
    It::FreeItem(pAxe);

    // A short bow (itemtypes bow, body loc 4 the right arm) goes onto the merc and leaves the cursor.
    D2UnitStrc * pBow = It::GroundItem("sbw");
    REQUIRE(pBow != nullptr);
    const int32_t nBowClass = pBow->nClassId;
    REQUIRE(It::PickUp(tPlayer.pUnit, pBow));
    REQUIRE(It::CItems::CheckItemFlag(pBow, ITEMFLAG_IDENTIFIED, __LINE__, (char *)__FILE__) != 0);
    CHECK(Send(tPlayer, aGive) == kOk);
    CHECK(It::Inv::INVENTORYGetHandItem(tPlayer.pUnit->pInventory) == nullptr);
    D2UnitStrc * pWorn = D2Common::INVENTORY::Inventory::GetItemByGridOffset(pMerc->pInventory, BODYLOC_R_ARM);
    REQUIRE(pWorn != nullptr);
    CHECK(pWorn->nClassId == nBowClass);

    // 0x61 with an empty cursor and body loc 4 takes it back to the player's cursor.
    const std::vector<uint8_t> aTake = {0x61, (uint8_t)BODYLOC_R_ARM, 0};
    CHECK(Send(tPlayer, aTake) == kOk);
    D2UnitStrc * pHand = It::Inv::INVENTORYGetHandItem(tPlayer.pUnit->pInventory);
    REQUIRE(pHand != nullptr);
    CHECK(pHand->nClassId == nBowClass);
    CHECK(D2Common::INVENTORY::Inventory::GetItemByGridOffset(pMerc->pInventory, BODYLOC_R_ARM) == nullptr);
    // An empty slot: bad data (sEquipOrUnequipMercItem); a slot past 10: bad params.
    It::Inv::SetCursorItem(tPlayer.pUnit->pInventory, nullptr);
    It::FreeItem(pHand);
    CHECK(Send(tPlayer, aTake) == 2);
    const std::vector<uint8_t> aFar = {0x61, 11, 0};
    CHECK(Send(tPlayer, aFar) == 3);

    // A healing potion is drunk by the merc: used up, off the cursor (DispatchItemSpell).
    D2UnitStrc * pPotion = It::GroundItem("hp1");
    REQUIRE(pPotion != nullptr);
    const uint32_t nPotion = UnitGetId(pPotion);
    REQUIRE(It::PickUp(tPlayer.pUnit, pPotion));
    CHECK(Send(tPlayer, aGive) == kOk);
    CHECK(It::Inv::INVENTORYGetHandItem(tPlayer.pUnit->pInventory) == nullptr);
    CHECK(D2Game::UNIT::SUnit::FindUnitFromTable(tPlayer.pGame, UNIT_ITEM, nPotion) == nullptr);
    RemoveGroundItemsExcept(tPlayer.pGame, aGround);
}
