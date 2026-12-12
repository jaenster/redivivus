// Redivivus' own code, not recovered from any Blizzard binary.
//
// Every monster skill cast as the monster AI casts it: UnitCastSkill in the monstats Sk<n>mode of the
// first monster that has the skill, at a player beside it, with the game's timers running the mode
// until the monster leaves it.
#include "Redivivus/Server/test/engine/d2game_skills/sweep.h"

#include "Source/D2Game/Monster/Ai/AI.h"

using namespace d2game_skills;

namespace {

constexpr int kMaxFrames = 300;

struct MonsterRow {
    int nSkill = 0;
    int nMonster = -1;
    int nMode = 0;
    bool bStarted = false;  // UnitCastSkill accepted it and the monster is in the skill's mode
    bool bLeft = false;     // the monster left the skill's mode again within kMaxFrames
    int nFrames = 0;
    std::vector<int> aMissiles;
};

// The monstats slot of the first monster with the skill (MonsterWithSkill picks the same row).
int SkillSlot(int nMonster, int nSkill) {
    const D2MonStatsTxt * pTxt = &D2Common::ITEMS::Items::sgptDataTable->pTxtMonStats[nMonster];
    for (int k = 0; k < 8; k++) {
        if (pTxt->aSkill[k] == nSkill) {
            return k;
        }
    }
    return -1;
}

// Casts every monster skill from a monster nDistance tiles from the player and holds the rows to
// the mode ending (and, beside the player, to the srvmissile).
void MonsterModeSweep(int nDistance) {
    FieldPlayer tPlayer(4, "SkillMonMode");
    REQUIRE(tPlayer.Ok());
    D2UnitStrc * pUnit = tPlayer.Unit();
    const std::vector<bool> aBefore = States(pUnit);
    std::vector<MonsterRow> aRows;
    for (int nSkill = 0; nSkill < SkillCount(); nSkill++) {
        if (SkillTxt(nSkill)->charclass != -1 || NeedsMonsterCaster(nSkill)) {
            continue;
        }
        const int nMonster = MonsterWithSkill(nSkill);
        if (nMonster < 0) {
            continue;
        }
        const int nSlot = SkillSlot(nMonster, nSkill);
        const int nMode = (uint8_t)D2Common::ITEMS::Items::sgptDataTable->pTxtMonStats[nMonster].aSkMode[nSlot];
        if (nMode <= 1 || nMode >= 0x10) {
            continue;  // a skill used in Neutral or no mode at all: not a cast animation
        }
        d2game_units::UnitScope tScope;
        D2UnitStrc * pMonster = SpawnNear(pUnit, nMonster, nDistance, 0);
        if (!pMonster) {
            continue;
        }
        MonsterRow t;
        t.nSkill = nSkill;
        t.nMonster = nMonster;
        t.nMode = nMode;
        std::set<std::pair<int, uint32_t>> tSeen = d2game_units::AllUnits();
        t.bStarted = D2Game::Monster::AI::UnitCastSkill(Game(), pMonster, (uint8_t)nMode, (eD2Skills)nSkill, pUnit, X(pUnit), Y(pUnit)) &&
                     pMonster->eAnimMode.eMonsterMode == (eD2MonsterAnimMode)nMode;
        while (t.bStarted && t.nFrames < kMaxFrames) {
            d2game_units::Tick(1);
            t.nFrames++;
            for (D2UnitStrc * p : d2game_units::UnitsOfType(UNIT_MISSILE)) {
                if (tSeen.insert(std::make_pair((int)UNIT_MISSILE, p->nUnitGUID)).second) {
                    t.aMissiles.push_back(p->nClassId);
                }
            }
            if (!D2Game::UNIT::SUnit::FindUnitFromTable(Game(), UNIT_MONSTER, pMonster->nUnitGUID) ||
                pMonster->eAnimMode.eMonsterMode != (eD2MonsterAnimMode)nMode) {
                t.bLeft = true;
                break;
            }
        }
        aRows.push_back(t);
        tScope.FreeAdded();
        tPlayer.Reset();
    }
    RestoreStates(pUnit, aBefore);
    // Most monster skills have a cast mode (the direct sweep counts > 100 monster-cast rows).
    CHECK(aRows.size() >= 80);
    int nStarted = 0;
    for (const MonsterRow & t : aRows) {
        CAPTURE(t.nSkill);
        CAPTURE(t.nMonster);
        CAPTURE(t.nMode);
        nStarted += t.bStarted ? 1 : 0;
        if (!t.bStarted) {
            continue;
        }
        // Every monster mode animation ends (MonsterMode moves the unit on at the sequence end).
        CHECK(t.bLeft);
        const D2SkillsTxt * pTxt = SkillTxt(t.nSkill);
        // ImpFireball (283): the first monster with it is minionspawner8 (monstats row 492), a spawner
        // whose cast mode makes no missile here; the direct sweep checks the missile.
        if (nDistance == 2 && pTxt->srvmissile[0] >= 0 && pTxt->srvmissile[0] < MissileCount() && t.nSkill != 283) {
            CHECK(Contains(t.aMissiles, pTxt->srvmissile[0]));
        }
    }
    CHECK(nStarted >= 60);
}

}  // namespace

TEST_CASE("skills: every monster skill cast through its monster mode ends that mode") {
    SKILLS_TEST_REQUIRE_WORLD();
    MonsterModeSweep(2);
}

TEST_CASE("skills: every monster skill cast at a player in melee reach ends its mode") {
    SKILLS_TEST_REQUIRE_WORLD();
    // Adjacent, the melee monster skills (leech bites, multi-hits, grabs) land their strikes.
    MonsterModeSweep(1);
}

TEST_CASE("skills: every monster skill cast from across the room ends its mode") {
    SKILLS_TEST_REQUIRE_WORLD();
    // Seven tiles off the charging, leaping and summoning skills run their travel and their search
    // for a spot; every mode animation still ends.
    MonsterModeSweep(7);
}
