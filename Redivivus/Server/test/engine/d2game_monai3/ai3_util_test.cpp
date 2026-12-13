// Redivivus' own code, not recovered from any Blizzard binary.
//
// AI helpers of Monster/Ai AiThink4.cpp and the death update of MonsterMode.cpp: the map-AI walk
// handlers (WalkToStoredPosition 0x005e6de0 and the three built on it), the skill condition check of
// the hireling and shadow casters (CheckSkillConditions 0x005eabf0) and MonmodeUpdateDeath 0x005a7350.
#include "Redivivus/Server/test/engine/d2game_monai3/ai3_world.h"

#include "Source/D2Common/DataTbls/ItemStats.h"
#include "Source/D2Common/DataTbls/MonsterTbls.h"
#include "Source/D2Common/D2SkillsTxt.h"
#include "Source/D2Game/Ai/AiGeneral.h"
#include "Source/D2Game/D2Game.h"
#include "Source/D2Game/Monster/MonsterMode.h"

using namespace d2game_monai3;
using d2game_units::UnitScope;

namespace {

namespace AI = D2Game::Monster::AI;

constexpr int kFallen = 19;

// The handlers have the type of ExecuteMapAiBehavior's table: the AI parameter is a pointer.
typedef pfnAiMapDirectionHandler WalkFn;

struct Cmd {
    bool bFound;
    int a[5];
};

Cmd CmdOf(D2UnitStrc * p, int nType) {
    Cmd t = {false, {0, 0, 0, 0, 0}};
    D2MonsterAiCmdStrc * pCmd = D2Game::Ai::AiGeneral::FindMonsterAiCmd(p, nType, 0);
    if (pCmd) {
        t.bFound = true;
        for (int i = 0; i < 5; i++) {
            t.a[i] = pCmd->nCmdArg[i];
        }
    }
    return t;
}

}  // namespace

TEST_CASE("ai3 mapai: the walk handlers store their target and step counts in commands 4 and 7") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    Field f(1, "ai3walk");
    REQUIRE(f.Ok());
    struct Handler {
        const char * szName;
        WalkFn pfn;
        int nSteps;       // command 4 argument 3
        int nFaceFlag;    // monstats flag bit for command 7, -1 for none
    };
    // 005e6de0: 0xc; 005e6e80: 0x14; 005e6ef0 calls 005e6de0; 005e6f00: flag bit 8 gives 8, else 1;
    // 005e6fc0: flag bit 9 gives 9, else 1.
    const Handler kHandlers[5] = {
        {"stored", &AI::WalkToStoredPosition, 0xc, -1},
        {"slow", &AI::WalkToStoredPositionSlow, 0x14, -1},
        {"handler3", &AI::MapAiHandler3WalkToStoredPosition, 0xc, -1},
        {"face8", &AI::WalkToPositionAndFace, 0xc, 8},
        {"face9", &AI::WalkToPositionAndFaceMonStatFlag9, 0xc, 9},
    };
    int nCase = 0;
    for (const Handler & h : kHandlers) {
        CAPTURE(h.szName);
        D2UnitStrc * pMon = f.Spawn(kFallen, 5, nCase - 2, 0x5301 + (uint32_t)nCase);
        REQUIRE(pMon != nullptr);
        nCase++;
        const POINT tAt = Coords(pMon);
        D2PathPosStrc tPos;
        tPos.nDirection = 1;
        tPos.nXpos = tAt.x + 3;
        tPos.nYpos = tAt.y + 2;
        // A spot away from the unit: it walks (true) and command 4 holds (x, y, steps, 10).
        CHECK(h.pfn(f.Game(), pMon, 0, &tPos));
        const Cmd t4 = CmdOf(pMon, 4);
        REQUIRE(t4.bFound);
        CHECK(t4.a[1] == tPos.nXpos);
        CHECK(t4.a[2] == tPos.nYpos);
        CHECK(t4.a[3] == h.nSteps);
        CHECK(t4.a[4] == 10);
        if (h.nFaceFlag >= 0) {
            // Command 7: (flag ? 1 + (bit index 8 -> 7, 9 -> 8) : 1, x, y, 4).
            const Cmd t7 = CmdOf(pMon, 7);
            REQUIRE(t7.bFound);
            const bool bFlag = D2Common::DATATBLS::MonsterTbls::GetSomeMonsterStatFlag(kFallen, (uint32_t)h.nFaceFlag) != 0;
            CHECK(t7.a[1] == (bFlag ? (h.nFaceFlag == 8 ? 8 : 9) : 1));
            CHECK(t7.a[2] == tPos.nXpos);
            CHECK(t7.a[3] == tPos.nYpos);
            CHECK(t7.a[4] == 4);
        }
        // A zero coordinate: nothing done, false.
        D2PathPosStrc tZero;
        tZero.nDirection = 1;
        tZero.nXpos = 0;
        tZero.nYpos = tAt.y;
        CHECK_FALSE(h.pfn(f.Game(), pMon, 0, &tZero));
        CHECK_FALSE(h.pfn(f.Game(), pMon, 0, nullptr));
        f.Free(pMon);
    }
    // The unit's own tile is no walk for the base handler (distance 0): false, no command 4.
    D2UnitStrc * pMon = f.Spawn(kFallen, 6, 3, 0x5310);
    REQUIRE(pMon != nullptr);
    const POINT tAt = Coords(pMon);
    D2PathPosStrc tHere;
    tHere.nDirection = 1;
    tHere.nXpos = tAt.x;
    tHere.nYpos = tAt.y;
    const bool bHad = CmdOf(pMon, 4).bFound;
    CHECK_FALSE(AI::WalkToStoredPosition(f.Game(), pMon, 0, &tHere));
    CHECK(CmdOf(pMon, 4).bFound == bHad);
    // The slow handler fills command 4 even then, with 0x14.
    CHECK_FALSE(AI::WalkToStoredPositionSlow(f.Game(), pMon, 0, &tHere));
    CHECK(CmdOf(pMon, 4).a[3] == 0x14);
    f.Free(pMon);
}

TEST_CASE("ai3 skillcond: the aitype gates a skill by engagement and by a second unit") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    Field f(1, "ai3skc");
    REQUIRE(f.Ok());
    D2UnitStrc * pMon = f.Spawn(kFallen, 4, 0, 0x5320);
    REQUIRE(pMon != nullptr);
    ::SGAMEDATA * pGame = f.Game();
    D2DataTableTxtStrc * pTables = D2Common::ITEMS::Items::sgptDataTable;
    // Out of range ids: 0.
    D2AiParamStrc tParam = Param(pMon, f.Player(), 3, 0);
    CHECK(AI::CheckSkillConditions(pGame, f.Player(), pMon, -1, &tParam) == 0);
    CHECK(AI::CheckSkillConditions(pGame, f.Player(), pMon, pTables->nTxtSkillsCount, &tParam) == 0);
    int nChecked = 0;
    int nAllowed = 0;
    for (int nSkill = 0; nSkill < pTables->nTxtSkillsCount; nSkill++) {
        if (!AI::CanSummonPetType(pGame, f.Player(), pMon, nSkill)) {
            continue;
        }
        const D2SkillsTxt * pTxt = pTables->pTxtSkills + nSkill;
        // The caster is the player (CanSummonPetType reads a player owner), the target the monster.
        // A target with no states: the aura-state tests never reject, so the result is the aitype
        // gate of 005eabf0: engaged only aitype 4 and 0xd, out of combat anything but those; with
        // no second unit (pAiParam->pTarget) aitypes 2, 4, 5, 0xb, 0xc, 0xd are refused.
        const int nType = pTxt->aitype;
        if (pTxt->aurastate > 0 && D2Common::DATATBLS::ItemStats::StatsGetState(pMon, pTxt->aurastate)) {
            continue;
        }
        for (int bEngaged = 0; bEngaged <= 1; bEngaged++) {
            for (int bSecond = 0; bSecond <= 1; bSecond++) {
                CAPTURE(nSkill);
                CAPTURE(bEngaged);
                CAPTURE(bSecond);
                D2AiParamStrc t = Param(pMon, bSecond ? f.Player() : nullptr, 3, bEngaged);
                if (bSecond && pTxt->auratargetstate > 0 &&
                    D2Common::DATATBLS::ItemStats::StatsGetState(f.Player(), pTxt->auratargetstate)) {
                    continue;
                }
                const bool bAura = nType == 4 || nType == 0xd;
                bool bExpect = bEngaged ? bAura : !bAura;
                if (!bSecond && (nType == 2 || nType == 4 || nType == 5 || nType == 0xb || nType == 0xc || nType == 0xd)) {
                    bExpect = false;
                }
                const int n = AI::CheckSkillConditions(pGame, f.Player(), pMon, nSkill, &t);
                CHECK(n == (bExpect ? 1 : 0));
                nChecked++;
                nAllowed += n;
            }
        }
    }
    CHECK(nChecked > 100);
    CHECK(nAllowed > 0);
    f.Free(pMon);
}

TEST_CASE("ai3 skillcond: an aitype 1 skill whose aura state the target has is refused") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    Field f(1, "ai3skc2");
    REQUIRE(f.Ok());
    D2UnitStrc * pMon = f.Spawn(kFallen, 4, 1, 0x5321);
    REQUIRE(pMon != nullptr);
    ::SGAMEDATA * pGame = f.Game();
    D2DataTableTxtStrc * pTables = D2Common::ITEMS::Items::sgptDataTable;
    int nFound = 0;
    for (int nSkill = 0; nSkill < pTables->nTxtSkillsCount && nFound < 5; nSkill++) {
        const D2SkillsTxt * pTxt = pTables->pTxtSkills + nSkill;
        if (pTxt->aitype != 1 || pTxt->aurastate <= 0 || !AI::CanSummonPetType(pGame, f.Player(), pMon, nSkill)) {
            continue;
        }
        const eD2States eState = (eD2States)pTxt->aurastate;
        if (D2Common::DATATBLS::ItemStats::StatsGetState(pMon, eState)) {
            continue;
        }
        CAPTURE(nSkill);
        D2AiParamStrc t = Param(pMon, f.Player(), 3, 0);
        CHECK(AI::CheckSkillConditions(pGame, f.Player(), pMon, nSkill, &t) == 1);
        D2Common::DATATBLS::ItemStats::SetState(pMon, eState, 1);
        CHECK(AI::CheckSkillConditions(pGame, f.Player(), pMon, nSkill, &t) == 0);
        D2Common::DATATBLS::ItemStats::SetState(pMon, eState, 0);
        nFound++;
    }
    CHECK(nFound > 0);
    f.Free(pMon);
}

TEST_CASE("ai3 monmode: the death update puts a monster that is no sand leaper in its dead mode") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    Field f(1, "ai3death");
    REQUIRE(f.Ok());
    D2UnitStrc * pMon = f.Spawn(kFallen, 5, 2, 0x5330);
    REQUIRE(pMon != nullptr);
    REQUIRE_FALSE(D2Common::Monsters::MONSTERS::IsSandLeaper(pMon, 0));
    // 005a7350: not a sand leaper, FreeCombatAndChangeAnimMode(0xc) and 1.
    CHECK(D2Game::Monster::MonsterMode::MonmodeUpdateDeath(f.Game(), pMon) == 1);
    CHECK(Mode(pMon) == kModeDead);
    f.Free(pMon);
}
