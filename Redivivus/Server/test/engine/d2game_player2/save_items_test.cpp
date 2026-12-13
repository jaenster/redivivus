// Redivivus' own code, not recovered from any Blizzard binary.
//
// The .d2s item sections through the engine's writer (PlayerSave2 CreateSaveFile, PlayerSave
// SaveSerializeInventoryItems) and loader (LoadModernFormat, PlrSaveLoadItemListFromStream, the corpse,
// merc and golem readers): items on every page and in sockets come back where they were, and the
// corpse, merc and golem sections a save carries are rebuilt.
#include "Redivivus/Server/test/engine/d2game_player2/save_util.h"
#include "Redivivus/Server/test/engine/d2game_items/items_fixture.h"

#include <algorithm>
#include <initializer_list>

#include "Source/D2Common/Skills/Skills.h"
#include "Source/D2Game/Game/Clients.h"
#include "Source/D2Game/Player/PlayerPets.h"
#include "Source/D2Game/Skills/SkillsServer.h"

using namespace D2GamePlayersTest;
using namespace D2GamePlayer2Save;

namespace {

namespace Clients = D2Game::GAME::Clients;
using d2game_items::ClassIdOf;

struct Placed {
    int32_t nClassId;
    int32_t nPage;
    int32_t nX;
    int32_t nY;
    int32_t nMode;
    int32_t nQuality;
};

bool operator<(const Placed & a, const Placed & b) {
    return memcmp(&a, &b, sizeof(Placed)) < 0;
}

// Every item the player carries, with where it is, sorted (the list order is not part of the format).
std::vector<Placed> Inventory(D2UnitStrc * pPlayer) {
    std::vector<Placed> a;
    for (D2UnitStrc * p = d2game_items::Inv::GetFirstItem(pPlayer->pInventory); p; p = d2game_items::Inv::GetNextItem(p)) {
        Placed t;
        memset(&t, 0, sizeof(t));
        t.nClassId = p->nClassId;
        t.nPage = d2game_items::CItems::GetContainingInventoryPage(p);
        t.nX = d2game_items::GridX(p);
        t.nY = d2game_items::GridY(p);
        t.nMode = (int32_t)UnitGetMode(p);
        t.nQuality = (int32_t)d2game_items::CItems::GetItemQuality(p);
        a.push_back(t);
    }
    std::sort(a.begin(), a.end());
    return a;
}

int Filled(D2UnitStrc * pItem) {
    return pItem && pItem->pInventory ? d2game_items::Inv::ItemItemsInItem(pItem->pInventory) : 0;
}

// A new socketable picked to the cursor and put into pInto (the 0x1c socket handler's server half).
bool SocketInto(D2UnitStrc * pPlayer, const char * szCode, D2UnitStrc * pInto) {
    D2UnitStrc * pGem = d2game_items::GroundItem(szCode);
    if (!pGem || !d2game_items::PickUp(pPlayer, pGem)) {
        d2game_items::FreeGround(pGem);
        return false;
    }
    int32_t nResult = 0;
    return d2game_items::IMode::PutItemInItem(EngineTest::SharedGame(), pPlayer, UnitGetId(pGem), UnitGetId(pInto), &nResult, 0, 1, 1, 1) != 0;
}

// The first carried item of the class (not counting socketed ones).
D2UnitStrc * FirstOf(D2UnitStrc * pPlayer, const char * szCode) {
    for (D2UnitStrc * p = d2game_items::Inv::GetFirstItem(pPlayer->pInventory); p; p = d2game_items::Inv::GetNextItem(p)) {
        if (p->nClassId == ClassIdOf(szCode)) {
            return p;
        }
    }
    return nullptr;
}

int CountMode(D2UnitStrc * pUnit, int32_t nMode, bool bNot) {
    int n = 0;
    for (D2UnitStrc * p = d2game_items::Inv::GetFirstItem(pUnit->pInventory); p; p = d2game_items::Inv::GetNextItem(p)) {
        n += ((int32_t)UnitGetMode(p) == nMode) != bNot ? 1 : 0;
    }
    return n;
}

// The base image of a new character of the class, saved and loaded once so its items lose the new flag.
std::vector<uint8_t> BaseImage(uint8_t nClass, const char * szName) {
    std::vector<uint8_t> a;
    {
        TestPlayer tPlayer(nClass, szName);
        if (!tPlayer.Ok()) {
            return a;
        }
        a = tPlayer.Save();
    }
    if (a.empty()) {
        return a;
    }
    TestPlayer tLoaded(a.data(), (uint32_t)a.size(), nClass, szName);
    return tLoaded.Ok() ? tLoaded.Save() : std::vector<uint8_t>();
}

// The image with its last nine bytes ("JM" 0 0 "jf" "kf" 0) replaced by aTail, sealed.
std::vector<uint8_t> WithTail(const std::vector<uint8_t> & aBase, const std::vector<uint8_t> & aTail) {
    std::vector<uint8_t> a(aBase.begin(), aBase.end() - 9);
    a.insert(a.end(), aTail.begin(), aTail.end());
    Seal(a);
    return a;
}

void Append(std::vector<uint8_t> & a, std::initializer_list<uint8_t> aBytes) {
    a.insert(a.end(), aBytes.begin(), aBytes.end());
}

void Append(std::vector<uint8_t> & a, const std::vector<uint8_t> & b) {
    a.insert(a.end(), b.begin(), b.end());
}

}  // namespace

TEST_CASE("d2game player: items on every page and in sockets survive a save and a load") {
    ENGINE_TEST_REQUIRE_DATA();
    std::vector<uint8_t> aSave;
    std::vector<Placed> aBefore;
    {
        TestPlayer tPlayer(0, "TestSaveItems");
        REQUIRE(tPlayer.Ok());
        D2UnitStrc * pUnit = tPlayer.pUnit;
        d2game_items::SetStat(pUnit, UNITSTAT_level, 30);
        // A magic ring in the pack, a rare cap in the stash, a jewel in the cube (with the cube in the pack),
        // a two-socket shield with a gem in one socket.
        REQUIRE(d2game_items::GiveItem(pUnit, "rin", 5, 0, false, QUALITY_MAGIC) != nullptr);
        REQUIRE(d2game_items::GiveItem(pUnit, "cap", 0, 0, false, QUALITY_RARE, INVPAGE_STASH) != nullptr);
        REQUIRE(d2game_items::GiveItem(pUnit, "box", 6, 0) != nullptr);
        REQUIRE(d2game_items::GiveItem(pUnit, "gsv", 1, 1, false, QUALITY_NORMAL, INVPAGE_CUBE) != nullptr);
        // A long sword with 2 sockets and one gem; studded leather with Tal + Eth, the runeword Stealth
        // (runes.txt Runeword74: tors, 2 sockets, r07 r05).
        D2UnitStrc * pSword = d2game_items::GiveItem(pUnit, "lsd", 0, 0, true);
        REQUIRE(pSword != nullptr);
        d2game_items::CItems::SetSocketCount(pSword, 2);
        REQUIRE(SocketInto(pUnit, "gcv", pSword));
        D2UnitStrc * pArmor = d2game_items::GiveItem(pUnit, "stu", 0, 0, true);
        REQUIRE(pArmor != nullptr);
        d2game_items::CItems::SetSocketCount(pArmor, 2);
        REQUIRE(SocketInto(pUnit, "r07", pArmor));
        REQUIRE(SocketInto(pUnit, "r05", pArmor));
        REQUIRE((d2game_items::CItems::GetItemDataD2ItemFlag(pArmor) & ITEMFLAG_RUNEWORD) != 0);
        aBefore = Inventory(pUnit);
        aSave = tPlayer.Save();
    }
    REQUIRE(aSave.size() > 0x300);
    CHECK(HasEmptyTail(aSave));
    TestPlayer tLoaded(aSave.data(), (uint32_t)aSave.size(), 0, "TestSaveItems");
    INFO("join result " << tLoaded.nJoinResult);
    REQUIRE(tLoaded.Ok());
    const std::vector<Placed> aAfter = Inventory(tLoaded.pUnit);
    REQUIRE(aAfter.size() == aBefore.size());
    for (size_t i = 0; i < aAfter.size(); i++) {
        INFO("item " << i << " class " << aBefore[i].nClassId);
        CHECK(aAfter[i].nClassId == aBefore[i].nClassId);
        CHECK(aAfter[i].nPage == aBefore[i].nPage);
        CHECK(aAfter[i].nX == aBefore[i].nX);
        CHECK(aAfter[i].nY == aBefore[i].nY);
        CHECK(aAfter[i].nQuality == aBefore[i].nQuality);
    }
    D2UnitStrc * pSword = FirstOf(tLoaded.pUnit, "lsd");
    D2UnitStrc * pArmor = FirstOf(tLoaded.pUnit, "stu");
    REQUIRE(pSword != nullptr);
    REQUIRE(pArmor != nullptr);
    CHECK(d2game_items::CItems::GetSocketsCount(pSword) == 2);
    CHECK(Filled(pSword) == 1);
    CHECK(Filled(pArmor) == 2);
    CHECK((d2game_items::CItems::GetItemDataD2ItemFlag(pArmor) & ITEMFLAG_RUNEWORD) != 0);
    // New items carry the "new since the last save" flag (0x2000) in the first image only; from the
    // first load on, a load and a save are a fixed point (the save time aside).
    const std::vector<uint8_t> aSecond = tLoaded.Save();
    REQUIRE(aSecond.size() == aSave.size());
    TestPlayer tAgain(aSecond.data(), (uint32_t)aSecond.size(), 0, "TestSaveItems");
    REQUIRE(tAgain.Ok());
    std::vector<uint8_t> aThird = tAgain.Save();
    REQUIRE(aThird.size() == aSecond.size());
    for (size_t i = 0x30; i < 0x34; i++) {
        aThird[i] = aSecond[i];
    }
    for (size_t i = kChecksum; i < kChecksum + 4; i++) {
        aThird[i] = aSecond[i];
    }
    CHECK(memcmp(aThird.data(), aSecond.data(), aSecond.size()) == 0);
}

// PlrSaveLoadCorpseFromBuffer: "JM", a count of at most one, then per corpse 12 bytes and its item
// list. The corpse is a player unit of the loader's class in state playerbody, linked to the player's
// inventory as a corpse. PlrSaveLoadItemsFromBuffer passes 0 as the page-handler flag (0056a7f1
// PUSH 0x0), so the corpse's items go back by PlrSaveRestoreItemToUnit like the player's own: the
// belt potions land in the corpse's belt.
TEST_CASE("d2game player: a saved corpse loads with every item of its list") {
    ENGINE_TEST_REQUIRE_DATA();
    const std::vector<uint32_t> aPlayers = UnitGuids(EngineTest::SharedGame(), UNIT_PLAYER);
    const std::vector<uint32_t> aItems = UnitGuids(EngineTest::SharedGame(), UNIT_ITEM);
    const std::vector<uint8_t> aBase = BaseImage(0, "TestSaveCorpse");
    REQUIRE(HasEmptyTail(aBase));
    const size_t nList = ItemListAt(aBase);
    REQUIRE(nList != 0);
    const std::vector<uint8_t> aList(aBase.begin() + (ptrdiff_t)nList, aBase.end() - 9);
    std::vector<uint8_t> aTail;
    Append(aTail, {'J', 'M', 1, 0, 0, 0, 0, 0, 0x10, 0, 0, 0, 0x20, 0, 0, 0});
    Append(aTail, aList);
    Append(aTail, {'j', 'f', 'k', 'f', 0});
    const std::vector<uint8_t> aImage = WithTail(aBase, aTail);
    std::vector<uint8_t> aResave;
    {
        TestPlayer tLoaded(aImage.data(), (uint32_t)aImage.size(), 0, "TestSaveCorpse");
        INFO("join result " << tLoaded.nJoinResult);
        REQUIRE(tLoaded.Ok());
        D2CorpseStrc * pCorpseRec = d2game_items::Inv::GetCorpse(tLoaded.pUnit->pInventory);
        REQUIRE(pCorpseRec != nullptr);
        CHECK(d2game_items::Inv::GetNextCorpse(pCorpseRec) == nullptr);
        D2UnitStrc * pCorpse = D2Game::UNIT::SUnit::FindUnitFromTable(tLoaded.pGame, UNIT_PLAYER, (uint32_t)d2game_items::Inv::RoomCorpseGetGUID(pCorpseRec));
        REQUIRE(pCorpse != nullptr);
        CHECK(pCorpse != tLoaded.pUnit);
        CHECK(UnitGetClass(pCorpse) == 0);
        CHECK((pCorpse->eUnitFlags & UNITFLAG_CANBEATTACKED) == 0);
        // The corpse list is a copy of the player's own: the same count, the same belt items.
        CHECK(d2game_items::Inv::ItemItemsInItem(pCorpse->pInventory) == d2game_items::Inv::ItemItemsInItem(tLoaded.pUnit->pInventory));
        CHECK(CountMode(pCorpse, 2, false) == CountMode(tLoaded.pUnit, 2, false));
        CHECK(CountMode(pCorpse, 2, false) > 0);
        // The 0x8e corpse-assign packet went out: [8e][assign 1][player guid][corpse guid].
        const std::vector<uint8_t> aStream = tLoaded.Drain();
        const std::vector<uint8_t> a8e = FindCorpseAssign(aStream, UnitGetId(tLoaded.pUnit));
        REQUIRE(a8e.size() == 10);
        CHECK(a8e[1] == 1);
        CHECK(ReadU32(&a8e[2]) == UnitGetId(tLoaded.pUnit));
        CHECK(ReadU32(&a8e[6]) == UnitGetId(pCorpse));
        aResave = tLoaded.Save();
    }
    // SaveCorpseItems writes the corpse back: "JM", count 1, 12 bytes, the corpse's item list.
    REQUIRE(aResave.size() > aBase.size());
    const size_t nCorpse = aResave.size() - 5 - (aResave.size() - aBase.size()) - 4;
    REQUIRE(nCorpse + 20 < aResave.size());
    CHECK(aResave[nCorpse] == 'J');
    CHECK(aResave[nCorpse + 1] == 'M');
    CHECK(ReadU16(&aResave[nCorpse + 2]) == 1);
    CHECK(aResave[nCorpse + 16] == 'J');
    CHECK(aResave[nCorpse + 17] == 'M');
    CHECK(memcmp(aResave.data() + aResave.size() - 5, "jfkf\0", 5) == 0);
    FreeNew(EngineTest::SharedGame(), UNIT_PLAYER, aPlayers);
    FreeNew(EngineTest::SharedGame(), UNIT_ITEM, aItems);
}

// LoadMerc and LoadMerc2: the header's merc record (seed, name offset, hireling id, experience) makes
// the merc, and the "jf" section holds its items. hireling.txt, expansion rows of Id 0 (Rogue Scout,
// fire, normal): class 271, ExpPerLvl 100. Merc experience for level L is ExpPerLvl * L * L * (L + 1)
// (D2Common GetBaseExperience), so 110000 is level 10 and 145200 would be 11.
TEST_CASE("d2game player: the header's merc record makes the merc and jf gives it its items") {
    ENGINE_TEST_REQUIRE_DATA();
    ::SGAMEDATA * pGame = EngineTest::SharedGame();
    const std::vector<uint32_t> aPlayers = UnitGuids(pGame, UNIT_PLAYER);
    const std::vector<uint32_t> aMonsters = UnitGuids(pGame, UNIT_MONSTER);
    const std::vector<uint32_t> aItems = UnitGuids(pGame, UNIT_ITEM);
    std::vector<uint8_t> aCap;
    std::vector<uint8_t> aBase;
    {
        TestPlayer tPlayer(0, "TestSaveMerc");
        REQUIRE(tPlayer.Ok());
        D2UnitStrc * pCap = d2game_items::WearItem(tPlayer.pUnit, "cap", BODYLOC_HEAD);
        REQUIRE(pCap != nullptr);
        aCap = ItemRecord(pGame, tPlayer.pUnit, pCap);
        REQUIRE(!aCap.empty());
        d2game_items::IMode::RemoveItemFromCurrentLocation(pGame, tPlayer.pUnit, pCap);
        d2game_items::FreeItem(pCap);
        aBase = tPlayer.Save();
    }
    REQUIRE(HasEmptyTail(aBase));
    PutU32(aBase, kMercFlags, 0);
    PutU32(aBase, kMercSeed, 0x01234567);
    PutU16(aBase, kMercName, 2);
    PutU16(aBase, kMercType, 0);
    PutU32(aBase, kMercExp, 110000);
    std::vector<uint8_t> aTail;
    Append(aTail, {'J', 'M', 0, 0, 'j', 'f', 'J', 'M', 1, 0});
    Append(aTail, aCap);
    Append(aTail, {'k', 'f', 0});
    const std::vector<uint8_t> aImage = WithTail(aBase, aTail);
    std::vector<uint8_t> aResave;
    {
        TestPlayer tLoaded(aImage.data(), (uint32_t)aImage.size(), 0, "TestSaveMerc");
        INFO("join result " << tLoaded.nJoinResult);
        REQUIRE(tLoaded.Ok());
        D2UnitStrc * pMerc = D2Game::PLAYER::PlayerPets::GetUnitPetByTypeId(pGame, tLoaded.pUnit, PETTYPE_hireable, 1);
        REQUIRE(pMerc != nullptr);
        CHECK(UnitGetType(pMerc) == UNIT_MONSTER);
        CHECK(UnitGetClass(pMerc) == 271);
        CHECK(d2game_items::Stat(pMerc, UNITSTAT_level) == 10);
        CHECK(d2game_items::Stat(pMerc, UNITSTAT_experience) == 110000);
        D2PetDataStrc * pPet = D2Game::PLAYER::PlayerPets::GetPlayersPetData(tLoaded.pUnit, (int32_t)UnitGetId(pMerc));
        REQUIRE(pPet != nullptr);
        CHECK(pPet->nSeed == 0x01234567);
        CHECK(pPet->nType == 0);
        // The cap from the jf list is worn on the merc's head, and the merc is at full life.
        REQUIRE(pMerc->pInventory != nullptr);
        D2UnitStrc * pWorn = d2game_items::Inv::GetItemByGridOffset(pMerc->pInventory, BODYLOC_HEAD);
        REQUIRE(pWorn != nullptr);
        CHECK(pWorn->nClassId == ClassIdOf("cap"));
        CHECK(d2game_items::Stat(pMerc, UNITSTAT_hitpoints) == D2Common::Stats::StatsEx::GetMaxLifeFromUnit(pMerc));
        aResave = tLoaded.Save();
    }
    // SaveMercData writes the record back with the name as an offset from hireling.txt NameFirst.
    REQUIRE(aResave.size() == aImage.size());
    CHECK(ReadU32(&aResave[kMercFlags]) == 0);
    CHECK(ReadU32(&aResave[kMercSeed]) == 0x01234567);
    CHECK(ReadU16(&aResave[kMercName]) == 2);
    CHECK(ReadU16(&aResave[kMercType]) == 0);
    CHECK(ReadU32(&aResave[kMercExp]) == 110000);
    const size_t nJf = aResave.size() - 3 - aCap.size() - 6;
    CHECK(memcmp(aResave.data() + nJf, "jfJM\x01\x00", 6) == 0);
    FreeNew(pGame, UNIT_MONSTER, aMonsters);
    FreeNew(pGame, UNIT_PLAYER, aPlayers);
    FreeNew(pGame, UNIT_ITEM, aItems);
}

// LoadGolem: "kf", a has-golem byte, then the iron golem's item. The player needs the Iron Golem skill
// (90); the item is made and handed to the client as its golem (SetGolem), and placing the player
// raises the golem from it. Without the skill
// the load fails with 0x17, which LoadModernFormat's table turns into join error 10.
TEST_CASE("d2game player: the kf golem item loads only for an iron golem caster") {
    ENGINE_TEST_REQUIRE_DATA();
    ::SGAMEDATA * pGame = EngineTest::SharedGame();
    const std::vector<uint32_t> aPlayers = UnitGuids(pGame, UNIT_PLAYER);
    const std::vector<uint32_t> aItems = UnitGuids(pGame, UNIT_ITEM);
    const std::vector<uint32_t> aMonsters = UnitGuids(pGame, UNIT_MONSTER);
    std::vector<uint8_t> aRing;
    std::vector<uint8_t> aNecro;
    {
        TestPlayer tPlayer(2, "TestSaveGolem");
        REQUIRE(tPlayer.Ok());
        D2Game::SKILLS::SkillsServer::SetSkill(tPlayer.pUnit, (eD2Skills)90, 1, 1);
        D2UnitStrc * pRing = d2game_items::NewItem("rin", QUALITY_MAGIC);
        REQUIRE(pRing != nullptr);
        aRing = ItemRecord(pGame, tPlayer.pUnit, pRing);
        d2game_items::FreeItem(pRing);
        aNecro = tPlayer.Save();
    }
    REQUIRE(!aRing.empty());
    REQUIRE(HasEmptyTail(aNecro));
    std::vector<uint8_t> aTail;
    Append(aTail, {'J', 'M', 0, 0, 'j', 'f', 'k', 'f', 1});
    Append(aTail, aRing);
    {
        const std::vector<uint8_t> aImage = WithTail(aNecro, aTail);
        TestPlayer tLoaded(aImage.data(), (uint32_t)aImage.size(), 2, "TestSaveGolem");
        INFO("join result " << tLoaded.nJoinResult);
        REQUIRE(tLoaded.Ok());
        // The item is made by ITEMSCreateEx and set to mode 3 (LoadGolem); placing the player hands it to
        // the golem skill (Clients, the room-change update) and clears the client's golem GUID to -1.
        CHECK(D2Game::GAME::Clients::GetGolemGUID(tLoaded.pClient) == -1);
        D2UnitStrc * pRing = nullptr;
        for (uint32_t n : NewGuids(aItems, UnitGuids(pGame, UNIT_ITEM))) {
            D2UnitStrc * p = D2Game::UNIT::SUnit::FindUnitFromTable(pGame, UNIT_ITEM, n);
            if (p && p->nClassId == ClassIdOf("rin")) {
                pRing = p;
            }
        }
        REQUIRE(pRing != nullptr);
        CHECK(UnitGetMode(pRing) == 3);
        CHECK(d2game_items::CItems::GetItemQuality(pRing) == QUALITY_MAGIC);
        // No golem pet stands in the game (no frame ran to raise it), so SaveGolemItems writes "kf" 0.
        CHECK(D2Game::PLAYER::PlayerPets::GetUnitPetByTypeId(pGame, tLoaded.pUnit, PETTYPE_golem, 1) == nullptr);
        CHECK(HasEmptyTail(tLoaded.Save()));
    }
    FreeNew(pGame, UNIT_MONSTER, aMonsters);
    FreeNew(pGame, UNIT_ITEM, aItems);
    // An amazon has no Iron Golem: the same section fails the load and leaves no player behind.
    std::vector<uint8_t> aAmazon;
    {
        TestPlayer tPlayer(0, "TestSaveGolem2");
        REQUIRE(tPlayer.Ok());
        aAmazon = tPlayer.Save();
    }
    const std::vector<uint8_t> aBad = WithTail(aAmazon, aTail);
    {
        TestPlayer tLoaded(aBad.data(), (uint32_t)aBad.size(), 0, "TestSaveGolem2");
        CHECK(tLoaded.nJoinResult == 10);
        CHECK_FALSE(tLoaded.Ok());
    }
    CHECK(NewGuids(aPlayers, UnitGuids(pGame, UNIT_PLAYER)).empty());
    FreeNew(pGame, UNIT_PLAYER, aPlayers);
    FreeNew(pGame, UNIT_ITEM, aItems);
}

// SaveHeader writes the 16 hotkeys at 0x38 (skill | 0x8000 for the left hand) and the weapon-swap
// bit at 0x10; ParseHeaderAndCreateUnit and SetStatsAndHotkeys put them back on the client, and a
// swapped player is sent the 0x97 weapon-switch packet.
TEST_CASE("d2game player: hotkeys and the weapon swap come back from the header") {
    ENGINE_TEST_REQUIRE_DATA();
    std::vector<uint8_t> aSave;
    {
        TestPlayer tPlayer(1, "TestSaveKeys");
        REQUIRE(tPlayer.Ok());
        Clients::SetGotkeyInfo(tPlayer.pClient, 2, 36, 1, -1);  // Fire Bolt, left hand
        Clients::SetGotkeyInfo(tPlayer.pClient, 5, 36, 0, -1);  // Fire Bolt, right hand
        Clients::SetWeaponSwap(tPlayer.pClient, 1);
        aSave = tPlayer.Save();
    }
    REQUIRE(aSave.size() > 0x80);
    CHECK((ReadU32(&aSave[0x10]) & 1) == 1);
    CHECK(ReadU16(&aSave[0x38 + 4 * 2]) == (36 | 0x8000));
    CHECK(ReadU16(&aSave[0x38 + 4 * 5]) == 36);
    TestPlayer tLoaded(aSave.data(), (uint32_t)aSave.size(), 1, "TestSaveKeys");
    REQUIRE(tLoaded.Ok());
    int nSkill = 0;
    uint32_t nHand = 0;
    int nItem = 0;
    Clients::GetHotKey(tLoaded.pClient, 2, &nSkill, &nHand, &nItem);
    CHECK(nSkill == 36);
    CHECK(nHand == 1);
    CHECK(nItem == -1);
    Clients::GetHotKey(tLoaded.pClient, 5, &nSkill, &nHand, &nItem);
    CHECK(nSkill == 36);
    CHECK(nHand == 0);
    CHECK(Clients::HasWeaponSwapped(tLoaded.pClient) != 0);
    CHECK(!FindFramedPacket(tLoaded.Drain(), 0x97, 1).empty());
}

// ParseHeaderAndCreateUnit and the section readers each fail with their own code, which
// LoadModernFormat maps through its table (gdwPlayerSaveVersion: 4->9, 5->14, 6->14, 7->1, 9->23,
// 10->21, 11->20, 15->2, 16->3, 17->11, 18->4, 19->5, 20->7, 21->8, 22->10). A failed load frees the
// unit it made.
TEST_CASE("d2game player: each damaged save section fails the join with its mapped code") {
    ENGINE_TEST_REQUIRE_DATA();
    ::SGAMEDATA * pGame = EngineTest::SharedGame();
    const std::vector<uint32_t> aPlayers = UnitGuids(pGame, UNIT_PLAYER);
    const std::vector<uint32_t> aItems = UnitGuids(pGame, UNIT_ITEM);
    std::vector<uint8_t> aBase;
    {
        TestPlayer tPlayer(0, "TestSaveDamage");
        REQUIRE(tPlayer.Ok());
        aBase = tPlayer.Save();
    }
    REQUIRE(HasEmptyTail(aBase));
    const size_t nList = ItemListAt(aBase);
    REQUIRE(nList != 0);
    const size_t nEnd = aBase.size();
    struct Damage {
        const char * szWhat;
        size_t nAt;
        uint8_t nValue;
        bool bSeal;
        int32_t nExpected;
    };
    const Damage aDamage[] = {
        {"checksum", 0x40, 0x5a, false, 0xe},
        {"version", 0x04, 0x61, true, 1},
        {"class", kClass, 8, true, 9},
        {"hardcore", kStatus, 0x24, true, 0x14},
        {"dead hardcore", kStatus, 0x2c, true, 0x15},
        {"classic", kStatus, 0x00, true, 0x17},
        {"quests", 0x14f, 'X', true, 2},
        {"waypoints", 0x279, 'X', true, 3},
        {"npcs", 0x2ca, 'X', true, 0xb},
        {"stats", 0x2fd, 'X', true, 4},
        {"skills", nList - 32, 'X', true, 5},
        {"items", nList, 'X', true, 7},
        {"corpse", nEnd - 9, 'X', true, 8},
        {"merc", nEnd - 5, 'X', true, 0xa},
        {"golem", nEnd - 3, 'X', true, 0xa},
    };
    for (const Damage & t : aDamage) {
        INFO(t.szWhat);
        std::vector<uint8_t> a = aBase;
        a[t.nAt] = t.nValue;
        if (t.bSeal) {
            Seal(a);
        }
        TestPlayer tLoaded(a.data(), (uint32_t)a.size(), 0, "TestSaveDamage");
        CHECK(tLoaded.nJoinResult == t.nExpected);
    }
    // A size field that disagrees with the length (checksum still valid): 5, mapped to 14.
    {
        std::vector<uint8_t> a = aBase;
        a.push_back(0);
        Seal(a);
        PutU32(a, kSize, (uint32_t)aBase.size());
        PutU32(a, kChecksum, 0);
        uint32_t nSum = 0;
        for (uint8_t b : a) {
            nSum = ((nSum << 1) | (nSum >> 31)) + b;
        }
        PutU32(a, kChecksum, nSum);
        TestPlayer tLoaded(a.data(), (uint32_t)a.size(), 0, "TestSaveDamage");
        CHECK(tLoaded.nJoinResult == 0xe);
    }
    // Another character's file: the name test fails with 7, mapped to 1.
    {
        TestPlayer tLoaded(aBase.data(), (uint32_t)aBase.size(), 0, "TestSaveOther");
        CHECK(tLoaded.nJoinResult == 1);
    }
    CHECK(NewGuids(aPlayers, UnitGuids(pGame, UNIT_PLAYER)).empty());
    FreeNew(pGame, UNIT_PLAYER, aPlayers);
    FreeNew(pGame, UNIT_ITEM, aItems);
}

// Status bit 1 marks a character never played: ParseHeaderAndCreateUnit returns 2, and when the file
// ends right after the header LoadModernFormat makes a new character (sCreateNewCharacter) of the
// header's class with its starter items. With more data after the header the 2 maps to join error 9.
TEST_CASE("d2game player: a header-only save with status bit 1 makes a new character") {
    ENGINE_TEST_REQUIRE_DATA();
    std::vector<uint8_t> aBase;
    {
        TestPlayer tPlayer(4, "TestSaveFresh");
        REQUIRE(tPlayer.Ok());
        aBase = tPlayer.Save();
    }
    REQUIRE(aBase.size() > 0x14f);
    std::vector<uint8_t> aHeader(aBase.begin(), aBase.begin() + 0x14f);
    aHeader[kStatus] |= 1;
    Seal(aHeader);
    {
        TestPlayer tLoaded(aHeader.data(), (uint32_t)aHeader.size(), 4, "TestSaveFresh");
        INFO("join result " << tLoaded.nJoinResult);
        REQUIRE(tLoaded.Ok());
        CHECK(UnitGetClass(tLoaded.pUnit) == 4);
        // CharStats.txt, Barbarian: level 1, str 30, and the starter items (hax, buc, hp1 in the belt).
        CHECK(d2game_items::Stat(tLoaded.pUnit, UNITSTAT_level) == 1);
        CHECK(d2game_items::Stat(tLoaded.pUnit, UNITSTAT_strength) == 30);
        CHECK(FirstOf(tLoaded.pUnit, "hax") != nullptr);
        CHECK(FirstOf(tLoaded.pUnit, "buc") != nullptr);
    }
    std::vector<uint8_t> aFull = aBase;
    aFull[kStatus] |= 1;
    Seal(aFull);
    TestPlayer tLoaded(aFull.data(), (uint32_t)aFull.size(), 4, "TestSaveFresh");
    CHECK(tLoaded.nJoinResult == 9);
}
