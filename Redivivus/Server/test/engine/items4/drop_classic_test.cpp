// Redivivus' own code, not recovered from any Blizzard binary.
//
// RollItemToDrop (0x0055a6d0) in a classic game: the shared game is an expansion game, so the case
// clears SGAMEDATA bExpansion for its own calls and restores it.
#include "Redivivus/Server/test/engine/items4/items4_fixture.h"

#include "Source/D2Game/Items/Items/Drop.h"

using namespace items4;

namespace {

namespace CItems = D2Common::ITEMS::Items;

// Restores the game's expansion flag however the case leaves.
class ClassicScope {
public:
    explicit ClassicScope(::SGAMEDATA * pGame) : m_pGame(pGame), m_bWas(pGame->bExpansion) { pGame->bExpansion = 0; }
    ~ClassicScope() { m_pGame->bExpansion = m_bWas; }
    ClassicScope(const ClassicScope &) = delete;
    ClassicScope & operator=(const ClassicScope &) = delete;

private:
    ::SGAMEDATA * m_pGame;
    decltype(SGAMEDATA::bExpansion) m_bWas;
};

}  // namespace

TEST_CASE("items4: a classic game's treasure classes drop no expansion item and no throwable") {
    ITEMS_TEST_REQUIRE_TOWN();
    TestPlayer tPlayer(4, "I4Classic");
    REQUIRE(tPlayer.Ok());
    ::SGAMEDATA * pGame = tPlayer.pGame;
    const std::vector<uint32_t> aKeep = D2GamePlayersTest::UnitGuids(pGame, UNIT_ITEM);
    const int nTCs = CItems::sgptDataTable->nParsedTreasureClassSize;
    REQUIRE(nTCs > 1);
    int nItems = 0;
    {
        ClassicScope tClassic(pGame);
        for (int nTC = 1; nTC < nTCs; nTC++) {
            D2ParsedTreasureClassStrc * pTC = D2Common::DATATBLS::MonsterTbls::TcGetParsedTreasureClassByLevel((uint16_t)nTC, 0);
            if (!pTC || !pTC->nTotalWeightClassic) {
                continue;
            }
            D2UnitStrc * aItems[6] = {};
            int nCount = 0;
            // A fixed quality keeps the once-per-game unique bookkeeping of the shared game untouched.
            D2Game::ITEMS::Items::Drop::RollItemToDrop(pGame, tPlayer.pUnit, tPlayer.pUnit, pTC, QUALITY_NORMAL, 1, 0, aItems, &nCount, 6);
            REQUIRE(nCount <= 6);
            for (int i = 0; i < nCount; i++) {
                D2UnitStrc * pItem = aItems[i];
                REQUIRE(pItem != nullptr);
                CAPTURE(nTC);
                CAPTURE(pItem->nClassId);
                nItems++;
                // 0x0055a6d0, classic: an entry whose items.txt version is above 99 is skipped, and a
                // throwable (ItemTypesCheckIfTypeIsThrowable, 0x00628860) is re-picked up to ten times,
                // then replaced by "lsd".
                D2ItemsTxt * pTxt = D2Common::DATATBLS::ItemTbls::ItemsGetLine(pItem->nClassId);
                REQUIRE(pTxt != nullptr);
                CHECK((int)(uint16_t)pTxt->wVersion < 100);
                CHECK_FALSE(CItems::ItemTypesCheckIfTypeIsThrowable(CItems::GetType(pItem->nClassId)));
                if (!D2Common::Units::UnitGetRoom(pItem)) {
                    d2game_items::FreeItem(pItem);
                }
            }
            D2GamePlayersTest::RemoveGroundItemsExcept(pGame, aKeep);
        }
    }
    CHECK(nItems > 0);
}
