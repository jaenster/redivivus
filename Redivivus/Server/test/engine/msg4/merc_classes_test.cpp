// Redivivus' own code, not recovered from any Blizzard binary.
//
// The 0x61 merc equip packet (ReceiveMercEquipItem, sMercCanEquipItem 1.14d 0054d230 and
// sMercSwapEquippedItem 0054ced0) for every hireling class, and the 0x46 / 0x47 merc commands
// (ReceiveNpcInteractMerc, ReceiveCommandMercenary, sCanInteractWithMerc). Each merc comes from a
// .d2s merc record (CreateMerc through LoadMerc) of the hireling.txt row whose class is wanted.
#include "Redivivus/Server/test/engine/d2game_player2/msg_common.h"
#include "Redivivus/Server/test/engine/d2game_player2/save_util.h"

#include "Source/D2Common/DataTbls/MonsterTbls.h"
#include "Source/D2Common/Units/UnitFinds.h"
#include "Source/D2Game/Player/PlayerPets.h"
#include "Source/D2Game/Unit/SUNITNPC.h"

#include <memory>

using namespace D2GamePlayer2Msg;

namespace msg4_merc {

namespace Save = D2GamePlayer2Save;
namespace Pets = D2Game::PLAYER::PlayerPets;
namespace It = d2game_items;

// monstats.txt rows of the hirelings, the cases of sMercCanEquipItem's class switch.
constexpr int32_t kRogue = 0x10f;
constexpr int32_t kDesert = 0x152;
constexpr int32_t kIronWolf = 0x167;
constexpr int32_t kBarbarian1 = 0x230;
constexpr int32_t kBarbarian2 = 0x231;

// The first expansion hireling.txt id whose row makes a merc of the class.
int32_t HirelingIdOf(int32_t nClass) {
    for (int32_t nId = 0; nId < 0x100; nId++) {
        const D2HirelingTxt * pRow = D2Common::DATATBLS::MonsterTbls::GetHirelingText(1, nId, 1);
        if (pRow && pRow->classId == nClass) {
            return nId;
        }
    }
    return -1;
}

// A fresh character's save image, made once.
const std::vector<uint8_t> & BaseImage() {
    static std::vector<uint8_t> a;
    if (a.empty()) {
        TestPlayer tPlayer(4, "Msg4Merc");
        if (tPlayer.Ok()) {
            a = tPlayer.Save();
        }
    }
    return a;
}

// A player loaded with a living merc of the class (the header's merc record: flags 0, seed, name
// index 0, the hireling id, 2000000 experience). Everything the load made is freed afterwards.
struct MercPlayer {
    ::SGAMEDATA * pGame = nullptr;
    std::vector<uint32_t> aPlayers;
    std::vector<uint32_t> aMonsters;
    std::vector<uint32_t> aItems;
    std::unique_ptr<TestPlayer> pPlayer;
    D2UnitStrc * pMerc = nullptr;

    explicit MercPlayer(int32_t nClass) {
        pGame = EngineTest::SharedGame();
        aPlayers = UnitGuids(pGame, UNIT_PLAYER);
        aMonsters = UnitGuids(pGame, UNIT_MONSTER);
        aItems = UnitGuids(pGame, UNIT_ITEM);
        const int32_t nId = HirelingIdOf(nClass);
        std::vector<uint8_t> aImage = BaseImage();
        if (nId < 0 || aImage.empty()) {
            return;
        }
        Save::PutU32(aImage, Save::kMercFlags, 0);
        Save::PutU32(aImage, Save::kMercSeed, 0x2468ace0);
        Save::PutU16(aImage, Save::kMercName, 0);
        Save::PutU16(aImage, Save::kMercType, (uint16_t)nId);
        Save::PutU32(aImage, Save::kMercExp, 2000000);
        // A merc record makes the loader read the merc's item list after "jf": an empty "JM" list.
        if (!Save::HasEmptyTail(aImage)) {
            return;
        }
        aImage.resize(aImage.size() - 9);
        static const uint8_t kTail[] = {'J', 'M', 0, 0, 'j', 'f', 'J', 'M', 0, 0, 'k', 'f', 0};
        aImage.insert(aImage.end(), kTail, kTail + sizeof(kTail));
        Save::Seal(aImage);
        pPlayer.reset(new TestPlayer(aImage.data(), (uint32_t)aImage.size(), 4, "Msg4Merc"));
        if (pPlayer->Ok()) {
            pMerc = Pets::GetUnitPetByTypeId(pGame, pPlayer->pUnit, PETTYPE_hireable, 0);
            StatsEx::SetUnitStat(pPlayer->pUnit, UNITSTAT_strength, 200, 0);
            StatsEx::SetUnitStat(pPlayer->pUnit, UNITSTAT_dexterity, 200, 0);
            pPlayer->Drain();
        }
    }
    ~MercPlayer() {
        if (pPlayer && pPlayer->Ok()) {
            if (D2UnitStrc * pHand = HandItem(pPlayer->pUnit)) {
                Inv::SetCursorItem(pPlayer->pUnit->pInventory, nullptr);
                It::FreeItem(pHand);
            }
            if (pMerc) {
                D2GamePlayersTest::ClearUnitCollision(pMerc);
            }
        }
        pPlayer.reset();
        Save::FreeNew(pGame, UNIT_MONSTER, aMonsters);
        Save::FreeNew(pGame, UNIT_PLAYER, aPlayers);
        RemoveGroundItemsExcept(pGame, aItems);
        Save::FreeNew(pGame, UNIT_ITEM, aItems);
    }
    bool Ok() const { return pMerc != nullptr; }
    TestPlayer & P() { return *pPlayer; }
};

// A new item of the code picked up to the player's cursor.
D2UnitStrc * ToCursor(TestPlayer & tPlayer, const char * szCode) {
    D2UnitStrc * pItem = It::GroundItem(szCode);
    if (pItem && !It::PickUp(tPlayer.pUnit, pItem)) {
        It::FreeGround(pItem);
        return nullptr;
    }
    return pItem;
}

D2UnitStrc * Worn(D2UnitStrc * pMerc, eD2BodyLoc eLoc) {
    return pMerc->pInventory ? Inv::GetItemByGridOffset(pMerc->pInventory, eLoc) : nullptr;
}

// 0x61 with the cursor item: [op][body loc u16 = 0].
int32_t Give(TestPlayer & tPlayer) {
    return Send(tPlayer, Pkt(0x61).U16(0));
}

// Offers the item and reports whether the merc took it: off the cursor, worn at eLoc as the class.
bool Takes(MercPlayer & m, const char * szCode, eD2BodyLoc eLoc) {
    D2UnitStrc * pItem = ToCursor(m.P(), szCode);
    if (!pItem) {
        return false;
    }
    const int32_t nClass = pItem->nClassId;
    Give(m.P());
    if (HandItem(m.P().pUnit) == pItem) {
        Inv::SetCursorItem(m.P().pUnit->pInventory, nullptr);
        It::FreeItem(pItem);
        return false;
    }
    D2UnitStrc * pWorn = Worn(m.pMerc, eLoc);
    return pWorn != nullptr && pWorn->nClassId == nClass;
}

}  // namespace msg4_merc

using namespace msg4_merc;

TEST_CASE("msg4: the desert merc takes spears, not bows, and hands back the spear it wore") {
    ENGINE_TEST_REQUIRE_DATA();
    MercPlayer m(kDesert);
    REQUIRE(m.Ok());
    REQUIRE(UnitGetClass(m.pMerc) == kDesert);
    // Case 0x152: Spear or Polearm item types. A short bow is not one: refused, left on the cursor.
    CHECK_FALSE(Takes(m, "sbw", BODYLOC_R_ARM));
    CHECK(Takes(m, "spr", BODYLOC_R_ARM));
    // A second weapon swaps: the worn spear comes back on the player's cursor as a copy
    // (sMercSwapEquippedItem's pOldItem path) and the new one is worn.
    D2UnitStrc * pTrident = ToCursor(m.P(), "tri");
    REQUIRE(pTrident != nullptr);
    Give(m.P());
    D2UnitStrc * pBack = HandItem(m.P().pUnit);
    REQUIRE(pBack != nullptr);
    CHECK(ItemCode(pBack) == ItemCode("spr"));
    REQUIRE(Worn(m.pMerc, BODYLOC_R_ARM) != nullptr);
    CHECK(ItemCode(Worn(m.pMerc, BODYLOC_R_ARM)) == ItemCode("tri"));
    // Armor and helms go on every hireling (the check before the class switch).
    Inv::SetCursorItem(m.P().pUnit->pInventory, nullptr);
    It::FreeItem(pBack);
    CHECK(Takes(m, "cap", BODYLOC_HEAD));
    CHECK(Takes(m, "qui", BODYLOC_TORSO));
}

TEST_CASE("msg4: the iron wolf takes a one-handed sword and a shield on the other arm") {
    ENGINE_TEST_REQUIRE_DATA();
    MercPlayer m(kIronWolf);
    REQUIRE(m.Ok());
    REQUIRE(UnitGetClass(m.pMerc) == kIronWolf);
    // Case 0x167: a Shield, or a Sword that is not two-handed. The two-handed sword and an axe are refused.
    CHECK_FALSE(Takes(m, "2hs", BODYLOC_R_ARM));
    CHECK_FALSE(Takes(m, "hax", BODYLOC_R_ARM));
    CHECK(Takes(m, "ssd", BODYLOC_R_ARM));
    // The shield goes to its second body location (the left arm) and leaves the sword in place.
    CHECK(Takes(m, "buc", BODYLOC_L_ARM));
    REQUIRE(Worn(m.pMerc, BODYLOC_R_ARM) != nullptr);
    CHECK(ItemCode(Worn(m.pMerc, BODYLOC_R_ARM)) == ItemCode("ssd"));
}

TEST_CASE("msg4: the act 5 barbarian takes swords and primal helms, not axes") {
    ENGINE_TEST_REQUIRE_DATA();
    // hireling.txt's act 5 rows make class 0x231; no row makes 0x230, the switch's other barbarian.
    CHECK(HirelingIdOf(kBarbarian1) < 0);
    MercPlayer m(kBarbarian2);
    REQUIRE(m.Ok());
    REQUIRE(UnitGetClass(m.pMerc) == kBarbarian2);
    // Case 0x231: any Sword (two-handed too), or a Primal Helm; an axe is refused.
    CHECK_FALSE(Takes(m, "hax", BODYLOC_R_ARM));
    CHECK(Takes(m, "2hs", BODYLOC_R_ARM));
    CHECK(Takes(m, "ba1", BODYLOC_HEAD));
}

TEST_CASE("msg4: an unidentified item is refused by the merc and stays on the cursor") {
    ENGINE_TEST_REQUIRE_DATA();
    MercPlayer m(kRogue);
    REQUIRE(m.Ok());
    // sMercCanEquipItem returns 0 before any type check for an item without ITEMFLAG_IDENTIFIED.
    D2UnitStrc * pBow = ToCursor(m.P(), "sbw");
    REQUIRE(pBow != nullptr);
    CItems::EditItemDataItemFlag(pBow, ITEMFLAG_IDENTIFIED, 0);
    CHECK(Give(m.P()) == kOk);
    CHECK(HandItem(m.P().pUnit) == pBow);
    CHECK(Worn(m.pMerc, BODYLOC_R_ARM) == nullptr);
}

TEST_CASE("msg4: 0x46 and 0x47 command only the player's own merc") {
    ENGINE_TEST_REQUIRE_DATA();
    MercPlayer m(kRogue);
    REQUIRE(m.Ok());
    TestPlayer & t = m.P();
    const uint32_t nMerc = UnitGetId(m.pMerc);
    const uint32_t nSelf = UnitGetId(t.pUnit);
    // 0x46 [op][merc guid][target guid][target type]: a type past the unit types is bad data, an
    // unknown target a bad target (sCloseEnoughToInteract), a guid that is no monster a bad target.
    CHECK(Send(t, Pkt(0x46).U32(nMerc).U32(nSelf).U32(6)) == kBadData);
    CHECK(Send(t, Pkt(0x46).U32(nMerc).U32(0x7fffff00).U32(UNIT_PLAYER)) == kBadTarget);
    CHECK(Send(t, Pkt(0x46).U32(0x7fffff00).U32(nSelf).U32(UNIT_PLAYER)) == kBadTarget);
    // A monster that is not the player's hireling (sCanInteractWithMerc compares the pet): bad target.
    TestPlayer tOther(1, "Msg4MercOther", t);
    REQUIRE(tOther.Ok());
    CHECK(Send(tOther, Pkt(0x46).U32(nMerc).U32(nSelf).U32(UNIT_PLAYER)) == kBadTarget);
    // The own merc at the player: ok.
    CHECK(Send(t, Pkt(0x46).U32(nMerc).U32(nSelf).U32(UNIT_PLAYER)) == kOk);
    // 0x47 [op][merc][x u16][pad][y u16][pad]: a spot more than 0x32 subtiles off is a bad target
    // (sCheckIfCoordsAreInRange); in range it is ok, also for a guid that is not the merc (the
    // result of sCanInteractWithMerc is not returned).
    POINT tAt;
    D2Common::Units::GetCoords(t.pUnit, &tAt);
    CHECK(Send(t, Pkt(0x47).U32(nMerc).U16(tAt.x + 0x33).U16(0).U16(tAt.y).U16(0)) == kBadTarget);
    CHECK(Send(t, Pkt(0x47).U32(nMerc).U16(tAt.x).U16(0).U16(tAt.y + 0x40).U16(0)) == kBadTarget);
    CHECK(Send(t, Pkt(0x47).U32(nMerc).U16(tAt.x + 2).U16(0).U16(tAt.y + 2).U16(0)) == kOk);
    CHECK(Send(t, Pkt(0x47).U32(0x7fffff00).U16(tAt.x).U16(0).U16(tAt.y).U16(0)) == kOk);
    // Wrong sizes: bad params.
    CHECK(Send(t, Pkt(0x46).U32(nMerc)) == kBadParams);
    CHECK(Send(t, Pkt(0x47).U32(nMerc)) == kBadParams);
}

TEST_CASE("msg4: HandleResurrect strips the merc the last heal visit named") {
    ENGINE_TEST_REQUIRE_DATA();
    MercPlayer m(kRogue);
    REQUIRE(m.Ok());
    REQUIRE(Takes(m, "cap", BODYLOC_HEAD));
    // OnInteractHeal stores the visited unit's GUID; the merc is no healer. HandleResurrect (00579090):
    // a monster without an AI sub and without an NPC record gets RemoveAllItems and nothing else.
    D2Game::UNIT::SUNITNPC::OnInteractHeal(m.pGame, m.P().pUnit, m.pMerc);
    D2Game::UNIT::SUNITNPC::HandleResurrect(m.pGame, m.P().pUnit);
    CHECK(Worn(m.pMerc, BODYLOC_HEAD) == nullptr);
    CHECK((m.pMerc->pInventory == nullptr || Inv::GetFirstItem(m.pMerc->pInventory) == nullptr));
    D2Game::UNIT::SUNITNPC::OnInteractHeal(m.pGame, m.P().pUnit, nullptr);
}
