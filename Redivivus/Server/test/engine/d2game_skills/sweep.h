// Redivivus' own code, not recovered from any Blizzard binary.
//
// The skill sweep: every skills.txt row of one character class (or the monster rows) cast once on a
// real unit in the shared game, at a target of the kind its skills.txt flags ask for, with what the
// cast made recorded per row. The cases check each record against the row's own columns.
#pragma once

#include "Redivivus/Server/test/engine/d2game_skills/skills_fixture.h"

#include <memory>

namespace d2game_skills {

struct SweepRow {
    int nSkill = 0;
    int nCasterClass = -1;  // the monstats row of a monster caster, -1 for a player
    bool bTarget = false;
    bool bPetBefore = false;
    CastReport r;
    std::vector<int> aAuraStates;  // the caster's states after the timers ran (auras)
    bool bPassiveState = false;  // the row's passivestate on the caster once it has the skill
    bool bCasterAlive = true;
    int32_t nCasterHp = 0;
    int32_t nCasterMaxHp = 0;
};

// The weapons each class needs for its skills beside its starting gear: an Amazon's spear and bow
// (itypes spea, bow), a Necromancer's dagger (knif), a Barbarian's two axes and two throwing axes
// (dual wield, thro), an Assassin's two claws.
inline std::vector<Loadout> ClassLoadouts(int nClass) {
    std::vector<Loadout> a(1);
    switch (nClass) {
        case 0:
            a.push_back({"spr", nullptr});
            a.push_back({"sbw", "aqv"});
            break;
        case 2:
            a.push_back({"dgr", nullptr});
            break;
        case 4:
            a.push_back({"hax", "hax"});
            a.push_back({"tax", "tax"});
            break;
        case 6:
            a.push_back({"ktr", "ktr"});
            break;
    }
    return a;
}

// The first monstats row whose Skill1..Skill8 names the skill, -1 when none does.
inline int MonsterWithSkill(int nSkill) {
    D2DataTableTxtStrc * pTables = D2Common::ITEMS::Items::sgptDataTable;
    for (int m = 0; m < pTables->nTxtMonStatsSize; m++) {
        for (int k = 0; k < 8; k++) {
            if (pTables->pTxtMonStats[m].aSkill[k] == nSkill) {
                return m;
            }
        }
    }
    return -1;
}

constexpr int kSkillWerewolf = 223;
constexpr int kSkillWerebear = 228;
constexpr int kSweepLevel = 5;

// Casts every row of skills.txt whose charclass is nClass (-1: the monster and item rows, cast by the
// first monster that has the skill, or by an Amazon when none does) except those in aSkip.
// Rows no monster in monstats.txt has that read a monster caster's own data: SuckBlood (289) heals the
// caster's owner, which is null for a player (SkillEMonst SrvDoFuncSuckBlood), and EvilHutSpawner (320)
// reads the caster's monster region (AiGeneral GetMinionSpawnClassId). A skeleton casts them.
inline bool NeedsMonsterCaster(int nSkill) {
    return nSkill == 289 || nSkill == 320;
}

inline std::vector<SweepRow> Sweep(int nClass, const std::vector<int> & aSkip, int nLevel = kSweepLevel) {
    std::vector<SweepRow> aRows;
    std::vector<std::unique_ptr<FieldPlayer>> aPlayers;
    for (const Loadout & tLoadout : ClassLoadouts(nClass < 0 ? 0 : nClass)) {
        aPlayers.emplace_back(new FieldPlayer(nClass < 0 ? 0 : (uint8_t)nClass, "SkillSweep", tLoadout));
        if (!aPlayers.back()->Ok()) {
            return aRows;
        }
    }
    for (int nSkill = 0; nSkill < SkillCount(); nSkill++) {
        D2SkillsTxt * pTxt = SkillTxt(nSkill);
        if (pTxt->charclass != nClass || Contains(aSkip, nSkill)) {
            continue;
        }
        // The first loadout whose weapons the skill accepts (CanUseSkill 2: wrong weapon).
        FieldPlayer * pPlayer = aPlayers[0].get();
        int nUse = 0;
        for (auto & p : aPlayers) {
            SkSrv::SetSkill(p->Unit(), (eD2Skills)nSkill, nLevel, 1);
            nUse = D2Common::Skills::CanUseSkill(p->Unit(), D2Common::Skills::GetSkillByEnum(p->Unit(), (eD2Skills)nSkill));
            if (nUse != 2) {
                pPlayer = p.get();
                break;
            }
        }
        D2UnitStrc * pUnit = pPlayer->Unit();
        d2game_units::UnitScope tScope;
        const std::vector<bool> aBefore = States(pUnit);
        // A Druid's shape skills need the shape (CanUseSkill 4: restrict): wolf first, then bear.
        if (nUse == 4 && nClass == 5) {
            for (int nShape : {kSkillWerewolf, kSkillWerebear}) {
                Cast(pUnit, nShape, 1);
                if (D2Common::Skills::CanUseSkill(pUnit, D2Common::Skills::GetSkillByEnum(pUnit, (eD2Skills)nSkill)) != 4) {
                    break;
                }
                Uncast(pUnit, aBefore);
            }
        }
        SweepRow tRow;
        tRow.nSkill = nSkill;
        D2UnitStrc * pCaster = pUnit;
        if (nClass < 0) {
            const int nMonster = NeedsMonsterCaster(nSkill) ? 0 : MonsterWithSkill(nSkill);
            if (nMonster >= 0) {
                pCaster = SpawnNear(pUnit, nMonster, 2, 2);
                if (!pCaster) {
                    continue;
                }
                tRow.nCasterClass = nMonster;
            }
        }
        D2UnitStrc * pTarget = nullptr;
        if (SkillFlag(pTxt, kFlagTargetCorpse)) {
            pTarget = SpawnCorpse(pCaster, pUnit, 0, 3, 0);
        } else if (SkillFlag(pTxt, kFlagTargetItem)) {
            pTarget = DropNear(pCaster, "hax", 3, 0);
        } else {
            pTarget = SpawnNear(pCaster, 0, 4, 0);
            // A monster caster's target is a skeleton turned good (alignment 2).
            if (pCaster != pUnit && pTarget) {
                D2Game::UNIT::SUnit::SetAlignment(pTarget, 2, 0);
            }
        }
        tRow.bTarget = pTarget != nullptr;
        Aim(pCaster, pTarget);
        tRow.r = Cast(pCaster, nSkill, nLevel);
        tRow.bPassiveState = HasState(pCaster, pTxt->passivestate);
        d2game_units::Tick(40);
        const std::vector<bool> aAfter = States(pCaster);
        for (int i = 0; i < StateCount(); i++) {
            if (aAfter[(size_t)i] && (pCaster != pUnit || !aBefore[(size_t)i])) {
                tRow.aAuraStates.push_back(i);
            }
        }
        if (pCaster == pUnit) {
            tRow.bCasterAlive = !UnitIsDead(pUnit);
            tRow.nCasterHp = Stat(pUnit, UNITSTAT_hitpoints);
            tRow.nCasterMaxHp = Stat(pUnit, UNITSTAT_maxhp);
        }
        aRows.push_back(tRow);
        Uncast(pUnit, aBefore);
        tScope.FreeAdded();
        pPlayer->Reset();
    }
    return aRows;
}

// The checks every swept row is held to, from the cast path's own logic and the row's columns:
// - the unit holds the skill once SetSkill gave it (AddSkill);
// - a started cast whose row names a srvmissile made that missile (SpawnMissileFunc creates
//   srvmissile after the do-function whenever it is a valid missiles.txt row);
// - an aura's aurastate is on its caster after the timers ran (SelectSkill starts the aura);
// - a started summon skill made a monster of its summon column (CreateSummon);
// - a passive skill's passivestate is on its owner (UpdateAllPassiveSkills);
// - a player caster is alive with 0 <= hit points <= max hit points.
inline void CheckRows(const std::vector<SweepRow> & aRows) {
    for (const SweepRow & t : aRows) {
        const D2SkillsTxt * pTxt = SkillTxt(t.nSkill);
        CAPTURE(t.nSkill);
        CAPTURE(t.nCasterClass);
        CHECK(t.r.bHadSkill);
        if (t.r.bStarted && pTxt->srvmissile[0] >= 0 && pTxt->srvmissile[0] < MissileCount()) {
            CHECK(CountClass(t.r.aMissiles, pTxt->srvmissile[0]) >= 1);
        }
        if (SkillFlag(pTxt, kFlagAura) && t.r.bStarted && pTxt->aurastate > 0) {
            CHECK(Contains(t.aAuraStates, pTxt->aurastate));
        }
        // OverseerWhip (295) turns a minion of a set class into its summon, and Impregnate (300) spawns
        // its summon when the pregnant target dies (SkillEMonst OnDeathSpawnExpire): neither at once.
        if (t.r.bStarted && pTxt->summon >= 0 && t.nSkill != 295 && t.nSkill != 300) {
            CHECK(CountClass(t.r.aMonsters, pTxt->summon) >= 1);
        }
        if (SkillFlag(pTxt, kFlagPassive) && pTxt->passivestate > 0) {
            CHECK(t.bPassiveState);
        }
        if (t.nCasterClass < 0) {
            CHECK(t.bCasterAlive);
            CHECK(t.nCasterHp > 0);
            CHECK(t.nCasterHp <= t.nCasterMaxHp);
        }
    }
}

}  // namespace d2game_skills
