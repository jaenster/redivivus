// Redivivus' own code, not recovered from any Blizzard binary.
//
// The Pandemonium Event through the Horadric Cube itself: the three keys and the three organs of
// 1.14d's cubemain.txt rows, put into the cube and transmuted with its button.
#include "Redivivus/Server/test/engine/d2game_items/items_fixture.h"
#include "Redivivus/Server/test/engine/d2game_quests/quests_a4_fixture.h"

#include "Redivivus/Server/PandemoniumEvent.h"
#include "Source/D2Game/Player/PlayerTrade.h"

#include <vector>

namespace {

namespace PE = Redivivus::PandemoniumEvent;
namespace Trade = D2Game::PLAYER::PlayerTrade;

constexpr int32_t kTransmute = 0x18;
constexpr int32_t kCloseCube = 0x17;

// The codes left in the cube after the player transmutes the given items in it.
int Transmute(d2game_quests_a4::ActPlayer & tPlayer, UNIT * pCube, std::initializer_list<const char *> aCodes) {
    for (const char * szCode : aCodes) {
        CAPTURE(szCode);
        REQUIRE(d2game_items::GiveItem(tPlayer.pUnit, szCode, 0, 0, true, QUALITY_NORMAL, INVPAGE_CUBE) != nullptr);
    }
    BOOL bResult = 0;
    d2game_items::IMode::SpecialItemsBonuses(tPlayer.pGame, tPlayer.pUnit, UnitGetId(pCube), d2game_items::GridX(tPlayer.pUnit),
                                             d2game_items::GridY(tPlayer.pUnit), &bResult);
    Trade::ClickButton(tPlayer.pGame, tPlayer.pUnit, kTransmute, 0);
    Trade::ClickButton(tPlayer.pGame, tPlayer.pUnit, kCloseCube, 0);
    int nLeft = 0;
    for (UNIT * p = d2game_items::Inv::GetFirstItem(d2game_items::InvOf(tPlayer.pUnit)); p; p = d2game_items::Inv::GetNextItem(p)) {
        nLeft += d2game_items::CItems::GetContainingInventoryPage(p) == INVPAGE_CUBE;
    }
    return nLeft;
}

void Run(bool bOn, std::initializer_list<const char *> aCodes, bool bOrgans) {
    CAPTURE(bOn);
    CAPTURE(bOrgans);
    d2game_quests_a4::ActPlayer tPlayer(4, 1, "peCube");
    REQUIRE(tPlayer.Ok());
    ::SGAMEDATA * pGame = tPlayer.pGame;
    d2game_quests_a4::UnitScope tUnits(pGame);
    const uint8_t nDifficulty = pGame->bDifficultyLevel;
    PE::ForgetGame(pGame);
    PE::SetEnabled(bOn);
    pGame->bDifficultyLevel = 2;
    UNIT * pCube = d2game_items::GiveItem(tPlayer.pUnit, "box", 0, 0);
    CHECK(pCube != nullptr);
    if (pCube) {
        // taken when a portal opens; refused, the ingredients stay
        CHECK(Transmute(tPlayer, pCube, aCodes) == (bOn ? 0 : 3));
        const uint32_t nOpened = PE::OpenedPortals(pGame);
        CHECK(((nOpened == 8) == (bOn && bOrgans)));
        CHECK(((nOpened == 1 || nOpened == 2 || nOpened == 4) == (bOn && !bOrgans)));
        CHECK(tUnits.AddedOfClass(UNIT_OBJECT, 0x3c).empty() == !bOn);
    }
    PE::SetEnabled(false);
    PE::ForgetGame(pGame);
    pGame->bDifficultyLevel = nDifficulty;
}

}  // namespace

TEST_CASE("pandemonium engine: a set refused below Hell or for what is open already stays in the cube") {
    ENGINE_TEST_REQUIRE_DATA();
    struct Case {
        uint8_t nDifficulty;
        uint32_t nSets;  // transmuted before the one that is refused
        bool bOrgans;
    };
    for (const Case & c : {Case{1, 0, false}, Case{1, 0, true}, Case{2, 3, false}, Case{2, 1, true}}) {
        CAPTURE((int)c.nDifficulty);
        CAPTURE(c.bOrgans);
        d2game_quests_a4::ActPlayer tPlayer(4, 1, "peKeep");
        REQUIRE(tPlayer.Ok());
        ::SGAMEDATA * pGame = tPlayer.pGame;
        d2game_quests_a4::UnitScope tUnits(pGame);
        const uint8_t nDifficulty = pGame->bDifficultyLevel;
        PE::ForgetGame(pGame);
        PE::SetEnabled(true);
        pGame->bDifficultyLevel = c.nDifficulty;
        UNIT * pCube = d2game_items::GiveItem(tPlayer.pUnit, "box", 0, 0);
        CHECK(pCube != nullptr);
        for (uint32_t n = 0; pCube && n <= c.nSets; n++) {
            CAPTURE(n);
            const int nLeft = c.bOrgans ? Transmute(tPlayer, pCube, {"mbr", "dhn", "bey"}) : Transmute(tPlayer, pCube, {"pk1", "pk2", "pk3"});
            CHECK(nLeft == (n < c.nSets ? 0 : 3));
        }
        PE::SetEnabled(false);
        PE::ForgetGame(pGame);
        pGame->bDifficultyLevel = nDifficulty;
    }
}

TEST_CASE("pandemonium engine: the shipped cube rows open the portals, and keep the ingredients while the event is off") {
    ENGINE_TEST_REQUIRE_DATA();
    for (bool bOn : {false, true}) {
        Run(bOn, {"pk1", "pk2", "pk3"}, false);
        Run(bOn, {"mbr", "dhn", "bey"}, true);
    }
}
