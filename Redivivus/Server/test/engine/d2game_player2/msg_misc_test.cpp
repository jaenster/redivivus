// Redivivus' own code, not recovered from any Blizzard binary.
//
// Small PlayerMsg handlers sent by a joined fixture player: 0x58 quest seen, 0x4D NPC welcome heard,
// 0x48 cutscene done, 0x4B unit update request, 0x4C transmogrify, 0x59 moving an NPC and 0x3E
// reading a quest item.
#include "Redivivus/Server/test/engine/d2game_player2/msg_common.h"
#include "Redivivus/Server/test/engine/d2game_items/npc_fixture.h"

#include "Source/D2Common/Collision.h"
#include "Source/D2Common/QuestRecord/QuestRecord.h"
#include "Source/D2Common/Unit.h"
#include "Source/D2Game/Ai/AiGeneral.h"
#include "Source/D2Game/Player/PlayerIntro.h"

using namespace D2GamePlayer2Msg;

TEST_CASE("d2game player: 0x58 greys out a seen quest box below QUEST_ActIntroduced") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(4, "MsgQuestSeen");
    REQUIRE(tPlayer.Ok());
    D2BitBufferStrc * pRecord = D2Common::Units::GetPlayerData(tPlayer.pUnit)->pQuestRecord[tPlayer.pGame->nDifficulty];
    REQUIRE(pRecord != nullptr);
    // [op][quest:u16]: ReceiveMarkQuestDone sets QUESTSTATE_BoxGrayed (12) on the quest.
    CHECK(D2Common::QuestRecord::GetQuestState(pRecord, QUEST_DenOfEvil, QUESTSTATE_BoxGrayed) == 0);
    CHECK(Send(tPlayer, Pkt(0x58).U16(QUEST_DenOfEvil)) == kOk);
    CHECK(D2Common::QuestRecord::GetQuestState(pRecord, QUEST_DenOfEvil, QUESTSTATE_BoxGrayed) != 0);
    // QUEST_ActIntroduced (42) and up are not quests with a box: bad data.
    CHECK(Send(tPlayer, Pkt(0x58).U16(QUEST_ActIntroduced)) == kBadData);
}

TEST_CASE("d2game player: 0x4D clears the NPC's second welcome bit for a MonStats row") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(4, "MsgWelcome");
    REQUIRE(tPlayer.Ok());
    D2UnitDataPlayerInteractedNPCStrc * pNpcs = D2Common::Units::GetPlayerData(tPlayer.pUnit)->pInteractedNPCs[tPlayer.pGame->nDifficulty];
    REQUIRE(pNpcs != nullptr);
    namespace Intro = D2Game::PLAYER::PlayerIntro;
    Intro::IntroNPCSetSpokenWithNPCIntro2(pNpcs, d2game_items::kAkara);
    CHECK(Intro::IntroNPCCheckIfSpokenWithNPCIntro2(pNpcs, d2game_items::kAkara) != 0);
    // [op][monstats id:u16]: a row past MonStats.txt is bad data and clears nothing.
    CHECK(Send(tPlayer, Pkt(0x4d).U16(0x7fff)) == kBadData);
    CHECK(Intro::IntroNPCCheckIfSpokenWithNPCIntro2(pNpcs, d2game_items::kAkara) != 0);
    CHECK(Send(tPlayer, Pkt(0x4d).U16(d2game_items::kAkara)) == kOk);
    CHECK(Intro::IntroNPCCheckIfSpokenWithNPCIntro2(pNpcs, d2game_items::kAkara) == 0);
}

TEST_CASE("d2game player: 0x48 ends a pending cutscene only") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(4, "MsgCutscene");
    REQUIRE(tPlayer.Ok());
    D2UnitDataPlayerStrc * pData = D2Common::Units::GetPlayerData(tPlayer.pUnit);
    // No cutscene pending: bad data. Pending: ClearCutsceneFlag clears it.
    pData->bCutscenePending = 0;
    CHECK(Send(tPlayer, Pkt(0x48)) == kBadData);
    pData->bCutscenePending = 1;
    CHECK(Send(tPlayer, Pkt(0x48)) == kOk);
    CHECK(pData->bCutscenePending == 0);
}

TEST_CASE("d2game player: 0x4B refreshes a unit near the player and marks it teleported") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(4, "MsgRefresh");
    REQUIRE(tPlayer.Ok());
    TestPlayer tOther(1, "MsgRefreshed", tPlayer);
    REQUIRE(tOther.Ok());
    D2UnitStrc * pUnit = tPlayer.pUnit;
    // [op][unit type][guid]: type 6 is bad data, another player bad params, an unknown monster a bad target.
    CHECK(Send(tPlayer, Pkt(0x4b).U32(6).U32(1)) == kBadData);
    CHECK(Send(tPlayer, Pkt(0x4b).U32(UNIT_PLAYER).U32(UnitGetId(tOther.pUnit))) == kBadParams);
    CHECK(Send(tPlayer, Pkt(0x4b).U32(UNIT_MONSTER).U32(0x7fffff00)) == kBadTarget);
    pUnit->eUnitFlagsEx &= ~UNITFLAGEX_TELEPORTED;
    CHECK(Send(tPlayer, Pkt(0x4b).U32(UNIT_PLAYER).U32(UnitGetId(pUnit))) == kOk);
    CHECK((pUnit->eUnitFlagsEx & UNITFLAGEX_TELEPORTED) != 0);
    // An item of its own inventory has no room: AreUnitsInNeighboredRooms fails, bad target.
    D2UnitStrc * pIsc = FindCarried(pUnit, "isc");
    REQUIRE(pIsc != nullptr);
    CHECK(Send(tPlayer, Pkt(0x4b).U32(UNIT_ITEM).U32(UnitGetId(pIsc))) == kBadTarget);
    pUnit->eUnitFlagsEx &= ~UNITFLAGEX_TELEPORTED;
}

TEST_CASE("d2game player: 0x4C refuses an unknown item") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(4, "MsgTransmog");
    REQUIRE(tPlayer.Ok());
    // ReceiveTransmogrifyItem2: an item guid that is neither an item nor -1 is a bad target.
    CHECK(Send(tPlayer, Pkt(0x4c).U32(0x7fffff00)) == kBadTarget);
}

TEST_CASE("d2game player: 0x59 sends a town NPC walking to a point and refuses other monsters") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(4, "MsgMoveNpc");
    REQUIRE(tPlayer.Ok());
    d2game_items::Npc tKashya(d2game_items::kKashya);
    REQUIRE(tKashya.pNpc != nullptr);
    REQUIRE(D2Common::Collision::GetDistanceBetweenUnits(tPlayer.pUnit, tKashya.pNpc) <= 0x32);
    // [op][unit type][guid][x][y]: type 6 bad data, an unknown unit bad target.
    CHECK(Send(tPlayer, Pkt(0x59).U32(6).U32(1).U32(0).U32(0)) == kBadData);
    CHECK(Send(tPlayer, Pkt(0x59).U32(UNIT_MONSTER).U32(0x7fffff00).U32(0).U32(0)) == kBadTarget);
    // Kashya is an interactable NPC (MonStats.txt npc and interact flags): ReceiveCommandNPC (0054ca10)
    // sets AI argument 1 to 0x28, the walk order, and arguments 2 and 3 to the packet's two coordinates.
    // Which coordinate field comes first in the packet is not settled (the struct's names and
    // docs/packets.md disagree), so the case checks the pair and not the order.
    CHECK(Send(tPlayer, Pkt(0x59).U32(UNIT_MONSTER).U32(tKashya.Guid()).U32(0x1234).U32(0x2345)) == kOk);
    CHECK(D2Game::Ai::AiGeneral::GetAiArgument(tKashya.pNpc, 1) == 0x28);
    const int nArg2 = D2Game::Ai::AiGeneral::GetAiArgument(tKashya.pNpc, 2);
    const int nArg3 = D2Game::Ai::AiGeneral::GetAiArgument(tKashya.pNpc, 3);
    CHECK(((nArg2 == 0x1234 && nArg3 == 0x2345) || (nArg2 == 0x2345 && nArg3 == 0x1234)));
    // A player is no NPC: bad target.
    CHECK(Send(tPlayer, Pkt(0x59).U32(UNIT_PLAYER).U32(UnitGetId(tPlayer.pUnit)).U32(0).U32(0)) == kBadTarget);
}

TEST_CASE("d2game player: 0x3E reads a carried item at once and a ground item only within 10 tiles") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(4, "MsgQuestItem");
    REQUIRE(tPlayer.Ok());
    D2UnitStrc * pUnit = tPlayer.pUnit;
    D2Game::Quests::QUESTS::OnPlayerJoinGame(tPlayer.pGame, pUnit, 0);
    CHECK(Send(tPlayer, Pkt(0x3e).U32(0x7fffff00)) == kBadTarget);
    // A carried item skips the range check (AlreadyHoldingItem) and goes to HandleClientQuestMessage.
    CHECK(Send(tPlayer, Pkt(0x3e).U32(UnitGetId(FindCarried(pUnit, "isc")))) == kOk);
    // A ground item more than 10 tiles away is out of range: bad target.
    D2UnitStrc * pFar = d2game_items::OnGround(d2game_items::NewItem("isc"), 16, 0);
    REQUIRE(pFar != nullptr);
    POINT tAt;
    D2Common::Units::GetCoords(pUnit, &tAt);
    const int32_t nDx = d2game_items::GridX(pFar) - tAt.x;
    REQUIRE((nDx > 10 || nDx < -10));
    CHECK(Send(tPlayer, Pkt(0x3e).U32(UnitGetId(pFar))) == kBadTarget);
    d2game_items::FreeGround(pFar);
}
