// Redivivus' own code, not recovered from any Blizzard binary.
//
// D2Common's monster helpers, second round (Monsters/MONSTERS.cpp; cases of
// redivivus_engine_test): the composite offset rings, missiles per animation mode, spawner and
// summon parameters, the prime-evil flag, upgrade flags, the super-unique name and the
// difficulty scaling guards, on monsters built here with a hand-made dynamic path.
#include "Source/globals/globals.h"
#include "Source/D2Common/D2Common.h"
#include "Source/D2Common/D2UnitStrc.h"
#include "Source/D2Common/D2DynamicPathStrc.h"
#include "Source/D2Common/Unit.h"
#include "Source/D2Common/Items/Items.h"
#include "Source/D2Common/DataTbls/ItemTbls.h"
#include "Source/D2Common/DataTbls/MonsterTbls.h"
#include "Source/D2Common/DataTbls/MonsterTbls.inline.h"
#include "Source/D2Common/DataTbls/OverlayTbls.h"
#include "Source/D2Common/Monsters/MONSTERS.h"
#include "Source/D2Common/Monsters/MONSTERS.inline.h"
#include "Source/D2Common/Path/DynamicPath.h"
#include "Source/Fog/Memory.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <stdlib.h>
#include <string.h>

namespace Mon = D2Common::Monsters::MONSTERS;
namespace MonTbls = D2Common::DATATBLS::MonsterTbls;

namespace {

// monstats.txt hcIdx (1.13c/1.14d).
const int kSkeleton1 = 0;
const int kZombie1 = 7;
const int kFoulCrow1 = 15;      // foulcrow1..4 are 15..18
const int kFallen1 = 19;
const int kSandMaggot1 = 68;
const int kSucker1 = 114;       // sucker1..5
const int kAndariel = 156;
const int kFoulCrowNest1 = 206; // foulcrownest1..4
const int kDuriel = 211;
const int kMephisto = 242;
const int kDiablo = 243;
const int kBloodRaven = 267;
const int kRogueHire = 271;
const int kSandMaggotQueen1 = 284;
const int kSuckerNest1 = 334;
const int kMinion1 = 453;       // minion1 (the act 5 "minionexp")
const int kMinionSpawner1 = 484;
const int kNihlathakNpc = 526;
const int kHut = 528;
const int kBaal = 544;          // baalcrab
const int kBaalTentacle1 = 562;
const int kBaalClone = 570;

// A monster with its own dynamic path at tile (nX, nY), and monster data.
struct TestMonster {
    D2UnitStrc u;
    D2DynamicPathStrc path;
    D2UnitDataMonsterStrc data;
};

TestMonster * MakeMonster(int nClassId, int nX, int nY) {
    TestMonster * t = (TestMonster *)calloc(1, sizeof(TestMonster));
    t->u.eUnitType = UNIT_MONSTER;
    t->u.nClassId = nClassId;
    t->u.pPath.pDynamicPath = &t->path;
    t->u.pUnitData.pUnitDataMonster = &t->data;
    t->path.Coords.tFixed.x = (nX << 16) | 0x8000;
    t->path.Coords.tFixed.y = (nY << 16) | 0x8000;
    return t;
}

int32_t __fastcall ReturnZombie(D2UnitStrc *) {
    return kZombie1;
}

}  // namespace

// GetCompositeDimensions (1.14d mac 0017c24b): 32 offsets in three rings around the unit:
// 0..7 one tile out, 8..23 two tiles out, 24..31 three tiles out (the corners and edges).
TEST_CASE("d2common: composite offsets form three rings of distinct points") {
    int aX[32];
    int aY[32];
    for (int d = 0; d < 32; ++d) {
        Mon::GetCompositeDimensions((uint8_t)d, &aX[d], &aY[d]);
        const int nRing = d < 8 ? 1 : d < 24 ? 2 : 3;
        const int nAbsX = aX[d] < 0 ? -aX[d] : aX[d];
        const int nAbsY = aY[d] < 0 ? -aY[d] : aY[d];
        CAPTURE(d);
        CHECK((nAbsX > nAbsY ? nAbsX : nAbsY) == nRing);
        for (int e = 0; e < d; ++e) {
            CHECK(!(aX[e] == aX[d] && aY[e] == aY[d]));
        }
    }
    // The first ring is the eight neighbours, walked in order: each step moves one tile.
    for (int d = 0; d < 8; ++d) {
        const int n = (d + 1) % 8;
        const int nDx = aX[n] - aX[d];
        const int nDy = aY[n] - aY[d];
        CAPTURE(d);
        CHECK(nDx >= -1);
        CHECK(nDx <= 1);
        CHECK(nDy >= -1);
        CHECK(nDy <= 1);
    }
    CHECK(aX[0] == 0);
    CHECK(aY[0] == -1);
}

// GetMissileForAnimEvent with no frame: the monstats.txt missile column of the animation mode
// (A1, A2, SC, S1..S4, SQ). Modes without a column, and zombies, fire nothing (-1).
TEST_CASE("d2common: monster missiles per animation mode") {
    ENGINE_TEST_REQUIRE_DATA();
    TestMonster * t = MakeMonster(kZombie1, 10, 10);
    const int aNoColumn[] = { 0, 1, 2, 3, 6, 12, 13, 15 };
    for (size_t i = 0; i < sizeof(aNoColumn) / sizeof(aNoColumn[0]); ++i) {
        t->u.eAnimMode.field_1c = aNoColumn[i];
        CAPTURE(aNoColumn[i]);
        CHECK(Mon::GetMissileForAnimEvent(&t->u, 0) == -1);
    }
    for (int nMode = 4; nMode <= 14; ++nMode) {
        t->u.eAnimMode.field_1c = nMode;
        CAPTURE(nMode);
        CHECK(Mon::GetMissileForAnimEvent(&t->u, 0) == -1);   // a zombie only claws
    }
    CHECK(Mon::GetMissileForAnimEvent(nullptr, 0) == -1);   // a null unit counts as dying
    // With a frame, no action frame means no shot.
    t->u.eAnimMode.field_1c = 4;
    t->u.nActionFrame = 0;
    CHECK(Mon::GetMissileForAnimEvent(&t->u, 0x500) == -1);

    // Every monster's A1 column reads its own missile field, a missiles.txt row or -1.
    const int nMissiles = D2Common::ITEMS::Items::sgptDataTable->nTxtMissilesSize;
    int nShooters = 0;
    for (int nClass = 0; nClass < D2Common::ITEMS::Items::sgptDataTable->nTxtMonStatsSize; nClass += 3) {
        t->u.nClassId = nClass;
        t->u.eAnimMode.field_1c = 4;
        const int nMissile = Mon::GetMissileForAnimEvent(&t->u, 0);
        CAPTURE(nClass);
        CHECK(nMissile >= -1);
        CHECK(nMissile < nMissiles);
        nShooters += nMissile >= 0 ? 1 : 0;
    }
    CHECK(nShooters > 0);
    free(t);
}

// GetSpawnParameters (1.14d mac 0017c704) for the spawners: the spawned class follows the
// spawner's place in its class chain, at a fixed offset from it.
TEST_CASE("d2common: spawners spawn their own monster beside themselves") {
    ENGINE_TEST_REQUIRE_DATA();
    int nMon = -2;
    uint32_t nX = 0;
    uint32_t nY = 0;
    eD2MonsterAnimMode eMode = (eD2MonsterAnimMode)-1;

    // A foul crow nest (chain member 0, then 1) lets out foul crows three tiles south.
    TestMonster * nest = MakeMonster(kFoulCrowNest1, 100, 200);
    Mon::GetSpawnParameters(&nest->u, &nMon, &nX, &nY, &eMode, 0, nullptr);
    CHECK(nMon == kFoulCrow1);
    CHECK(nX == 100u);
    CHECK(nY == 203u);
    CHECK(eMode == eD2MonsterAnimMode_ns::Neutral);
    nest->u.nClassId = kFoulCrowNest1 + 1;
    Mon::GetSpawnParameters(&nest->u, &nMon, &nX, &nY, &eMode, 0, nullptr);
    CHECK(nMon == kFoulCrow1 + 1);

    // Sucker nests two tiles up and left; minion spawners three south; Blood Raven raises the
    // hungry dead at her target (SP1) with her skill mode.
    TestMonster * suckers = MakeMonster(kSuckerNest1, 50, 60);
    Mon::GetSpawnParameters(&suckers->u, &nMon, &nX, &nY, &eMode, 0, nullptr);
    CHECK(nMon == kSucker1);
    CHECK(nX == 48u);
    CHECK(nY == 58u);
    TestMonster * minions = MakeMonster(kMinionSpawner1, 70, 80);
    Mon::GetSpawnParameters(&minions->u, &nMon, &nX, &nY, &eMode, 0, nullptr);
    CHECK(nMon == kMinion1);
    CHECK(nX == 70u);
    CHECK(nY == 83u);
    TestMonster * raven = MakeMonster(kBloodRaven, 10, 10);
    D2Common::PATH::DynamicPath::SetSP1(&raven->path, 33, 44);
    Mon::GetSpawnParameters(&raven->u, &nMon, &nX, &nY, &eMode, 0, nullptr);
    CHECK(nMon == 6);   // hungrydead1
    CHECK(nX == 33u);
    CHECK(nY == 44u);
    CHECK(eMode == eD2MonsterAnimMode_ns::Skill1);
    TestMonster * queen = MakeMonster(kSandMaggotQueen1, 20, 30);
    Mon::GetSpawnParameters(&queen->u, &nMon, &nX, &nY, &eMode, 0, nullptr);
    CHECK(nMon == kSandMaggot1);
    CHECK(nX == 28u);
    CHECK(nY == 30u);
    CHECK(eMode == eD2MonsterAnimMode_ns::Skill1);

    // Huts and Nihlathak ask the callback, two tiles down-right.
    TestMonster * hut = MakeMonster(kHut, 5, 6);
    Mon::GetSpawnParameters(&hut->u, &nMon, &nX, &nY, &eMode, 0, ReturnZombie);
    CHECK(nMon == kZombie1);
    CHECK(nX == 7u);
    CHECK(nY == 8u);
    hut->u.nClassId = kNihlathakNpc;
    nMon = -2;
    Mon::GetSpawnParameters(&hut->u, &nMon, &nX, &nY, &eMode, 0, ReturnZombie);
    CHECK(nMon == kZombie1);

    // Baal sends tentacles (by the seed) within 12 tiles, unless he is asked about his clone.
    TestMonster * baal = MakeMonster(kBaal, 500, 500);
    baal->u.sSeed.nSeedLow = 0x12345;
    baal->u.sSeed.nSeedHigh = 0x666;
    for (int i = 0; i < 8; ++i) {
        nMon = -2;
        Mon::GetSpawnParameters(&baal->u, &nMon, &nX, &nY, &eMode, 0, nullptr);
        CAPTURE(i);
        CHECK(nMon >= kBaalTentacle1);
        CHECK(nMon <= kBaalTentacle1 + 1);
        CHECK(nX >= 488u);
        CHECK(nX < 512u);
        CHECK(nY >= 488u);
        CHECK(nY < 512u);
        CHECK(eMode == eD2MonsterAnimMode_ns::Attack1);
    }
    nMon = kBaalClone;
    Mon::GetSpawnParameters(&baal->u, &nMon, &nX, &nY, &eMode, 0, nullptr);
    CHECK(nMon == kBaalClone);
    CHECK(eMode == eD2MonsterAnimMode_ns::Neutral);

    // Anything else: a skeleton at (0,0).
    TestMonster * zombie = MakeMonster(kZombie1, 9, 9);
    nX = 1;
    nY = 1;
    Mon::GetSpawnParameters(&zombie->u, &nMon, &nX, &nY, &eMode, 0, nullptr);
    CHECK(nMon == kSkeleton1);
    CHECK(nX == 0u);
    CHECK(nY == 0u);
    CHECK(eMode == eD2MonsterAnimMode_ns::Neutral);
    nMon = -2;
    Mon::GetSpawnParameters(nullptr, &nMon, &nX, &nY, &eMode, 0, nullptr);
    CHECK(nMon == kSkeleton1);

    free(nest);
    free(suckers);
    free(minions);
    free(raven);
    free(queen);
    free(hut);
    free(baal);
    free(zombie);
}

// SummonOrSpawnMode (1.14d mac 0017c511): with bUseMonStatsSpawn a monster reads its own
// monstats.txt spawn columns, otherwise the skill's summon and summode (skills.txt). Raise
// Skeleton (skill 70) summons necroskeleton (hcIdx 363), Valkyrie (32) the valkyrie (357).
TEST_CASE("d2common: summon and spawn modes come from skills.txt and monstats.txt") {
    ENGINE_TEST_REQUIRE_DATA();
    TestMonster * t = MakeMonster(kZombie1, 40, 41);
    int nMode = -5;
    int nX = 0;
    int nY = 0;
    CHECK(Mon::SummonOrSpawnMode(&t->u, 0, 70, 0, &nMode, &nX, &nY) == 363);
    CHECK(nX == 40);
    CHECK(nY == 41);
    CHECK(nMode >= 0);
    CHECK(nMode < 16);
    CHECK(Mon::SummonOrSpawnMode(&t->u, 0, 32, 0, nullptr, nullptr, nullptr) == 357);
    CHECK(Mon::SummonOrSpawnMode(&t->u, 0, 0, 0, &nMode, &nX, &nY) == -1);   // Attack summons nothing
    CHECK(Mon::SummonOrSpawnMode(&t->u, 0, -1, 0, &nMode, &nX, &nY) == -1);

    // The monstats.txt spawn columns, offset from the monster.
    for (int nClass = 0; nClass < D2Common::ITEMS::Items::sgptDataTable->nTxtMonStatsSize; nClass += 5) {
        t->u.nClassId = nClass;
        D2MonStatsTxt * p = MonTbls::MonStatsGetLine(nClass);
        nMode = -5;
        CAPTURE(nClass);
        const int nSpawn = p->spawn;
        CHECK(Mon::SummonOrSpawnMode(&t->u, 1, 0, 0, &nMode, &nX, &nY) == nSpawn);
        CHECK(nX == 40 + p->spawnx);
        CHECK(nY == 41 + p->spawny);
        CHECK(nMode >= 0);
        CHECK(nMode < 16);
    }
    t->u.nClassId = -1;
    CHECK(Mon::SummonOrSpawnMode(&t->u, 1, 70, 0, &nMode, &nX, &nY) == -1);
    free(t);
}

// monstats.txt flag bit 7 of the first flag byte is primeevil: Andariel, Duriel, Mephisto,
// Diablo and Baal.
TEST_CASE("d2common: the prime evils carry the prime-evil flag") {
    ENGINE_TEST_REQUIRE_DATA();
    TestMonster * t = MakeMonster(kAndariel, 0, 0);
    const int aEvils[] = { kAndariel, kDuriel, kMephisto, kDiablo, kBaal };
    for (size_t i = 0; i < sizeof(aEvils) / sizeof(aEvils[0]); ++i) {
        t->u.nClassId = aEvils[i];
        CAPTURE(aEvils[i]);
        CHECK(Mon::CheckMonStatFlag0xcBit7(&t->u) != 0u);
    }
    t->u.nClassId = kZombie1;
    CHECK(Mon::CheckMonStatFlag0xcBit7(&t->u) == 0u);
    t->u.nClassId = kRogueHire;
    CHECK(Mon::CheckMonStatFlag0xcBit7(&t->u) == 0u);
    t->u.nClassId = -1;
    CHECK(Mon::CheckMonStatFlag0xcBit7(&t->u) == 0u);
    t->u.eUnitType = UNIT_PLAYER;
    t->u.nClassId = kAndariel;
    CHECK(Mon::CheckMonStatFlag0xcBit7(&t->u) == 0u);
    CHECK(Mon::CheckMonStatFlag0xcBit7(nullptr) == 0u);
    free(t);
}

// GetUpgradeSkillsAndCount (1.14d mac 0017d4f0): the flags of the monster's place in its class
// chain: member 0 {0, 1}, 1 and 2 {1, 0}, 3 {-1, 0}.
TEST_CASE("d2common: upgrade flags follow the class chain") {
    ENGINE_TEST_REQUIRE_DATA();
    TestMonster * t = MakeMonster(kFallen1, 0, 0);
    const uint32_t aFlags[4] = { 0, 1, 1, 0xffffffffu };
    const uint32_t aValid[4] = { 1, 0, 0, 0 };
    for (int i = 0; i < 4; ++i) {
        t->u.nClassId = kFallen1 + i;
        uint32_t nFlags = 7;
        uint32_t nValid = 7;
        Mon::GetUpgradeSkillsAndCount(&t->u, &nFlags, &nValid);
        CAPTURE(i);
        CHECK(nFlags == aFlags[i]);
        CHECK(nValid == aValid[i]);
    }
    free(t);
}

TEST_CASE("d2common: a super-unique name is copied into the monster") {
    TestMonster * t = MakeMonster(kZombie1, 0, 0);
    const uint16_t wszName[] = { 'B', 'i', 's', 'h', 'i', 'b', 'o', 's', 'h', 0 };
    uint16_t wszCopy[10];
    memcpy(wszCopy, wszName, sizeof(wszCopy));
    Mon::SetSuperUniqueName(&t->u, wszCopy);
    uint16_t * pName = t->data.pPathParamOrName.wszMonsterName;
    REQUIRE(pName != nullptr);
    CHECK(pName != wszCopy);
    CHECK(memcmp(pName, wszName, sizeof(wszName)) == 0);
    Fog::Memory::FreeClientMemory(pName, (char *)__FILE__, __LINE__, 0);
    t->data.pPathParamOrName.wszMonsterName = nullptr;

    // Without a name, monster data or a monster, nothing is written.
    Mon::SetSuperUniqueName(&t->u, nullptr);
    CHECK(t->data.pPathParamOrName.wszMonsterName == nullptr);
    t->u.eUnitType = UNIT_PLAYER;
    Mon::SetSuperUniqueName(&t->u, wszCopy);
    CHECK(t->data.pPathParamOrName.wszMonsterName == nullptr);
    t->u.eUnitType = UNIT_MONSTER;
    t->u.pUnitData.pUnitDataMonster = nullptr;
    Mon::SetSuperUniqueName(&t->u, wszCopy);
    Mon::SetSuperUniqueName(nullptr, wszCopy);
    CHECK(t->data.pPathParamOrName.wszMonsterName == nullptr);
    free(t);
}

// GetMaxLightRadiusFromEquipment (1.14d mac 0017d404): the brightest items.txt light radius
// among the item codes the monster's components draw ("lit", "med" and "hvy" are no items).
TEST_CASE("d2common: a monster's light radius is its brightest drawn item") {
    ENGINE_TEST_REQUIRE_DATA();
    TestMonster * t = MakeMonster(kSkeleton1, 0, 0);
    for (int nClass = 0; nClass < 60; ++nClass) {
        t->u.nClassId = nClass;
        int nExpected = 0;
        for (int nComp = 0; nComp < 16; ++nComp) {
            const int nVariants = D2Common::DATATBLS::OverlayTbls::GetMonStats2Component(nClass, nComp);
            t->data.Components[nComp] = nVariants > 0 ? (uint8_t)(nVariants - 1) : 0;
            const uint32_t nCode = D2Common::DATATBLS::OverlayTbls::GetMonsterComponentOverlay(nClass, nComp, t->data.Components[nComp]);
            if (!nCode || nCode == 0x2074696c || nCode == 0x2064656d || nCode == 0x20797668) {
                continue;
            }
            int nItem = -1;
            D2ItemsTxt * pItem = D2Common::DATATBLS::ItemTbls::ConvertItemCodeToClassIdAndGetItemsTxtLine(nCode, &nItem);
            if (pItem && (int)(uint8_t)pItem->bLightRadius > nExpected) {
                nExpected = (uint8_t)pItem->bLightRadius;
            }
        }
        CAPTURE(nClass);
        CHECK(Mon::GetMaxLightRadiusFromEquipment(&t->u) == nExpected);
    }
    t->u.pUnitData.pUnitDataMonster = nullptr;
    CHECK(Mon::GetMaxLightRadiusFromEquipment(&t->u) == 0);
    t->u.eUnitType = UNIT_PLAYER;
    CHECK(Mon::GetMaxLightRadiusFromEquipment(&t->u) == 0);
    CHECK(Mon::GetMaxLightRadiusFromEquipment(nullptr) == 0);
    free(t);
}

// ApplyDifficultyScaling only acts on classic games above normal, for monsters not allied with
// the player (monstats.txt Align 1); every other case returns before touching the stats.
TEST_CASE("d2common: classic difficulty scaling leaves expansion, normal and allies alone") {
    ENGINE_TEST_REQUIRE_DATA();
    TestMonster * t = MakeMonster(kRogueHire, 0, 0);
    REQUIRE(MonTbls::MonStatsGetLine(kRogueHire)->Align == 1);
    TestMonster before = *t;
    Mon::ApplyDifficultyScaling(&t->u, 0, 2);   // an ally
    Mon::ApplyDifficultyScaling(&t->u, 1, 2);   // expansion
    t->u.nClassId = kZombie1;
    Mon::ApplyDifficultyScaling(&t->u, 0, 0);   // normal
    Mon::ApplyDifficultyScaling(&t->u, 1, 1);
    t->u.nClassId = -1;
    Mon::ApplyDifficultyScaling(&t->u, 0, 1);   // no monstats row
    t->u.nClassId = kRogueHire;
    CHECK(t->u.pStatsEx == nullptr);
    CHECK(memcmp(&before, t, sizeof(before)) == 0);
    Mon::ApplyDifficultyScaling(nullptr, 0, 1);
    free(t);
}
