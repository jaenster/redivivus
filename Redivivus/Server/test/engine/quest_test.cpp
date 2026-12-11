// Redivivus' own code, not recovered from any Blizzard binary.
//
// Quest state on the 64-bit layout (cases of redivivus_engine_test, engine_test.h). Where quest
// code passes a value between an event's writer and its handlers, or reads one quest's block, the
// field keeps its 32-bit width and offset when pointers widen, so every target behaves as i686.
#include "Source/globals/globals.h"
#include "Source/D2Client/Game/Game/SGAMEDATA.h"
#include "Source/D2Game/D2QuestDataStrc.h"
#include "Source/D2Game/Quests/QUESTS.h"
#include "Source/D2Game/Quests/A2Q3.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <stddef.h>
#include <string.h>

namespace Quests = D2Game::Quests::QUESTS;

// Event 0xB (OnNpcGossip): the npc class is a whole dword the handlers compare, and the message
// index is the next dword, where sNpcMessage reads it.
static_assert(sizeof(((uD2QuestArgStrcUnion *)0)->sNpcGossip.nNpcClassId) == 4,
              "the gossip npc class is a dword on every target");
static_assert(offsetof(uD2QuestArgStrcUnion, sNpcGossip.nMessageIndex) == 4 &&
                  offsetof(uD2QuestArgStrcUnion, sNpcMessage.nMessageIndex) == 4,
              "the gossip message index is the second dword on every target");

TEST_CASE("quests: Drognan's gossip moves The Tainted Sun to state 2") {
    ENGINE_TEST_REQUIRE_DATA();
    ::SGAMEDATA * pGame = EngineTest::CreateGame("quest-gossip", 0, true, 1);
    REQUIRE(pGame != nullptr);
    D2QuestDataStrc * pQuestData = Quests::GetQuestDataByQuestNoInternal(pGame, QUESTINT_TheTaintedSun);
    REQUIRE(pQuestData != nullptr);
    pQuestData->bIsNotIntroduction = 1;
    pQuestData->nStateFlagPrev = 0;
    pQuestData->nStateFlag = 1;

    // The argument as OnNpcGossip fills it for Drognan (class 0xb1) and message 0x15c.
    D2QuestArgStrc sArg;
    memset(&sArg, 0, sizeof(sArg));
    sArg.pGame = pGame;
    sArg.nEvent = 0xb;
    sArg.sQuestArgs.sNpcGossip.nNpcClassId = 0xb1;
    sArg.sQuestArgs.sNpcGossip.nMessageIndex = 0x15c;
    Quests::A2Q3::ScrollMessageCallback(pQuestData, &sArg);
    CHECK(pQuestData->nStateFlag == 2);
}
