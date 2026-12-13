// Redivivus' own code, not recovered from any Blizzard binary.
//
// Promoting a plain monster to a unique (Monsters.cpp PromoteToUnique 0x005a4940, as the warping
// shrine does) and the modifier roll it runs (RollAndAssignUMods 0x005a0760 with bResult 1): the
// first seed roll % 100 against monumod.txt row 0's constants makes a champion with one champion
// modifier (sSelectChampionMod 0x005a0500, sAddEnchantmentToList 0x005a02e0); otherwise normal
// difficulty adds 1 + 0 random unique modifiers. Then the promoted monster is killed.
#include "Redivivus/Server/test/engine/d2game_monai3/ai3_world.h"

#include "Source/D2Common/D2Common.h"
#include "Source/D2Game/Monster/Monsters.h"
#include "Source/D2Game/Unit/SUnitDmg.h"

using namespace d2game_monai3;
using d2game_units::UnitScope;

namespace {

constexpr int kFallen = 19;

int CountMods(const D2UnitDataMonsterStrc * pData) {
    int n = 0;
    for (int i = 0; i < 9; i++) {
        if (pData->MonUModList[i]) {
            n++;
        }
    }
    return n;
}

}  // namespace

TEST_CASE("ai3 umod: a promoted monster is a champion exactly when its first roll is under the constant") {
    UNITS_TEST_REQUIRE_WORLD();
    Field f(1, "ai3umod");
    REQUIRE(f.Ok());
    REQUIRE(f.Game()->nDifficulty == 0);
    D2DataTableTxtStrc * pTables = D2Common::ITEMS::Items::sgptDataTable;
    // Packed table fields are copied out: g++ binds no reference to one.
    const int nUmodRows = pTables->nTxtMonUmodSize;
    REQUIRE(nUmodRows > 0);
    const int nConstant = pTables->pTxtMonUmod[0].constants;
    int nChampions = 0;
    int nUniques = 0;
    for (uint32_t nSeed = 0; nSeed < 48; nSeed++) {
        CAPTURE(nSeed);
        UnitScope tScope;
        D2UnitStrc * pMon = f.Spawn(kFallen, 3 + (int)(nSeed % 3), (int)(nSeed % 5) - 2, 0x7100 + nSeed * 0x3f);
        if (!pMon) {
            continue;
        }
        D2UnitDataMonsterStrc * pData = pMon->pUnitData.pUnitDataMonster;
        REQUIRE(pData != nullptr);
        if (CountMods(pData) != 0 || (pData->eMonsterType & (MONTYPE_CHAMPION | MONTYPE_UNIQUE))) {
            f.Free(pMon);
            continue;
        }
        // sSetUniqueMonsterType rolls nothing, so the champion roll is the unit's next roll.
        const bool bChampion = (int)Roll(pMon, 0, 100) < nConstant;
        D2Game::Monsters::PromoteToUnique(f.Game(), pMon);
        CHECK((pData->eMonsterType & 1) != 0);
        CHECK((pData->eMonsterType & MONTYPE_UNIQUE) != 0);
        CHECK((pMon->eUnitFlags & UNITFLAG_SUMMONER) != 0);
        CHECK(((pData->eMonsterType & MONTYPE_CHAMPION) != 0) == bChampion);
        const int nMods = CountMods(pData);
        // One modifier either way (normal: 1 + difficulty 0 rolls), always in the first slot.
        CHECK(nMods <= 1);
        const int nMod = pData->MonUModList[0];
        if (nMod) {
            REQUIRE(nMod < nUmodRows);
            const D2MonUModTxt & tRow = pTables->pTxtMonUmod[nMod];
            const int nIsChampion = tRow.champion;
            const int nCpick = tRow.cpick[0];
            const int nUpick = tRow.upick[0];
            if (bChampion) {
                CHECK(nIsChampion != 0);
                CHECK(nCpick > 0);
            } else {
                CHECK(nIsChampion == 0);
                CHECK(nUpick > 0);
            }
        }
        nChampions += bChampion ? 1 : 0;
        nUniques += bChampion ? 0 : 1;
        // The promoted monster dies like any other, to the player on odd seeds.
        const uint32_t nGuid = pMon->nUnitGUID;
        D2Game::UNIT::SUnitDmg::KillMonster(f.Game(), pMon, (nSeed & 1) ? f.Player() : nullptr, 1);
        if (D2UnitStrc * p = FindMonster(nGuid)) {
            CHECK((Mode(p) == kModeDeath || Mode(p) == kModeDead));
        }
        f.Run(30);
    }
    CHECK(nUniques > 0);
    if (nConstant > 0) {
        CHECK(nChampions > 0);
    }
}
