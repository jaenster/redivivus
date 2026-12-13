// Redivivus' own code, not recovered from any Blizzard binary.
//
// Every monstats.txt row killed beside a player in the Cold Plains (KillMonster), by the player, by
// another monster and by nobody, then its death run on the server's timers: the death mode start and
// its special death handling (MonsterMode.cpp OnDeathDispatch 0x005a6ff0 area, the treasure-class
// pick of ItemDecideDrops, MonmodeHandleSpecialEndDeath) and the drops.
#include "Redivivus/Server/test/engine/d2game_monai3/ai3_world.h"

#include "Source/D2Common/DataTbls/ItemStats.h"
#include "Source/D2Common/DataTbls/MonsterTbls.h"
#include "Source/D2Game/Unit/SUnitDmg.h"

using namespace d2game_monai3;
using d2game_units::Stat;
using d2game_units::UnitScope;

namespace {

constexpr int kFallen = 19;

bool Skips(int nClass) {
    // As the AI sweeps: quest-record spawns (434, 498, 517) and the owner-rate readers (413, 414).
    return nClass == 434 || nClass == 498 || nClass == 517 || nClass == 413 || nClass == 414;
}

struct Tally {
    int nKilled = 0;
    int nDead = 0;      // in Death or Dead mode right after the kill
    int nDropped = 0;   // rows whose death put an item on the ground
};

void KillRows(Field & f, int nFirst, int nLast, uint32_t nSeedBase, Tally & t) {
    const int nRows = D2Common::ITEMS::Items::sgptDataTable->nTxtMonStatsSize;
    for (int nClass = nFirst; nClass <= nLast && nClass < nRows; nClass++) {
        if (Skips(nClass)) {
            continue;
        }
        CAPTURE(nClass);
        UnitScope tScope;
        const size_t nItemsBefore = d2game_units::UnitsOfType(UNIT_ITEM).size();
        D2UnitStrc * pKiller = nullptr;
        if (nClass % 3 == 0) {
            pKiller = f.Player();
        } else if (nClass % 3 == 1) {
            pKiller = f.Spawn(kFallen, -4, 0, nSeedBase + 0x800 + (uint32_t)nClass);
        }
        D2UnitStrc * pMon = f.Spawn(nClass, 3, 0, nSeedBase + (uint32_t)nClass);
        if (!pMon || D2Common::DATATBLS::ItemStats::StatsGetState(pMon, STATE_uninterruptable)) {
            continue;
        }
        // A quest monster (one the spawn gave a quest event list) would move the shared game's quest
        // state on its death (QUESTS.cpp OnMonsterKilled); other cases depend on that state.
        if (pMon->uSideData.pServerSide.pQuestEventList) {
            continue;
        }
        const uint32_t nGuid = pMon->nUnitGUID;
        // monstats.txt killable 0 (the town NPCs, the hirelings): KillMonster returns at once.
        if (!D2Common::DATATBLS::MonsterTbls::MonStatsGetFlagsByBitOffset(nClass, killable)) {
            const uint32_t eMode = Mode(pMon);
            D2Game::UNIT::SUnitDmg::KillMonster(f.Game(), pMon, pKiller, 1);
            CHECK(Mode(pMon) == eMode);
            continue;
        }
        d2game_units::ResetSeed(nSeedBase + 0x400 + (uint32_t)nClass);
        D2Game::UNIT::SUnitDmg::KillMonster(f.Game(), pMon, pKiller, 1);
        t.nKilled++;
        D2UnitStrc * p = FindMonster(nGuid);
        // KillMonster leaves the unit dying or dead, or (a death that frees it) gone; it never stays
        // in a living mode with its class unchanged.
        if (p && p->nClassId == nClass) {
            const bool bDead = Mode(p) == kModeDeath || Mode(p) == kModeDead;
            CHECK(bDead);
            t.nDead += bDead ? 1 : 0;
        } else {
            t.nDead++;
        }
        for (int i = 0; i < 40; i++) {
            d2game_units::Tick();
            f.UpdateClient();
            d2game_monai2::MakeSturdy(f.Player());
        }
        p = FindMonster(nGuid);
        if (p && p->nClassId == nClass && D2Common::Units::UnitGetRoom(p)) {
            CHECK(Stat(p, UNITSTAT_hitpoints) >= 0);
        }
        if (d2game_units::UnitsOfType(UNIT_ITEM).size() > nItemsBefore) {
            t.nDropped++;
        }
        CHECK(D2Common::Units::UnitGetRoom(f.Player()) != nullptr);
    }
}

}  // namespace

TEST_CASE("ai3 death: rows 0 to 349 killed by the player, a monster or nobody die soundly") {
    UNITS_TEST_REQUIRE_WORLD();
    Field f(1, "ai3die1");
    REQUIRE(f.Ok());
    Tally t;
    KillRows(f, 0, 349, 0xd000, t);
    CHECK(t.nKilled > 250);
    CHECK(t.nDead == t.nKilled);
    // A third of the rows die to the player, and most monsters have a treasure class.
    CHECK(t.nDropped > 0);
}

TEST_CASE("ai3 death: rows 350 on killed by the player, a monster or nobody die soundly") {
    UNITS_TEST_REQUIRE_WORLD();
    Field f(1, "ai3die2");
    REQUIRE(f.Ok());
    Tally t;
    KillRows(f, 350, 100000, 0xe000, t);
    CHECK(t.nKilled > 250);
    CHECK(t.nDead == t.nKilled);
    CHECK(t.nDropped > 0);
}
