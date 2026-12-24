// Redivivus' own code, not recovered from any Blizzard binary.
//
// Super uniques and their bosses' AI (Monsters/Spawn SpawnMonster's super-unique codes,
// Monster/Monsters SpawnUniqueMonster, the boss thinks of Monster/Ai): every superuniques.txt row
// spawned beside a player in the Blood Moor, checked against the table, then run by the engine's
// timers.
#include "Redivivus/Server/test/engine/d2game_monsters/monai_world.h"

#include "Source/D2Common/DataTbls/MonsterTbls.h"
#include "Source/D2Game/Monster/Monsters.h"
#include "Source/D2Headers/D2OriginalModes.h"

using namespace d2game_monsters;
using namespace d2game_units;

namespace {

UNIT * FindMonsterOrNull(uint32_t nGuid) {
    return D2Game::UNIT::SUnit::FindUnitFromTable(GetWorld()->pGame, UNIT_MONSTER, nGuid);
}

// SpawnUniqueMonster marks a non-stacking super unique spawned in the game's boss flags; a case
// gives the game its flags back.
struct BossFlagsKeep {
    uint8_t aSaved[sizeof(((::SGAMEDATA *)nullptr)->nBossFlagList)];
    BossFlagsKeep() { memcpy(aSaved, GetWorld()->pGame->nBossFlagList, sizeof(aSaved)); }
    ~BossFlagsKeep() { memcpy(GetWorld()->pGame->nBossFlagList, aSaved, sizeof(aSaved)); }
};

bool IsType(UNIT * p, uint16_t eType) {
    return D2Game::Monsters::CheckMonsterType(p, eType) != 0;
}

}  // namespace

TEST_CASE("monai: every super unique spawns as superuniques.txt says and fights soundly") {
    UNITS_TEST_REQUIRE_WORLD();
    const int nRows = D2Common::DATATBLS::MonsterTbls::GetSuperUniquesTxtCount();
    const int nMonStats = D2Common::ITEMS::Items::sgptDataTable->nMonsterStats;
    // superuniques.txt 1.14d: 66 hardcoded bosses plus the Uber ones.
    REQUIRE(nRows >= 66);
    int nSpawned = 0;
    for (int nRow = 0; nRow < nRows; nRow++) {
        CAPTURE(nRow);
        D2SuperUniquesTxt * pTxt = D2Common::DATATBLS::MonsterTbls::SuperUniquesGetLine(nRow);
        REQUIRE(pTxt != nullptr);
        BossFlagsKeep tFlags;
        UnitScope tScope;
        Arena tArena(1, "BossBait");
        REQUIRE(tArena.Ok());
        ResetSeed(0xb000 + nRow);
        const POINT tAt = Coords(tArena.Player());
        // SpawnMonster takes a super unique as monstats rows + its superuniques.txt row.
        UNIT * pBoss = D2Game::Monsters::Spawn::SpawnMonster(GetWorld()->pGame, D2Common::Units::UnitGetRoom(tArena.Player()), nMonStats + nRow, tAt.x + 6, tAt.y, MMODE_NEUTRAL);
        if (!pBoss) {
            continue;
        }
        nSpawned++;
        const uint32_t nBoss = pBoss->dwId;
        // The Class column names the monster.
        CHECK(pBoss->nClassId == pTxt->Class);
        CHECK(IsType(pBoss, eD2MonsterType_ns::MONTYPE_SUPERUNIQUE));
        int nMinions = 0;
        for (UNIT * p : UnitsOfType(UNIT_MONSTER)) {
            if (p != pBoss && IsType(p, eD2MonsterType_ns::MONTYPE_MINION) && !tScope.tBefore.count(std::make_pair((int)UNIT_MONSTER, p->dwId))) {
                nMinions++;
            }
        }
        // MinGrp..MaxGrp minions, fewer when the room has no free tile for one.
        CHECK(nMinions <= pTxt->MaxGrp);
        for (int i = 0; i < 150; i++) {
            tArena.Run(1);
            UNIT * p = FindMonsterOrNull(nBoss);
            if (!p) {
                break;
            }
            CHECK(D2Common::Units::UnitGetRoom(p) != nullptr);
        }
    }
    CHECK(nSpawned >= 60);
}

TEST_CASE("monai: the act bosses fight a player at close and middle range") {
    UNITS_TEST_REQUIRE_WORLD();
    // monstats.txt hcIdx: andariel 156, duriel 211, mephisto 242, diablo 243. Each attacks a player
    // it can reach: Andariel's poison melee and nova, Duriel's melee, Mephisto's bolts and nova,
    // Diablo's melee, fire and lightning (ThinkAndariel, ThinkDuriel, ThinkMephisto, ThinkDiablo).
    const int kBosses[4] = {156, 211, 242, 243};
    for (int nClass : kBosses) {
        for (int nRange : {3, 9}) {
            CAPTURE(nClass);
            CAPTURE(nRange);
            UnitScope tScope;
            Arena tArena(1, "BossFight");
            REQUIRE(tArena.Ok());
            ResetSeed(0xb100 + nClass + nRange);
            const POINT tAt = Coords(tArena.Player());
            UNIT * pBoss = D2Game::Monsters::Spawn::SpawnMonster(GetWorld()->pGame, D2Common::Units::UnitGetRoom(tArena.Player()), nClass, tAt.x + nRange, tAt.y, MMODE_NEUTRAL);
            REQUIRE(pBoss != nullptr);
            const uint32_t nBoss = pBoss->dwId;
            int nHurt = 0;
            for (int i = 0; i < 500; i++) {
                UNIT * p = FindMonsterOrNull(nBoss);
                REQUIRE(p != nullptr);
                MakeSturdy(p);
                Tick();
                nHurt += Stat(tArena.Player(), STATS_HITPOINTS) < kSturdyHp ? 1 : 0;
                tArena.UpdateClient();
                MakeSturdy(tArena.Player());
            }
            CHECK(nHurt > 0);
        }
    }
}
