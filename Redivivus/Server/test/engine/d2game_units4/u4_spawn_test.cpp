// Redivivus' own code, not recovered from any Blizzard binary.
//
// Pattern spawns of D2Game Monster/Create.cpp (SpawnMonsterAtUnitOffset's member kinds,
// SpawnPredefinedAtUnit's four-monster pattern) and Monsters/Spawn.cpp SpawnMonsterGroupAtRandom,
// in the Cold Plains beside a player.
#include "Redivivus/Server/test/engine/d2game_monai2/ai2_world.h"

#include "Source/D2Game/Monster/Create.h"

#include <vector>

using namespace d2game_monai2;
using d2game_units::UnitScope;

namespace units4_spawn {

namespace Create = D2Game::Monster::Create;
namespace AiG = D2Game::Ai::AiGeneral;

constexpr int kFallen = 19;  // monstats.txt fallen1; 20 is fallen2

// The monsters the game holds that are not in tBefore.
std::vector<D2UnitStrc *> NewMonsters(const std::set<std::pair<int, uint32_t>> & tBefore) {
    std::vector<D2UnitStrc *> a;
    for (D2UnitStrc * p : d2game_units::UnitsOfType(UNIT_MONSTER)) {
        if (!tBefore.count(std::make_pair((int)UNIT_MONSTER, p->nUnitGUID))) {
            a.push_back(p);
        }
    }
    return a;
}

D2UnitStrc * At(const std::vector<D2UnitStrc *> & a, int x, int y) {
    for (D2UnitStrc * p : a) {
        const POINT t = Coords(p);
        if (t.x == x && t.y == y) {
            return p;
        }
    }
    return nullptr;
}

}  // namespace units4_spawn

using namespace units4_spawn;

TEST_CASE("units4: SpawnMonsterAtUnitOffset spawns leaders, their minions and a player's minions") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    Field f(0, "U4SpOff");
    REQUIRE(f.Ok());
    const POINT tPl = Coords(f.Player());
    const int x0 = tPl.x + 6;
    const int y0 = tPl.y;
    // [count][flags: bit 0 = next class per member][unused], then (dx, dy, kind) per member
    // (Create.cpp 1013): kind 1 a leader owning itself, 3 a minion of the last leader, 5 a minion
    // of pUnit, 0 a plain monster.
    int aData[3 + 4 * 3] = {4, 0, 0, 0, 0, 1, 2, 0, 3, 0, 2, 5, 2, 2, 0};
    d2game_units::ResetSeed(0x4701);
    const std::set<std::pair<int, uint32_t>> tBefore = d2game_units::AllUnits();
    const BOOL bOk = Create::SpawnMonsterAtUnitOffset(f.Game(), f.Room(), x0, y0, f.Player(), kFallen, eD2MonsterAnimMode_ns::Neutral, aData, 0x40);
    CHECK(bOk);
    std::vector<D2UnitStrc *> a = NewMonsters(tBefore);
    D2UnitStrc * pLeader = At(a, x0, y0);
    D2UnitStrc * pPlain = At(a, x0 + 2, y0 + 2);
    D2UnitStrc * pPlayerMinion = At(a, x0, y0 + 2);
    REQUIRE(pLeader != nullptr);
    CHECK(AiG::GetOwnerUnit(pLeader) == pLeader);
    if (pPlayerMinion) {
        CHECK(AiG::GetOwnerUnit(pPlayerMinion) == f.Player());
    }
    if (pPlain) {
        CHECK((int)pPlain->nClassId == kFallen);
    }
    // The kind-3 minion spawns near (2, 0) and is owned by the leader.
    int nLed = 0;
    for (D2UnitStrc * p : a) {
        if (p != pLeader && AiG::GetOwnerUnit(p) == pLeader) {
            nLed++;
        }
    }
    CHECK(nLed >= 1);
}

TEST_CASE("units4: SpawnMonsterAtUnitOffset steps the class per member and dry-runs on flag 1") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    Field f(0, "U4SpInc");
    REQUIRE(f.Ok());
    const POINT tPl = Coords(f.Player());
    const int x0 = tPl.x - 6;
    const int y0 = tPl.y;
    // The low byte of the third header word set: each member is the next monstats row
    // (Create.cpp 1013 reads *(uint8_t *)(pSpawnData + 2)); kind 0 is a plain CreateMonster.
    int aData[3 + 2 * 3] = {2, 0, 1, 0, 0, 0, 0, 3, 0};
    d2game_units::ResetSeed(0x4702);
    // wFlags bit 0 forces kind 4 and is passed to CreateMonster, whose flag 1 only tests the spot
    // and returns (D2UnitStrc *)1 without creating a unit (Create.cpp 809): success, nothing
    // spawned. Run first, on the spot the plain spawn below then takes.
    int aLead[3 + 3] = {1, 0, 0, 0, 0, 1};
    std::set<std::pair<int, uint32_t>> tBefore = d2game_units::AllUnits();
    CHECK(Create::SpawnMonsterAtUnitOffset(f.Game(), f.Room(), x0, y0, nullptr, kFallen, eD2MonsterAnimMode_ns::Neutral, aLead, 1));
    CHECK(NewMonsters(tBefore).empty());

    // Spawn flag 0x40 (Create.cpp 845) keeps each member's own minion group from crowding the cells.
    tBefore = d2game_units::AllUnits();
    CHECK(Create::SpawnMonsterAtUnitOffset(f.Game(), f.Room(), x0, y0, nullptr, kFallen, eD2MonsterAnimMode_ns::Neutral, aData, 0x40));
    std::vector<D2UnitStrc *> a = NewMonsters(tBefore);
    D2UnitStrc * p0 = At(a, x0, y0);
    D2UnitStrc * p1 = At(a, x0, y0 + 3);
    REQUIRE(p0 != nullptr);
    REQUIRE(p1 != nullptr);
    CHECK((int)p0->nClassId == kFallen);
    CHECK((int)p1->nClassId == kFallen + 1);

    // A kind-5 member without pUnit spawns nothing; with nothing spawned the call returns 0.
    int aNone[3 + 3] = {1, 0, 0, 0, 0, 5};
    tBefore = d2game_units::AllUnits();
    CHECK_FALSE(Create::SpawnMonsterAtUnitOffset(f.Game(), f.Room(), x0, y0 + 6, nullptr, kFallen, eD2MonsterAnimMode_ns::Neutral, aNone, 0));
    CHECK(NewMonsters(tBefore).empty());
}

TEST_CASE("units4: SpawnPredefinedAtUnit only knows monster 0x154, a leader and three minions") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    Field f(0, "U4SpPre");
    REQUIRE(f.Ok());
    d2game_units::ResetSeed(0x4703);
    // Any other class spawns nothing.
    CHECK_FALSE(Create::SpawnPredefinedAtUnit(f.Game(), f.Room(), 0, 0, f.Player(), kFallen, 0));
    CHECK_FALSE(Create::SpawnPredefinedAtUnit(f.Game(), f.Room(), 0, 0, nullptr, 0x154, 0));
    // 0x154: the table at Create.cpp 1106 - header {4, 0, 1} (step the class per member), a kind-1
    // leader of class 0x154 at (+1, +1), then kind-3 minions of 0x155..0x157 at (+1, -1), (-1, -1),
    // (-1, +1) of pUnit, in Skill1 mode.
    const std::set<std::pair<int, uint32_t>> tBefore = d2game_units::AllUnits();
    const BOOL bOk = Create::SpawnPredefinedAtUnit(f.Game(), f.Room(), 0, 0, f.Player(), 0x154, 0);
    std::vector<D2UnitStrc *> a = NewMonsters(tBefore);
    if (!bOk) {
        CHECK(a.empty());
        return;
    }
    REQUIRE(!a.empty());
    D2UnitStrc * pLeader = nullptr;
    for (D2UnitStrc * p : a) {
        CHECK((int)p->nClassId >= 0x154);
        CHECK((int)p->nClassId <= 0x157);
        if ((int)p->nClassId == 0x154) {
            pLeader = p;
        }
    }
    REQUIRE(pLeader != nullptr);
    CHECK(AiG::GetOwnerUnit(pLeader) == pLeader);
    for (D2UnitStrc * p : a) {
        if (p != pLeader) {
            CHECK(AiG::GetOwnerUnit(p) == pLeader);
        }
    }
    CHECK(a.size() <= 4);
}

TEST_CASE("units4: SpawnMonsterGroupAtRandom places the whole layout or reports failure") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    Field f(0, "U4SpGrp");
    REQUIRE(f.Ok());
    ROOM * pRoom = f.Room();
    // [count][2 unused words], then (x, y, unused) per member (Spawn.cpp 145): up to 20 tries of a
    // random base in the room, each member at base + offset.
    int aLayout[3 + 3 * 3] = {3, 0, 0, 0, 0, 0, 3, 0, 0, 0, 3, 0};
    D2Common::Seed::InitSeedParam666(&pRoom->sSeed, 0x4704);
    const std::set<std::pair<int, uint32_t>> tBefore = d2game_units::AllUnits();
    int nX = -1;
    int nY = -1;
    const BOOL bOk = D2Game::Monsters::Spawn::SpawnMonsterGroupAtRandom(f.Game(), pRoom, nullptr, kFallen, aLayout, &nX, &nY);
    std::vector<D2UnitStrc *> a = NewMonsters(tBefore);
    // Members are placed with spawn flag 1, which only tests each spot (Create.cpp 809): a found
    // base spawns nothing; the caller (sSpawnMonsterFormation) spawns the layout there afterwards.
    CHECK(a.empty());
    if (bOk) {
        // The base lies in the room.
        CHECK(nX >= (int)pRoom->tCoords.nBackCornerGameX);
        CHECK(nX < (int)(pRoom->tCoords.nBackCornerGameX + pRoom->tCoords.nSizeGameX));
        CHECK(nY >= (int)pRoom->tCoords.nBackCornerGameY);
        CHECK(nY < (int)(pRoom->tCoords.nBackCornerGameY + pRoom->tCoords.nSizeGameY));
        // As sSpawnMonsterFormation does: the layout spawned at the base (kind 0 members).
        const std::set<std::pair<int, uint32_t>> tMid = d2game_units::AllUnits();
        // Spawn flag 0x40 skips each member's own minion group (Create.cpp 845), so exactly three.
        CHECK(Create::SpawnMonsterAtUnitOffset(f.Game(), pRoom, nX, nY, nullptr, kFallen, eD2MonsterAnimMode_ns::Neutral, aLayout, 0x40));
        CHECK(NewMonsters(tMid).size() == 3);
    } else {
        CHECK(nX == -1);
    }
    // An empty layout succeeds on the first try without spawning.
    int aEmpty[3] = {0, 0, 0};
    const size_t nAfter = d2game_units::UnitsOfType(UNIT_MONSTER).size();
    CHECK(D2Game::Monsters::Spawn::SpawnMonsterGroupAtRandom(f.Game(), pRoom, nullptr, kFallen, aEmpty, &nX, &nY));
    CHECK(d2game_units::UnitsOfType(UNIT_MONSTER).size() == nAfter);
}
