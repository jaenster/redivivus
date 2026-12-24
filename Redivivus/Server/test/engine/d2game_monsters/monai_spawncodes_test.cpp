// Redivivus' own code, not recovered from any Blizzard binary.
//
// The preset spawn codes of Monsters/Spawn SpawnMonster: a code past the monstats and superuniques
// rows names a fixed monster, a group, a unique or a resurrected corpse. Each is spawned beside a
// player in the Blood Moor (normal difficulty) and checked against the decompiled switch. Codes 2
// and 3 roll from the room's monster region, which a room the test game never populated lacks.
#include "Redivivus/Server/test/engine/d2game_monsters/monai_world.h"

#include "Source/D2Common/Collision.h"
#include "Source/D2Common/D2MonStatsTxt.h"
#include "Source/D2Common/DataTbls/MonsterTbls.h"
#include "Source/D2Game/Monster/Monsters.h"
#include "Source/D2Headers/D2OriginalModes.h"

using namespace d2game_monsters;
using namespace d2game_units;

namespace {

int Base(int nClass) {
    return D2Common::DATATBLS::MonsterTbls::MonStatsGetLine(nClass)->BaseId;
}

// A spot beside the player whose 7x7 subtiles, all in the player's room, carry none of the bits the
// spawner tests (0x3c01, Monster/Create.cpp's default spawn mask): other cases leave units and
// their collision about this room, and a code spawned with no search radius needs its spot free.
POINT FreeSpotBeside(ROOM * pRoom, POINT tAt) {
    for (int nY = tAt.y; nY <= tAt.y + 8; nY++) {
        for (int nX = tAt.x + 4; nX <= tAt.x + 12; nX++) {
            bool bFree = true;
            for (int dy = -3; dy <= 3 && bFree; dy++) {
                for (int dx = -3; dx <= 3 && bFree; dx++) {
                    ROOM * p = D2Common::Collision::DungeonFindRoomGame(pRoom, nX + dx, nY + dy);
                    bFree = p == pRoom && D2Common::Collision::CheckCollisionBlockAllWidth(p, nX + dx, nY + dy, COLLISION_UNIT_SIZE_POINT, 0x3c01) == COLLIDE_NONE;
                }
            }
            if (bFree) {
                POINT t;
                t.x = nX;
                t.y = nY;
                return t;
            }
        }
    }
    POINT t;
    t.x = tAt.x + 4;
    t.y = tAt.y;
    return t;
}

struct Code {
    Arena tArena;
    UnitScope tScope;
    ROOM * pRoom = nullptr;
    D2SeedStrc tRoomSeed;
    UNIT * pMon = nullptr;
    explicit Code(int nCode, int nSeed) : tArena(1, "SpawnCode"), pRoom(tArena.Ok() ? D2Common::Units::UnitGetRoom(tArena.Player()) : nullptr) {
        ResetSeed(nSeed);
        // The spawner's spot search steps by the room's own seed (Monster/Create.cpp), which every
        // case using this room advances: seed it too, and give its state back when done.
        if (pRoom) {
            tRoomSeed = pRoom->sSeed;
            D2Common::Seed::InitSeedParam666(&pRoom->sSeed, nSeed);
        }
        const int nFirst = D2Common::ITEMS::Items::sgptDataTable->nMonsterStats + D2Common::DATATBLS::MonsterTbls::GetSuperUniquesTxtCount();
        const POINT tAt = pRoom ? FreeSpotBeside(pRoom, Coords(tArena.Player())) : POINT();
        pMon = D2Game::Monsters::Spawn::SpawnMonster(GetWorld()->pGame, pRoom, nFirst + nCode, tAt.x, tAt.y, MMODE_NEUTRAL);
    }
    ~Code() {
        if (pRoom) {
            pRoom->sSeed = tRoomSeed;
        }
    }
    Code(const Code &) = delete;
    Code & operator=(const Code &) = delete;
    int NewMonsters() {
        int n = 0;
        for (UNIT * p : UnitsOfType(UNIT_MONSTER)) {
            n += tScope.tBefore.count(std::make_pair((int)UNIT_MONSTER, p->dwId)) ? 0 : 1;
        }
        return n;
    }
};

}  // namespace

TEST_CASE("monai: the fixed preset spawn codes make their monster") {
    UNITS_TEST_REQUIRE_WORLD();
    REQUIRE(GetWorld()->pGame->bDifficultyLevel == 0);
    // Code -> class from the SpawnMonster switch (1.14d mac, Monsters/Spawn): 4 0x10a, 5 0x10b, 8 0x11c,
    // 10 and 11 the Blood Moor's own step of 0x105 (no step outside the jungle and sewer levels).
    const int kFixed[5][2] = {{4, 0x10a}, {5, 0x10b}, {8, 0x11c}, {10, 0x105}, {11, 0x105}};
    for (const auto & t : kFixed) {
        CAPTURE(t[0]);
        Code c(t[0], 0xd000 + t[0]);
        REQUIRE(c.tArena.Ok());
        REQUIRE(c.pMon != nullptr);
        CHECK(c.pMon->nClassId == t[1]);
        c.tArena.Run(40);
    }
}

TEST_CASE("monai: the level-based preset codes make the base monster's local kind") {
    UNITS_TEST_REQUIRE_WORLD();
    // 0x11 zombie (0x13), 0x12 fallen shaman (0x3a), 0x16 0x8d, 0x17 0x116: GetMonsterBaseId picks
    // a member of the class's family, so the spawned monster shares the class's base id.
    const int kFamily[4][2] = {{0x11, 0x13}, {0x12, 0x3a}, {0x16, 0x8d}, {0x17, 0x116}};
    for (const auto & t : kFamily) {
        CAPTURE(t[0]);
        Code c(t[0], 0xd100 + t[0]);
        REQUIRE(c.tArena.Ok());
        if (!c.pMon) {
            continue;
        }
        CHECK(Base(c.pMon->nClassId) == Base(t[1]));
        CHECK((c.pMon->eUnitFlags & UNITFLAG_ISRESURRECT) == 0);
        c.tArena.Run(40);
    }
    // 0x19, 0x1b and 0x1c are refused outright.
    for (int nCode : {0x19, 0x1b, 0x1c}) {
        CAPTURE(nCode);
        Code c(nCode, 0xd200 + nCode);
        CHECK(c.pMon == nullptr);
        CHECK(c.NewMonsters() == 0);
    }
}

TEST_CASE("monai: the corpse preset codes rise in mode 12 flagged as resurrected") {
    UNITS_TEST_REQUIRE_WORLD();
    // 0x1d 0x1c5, 0x1e 0x1ec outside the Bloody Foothills, 0x1f 0x20a, 0x20 0x1b6: mode 12 and
    // UNITFLAG_ISRESURRECT.
    const int kRise[4][2] = {{0x1d, 0x1c5}, {0x1e, 0x1ec}, {0x1f, 0x20a}, {0x20, 0x1b6}};
    int nRisen = 0;
    for (const auto & t : kRise) {
        CAPTURE(t[0]);
        Code c(t[0], 0xd300 + t[0]);
        REQUIRE(c.tArena.Ok());
        if (!c.pMon) {
            continue;
        }
        nRisen++;
        CHECK(Base(c.pMon->nClassId) == Base(t[1]));
        CHECK((c.pMon->eUnitFlags & UNITFLAG_ISRESURRECT) != 0);
        c.tArena.Run(60);
    }
    CHECK(nRisen >= 3);
}

TEST_CASE("monai: the group preset codes spawn a group on normal difficulty") {
    UNITS_TEST_REQUIRE_WORLD();
    REQUIRE(GetWorld()->pGame->bDifficultyLevel == 0);
    // 0x18 and 0x1a call sSpawnMonsterGroup and return no unit.
    for (int nCode : {0x18, 0x1a}) {
        CAPTURE(nCode);
        Code c(nCode, 0xd400 + nCode);
        REQUIRE(c.tArena.Ok());
        CHECK(c.pMon == nullptr);
        CHECK(c.NewMonsters() >= 1);
        c.tArena.Run(40);
    }
}
