// Redivivus' own code, not recovered from any Blizzard binary.
//
// Hirelings and their AI (Monster/Ai AiThink4: ThinkHireable, HirelingFollowOwnerAction,
// HirelingCombatThink, HirelingSelectAndCastSkill): one mercenary of each act hired through
// CreateMerc, as the save loader hires one, for a player in the Blood Moor, its stats against
// hireling.txt, and its fight with a hostile monster beside its owner.
#include "Redivivus/Server/test/engine/d2game_monsters/monai_world.h"

#include "Source/D2Common/DataTbls/MonsterTbls.h"
#include "Source/D2Game/Ai/AiGeneral.h"
#include "Source/D2Game/Monster/MonsterAI.h"
#include "Source/D2Game/Player/PlayerPets.h"
#include "Source/D2Game/Unit/SUNITNPC.h"
#include "Source/D2Headers/D2OriginalModes.h"

using namespace d2game_monsters;
using namespace d2game_units;

namespace {

// The first hireling.txt row of each mercenary class, expansion rows (version 100), level 1.
std::vector<D2HirelingTxt *> OneRowPerClass() {
    std::vector<D2HirelingTxt *> tRows;
    std::vector<int> tClasses;
    for (int nId = 0; nId < 64; nId++) {
        D2HirelingTxt * p = D2Common::DATATBLS::MonsterTbls::GetHirelingText(1, nId, 1);
        if (!p || p->nId != nId) {
            continue;
        }
        bool bSeen = false;
        for (int n : tClasses) {
            bSeen = bSeen || n == p->classId;
        }
        if (!bSeen) {
            tClasses.push_back(p->classId);
            tRows.push_back(p);
        }
    }
    return tRows;
}

// A mercenary hired as the save loader hires one (PlayerSave2 after CreateMerc): the pet record
// takes the hireling id, MercApplyLevelStats sets the stats of nLevel and the join places it.
UNIT * Hire(Arena & tArena, D2HirelingTxt * pRow, int nLevel) {
    UNIT * pMerc = D2Game::UNIT::SUNITNPC::CreateMerc(GetWorld()->pGame, tArena.Player(), (uint16_t)pRow->wNameFirst, 0x1234, (uint16_t)pRow->nId, pRow->classId, 0);
    if (!pMerc) {
        return nullptr;
    }
    D2PetDataStrc tPet;
    tPet.nSeed = 0x1234;
    tPet.nNameId = pRow->wNameFirst;
    tPet.nType = pRow->nId;
    D2Game::PLAYER::PlayerPets::PetsUpdatePetData(tArena.Player(), EPETTYPE_HIREABLE, (int32_t)pMerc->dwId, &tPet);
    D2Game::Monster::MonsterAI::MercApplyLevelStats(GetWorld()->pGame, tArena.Player(), pMerc, nLevel);
    // The join places the merc beside its player (PlacePlayerInRoom).
    D2Game::UNIT::SUNITNPC::UpdateHirelingPosition(GetWorld()->pGame, tArena.Player());
    return pMerc;
}

int AtLeast(int n, int nMin) {
    return n < nMin ? nMin : n;
}

UNIT * FindMonsterOrNull(uint32_t nGuid) {
    return D2Game::UNIT::SUnit::FindUnitFromTable(GetWorld()->pGame, UNIT_MONSTER, nGuid);
}

}  // namespace

TEST_CASE("monai: hireling.txt has the four mercenary classes and each hires as its row says") {
    UNITS_TEST_REQUIRE_WORLD();
    const std::vector<D2HirelingTxt *> tRows = OneRowPerClass();
    // hireling.txt: rogue scout (271), desert mercenary (338), eastern sorceror (359), barbarian
    // (560 and 561 in the expansion rows) - monstats.txt rows roguehire, act2hire, act3hire, act5hire1/2.
    REQUIRE(tRows.size() >= 4);
    CHECK(tRows[0]->classId == 271);
    CHECK(tRows[0]->act == 1);
    for (D2HirelingTxt * pRow : tRows) {
        CAPTURE(pRow->nId);
        UnitScope tScope;
        Arena tArena(0, "MercOwner");
        REQUIRE(tArena.Ok());
        ResetSeed(0x9000 + pRow->nId);
        const int nLevel = pRow->level + 5;
        UNIT * pMerc = Hire(tArena, pRow, nLevel);
        REQUIRE(pMerc != nullptr);
        CHECK(pMerc->nClassId == (int)pRow->classId);
        CHECK(D2Game::Ai::AiGeneral::GetOwnerUnit(pMerc) == tArena.Player());
        // MercApplyLevelStats (0x001d850e mac): base column plus per-level column times the levels
        // above the row's, strength and dexterity per-level in eighths and at least 10, hit points
        // at least 40.
        D2HirelingTxt * pAt = D2Common::DATATBLS::MonsterTbls::GetHirelingText(1, pRow->nId, nLevel);
        REQUIRE(pAt != nullptr);
        const int nUps = nLevel - pAt->level;
        CHECK(Stat(pMerc, STATS_LEVEL) == nLevel);
        CHECK(Stat(pMerc, STATS_STRENGTH) == AtLeast(pAt->str + nUps * pAt->strPerlvl / 8, 10));
        CHECK(Stat(pMerc, STATS_DEXTERITY) == AtLeast(pAt->dex + nUps * pAt->dexPerlvl / 8, 10));
        CHECK(D2Common::Stats::StatsEx::StatsGetCurrentStat(pMerc, STATS_MAXHP, 0) == AtLeast((pAt->hp << 8) + nUps * (pAt->hpPerlvl << 8), 0x2800));
        CHECK(D2Common::Stats::StatsEx::StatsGetCurrentStat(pMerc, STATS_ARMORCLASS, 0) == AtLeast(pAt->defense + nUps * pAt->defPerlvl, 0));
        CHECK(D2Common::Stats::StatsEx::StatsGetCurrentStat(pMerc, STATS_TOHIT, 0) == AtLeast(pAt->ar + nUps * pAt->arPerlvl, 0));
        CHECK(D2Common::Stats::StatsEx::StatsGetCurrentStat(pMerc, STATS_SECONDARY_MINDAMAGE, 0) == AtLeast(pAt->dmgMin + nUps * pAt->dmgPerlvl / 8, 0));
    }
}

TEST_CASE("monai: each hireling fights a hostile monster beside its owner") {
    UNITS_TEST_REQUIRE_WORLD();
    const std::vector<D2HirelingTxt *> tRows = OneRowPerClass();
    REQUIRE(tRows.size() >= 4);
    for (D2HirelingTxt * pRow : tRows) {
        CAPTURE(pRow->nId);
        UnitScope tScope;
        Arena tArena(4, "MercBoss");
        REQUIRE(tArena.Ok());
        ResetSeed(0x9100 + pRow->nId);
        UNIT * pMerc = Hire(tArena, pRow, pRow->level + 10);
        REQUIRE(pMerc != nullptr);
        const uint32_t nMerc = pMerc->dwId;
        MakeSturdy(pMerc);
        // monstats.txt row 2, zombie1, beside the owner.
        const POINT tNow = Coords(tArena.Player());
        UNIT * pFoe = D2Game::Monsters::Spawn::SpawnMonster(GetWorld()->pGame, D2Common::Units::UnitGetRoom(tArena.Player()), 2, tNow.x - 3, tNow.y, MMODE_NEUTRAL);
        REQUIRE(pFoe != nullptr);
        MakeSturdy(pFoe);
        const uint32_t nFoe = pFoe->dwId;
        int nLost = 0;
        for (int i = 0; i < 250; i++) {
            tArena.Run(1);
            UNIT * pMercNow = FindMonsterOrNull(nMerc);
            if (pMercNow) {
                MakeSturdy(pMercNow);
            }
            UNIT * p = FindMonsterOrNull(nFoe);
            REQUIRE(p != nullptr);
            nLost += kSturdyHp - Stat(p, STATS_HITPOINTS);
            MakeSturdy(p);
        }
        // HirelingCombatThink: the merc attacks the hostile nearest its owner.
        CHECK(nLost > 0);
    }
}
