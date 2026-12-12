// Redivivus' own code, not recovered from any Blizzard binary.
//
// The Assassin's charge-up skills (SkillAss): each hit of a charge skill adds one charge, up to three,
// on its aurastate; a finishing move releases them (the srvprgfunc of each charge level runs and the
// state's stat list is freed). Cast on a claw-wielding Assassin against a skeleton that cannot die.
#include "Redivivus/Server/test/engine/d2game_skills/skills_fixture.h"

#include "Source/D2Game/Skills/SkillAss.h"

#include <stdlib.h>

using namespace d2game_skills;

namespace {

constexpr int kSkeleton = 0;
// skills.txt 1.14d: the charge-up skills (progressive 1) and the finishing moves.
constexpr int kTigerStrike = 254;
constexpr int kFistsOfFire = 259;
constexpr int kCobraStrike = 265;
constexpr int kClawsOfThunder = 269;
constexpr int kBladesOfIce = 274;
constexpr int kPhoenixStrike = 280;
constexpr int kDragonTalon = 255;
constexpr int kDragonClaw = 260;
constexpr int kDragonTail = 270;
constexpr int kLevel = 10;

void SetStat(D2UnitStrc * pUnit, eD2UnitStat eStat, int32_t nValue) {
    D2Common::Stats::StatsEx::SetUnitStat(pUnit, eStat, nValue, 0);
}

// The charges a skill holds: its aurastat[0] on the stat list of its aurastate (sAddChargeUpStack).
int Charges(D2UnitStrc * pUnit, int nSkill) {
    const D2SkillsTxt * pTxt = SkillTxt(nSkill);
    D2StatListExStrc * pList = D2Common::Stats::StatsEx::GetStatsByState(pUnit, (eD2States)pTxt->aurastate);
    return pList ? D2Common::Stats::StatsEx::GetBaseStatValue(pList, (eD2UnitStat)pTxt->aurastat[0], 0) : 0;
}

// An Assassin with two claws and a sure-ish hit, a skeleton beside her with life enough for every
// blow. The hit roll stays a roll (at most 95%), so the cases repeat a cast until it lands.
struct Dojo {
    FieldPlayer tPlayer;
    d2game_units::UnitScope tScope;
    D2UnitStrc * pTarget = nullptr;
    std::vector<bool> aBefore;
    Dojo() : tPlayer(6, "SkillCharge", Loadout{"ktr", "ktr"}) {
        if (!tPlayer.Ok()) {
            return;
        }
        aBefore = States(tPlayer.Unit());
        SetStat(tPlayer.Unit(), UNITSTAT_tohit, 100000);
        pTarget = SpawnNear(tPlayer.Unit(), kSkeleton, 1, 0);
        if (pTarget) {
            // The spawn may land a few tiles off when the spot is taken; the Assassin steps beside it.
            D2Game::UNIT::SUnit::RelocateUnit(Game(), Unit(), D2Common::Units::UnitGetRoom(pTarget), X(pTarget) - 1, Y(pTarget), 1, 0);
            Toughen();
        }
    }
    ~Dojo() {
        if (tPlayer.Ok()) {
            Uncast(tPlayer.Unit(), aBefore);
            SetStat(tPlayer.Unit(), UNITSTAT_tohit, 0);
            tPlayer.Reset();
        }
    }
    void Toughen() {
        SetStat(pTarget, UNITSTAT_maxhp, 1000000 << 8);
        SetStat(pTarget, UNITSTAT_hitpoints, 1000000 << 8);
        SetStat(pTarget, UNITSTAT_armorclass, 0);
    }
    bool Ok() const {
        return tPlayer.Ok() && pTarget != nullptr && abs(X(pTarget) - X(Unit())) <= 2 && abs(Y(pTarget) - Y(Unit())) <= 2;
    }
    D2UnitStrc * Unit() const { return tPlayer.Unit(); }
    CastReport Hit(int nSkill) {
        Toughen();
        Aim(Unit(), pTarget);
        return Cast(Unit(), nSkill, kLevel);
    }
    // Casts the charge skill until it holds three charges; false when 30 casts did not get there.
    // Each cast must add at most one and never pass three (sAddChargeUpStack: min(n + 1, 3)).
    bool Charge(int nSkill) {
        for (int i = 0; i < 30; i++) {
            const int nBefore = Charges(Unit(), nSkill);
            Hit(nSkill);
            const int nAfter = Charges(Unit(), nSkill);
            CHECK(nAfter >= nBefore);
            CHECK(nAfter <= nBefore + 1);
            CHECK(nAfter <= 3);
            if (nAfter == 3) {
                return true;
            }
        }
        return false;
    }
    // Casts the finisher until the charges are gone; false when 30 casts did not release them.
    bool Release(int nFinisher, int nCharged) {
        for (int i = 0; i < 30; i++) {
            Hit(nFinisher);
            if (!HasState(Unit(), SkillTxt(nCharged)->aurastate)) {
                return true;
            }
        }
        return false;
    }
};

}  // namespace

TEST_CASE("skills: every Assassin charge skill builds to three charges under its aurastate") {
    SKILLS_TEST_REQUIRE_WORLD();
    for (int nSkill : {kTigerStrike, kFistsOfFire, kCobraStrike, kClawsOfThunder, kBladesOfIce, kPhoenixStrike}) {
        CAPTURE(nSkill);
        Dojo t;
        REQUIRE(t.Ok());
        const D2SkillsTxt * pTxt = SkillTxt(nSkill);
        REQUIRE(pTxt->aurastate > 0);
        CHECK(t.Charge(nSkill));
        CHECK(HasState(t.Unit(), pTxt->aurastate));
        // A fourth hit keeps three.
        t.Hit(nSkill);
        CHECK(Charges(t.Unit(), nSkill) == 3);
    }
}

TEST_CASE("skills: Dragon Talon, Claw and Tail release the charges of every charge skill") {
    SKILLS_TEST_REQUIRE_WORLD();
    for (int nFinisher : {kDragonTalon, kDragonClaw, kDragonTail}) {
        for (int nSkill : {kTigerStrike, kFistsOfFire, kCobraStrike, kClawsOfThunder, kBladesOfIce, kPhoenixStrike}) {
            CAPTURE(nFinisher);
            CAPTURE(nSkill);
            Dojo t;
            REQUIRE(t.Ok());
            REQUIRE(t.Charge(nSkill));
            // ReleaseChargeUpAttack: on a melee hit every charge state's list is
            // removed and freed, after its srvprgfunc ran.
            CHECK(t.Release(nFinisher, nSkill));
            CHECK(Charges(t.Unit(), nSkill) == 0);
        }
    }
}

TEST_CASE("skills: one and two charges release too, each count with its own srvprgfunc") {
    SKILLS_TEST_REQUIRE_WORLD();
    // skills.txt srvprgfunc1..3: the release does what the charge count names (Phoenix Strike: meteor,
    // chain lightning, chaos ice). A release at one or two charges spends them all the same.
    for (int nCount : {1, 2}) {
        for (int nSkill : {kTigerStrike, kFistsOfFire, kCobraStrike, kClawsOfThunder, kBladesOfIce, kPhoenixStrike}) {
            CAPTURE(nCount);
            CAPTURE(nSkill);
            Dojo t;
            REQUIRE(t.Ok());
            bool bBuilt = false;
            for (int i = 0; i < 30 && !bBuilt; i++) {
                t.Hit(nSkill);
                bBuilt = Charges(t.Unit(), nSkill) == nCount;
            }
            REQUIRE(bBuilt);
            CHECK(t.Release(kDragonClaw, nSkill));
            CHECK(Charges(t.Unit(), nSkill) == 0);
            // What the release launched plays out.
            d2game_units::Tick(40);
        }
    }
}

TEST_CASE("skills: charges of two skills stack side by side and one finisher releases both") {
    SKILLS_TEST_REQUIRE_WORLD();
    Dojo t;
    REQUIRE(t.Ok());
    REQUIRE(t.Charge(kTigerStrike));
    REQUIRE(t.Charge(kClawsOfThunder));
    CHECK(Charges(t.Unit(), kTigerStrike) == 3);
    // ReleaseChargeUpAttack walks every charge state (the states.txt group of pAllStatesDataTblFlag0x04).
    CHECK(t.Release(kDragonTalon, kTigerStrike));
    CHECK_FALSE(HasState(t.Unit(), SkillTxt(kClawsOfThunder)->aurastate));
}

TEST_CASE("skills: ClearAllChargeUpStates drops the remhit states and leaves the charges") {
    SKILLS_TEST_REQUIRE_WORLD();
    Dojo t;
    REQUIRE(t.Ok());
    REQUIRE(t.Charge(kFistsOfFire));
    // Despite its name, ClearAllChargeUpStates clears the states of the remhit group
    // (states.txt remhit 1: cloak_of_shadows among them), which no charge state belongs to.
    D2Common::DATATBLS::ItemStats::SetState(t.Unit(), STATE_cloak_of_shadows, 1);
    D2Game::SKILLS::SkillAss::ClearAllChargeUpStates(t.Unit());
    CHECK_FALSE(HasState(t.Unit(), STATE_cloak_of_shadows));
    CHECK(Charges(t.Unit(), kFistsOfFire) == 3);
}

TEST_CASE("skills: a charge skill's missile and calc follow the charge count") {
    SKILLS_TEST_REQUIRE_WORLD();
    Dojo t;
    REQUIRE(t.Ok());
    namespace SkAss = D2Game::SKILLS::SkillAss;
    const D2SkillsTxt * pTxt = SkillTxt(kFistsOfFire);
    // GetChargeUpMissile (mac 0024969f): with no charges it is srvmissile[1]; with n charges srvmissile[n].
    CHECK(SkAss::GetChargeUpMissile(t.Unit(), kFistsOfFire) == pTxt->srvmissile[1]);
    REQUIRE(t.Charge(kFistsOfFire));
    CHECK(SkAss::GetChargeUpMissile(t.Unit(), kFistsOfFire) == pTxt->srvmissile[3]);
    // A skill without the charge-up flag answers srvmissile[1] whatever the unit holds.
    CHECK(SkAss::GetChargeUpMissile(t.Unit(), kDragonTalon) == (int)SkillTxt(kDragonTalon)->srvmissile[1]);
    CHECK(SkAss::GetChargeUpMissile(t.Unit(), -1) == -1);
    CHECK(SkAss::GetChargeUpMissile(t.Unit(), SkillCount()) == -1);
    CHECK(SkAss::GetChargeUpCalcValue(t.Unit(), (eD2Skills)-1, 1) == 0);
}
