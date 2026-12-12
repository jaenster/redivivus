// Redivivus' own code, not recovered from any Blizzard binary.
//
// D2Common's monster helpers, fifth round (Monsters/MONSTERS.cpp): the classic difficulty scaling
// that does act (ApplyDifficultyScaling, 0017d635), the spawner cases round 2 left (evil holes,
// flesh spawners, ancient statues, the sarcophagus), the level's own class for a spawned monster
// (GetMonsterBaseId, 0017d288) in the shared game's Blood Moor, and a missile fired only on the
// animation frame that carries an attack event (GetMissileForAnimEvent). Class ids are
// monstats.txt hcIdx rows (1.13c/1.14d).
#include "Source/globals/globals.h"
#include "Source/D2Common/D2Common.h"
#include "Source/D2Common/D2UnitStrc.h"
#include "Source/D2Common/D2DynamicPathStrc.h"
#include "Source/D2Common/D2MonStatsTxt.h"
#include "Source/D2Common/Unit.h"
#include "Source/D2Common/DataTbls/ItemStats.h"
#include "Source/D2Common/DataTbls/MonsterTbls.h"
#include "Source/D2Common/DataTbls/MonsterTbls.inline.h"
#include "Source/D2Common/Dungeon/Dungeon.h"
#include "Source/D2Common/Items/Items.h"
#include "Source/D2Common/Monsters/MONSTERS.h"
#include "Source/D2Common/Monsters/MONSTERS.inline.h"
#include "Source/D2Common/Path/DynamicPath.h"
#include "Source/D2Common/Stats/StatsEx.h"
#include "Redivivus/Server/test/engine/d2common/d2common_fixtures.h"
#include "Redivivus/Server/test/engine/d2common/d2common_world.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <stdlib.h>

namespace Mon = D2Common::Monsters::MONSTERS;
namespace MonTbls = D2Common::DATATBLS::MonsterTbls;
namespace SE = D2Common::Stats::StatsEx;

namespace {

// monstats.txt hcIdx.
const int kZombie1 = 5;
const int kZombie3 = 7;
const int kFallen1 = 19;
const int kFallen2 = 20;
const int kGorgon1 = 34;          // gorgon1..4 = 34..37, levels 0 (unused rows)
const int kGorgon4 = 37;
const int kMummy1 = 96;
const int kSarcophagus = 228;     // the mummy generator
const int kVileMother1 = 298;     // flesh spawner
const int kVileChild1 = 301;      // flesh beast
const int kEvilHole1 = 321;
const int kAncientStatue1 = 537;
const int kAncientBarb1 = 540;
const int kDemonHole = 711;       // BaseId evilhole1
const int kMegaDemon6 = 712;

const int kModeAttack1 = 4;

// A monster at tile (nX, nY) with a dynamic path.
D2cTestUnit * NewMonster(int nClass, int nX, int nY) {
    D2cTestUnit * t = D2cMakeUnit(UNIT_MONSTER, nClass);
    t->dyn.Coords.tFixed.x = (nX << 16) | 0x8000;
    t->dyn.Coords.tFixed.y = (nY << 16) | 0x8000;
    return t;
}

struct Spawn {
    int nMon;
    uint32_t nX;
    uint32_t nY;
    eD2MonsterAnimMode eMode;
};

Spawn SpawnOf(D2UnitStrc * pUnit) {
    Spawn s = {-2, 0, 0, (eD2MonsterAnimMode)-1};
    Mon::GetSpawnParameters(pUnit, &s.nMon, &s.nX, &s.nY, &s.eMode, 0, nullptr);
    return s;
}

}  // namespace

// 0017d635: in a classic game above normal, a monster not allied with the player has maxhp (7)
// scaled by 1/2, armorclass (31) by 10/12 and experience (13) by 10/17 in nightmare, 1/2, 10/12
// and 10/26 in hell, and its level set to monstats Level + 25 per difficulty.
TEST_CASE("d2common: classic difficulty scaling scales life, defense and experience") {
    ENGINE_TEST_REQUIRE_DATA();
    const D2MonStatsTxt * pTxt = MonTbls::MonStatsGetLine(kZombie3);
    REQUIRE(pTxt != nullptr);
    REQUIRE(pTxt->Align != 1);
    const int nLevel = pTxt->aLevel[0];
    CHECK(nLevel == 12);   // monstats.txt zombie3 Level

    const uint8_t aDifficulty[2] = {1, 2};
    const int aExp[2] = {1000, 653};   // 1700 * 10 / 17, 1700 * 10 / 26
    for (int i = 0; i < (int)_countof(aDifficulty); ++i) {
        D2UnitStrc * pUnit = D2cNewUnit(UNIT_MONSTER, kZombie3);
        SE::SetUnitStat(pUnit, UNITSTAT_maxhp, 1000, 0);
        SE::SetUnitStat(pUnit, UNITSTAT_armorclass, 30, 0);
        SE::SetUnitStat(pUnit, UNITSTAT_experience, 1700, 0);
        Mon::ApplyDifficultyScaling(pUnit, 0, aDifficulty[i]);
        CAPTURE(i);
        CHECK(D2cStat(pUnit, UNITSTAT_maxhp) == 500);
        CHECK(D2cStat(pUnit, UNITSTAT_armorclass) == 25);
        CHECK(D2cStat(pUnit, UNITSTAT_experience) == aExp[i]);
        CHECK(D2cStat(pUnit, UNITSTAT_level) == nLevel + 25 * aDifficulty[i]);
        D2cFreeUnit(pUnit);
    }
}

// 0017c704, the cases round 2 did not reach.
TEST_CASE("d2common: evil holes, flesh spawners and statues spawn their own monsters") {
    ENGINE_TEST_REQUIRE_DATA();
    // An evil hole lets out fallen where it stands; the act 5 demon hole (BaseId evilhole1)
    // lets out megademon6 instead.
    D2cTestUnit * hole = NewMonster(kEvilHole1, 40, 50);
    Spawn s = SpawnOf(&hole->u);
    CHECK(s.nMon == kFallen1);
    CHECK(s.nX == 40u);
    CHECK(s.nY == 50u);
    CHECK(s.eMode == eD2MonsterAnimMode_ns::Neutral);
    hole->u.nClassId = kDemonHole;
    s = SpawnOf(&hole->u);
    CHECK(s.nMon == kMegaDemon6);
    CHECK(s.nX == 40u);

    // A vile mother births the vile child of its own chain place at its target (SP1).
    D2cTestUnit * mother = NewMonster(kVileMother1, 10, 10);
    D2Common::PATH::DynamicPath::SetSP1(&mother->dyn, 61, 62);
    s = SpawnOf(&mother->u);
    CHECK(s.nMon == kVileChild1);
    CHECK(s.nX == 61u);
    CHECK(s.nY == 62u);
    CHECK(s.eMode == eD2MonsterAnimMode_ns::Neutral);
    mother->u.nClassId = kVileMother1 + 2;   // vilemother3
    s = SpawnOf(&mother->u);
    CHECK(s.nMon == kVileChild1 + 2);         // vilechild3

    free(hole);
    free(mother);
}

TEST_CASE("d2common: an ancient statue wakes an ancient barbarian below itself and turns invisible") {
    ENGINE_TEST_REQUIRE_DATA();
    for (int nChain = 0; nChain < 3; ++nChain) {
        D2UnitStrc * pUnit = D2cNewUnit(UNIT_MONSTER, kAncientStatue1 + nChain);
        D2cTestUnitOf(pUnit)->dyn.Coords.tFixed.x = (70 << 16) | 0x8000;
        D2cTestUnitOf(pUnit)->dyn.Coords.tFixed.y = (80 << 16) | 0x8000;
        REQUIRE_FALSE(D2Common::DATATBLS::ItemStats::StatsGetState(pUnit, STATE_invis));
        const Spawn s = SpawnOf(pUnit);
        CAPTURE(nChain);
        // ancientstatue1..3 wake ancientbarb1..3.
        CHECK(s.nMon == kAncientBarb1 + nChain);
        CHECK(s.nX == 70u);
        CHECK(s.nY == 82u);
        CHECK(s.eMode == eD2MonsterAnimMode_ns::Neutral);
        CHECK(D2Common::DATATBLS::ItemStats::StatsGetState(pUnit, STATE_invis));
        D2cFreeUnit(pUnit);
    }
}

// GetMonsterBaseId in the shared game's Blood Moor: levels.txt mon1..3 are zombie1, fallen1 and
// quillrat1, MonLvl1Ex 1.
TEST_CASE("d2common: a spawned monster takes the level's own member of its class") {
    D2C_REQUIRE_WORLD();
    D2RoomStrc * pRoom = D2cGetWorld()->pRoom;
    REQUIRE(D2Common::DUNGEON::Dungeon::DrlgRoomGetLevelIdFromRoom(pRoom) == LEVEL_BloodMoor);
    // zombie3 and fallen2 share a BaseId with the level's zombie1 and fallen1.
    CHECK(Mon::GetMonsterBaseId(pRoom, kZombie3) == kZombie1);
    CHECK(Mon::GetMonsterBaseId(pRoom, kFallen2) == kFallen1);
    CHECK(Mon::GetMonsterBaseId(pRoom, kZombie1) == kZombie1);
    // No such row: returned as is.
    CHECK(Mon::GetMonsterBaseId(pRoom, -1) == -1);
    // mummy1 is not on the level, and mummy2 (Level 15) is above MonLvl1Ex + 1: stays mummy1.
    CHECK(Mon::GetMonsterBaseId(pRoom, kMummy1) == kMummy1);
    // The gorgons (Level 0) all fit, so the walk runs from gorgon1's NextInClass to the end.
    CHECK(Mon::GetMonsterBaseId(pRoom, kGorgon1) == kGorgon4);

    // A sarcophagus lets out the level's mummy two tiles below itself.
    D2cTestUnit * sarc = NewMonster(kSarcophagus, 15, 25);
    sarc->dyn.pRoom = pRoom;
    const Spawn s = SpawnOf(&sarc->u);
    CHECK(s.nMon == kMummy1);
    CHECK(s.nX == 15u);
    CHECK(s.nY == 27u);
    CHECK(s.eMode == eD2MonsterAnimMode_ns::Neutral);
    free(sarc);
}

// With a frame, GetMissileForAnimEvent fires only if an attack event (frame flag 1 or 2) lies
// after the previous frame (current - anim speed) and at or before the current one.
TEST_CASE("d2common: a monster's missile comes on the frame of its attack event") {
    ENGINE_TEST_REQUIRE_DATA();
    // A monster whose A1 column names a missile.
    int nShooter = -1;
    short nMissile = -1;
    for (int n = 0; n < D2Common::ITEMS::Items::sgptDataTable->nTxtMonStatsSize; ++n) {
        const short nA1 = MonTbls::MonStatsGetLine(n)->MissA1;
        if (nA1 > 0) {
            nShooter = n;
            nMissile = nA1;
            break;
        }
    }
    REQUIRE(nShooter >= 0);
    D2cTestUnit * t = NewMonster(nShooter, 1, 1);
    t->u.pAnimData = &t->anim;
    t->u.eAnimMode.field_1c = kModeAttack1;
    t->u.nActionFrame = 1;
    t->anim.pFrameFlags[6] = 1;

    // Frames 4 -> 6 (speed 2 frames): the event at 6 is crossed.
    t->u.nGfxCurrentFrame = 6 << 8;
    t->u.nAnimSpeed = 2 << 8;
    CHECK(Mon::GetMissileForAnimEvent(&t->u, 1) == nMissile);
    // Frames 6 -> 8: the event sits on the previous frame, already fired.
    t->u.nGfxCurrentFrame = 8 << 8;
    CHECK(Mon::GetMissileForAnimEvent(&t->u, 1) == -1);
    // Frames 2 -> 4: not reached yet.
    t->u.nGfxCurrentFrame = 4 << 8;
    CHECK(Mon::GetMissileForAnimEvent(&t->u, 1) == -1);
    // A flag 2 event counts too; a flag 3 one does not.
    t->anim.pFrameFlags[6] = 0;
    t->anim.pFrameFlags[3] = 2;
    CHECK(Mon::GetMissileForAnimEvent(&t->u, 1) == nMissile);
    t->anim.pFrameFlags[3] = 3;
    CHECK(Mon::GetMissileForAnimEvent(&t->u, 1) == -1);
    // A stopped animation (speed 0) crosses nothing.
    t->anim.pFrameFlags[4] = 1;
    t->u.nAnimSpeed = 0;
    CHECK(Mon::GetMissileForAnimEvent(&t->u, 1) == -1);
    free(t);
}
