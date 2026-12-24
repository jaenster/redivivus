// Redivivus' own code, not recovered from any Blizzard binary.
//
// Superuniques, uniques and monster modifiers (D2Game Monster/Monsters, Monster/Create's minion
// spawners): every superuniques.txt row through SpawnUniqueMonster, every monumod.txt modifier
// through AddUniqueModifier, champions through SpawnMonster, all in the shared game's Blood Moor.
#include "Redivivus/Server/test/engine/d2game_units/units_world.h"

#include "Source/D2Common/DataTbls/MonsterTbls.h"
#include "Source/D2Game/Monster/Monsters.h"
#include "Source/D2Headers/D2OriginalModes.h"

using namespace d2game_units;

namespace {

namespace Mon = D2Game::Monsters;

// The superuniques whose spawn attaches a quest or reports itself to the quest code (the switch on
// GetSuperUniqueHcIdx in SpawnUniqueMonster): the Countess (6), the Council (26, 27, 29), the Chaos
// Sanctuary seals (36-38), the Cow King (39), the Siege boss (42), the Ancients (43-45) and
// Nihlathak (60). They change the shared game's quest state.
bool TouchesQuests(int nSuperUnique) {
    switch (nSuperUnique) {
        case 6: case 26: case 27: case 29: case 36: case 37: case 38: case 39:
        case 42: case 43: case 44: case 45: case 60:
            return true;
    }
    return false;
}

constexpr uint16_t kTypeSuperUnique = 0x02;  // D2UnitDataMonsterStrc.eMonsterType
constexpr uint16_t kTypeChampion = 0x04;
constexpr uint16_t kTypeUnique = 0x08;

uint16_t MonsterType(UNIT * pUnit) {
    return pUnit->uTypeData.ptMonsterInfo->eMonsterType;
}

// The superunique bits SpawnUniqueMonster sets, put back after each case.
struct BossFlagsRestore {
    uint8_t aSaved[64];
    BossFlagsRestore() { memcpy(aSaved, GetWorld()->pGame->nBossFlagList, sizeof(aSaved)); }
    ~BossFlagsRestore() { memcpy(GetWorld()->pGame->nBossFlagList, aSaved, sizeof(aSaved)); }
};

int CountNewMonsters(const UnitScope & tScope) {
    int n = 0;
    for (UNIT * p : UnitsOfType(UNIT_MONSTER)) {
        n += tScope.tBefore.count(std::make_pair((int)UNIT_MONSTER, p->dwId)) ? 0 : 1;
    }
    return n;
}

}  // namespace

TEST_CASE("units: every superuniques.txt row spawns its class as a superunique with its txt modifiers") {
    UNITS_TEST_REQUIRE_WORLD();
    World * pWorld = GetWorld();
    const int nRows = D2Common::ITEMS::Items::sgptDataTable->nTxtSuperUniquesSize;
    CHECK(nRows == 66);  // superuniques.txt 1.14d: 66 rows
    for (int nSu = 0; nSu < nRows; nSu++) {
        if (TouchesQuests(nSu)) {
            continue;
        }
        CAPTURE(nSu);
        BossFlagsRestore tFlags;
        UnitScope tScope;
        ResetSeed(0x5000 + nSu);
        D2SuperUniquesTxt * pTxt = D2Common::DATATBLS::MonsterTbls::SuperUniquesGetLine(nSu);
        REQUIRE(pTxt != nullptr);
        UNIT * pBoss = Mon::SpawnUniqueMonster(pWorld->pGame, pWorld->pRoom, pWorld->nX, pWorld->nY, nSu);
        if (!pBoss) {
            continue;
        }
        CHECK(pBoss->nClassId == pTxt->Class);
        CHECK((MonsterType(pBoss) & kTypeSuperUnique) != 0);
        CHECK(Mon::GetBossNo(pBoss) == nSu);
        CHECK((pWorld->pGame->nBossFlagList[nSu >> 3] & (1 << (nSu & 7))) != 0);
        // Mod1..Mod3 follow the class's own modifiers in order, minus modifier 24 (which
        // SpawnUniqueMonster never lists); normal difficulty rolls no random ones.
        uint8_t * pList = Mon::GetMonUModList(pBoss);
        REQUIRE(pList != nullptr);
        int nSlot = 0;
        for (int i = 0; i < 3 && pTxt->Mod[i]; i++) {
            if (pTxt->Mod[i] == 24) {
                continue;
            }
            while (nSlot < 9 && pList[nSlot] != pTxt->Mod[i]) {
                nSlot++;
            }
            CHECK(nSlot < 9);
            nSlot++;
        }
        // A second spawn of a row that does not stack is refused while its bit is set.
        if (!pTxt->Stacks) {
            CHECK(Mon::SpawnUniqueMonster(pWorld->pGame, pWorld->pRoom, pWorld->nX + 3, pWorld->nY, nSu) == nullptr);
        }
    }
}

TEST_CASE("units: Bishibosh brings his two minions from superuniques.txt") {
    UNITS_TEST_REQUIRE_WORLD();
    World * pWorld = GetWorld();
    BossFlagsRestore tFlags;
    UnitScope tScope;
    ResetSeed(0x51);
    // superuniques.txt Bishibosh (row 0): Class fallenshaman1, Mod1 8, Mod2 9, MinGrp = MaxGrp = 2.
    UNIT * pBoss = Mon::SpawnUniqueMonster(pWorld->pGame, pWorld->pRoom, pWorld->nX, pWorld->nY, 0);
    REQUIRE(pBoss != nullptr);
    CHECK(pBoss->nClassId == 58);  // monstats.txt fallenshaman1
    CHECK(Mon::GetMonUModList(pBoss)[0] == 8);
    CHECK(Mon::GetMonUModList(pBoss)[1] == 9);
    CHECK(CountNewMonsters(tScope) == 1 + 2);
}

TEST_CASE("units: every monumod.txt modifier added to a skeleton lands in its modifier list") {
    UNITS_TEST_REQUIRE_WORLD();
    World * pWorld = GetWorld();
    const int nMods = D2Common::ITEMS::Items::sgptDataTable->nTxtMonUmodSize;
    CHECK(nMods == 43);  // monumod.txt 1.14d: 43 rows, uniquemod 0..42
    for (int nMod = 1; nMod < nMods; nMod++) {
        CAPTURE(nMod);
        UnitScope tScope;
        ResetSeed(0x6000 + nMod);
        UNIT * pUnit = D2Game::Monsters::Spawn::SpawnMonster(pWorld->pGame, pWorld->pRoom, 0, pWorld->nX, pWorld->nY, MMODE_NEUTRAL);
        REQUIRE(pUnit != nullptr);
        uint8_t * pList = Mon::GetMonUModList(pUnit);
        REQUIRE(pList != nullptr);
        const int nBefore = Mon::CountActiveUMods(pList);
        // AddUniqueModifier marks the monster (eMonsterType |= 5) and appends the modifier at the
        // end of the list before applying the list.
        Mon::AddUniqueModifier(pWorld->pGame, pUnit, (char)nMod);
        CHECK((MonsterType(pUnit) & 5) == 5);
        CHECK(Mon::CountActiveUMods(pList) >= nBefore + 1);
        CHECK(pList[nBefore] == nMod);
        Tick(10);
        pUnit = D2Game::UNIT::SUnit::FindUnitFromTable(pWorld->pGame, UNIT_MONSTER, pUnit->dwId);
        if (pUnit) {
            CHECK(Stat(pUnit, STATS_HITPOINTS) <= Stat(pUnit, STATS_MAXHP));
        }
    }
}

TEST_CASE("units: a promoted monster is unique and rolls its modifiers") {
    UNITS_TEST_REQUIRE_WORLD();
    World * pWorld = GetWorld();
    UnitScope tScope;
    ResetSeed(0x62);
    UNIT * pUnit = D2Game::Monsters::Spawn::SpawnMonster(pWorld->pGame, pWorld->pRoom, 19, pWorld->nX, pWorld->nY, MMODE_NEUTRAL);
    REQUIRE(pUnit != nullptr);
    Mon::PromoteToUnique(pWorld->pGame, pUnit);
    CHECK((MonsterType(pUnit) & kTypeUnique) != 0);
    CHECK(Mon::CountActiveUMods(Mon::GetMonUModList(pUnit)) > 0);
    CHECK((pUnit->eUnitFlags & UNITFLAG_SUMMONER) != 0);
}

TEST_CASE("units: a champion spawn is flagged champion and keeps its class") {
    UNITS_TEST_REQUIRE_WORLD();
    World * pWorld = GetWorld();
    UnitScope tScope;
    ResetSeed(0x61);
    uint8_t aMods[9] = {};
    UNIT * pUnit = Mon::SpawnMonster(pWorld->pGame, pWorld->pRoom, pWorld->nX, pWorld->nY, 19, -1, 0x1234, 1, 0, -1, (char *)aMods);
    REQUIRE(pUnit != nullptr);
    CHECK(pUnit->nClassId == 19);  // monstats.txt fallen1
    CHECK((MonsterType(pUnit) & kTypeChampion) != 0);
    CHECK((MonsterType(pUnit) & kTypeSuperUnique) == 0);
    CHECK(Mon::GetNameSeed(pUnit) == 0x1234);
}
