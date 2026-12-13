// Redivivus' own code, not recovered from any Blizzard binary.
//
// PlayerSave's item list readers called directly: PlrSaveLoadItemListFromStream with the page
// handler (sPlrSaveRestoreItemToBodyLoc, which takes grid, body and socket items and refuses the
// rest) on records the engine's serializer wrote, and PlrSaveRestoreItemsFromStream (the 0x47 reader)
// on bit-packed records with socket children, in both item modes.
#include "Redivivus/Server/test/engine/d2game_player2/save_util.h"
#include "Redivivus/Server/test/engine/d2game_items/items_fixture.h"

#include "Source/D2Common/Inventory/Inventory.h"

using namespace D2GamePlayersTest;
using namespace D2GamePlayer2Save;

namespace msg4_lists {

namespace PlayerSave = D2Game::PLAYER::PlayerSave;
namespace It = d2game_items;

void Append(std::vector<uint8_t> & a, const std::vector<uint8_t> & b) {
    a.insert(a.end(), b.begin(), b.end());
}

// A modern item list: "JM", the count, the records back to back.
std::vector<uint8_t> List(const std::vector<std::vector<uint8_t>> & aRecords) {
    std::vector<uint8_t> a = {'J', 'M', (uint8_t)aRecords.size(), 0};
    for (const std::vector<uint8_t> & r : aRecords) {
        Append(a, r);
    }
    return a;
}

D2UnitStrc * At(D2UnitStrc * pPlayer, int32_t nClass, int nPage, int nX, int nY) {
    for (D2UnitStrc * p = It::Inv::GetFirstItem(pPlayer->pInventory); p; p = It::Inv::GetNextItem(p)) {
        if (p->nClassId == nClass && It::CItems::GetContainingInventoryPage(p) == nPage && It::GridX(p) == nX && It::GridY(p) == nY) {
            return p;
        }
    }
    return nullptr;
}

int CountClass(D2UnitStrc * pPlayer, int32_t nClass) {
    return It::CountItems(pPlayer, nClass);
}

// LSB-first bit writer for the 0x47 records (Fog ReadUnsigned 00411020 reads that order).
struct Bits {
    std::vector<uint8_t> a = std::vector<uint8_t>(29, 0);
    size_t nPos = 0;
    Bits & Put(uint32_t nValue, int nBits) {
        for (int i = 0; i < nBits; i++, nPos++) {
            if ((nValue >> i) & 1) {
                a[nPos >> 3] |= (uint8_t)(1u << (nPos & 7));
            }
        }
        return *this;
    }
};

uint32_t Code(const char * sz) {
    return (uint32_t)(uint8_t)sz[0] | (uint32_t)(uint8_t)sz[1] << 8 | (uint32_t)(uint8_t)sz[2] << 16 | (uint32_t)(uint8_t)sz[3] << 24;
}

// "JM" and an extended current-format record (ParseItemFromBuffer 00532f30, 227 bits in 29 bytes):
// the storage field is the number of socket records that follow.
std::vector<uint8_t> OldRecord(const char * szCode, int nMode, int nStorage, int nX, int nY, int nPage) {
    Bits b;
    b.Put(ITEMFLAG_100000 | ITEMFLAG_IDENTIFIED, 32).Put(0x60, 10).Put(Code(szCode), 32).Put(0, 5).Put((uint32_t)nStorage, 3).Put(12, 12);
    b.Put((uint32_t)nMode, 3).Put(QUALITY_NORMAL, 4).Put(1, 20).Put(20, 8).Put(20, 8).Put((uint32_t)nX, 5).Put((uint32_t)nY, 3).Put(0, 10);
    b.Put(0x1111, 32).Put(0x2222, 32).Put((uint32_t)nPage, 8);
    std::vector<uint8_t> a = {'J', 'M'};
    Append(a, b.a);
    return a;
}

std::vector<uint8_t> OldList(const std::vector<std::vector<uint8_t>> & aRecords) {
    std::vector<uint8_t> a = {'J', 'M', (uint8_t)aRecords.size(), 0};
    for (const std::vector<uint8_t> & r : aRecords) {
        Append(a, r);
    }
    // The reader's bit buffer is given 0x40 bytes per record: slack after the last one.
    a.resize(a.size() + 0x40, 0);
    return a;
}

// Frees the items created since aBefore that are not in the player's inventory.
int FreeLoose(::SGAMEDATA * pGame, D2UnitStrc * pPlayer, const std::vector<uint32_t> & aBefore) {
    int n = 0;
    for (uint32_t nGuid : NewGuids(aBefore, UnitGuids(pGame, UNIT_ITEM))) {
        D2UnitStrc * pItem = D2Game::UNIT::SUnit::FindUnitFromTable(pGame, UNIT_ITEM, nGuid);
        bool bHeld = false;
        for (D2UnitStrc * p = It::Inv::GetFirstItem(pPlayer->pInventory); p; p = It::Inv::GetNextItem(p)) {
            bHeld = bHeld || p == pItem;
        }
        if (pItem && !bHeld) {
            D2Game::UNIT::SUnit::FreeServerUnit(pGame, pItem);
            n++;
        }
    }
    return n;
}

}  // namespace msg4_lists

using namespace msg4_lists;

TEST_CASE("msg4: the page-handler item list restores grid, body and socket items and drops the rest") {
    ENGINE_TEST_REQUIRE_DATA();
    ::SGAMEDATA * pGame = EngineTest::SharedGame();
    std::vector<uint8_t> aRing;
    std::vector<uint8_t> aCap;
    std::vector<uint8_t> aSword;
    std::vector<uint8_t> aGem;
    std::vector<uint8_t> aPotion;
    {
        TestPlayer tSource(0, "Msg4ListSrc");
        REQUIRE(tSource.Ok());
        D2UnitStrc * pUnit = tSource.pUnit;
        It::SetStat(pUnit, UNITSTAT_level, 30);
        D2UnitStrc * pRing = It::GiveItem(pUnit, "rin", 5, 2, false, QUALITY_MAGIC);
        REQUIRE(pRing != nullptr);
        D2UnitStrc * pCap = It::WearItem(pUnit, "cap", BODYLOC_HEAD);
        REQUIRE(pCap != nullptr);
        D2UnitStrc * pSword = It::GiveItem(pUnit, "lsd", 7, 0);
        REQUIRE(pSword != nullptr);
        It::CItems::SetSocketCount(pSword, 2);
        D2UnitStrc * pGem = It::GroundItem("gcv");
        REQUIRE(pGem != nullptr);
        REQUIRE(It::PickUp(pUnit, pGem));
        int32_t nResult = 0;
        REQUIRE(It::IMode::PutItemInItem(pGame, pUnit, UnitGetId(pGem), UnitGetId(pSword), &nResult, 0, 1, 1, 1) != 0);
        D2UnitStrc * pPotion = It::Inv::GetFirstItem(pUnit->pInventory);
        while (pPotion && UnitGetMode(pPotion) != eD2ItemAnimMode_ns::Belt) {
            pPotion = It::Inv::GetNextItem(pPotion);
        }
        REQUIRE(pPotion != nullptr);
        aRing = ItemRecord(pGame, pUnit, pRing);
        aCap = ItemRecord(pGame, pUnit, pCap);
        aSword = ItemRecord(pGame, pUnit, pSword);
        aGem = ItemRecord(pGame, pUnit, pGem);
        aPotion = ItemRecord(pGame, pUnit, pPotion);
    }
    REQUIRE(!aRing.empty());
    REQUIRE(!aGem.empty());

    TestPlayer tPlayer(0, "Msg4ListDst");
    REQUIRE(tPlayer.Ok());
    D2UnitStrc * pUnit = tPlayer.pUnit;
    const int32_t nPotionClass = It::ClassIdOf("hp1");
    const int nBelt = CountClass(pUnit, nPotionClass) + CountClass(pUnit, It::ClassIdOf("mp1"));
    // Grid ring, worn cap, the cap again (its slot is now taken), the sword with its gem record,
    // and a belt potion (no belt case in the page handler).
    const std::vector<uint8_t> aList = List({aRing, aCap, aCap, aSword, aGem, aPotion});
    std::vector<uint8_t> aBuf(aList);
    aBuf.resize(aBuf.size() + 0x40, 0);
    uint32_t nConsumed = 0;
    CHECK(PlayerSave::PlrSaveLoadItemListFromStream(tPlayer.pGame, pUnit, aBuf.data(), 0x60, (int32_t)aList.size(), 1, &nConsumed) == 0);
    // Every record is read whether or not its item was kept.
    CHECK(nConsumed == aList.size());
    CHECK(At(pUnit, It::ClassIdOf("rin"), INVPAGE_INVENTORY, 5, 2) != nullptr);
    D2UnitStrc * pHead = It::Inv::GetItemByGridOffset(pUnit->pInventory, BODYLOC_HEAD);
    REQUIRE(pHead != nullptr);
    CHECK(pHead->nClassId == It::ClassIdOf("cap"));
    // The second cap found its body location taken: refused (0xd) and freed, so one cap only.
    CHECK(CountClass(pUnit, It::ClassIdOf("cap")) == 1);
    D2UnitStrc * pSword = At(pUnit, It::ClassIdOf("lsd"), INVPAGE_INVENTORY, 7, 0);
    REQUIRE(pSword != nullptr);
    REQUIRE(pSword->pInventory != nullptr);
    CHECK(It::Inv::ItemItemsInItem(pSword->pInventory) == 1);
    // The belt potion is refused and freed: the belt holds what the character started with.
    CHECK(CountClass(pUnit, nPotionClass) + CountClass(pUnit, It::ClassIdOf("mp1")) == nBelt);
}

TEST_CASE("msg4: the 0x47 item reader restores grid records and stops at a socket that does not fit") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(0, "Msg4ListOld");
    REQUIRE(tPlayer.Ok());
    const std::vector<uint32_t> aItemsBefore = UnitGuids(tPlayer.pGame, UNIT_ITEM);
    D2UnitStrc * pUnit = tPlayer.pUnit;
    const int32_t nShield = It::ClassIdOf("lrg");
    for (int nMode = 0; nMode < 2; nMode++) {
        INFO("item mode " << nMode);
        // A large shield at (4 + 2 * mode, 0) (mode 0 the container) claiming one socket record, then
        // that record: a gem in mode 6 (in an item). The shield made from a record has no sockets, so
        // PutItemInItem fails and the reader returns the restore error: 0xc for the inventory path
        // (PlrSaveRestoreItemFromSaveData), 0xd for the equipped one (sPlrSaveRestoreEquippedItem).
        const int nX = 4 + 2 * nMode;
        const std::vector<uint8_t> aList = OldList({OldRecord("lrg ", 0, 1, nX, 0, 0), OldRecord("gcv ", 6, 0, 0, 0, 0)});
        int nRead = 0;
        const int nResult = PlayerSave::PlrSaveRestoreItemsFromStream(tPlayer.pGame, pUnit, (short *)aList.data(), 0x47,
                                                                      (uint32_t)aList.size(), nMode, &nRead);
        CHECK(nResult == (nMode ? 0xd : 0xc));
        CHECK(At(pUnit, nShield, INVPAGE_INVENTORY, nX, 0) != nullptr);
    }
    // Two plain grid records: both placed, 4 + 2 * (2 + 29) bytes read.
    const std::vector<uint8_t> aList = OldList({OldRecord("rin ", 0, 0, 9, 0, 0), OldRecord("amu ", 0, 0, 9, 1, 0)});
    int nRead = 0;
    CHECK(PlayerSave::PlrSaveRestoreItemsFromStream(tPlayer.pGame, pUnit, (short *)aList.data(), 0x47, (uint32_t)aList.size(), 1, &nRead) == 0);
    CHECK(nRead == 4 + 2 * 31);
    CHECK(At(pUnit, It::ClassIdOf("rin"), INVPAGE_INVENTORY, 9, 0) != nullptr);
    CHECK(At(pUnit, It::ClassIdOf("amu"), INVPAGE_INVENTORY, 9, 1) != nullptr);
    // A list without its "JM": 0xe.
    std::vector<uint8_t> aBad(aList);
    aBad[0] = 'X';
    CHECK(PlayerSave::PlrSaveRestoreItemsFromStream(tPlayer.pGame, pUnit, (short *)aBad.data(), 0x47, (uint32_t)aBad.size(), 0, &nRead) == 0xe);
    // The gems whose socket was refused are not freed by the reader: free the new items the player
    // does not hold.
    CHECK(FreeLoose(tPlayer.pGame, pUnit, aItemsBefore) == 2);
}
