// Redivivus' own code, not recovered from any Blizzard binary.
//
// PlayerTrade paths the trade cases leave out: CheckIfCanStartTradeWithPlayer's throttled refusals
// (0x5A system messages 8 and 9), RestoreInventoryAfterTrade (snapshot, delete and reload the
// inventory from the trade copy), the trade copy as GetCopyInventory hands it out (CopyInventory),
// the abort thunk on a player that is not trading, and GetDate's SYSTEMTIME fields.
#include "Redivivus/Server/test/engine/d2game_player2/msg_common.h"
#include "Redivivus/Server/test/engine/engine_world.h"

#include "Source/D2Common/Units/Units.h"
#include "Source/D2Game/Player/PlayerSave.h"
#include "Source/D2Game/Player/PlayerTrade.h"

#include <string.h>
#include <time.h>

// Defined in PlayerTrade.cpp (Game.exe 00568d10, no callers) but not declared in its header.
namespace D2Game::PLAYER::PlayerTrade {
void __fastcall RestoreInventoryAfterTrade(::SGAMEDATA * pGame, D2UnitStrc * pUnit);
}

using namespace D2GamePlayer2Msg;
using D2GamePlayersTest::FindFramedPacket;
using D2GamePlayersTest::ReadU32;

namespace msg4_trade {

namespace Trade = D2Game::PLAYER::PlayerTrade;
namespace SUnit = D2Game::UNIT::SUnit;

D2UnitDataPlayerStrc * Data(D2UnitStrc * p) {
    return D2Common::Units::GetPlayerData(p);
}

// The 0x5A event message in the stream: [5a][type][color][arg u32][arg types][name1 16][name2 16].
std::vector<uint8_t> EventMsg(const std::vector<uint8_t> & aStream) {
    return FindFramedPacket(aStream, 0x5a, 40);
}

int CountAt(D2UnitStrc * pPlayer, int32_t nClass, int nX, int nY) {
    int n = 0;
    for (D2UnitStrc * p = Inv::GetFirstItem(pPlayer->pInventory); p; p = Inv::GetNextItem(p)) {
        if (p->nClassId == nClass && GridX(p) == nX && GridY(p) == nY) {
            n++;
        }
    }
    return n;
}

}  // namespace msg4_trade

using namespace msg4_trade;

TEST_CASE("msg4: a trade request is refused with a throttled message while either side is not ready") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tA(0, "Msg4TrA");
    REQUIRE(tA.Ok());
    TestPlayer tB(1, "Msg4TrB", tA);
    REQUIRE(tB.Ok());
    D2UnitDataPlayerStrc * pA = Data(tA.pUnit);
    D2UnitDataPlayerStrc * pB = Data(tB.pUnit);
    SUnit::ClearInteractInfo(tA.pUnit);
    SUnit::ClearInteractInfo(tB.pUnit);
    tA.Drain();
    const uint32_t nNow = GetTickCount();
    REQUIRE(nNow > 10000);
    // B accepted a trade under 5 s ago: message 9 naming B, once a second at most (nAiState holds
    // the last message's tick).
    pB->nAcceptTradeTick = nNow;
    pA->nAcceptTradeTick = 0;
    pA->nAiState = 0;
    Trade::CheckIfCanStartTradeWithPlayer(tA.pGame, tA.pUnit, tB.pUnit);
    std::vector<uint8_t> a = EventMsg(tA.Drain());
    REQUIRE(a.size() == 40);
    CHECK(a[1] == 9);
    CHECK(strncmp((const char *)&a[8], "Msg4TrB", 16) == 0);
    CHECK(pA->nAiState != 0);
    Trade::CheckIfCanStartTradeWithPlayer(tA.pGame, tA.pUnit, tB.pUnit);
    CHECK(EventMsg(tA.Drain()).empty());
    CHECK(pA->dwTradeState == 0);
    CHECK(pB->dwTradeState == 0);
    // A itself accepted one under 5 s ago: message 9 without a name.
    pB->nAcceptTradeTick = nNow - 10000;
    pA->nAcceptTradeTick = nNow;
    pA->nAiState = 0;
    Trade::CheckIfCanStartTradeWithPlayer(tA.pGame, tA.pUnit, tB.pUnit);
    a = EventMsg(tA.Drain());
    REQUIRE(a.size() == 40);
    CHECK(a[1] == 9);
    CHECK(a[8] == 0);
    // B busy (interacting with something): message 8 naming B.
    pA->nAcceptTradeTick = nNow - 10000;
    pA->nAiState = 0;
    SUnit::SetInteractInfo(tB.pUnit, UNIT_OBJECT, 0x7fff0002);
    Trade::CheckIfCanStartTradeWithPlayer(tA.pGame, tA.pUnit, tB.pUnit);
    a = EventMsg(tA.Drain());
    REQUIRE(a.size() == 40);
    CHECK(a[1] == 8);
    CHECK(strncmp((const char *)&a[8], "Msg4TrB", 16) == 0);
    SUnit::ClearInteractInfo(tB.pUnit);
    // A busy itself: nothing at all.
    SUnit::SetInteractInfo(tA.pUnit, UNIT_OBJECT, 0x7fff0002);
    pA->nAiState = 0;
    Trade::CheckIfCanStartTradeWithPlayer(tA.pGame, tA.pUnit, tB.pUnit);
    CHECK(tA.Drain().empty());
    SUnit::ClearInteractInfo(tA.pUnit);
    CHECK(pA->dwTradeState == 0);
    CHECK(pB->dwTradeState == 0);
}

TEST_CASE("msg4: RestoreInventoryAfterTrade reloads the inventory from a fresh trade copy and drops the copy") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tA(2, "Msg4TrRestore");
    REQUIRE(tA.Ok());
    D2UnitStrc * pUnit = tA.pUnit;
    D2UnitStrc * pRing = d2game_items::GiveItem(pUnit, "rin", 3, 1, false, QUALITY_MAGIC);
    REQUIRE(pRing != nullptr);
    EngineTest::SettleItemCommands(tA.pGame, pUnit);
    const int32_t nRing = d2game_items::ClassIdOf("rin");
    const uint32_t nOldGuid = UnitGetId(pRing);
    const int nItems = d2game_items::CountItems(pUnit);
    REQUIRE(Data(pUnit)->pTradeCopyInventory == nullptr);
    tA.Drain();
    Trade::RestoreInventoryAfterTrade(tA.pGame, pUnit);
    CHECK(Data(pUnit)->pTradeCopyInventory == nullptr);
    // The client is told to clear the player's inventory: [92][0][player guid].
    const std::vector<uint8_t> a = FindFramedPacket(tA.Drain(), 0x92, 6);
    REQUIRE(a.size() == 6);
    CHECK(ReadU32(&a[2]) == UnitGetId(pUnit));
    // The old items carry ITEMCMD_DELETE; once the frame's item commands run, the reloaded copies
    // are what is left: the same count, the ring where it was, under a new GUID.
    EngineTest::SettleItemCommands(tA.pGame, pUnit);
    CHECK(d2game_items::CountItems(pUnit) == nItems);
    CHECK(CountAt(pUnit, nRing, 3, 1) == 1);
    D2UnitStrc * pNew = FindCarried(pUnit, "rin");
    REQUIRE(pNew != nullptr);
    CHECK(UnitGetId(pNew) != nOldGuid);
    CHECK(CItems::GetItemQuality(pNew) == QUALITY_MAGIC);
}

TEST_CASE("msg4: during a trade GetCopyInventory hands out the trade copy when the buffer holds it") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tA(3, "Msg4TrCopyA");
    REQUIRE(tA.Ok());
    TestPlayer tB(4, "Msg4TrCopyB", tA);
    REQUIRE(tB.Ok());
    SUnit::ClearInteractInfo(tA.pUnit);
    SUnit::ClearInteractInfo(tB.pUnit);
    D2UnitDataPlayerStrc * pA = Data(tA.pUnit);
    D2UnitDataPlayerStrc * pB = Data(tB.pUnit);
    pA->nAcceptTradeTick = 0;
    pB->nAcceptTradeTick = 0;
    std::vector<uint8_t> aBuf(0x2000, 0xcd);
    // No trade copy: the inventory is serialized as usual (the same bytes as without the flag).
    std::vector<uint8_t> aPlain(0x2000, 0);
    const int32_t nPlain = D2Game::PLAYER::PlayerSave::GetCopyInventory(tA.pGame, tA.pUnit, (uint16_t *)aPlain.data(), 0x2000, 0, 0, 0);
    REQUIRE(nPlain > 4);
    CHECK(D2Game::PLAYER::PlayerSave::GetCopyInventory(tA.pGame, tA.pUnit, (uint16_t *)aBuf.data(), 0x2000, 1, 0, 0) == nPlain);
    // Open the trade: A asks, B accepts (button 3), and each gets a trade copy.
    Trade::CheckIfCanStartTradeWithPlayer(tA.pGame, tA.pUnit, tB.pUnit);
    REQUIRE(pA->dwTradeState == 1);
    Trade::ClickButton(tA.pGame, tB.pUnit, 3, 0);
    D2TradeRecordStrc * pCopy = pA->pTradeCopyInventory;
    REQUIRE(pCopy != nullptr);
    REQUIRE(pCopy->nSaveSize > 0);
    // A buffer that holds the copy gets it byte for byte.
    CHECK(D2Game::PLAYER::PlayerSave::GetCopyInventory(tA.pGame, tA.pUnit, (uint16_t *)aBuf.data(), 0x2000, 1, 0, 0) == pCopy->nSaveSize);
    CHECK(memcmp(aBuf.data(), pCopy->pSaveBuffer, (size_t)pCopy->nSaveSize) == 0);
    // One byte too small: CopyInventory refuses (0) and the live inventory is serialized instead.
    CHECK(Trade::CopyInventory(tA.pUnit, aBuf.data(), pCopy->nSaveSize - 1) == 0);
    CHECK(Trade::CopyInventory(tA.pUnit, aBuf.data(), pCopy->nSaveSize) == pCopy->nSaveSize);
    // Cancel (button 2) frees both copies.
    Trade::ClickButton(tA.pGame, tA.pUnit, 2, 0);
    CHECK(pA->pTradeCopyInventory == nullptr);
    CHECK(pB->pTradeCopyInventory == nullptr);
    CHECK(Trade::CopyInventory(tA.pUnit, aBuf.data(), 0x2000) == 0);
    SUnit::ClearInteractInfo(tA.pUnit);
    SUnit::ClearInteractInfo(tB.pUnit);
}

TEST_CASE("msg4: the trade abort thunk leaves a player who is not trading alone") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tA(5, "Msg4TrAbort");
    REQUIRE(tA.Ok());
    SUnit::ClearInteractInfo(tA.pUnit);
    tA.Drain();
    Trade::PlrTradeAbortTradeThunk(tA.pGame, tA.pUnit);
    CHECK(tA.Drain().empty());
    CHECK(Data(tA.pUnit)->dwTradeState == 0);
}

TEST_CASE("msg4: GetDate gives day of week plus one, month, day and year of the local date") {
    int aDate[4] = {0, 0, 0, 0};
    time_t tNow = time(nullptr);
    struct tm tBefore = *localtime(&tNow);
    D2Game::PLAYER::PlayerTrade::GetDate(aDate);
    tNow = time(nullptr);
    struct tm tAfter = *localtime(&tNow);
    // SYSTEMTIME: wDayOfWeek 0 = Sunday (as tm_wday), wMonth 1..12, wDay, wYear. Across midnight
    // either side may match.
    const bool bBefore = aDate[0] == tBefore.tm_wday + 1 && aDate[1] == tBefore.tm_mon + 1 && aDate[2] == tBefore.tm_mday &&
                         aDate[3] == tBefore.tm_year + 1900;
    const bool bAfter = aDate[0] == tAfter.tm_wday + 1 && aDate[1] == tAfter.tm_mon + 1 && aDate[2] == tAfter.tm_mday &&
                        aDate[3] == tAfter.tm_year + 1900;
    CHECK((bBefore || bAfter));
}
