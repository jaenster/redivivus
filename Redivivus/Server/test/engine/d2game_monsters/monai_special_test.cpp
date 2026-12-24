// Redivivus' own code, not recovered from any Blizzard binary.
//
// The special-state AI functions (Monster/Ai AiThink GetAiFuncFromTable's arrSpecialStateAiList,
// AttachCorrectAiFuncToMonster): each attached to monsters beside a player in the Blood Moor, the
// installed think checked against the table, then run by the engine's timers.
#include "Redivivus/Server/test/engine/d2game_monsters/monai_world.h"

#include "Source/D2Game/Ai/AiGeneral.h"
#include "Source/D2Game/Ai/AiGeneral.inline.h"
#include "Source/D2Game/Monster/Ai/AI.h"
#include "Source/D2Headers/D2OriginalModes.h"

using namespace d2game_monsters;
using namespace d2game_units;

namespace {

namespace AI = D2Game::Monster::AI;

// arrSpecialStateAiList (GetAiFuncFromTable, 1.14d mac 0x001a4538): the think each special state
// installs, by function id. Ids 10 to 12 apply only to classes CanSwitchAI allows.
const AI_Main kSpecialThink[18] = {
    nullptr,
    &AI::ThinkIdle,
    &AI::HirelingFarWander,
    &AI::Function1SummonMaster,
    &AI::ThinkHireable,
    &AI::ThinkGoodNpcRanged,
    &AI::ThinkSpecialHireNoOwner,
    &AI::ThinkNecroPet,
    &AI::ThinkSpecialTownRogue,
    &AI::ThinkMinionReset,
    &AI::ThinkSpecialDimVision,
    &AI::ThinkSpecialTerror,
    &AI::ThinkSpecialTaunt,
    &AI::ThinkSpecialCountess,
    &AI::HirelingRandomMoveCheck,
    &AI::ThinkSuicideMinion,
    &AI::ThinkSpecialMounting,
    &AI::ThinkSpecialDimVision,
};

UNIT * FindMonsterOrNull(uint32_t nGuid) {
    return D2Game::UNIT::SUnit::FindUnitFromTable(GetWorld()->pGame, UNIT_MONSTER, nGuid);
}

}  // namespace

TEST_CASE("monai: each special AI state installs its table think and runs") {
    UNITS_TEST_REQUIRE_WORLD();
    // monstats.txt rows: skeleton1 (0), zombie1 (2), fallen1 (19), quillrat1 (63).
    const int kClasses[4] = {0, 2, 19, 63};
    for (int nState = 1; nState < 18; nState++) {
        for (int nClass : kClasses) {
            CAPTURE(nState);
            CAPTURE(nClass);
            UnitScope tScope;
            Arena tArena;
            REQUIRE(tArena.Ok());
            ResetSeed(0xa000 + nState * 16 + nClass);
            const POINT tAt = Coords(tArena.Player());
            UNIT * pMon = D2Game::Monsters::Spawn::SpawnMonster(GetWorld()->pGame, D2Common::Units::UnitGetRoom(tArena.Player()), nClass, tAt.x + 3, tAt.y, MMODE_NEUTRAL);
            REQUIRE(pMon != nullptr);
            const uint32_t nGuid = pMon->dwId;
            D2AiGeneralStrc * pAi = D2Game::Ai::AiGeneral::GetAiGeneralFromUnitInline(pMon);
            REQUIRE(pAi != nullptr);
            const AI_Main pGeneral = pAi->pfnAi;
            if (nState == 3) {
                // Function0AttachedCasterInit halts without an owner (0xe17): the master of a pack
                // owns itself, as SpawnMonsterSetOwnOwner makes one.
                D2Game::Ai::AiGeneral::AssignMinionOwner(GetWorld()->pGame, pMon, (int32_t)nGuid, UNIT_MONSTER, 0, 0);
            } else if (nState == 2 || nState == 4 || nState == 7 || nState == 14) {
                // The hireling and pet states serve a player's pet: PetEvaluateMovementPriority reads
                // the owner's player data (halts on another owner, Units.cpp 0xfb6).
                D2Game::Ai::AiGeneral::AssignMinionOwner(GetWorld()->pGame, pMon, (int32_t)tArena.Player()->dwId, UNIT_PLAYER, 0, 0);
            }
            AI::AttachCorrectAiFuncToMonster(GetWorld()->pGame, pMon, pAi, nState);
            const bool bSwitchable = nState < 10 || nState > 12 || D2Common::Units::CanSwitchAI(nClass);
            if (bSwitchable) {
                CHECK(pAi->nFunctionId == nState);
                CHECK(pAi->pfnAi == kSpecialThink[nState]);
            } else {
                // A class CanSwitchAI refuses keeps its monstats.txt AI (GetAiFuncFromTable falls back).
                CHECK(pAi->pfnAi == pGeneral);
            }
            for (int i = 0; i < 120; i++) {
                tArena.Run(1);
                UNIT * p = FindMonsterOrNull(nGuid);
                if (!p) {
                    break;
                }
                CHECK(D2Common::Units::UnitGetRoom(p) != nullptr);
            }
        }
    }
}
