// Redivivus' own code, not recovered from any Blizzard binary.
//
// The wounded and struck branches of the monster thinks in Monster/Ai AI.cpp (IsMonsterAttacking is
// AI state 3 or 0x13, which a monster in GetHit has): monsters of several AI kinds beside a player in
// the Cold Plains, kept wounded and struck by it as GetHitCalculation reacts to a heavy hit, and the
// corpse eaters given a corpse to go for.
#include "Redivivus/Server/test/engine/d2game_monai2/ai2_world.h"

#include "Source/D2Game/D2DamageStrc.h"
#include "Source/D2Game/Monster/Monster.h"
#include "Source/D2Game/Unit/SUnitDmg.h"
#include "Source/D2Headers/D2UnitAccess.h"

#include <string>

using namespace d2game_monai2;
using d2game_units::Stat;
using d2game_units::UnitScope;

namespace {

// A hit from the player whose total is the victim's whole life: past every roll of
// DamageShouldSkipHitRecovery, so GetHitCalculation (result flag 4) starts GetHit. It applies no
// damage itself.
// A light hit (total 1) skips the hit recovery instead: GetHitCalculation sets AI state 0x13, which
// the next mode change turns into 3 (MonsterMode SetAiState).
void Strike(Field & f, D2UnitStrc * pMon, bool bHeavy) {
    D2DamageStrc t;
    memset(&t, 0, sizeof(t));
    t.wResultFlags = 1 | 4;
    t.dwDmgTotal = bHeavy ? Stat(pMon, UNITSTAT_maxhp) : 1;
    t.dwPhysDamage = t.dwDmgTotal;
    t.dwHitClass = 1;
    D2Game::UNIT::SUnitDmg::GetHitCalculation(f.Game(), f.Player(), pMon, &t);
}

void Wound(D2UnitStrc * pMon, int nPercent) {
    const int nMax = Stat(pMon, UNITSTAT_maxhp);
    if (nMax <= 0) {
        return;
    }
    int32_t n = (int32_t)((int64_t)nMax * nPercent / 100);
    D2Common::Stats::StatsEx::SetUnitStat(pMon, UNITSTAT_hitpoints, n < 0x100 ? 0x100 : n, 0);
}

struct Kind {
    int nClass;
    const char * szAi;
};

// monstats.txt rows and their AI column.
const Kind kKinds[] = {
    {48, "Baboon"},        {131, "Vampire"},       {136, "BatDemon"},     {235, "ZakarumZealot"},
    {242, "Mephisto"},     {118, "WillOWisp"},     {307, "Regurgitator"}, {73, "ClawViper"},
    {594, "ClawViperEx"},  {141, "Fetish"},        {258, "Tentacle"},     {261, "TentacleHead"},
    {313, "QuillMother"},  {165, "CorruptLancer"}, {238, "ZakarumPriest"}, {110, "Vulture"},
    {256, "Izual"},        {68, "SandMaggot"},     {101, "GreaterMummy"}, {278, "FetishShaman"},
};

}  // namespace

TEST_CASE("ai2 struck: a struck monster goes into GetHit and its think keeps it sound") {
    UNITS_TEST_REQUIRE_WORLD();
    int nKindsHit = 0;
    int nRuns = 0;
    for (const Kind & k : kKinds) {
        for (int nLife : {20, 60}) {
            const std::string sAi = k.szAi;
            CAPTURE(sAi);
            CAPTURE(nLife);
            UnitScope tScope;
            Field f(1, "ai2hit");
            REQUIRE(f.Ok());
            D2UnitStrc * pMon = f.Spawn(k.nClass, 4, 0, 0x2e00 + (uint32_t)(k.nClass * 4 + nLife));
            if (!pMon) {
                continue;
            }
            const uint32_t nGuid = pMon->nUnitGUID;
            int nGetHit = 0;
            int nStruck = 0;
            for (int i = 0; i < 240; i++) {
                D2UnitStrc * p = FindMonster(nGuid);
                if (!p) {
                    break;
                }
                Wound(p, nLife);
                if (i % 9 == 0 && !UnitIsDead(p)) {
                    const bool bHeavy = (i / 9) % 2 == 0;
                    Strike(f, p, bHeavy);
                    nStruck++;
                    if (bHeavy) {
                        nGetHit += Mode(p) == eD2MonsterAnimMode_ns::GetHit ? 1 : 0;
                    } else if (Mode(p) != eD2MonsterAnimMode_ns::GetHit) {
                        // SUnitDmg GetHitCalculation, hit-recovery skipped: SetAiState(0x13).
                        CHECK(D2Game::Monster::GetAiState(p) == 0x13);
                    }
                }
                f.Run(1);
                p = FindMonster(nGuid);
                if (!p) {
                    break;
                }
                CHECK(D2Common::Units::UnitGetRoom(p) != nullptr);
                const int nHp = Stat(p, UNITSTAT_hitpoints);
                CHECK(nHp >= 0);
                // Rows spawned without hit points (maxhp 0) live on with what they have.
                const int nMaxNow = D2Common::Stats::StatsEx::StatsGetCurrentStat(p, UNITSTAT_maxhp, 0);
                if (nMaxNow > 0) {
                    CHECK(nHp <= nMaxNow);
                }
            }
            CHECK(nStruck > 0);
            nKindsHit += nGetHit > 0 ? 1 : 0;
            nRuns++;
        }
    }
    // A heavy hit starts GetHit for every row with a GetHit mode (monstats2 mGH); quillbear1 has none.
    CHECK(nRuns >= 36);
    CHECK(nKindsHit >= nRuns - 4);
}

TEST_CASE("ai2 struck: a regurgitator goes for a corpse within its reach") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    Field f(1, "ai2reg");
    REQUIRE(f.Ok());
    // A zombie corpse (monstats.txt 5, zombie1; FindCorpseForRaising takes only monstats2 "soft" bodies) beside
    // the regurgitator (307), whose search radius is aip6 = 25.
    D2UnitStrc * pReg = f.Spawn(307, 6, 0, 0x2e40);
    REQUIRE(pReg != nullptr);
    D2UnitStrc * pVictim = f.Spawn(5, 9, 2, 0x2e41);
    REQUIRE(pVictim != nullptr);
    const uint32_t nVictim = pVictim->nUnitGUID;
    const uint32_t nReg = pReg->nUnitGUID;
    D2Game::UNIT::SUnitDmg::KillMonster(f.Game(), pVictim, nullptr, 1);
    D2AiGeneralStrc * pAi = AiOf(pReg);
    REQUIRE(pAi != nullptr);
    // ThinkRegurgitator (0x005fa710): nArgs[0] walks 0 (look) -> 2 (walk to the corpse, its GUID in
    // nArgs[1]) -> 3 (cast skill 1 on it) -> 4 (attack) -> 5 (step back); 1 is a search state.
    bool bWentForCorpse = false;
    for (int i = 0; i < 400; i++) {
        f.Run(1);
        D2UnitStrc * p = FindMonster(nReg);
        REQUIRE(p != nullptr);
        CHECK((V(pAi->nArgs[0]) >= 0 && V(pAi->nArgs[0]) <= 5));
        if (pAi->nArgs[0] >= 2 && pAi->nArgs[0] <= 4) {
            bWentForCorpse = true;
            CHECK(V(pAi->nArgs[1]) == (int32_t)nVictim);
        }
    }
    CHECK(bWentForCorpse);
}
