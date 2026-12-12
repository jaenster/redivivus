// Redivivus' own code, not recovered from any Blizzard binary.
//
// Boss thinks that wait on a quest or a wave state (Monster/Ai AiThink4: ThinkAncient and the three
// Ancients, ThinkBaalThrone with BaalThroneClearFunc and the change to the stairs Baal), driven by the
// engine's timers beside a player in the Cold Plains with that state set and given back after.
#include "Redivivus/Server/test/engine/d2game_monai2/ai2_world.h"

#include "Source/D2Common/DataTbls/ItemStats.h"
#include "Source/D2Common/Skills/Skills.h"
#include "Source/D2Game/D2QuestDataStrc.h"
#include "Source/D2Game/Quests/QUESTS.h"

using namespace d2game_monai2;
using d2game_units::UnitScope;

namespace {

namespace AI = D2Game::Monster::AI;

// The Rite of Passage record's fight flag (A5Q5 +0x11), set for the case and given back.
struct AncientsFight {
    D2QuestDataA5Q5Strc * pA5Q5 = nullptr;
    uint8_t nSaved = 0;
    explicit AncientsFight(::SGAMEDATA * pGame) {
        D2QuestDataStrc * pQuest = D2Game::Quests::QUESTS::GetQuestDataByQuestNoInternal(pGame, QUESTINT_RiteOfPassage);
        if (pQuest) {
            pA5Q5 = pQuest->pQuestSpecificData.pA5Q5;
        }
        if (pA5Q5) {
            nSaved = pA5Q5->bAncientsFightStarted;
            pA5Q5->bAncientsFightStarted = 1;
        }
    }
    ~AncientsFight() {
        if (pA5Q5) {
            pA5Q5->bAncientsFightStarted = nSaved;
        }
    }
};

// Frames until the player loses hit points, or nFrames when it never does.
int FramesToHurt(Field & f, uint32_t nGuid, int nFrames) {
    for (int i = 0; i < nFrames; i++) {
        d2game_units::Tick();
        if (d2game_units::Stat(f.Player(), UNITSTAT_hitpoints) < kSturdyHp) {
            MakeSturdy(f.Player());
            return i;
        }
        f.UpdateClient();
        D2UnitStrc * p = FindMonster(nGuid);
        if (!p) {
            return nFrames;
        }
        MakeSturdy(p);
    }
    return nFrames;
}

}  // namespace

TEST_CASE("ai2 bosses: the Ancients stand idle until the fight starts, then attack") {
    UNITS_TEST_REQUIRE_WORLD();
    // monstats.txt 540..542 ancientbarb1..3; ThinkAncient (0x21c Koric, 0x21d Talic, 0x21e Madawc).
    for (int nClass = 540; nClass <= 542; nClass++) {
        CAPTURE(nClass);
        UnitScope tScope;
        Field f(4, "ai2anc");
        REQUIRE(f.Ok());
        D2UnitStrc * pMon = f.Spawn(nClass, 3, 0, 0x2d00 + (uint32_t)nClass);
        REQUIRE(pMon != nullptr);
        const uint32_t nGuid = pMon->nUnitGUID;
        REQUIRE(V(AiOf(pMon)->fpFunction) == &AI::ThinkAncient);
        // GetQuestDataAncients is !bAncientsFightStarted: each Ancient only plans its next think.
        CHECK(FramesToHurt(f, nGuid, 120) == 120);
        {
            AncientsFight tFight(f.Game());
            REQUIRE(tFight.pA5Q5 != nullptr);
            // Fight on: SelectTarget picks the player on the same level and the Ancient fights it.
            CHECK(FramesToHurt(f, nGuid, 400) < 400);
            // Wounded, it keeps fighting soundly.
            D2UnitStrc * p = FindMonster(nGuid);
            REQUIRE(p != nullptr);
            for (int i = 0; i < 150; i++) {
                D2Common::Stats::StatsEx::SetUnitStat(p, UNITSTAT_hitpoints, d2game_units::Stat(p, UNITSTAT_maxhp) / 5, 0);
                f.Run(1);
                p = FindMonster(nGuid);
                REQUIRE(p != nullptr);
                CHECK(D2Common::Units::UnitGetRoom(p) != nullptr);
            }
        }
    }
}

TEST_CASE("ai2 bosses: Baal's throne with no wave alive sends the next wave and waits 100 frames") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    Field f(1, "ai2thr1");
    REQUIRE(f.Ok());
    // monstats.txt 543 baalthrone, AI BaalThrone.
    D2UnitStrc * pMon = f.Spawn(543, 6, 0, 0x2d10);
    REQUIRE(pMon != nullptr);
    D2AiGeneralStrc * pAi = AiOf(pMon);
    REQUIRE(V(pAi->fpFunction) == &AI::ThinkBaalThrone);
    // Wave 2 announced (nArgs[1] bit 0) and its timer (nArgs[2]) passed: BaalThroneClearFunc
    // (0x002afe11 mac) gives Baal SKILL_BaalMonsterSpawn with the wave's preset id, casts it, counts
    // the wave and waits 100 frames, bit 1 set and bit 0 cleared.
    pAi->nArgs[0] = 2;
    pAi->nArgs[1] = 1;
    pAi->nArgs[2] = 0;
    for (int i = 0; i < 60 && pAi->nArgs[0] == 2; i++) {
        f.Run(1);
    }
    CHECK(V(pAi->nArgs[0]) == 3);
    CHECK((V(pAi->nArgs[1]) & 1) == 0);
    CHECK((V(pAi->nArgs[1]) & 2) != 0);
    CHECK(V(pAi->nArgs[2]) > (int32_t)f.Game()->dwGameFrame);
    CHECK(V(pAi->nArgs[2]) <= (int32_t)f.Game()->dwGameFrame + 100);
    CHECK(D2Common::Skills::GetSkillByEnum(pMon, SKILL_BaalMonsterSpawn) != nullptr);
}

TEST_CASE("ai2 bosses: Baal's throne after the fifth wave becomes the stairs Baal") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    Field f(1, "ai2thr2");
    REQUIRE(f.Ok());
    D2UnitStrc * pMon = f.Spawn(543, 6, 0, 0x2d11);
    REQUIRE(pMon != nullptr);
    const uint32_t nGuid = pMon->nUnitGUID;
    D2AiGeneralStrc * pAi = AiOf(pMon);
    pAi->nArgs[0] = 5;
    pAi->nArgs[1] = 1;
    pAi->nArgs[2] = 0;
    for (int i = 0; i < 60 && FindMonster(nGuid) && FindMonster(nGuid)->nClassId == 543; i++) {
        f.Run(1);
    }
    pMon = FindMonster(nGuid);
    REQUIRE(pMon != nullptr);
    // ThinkBaalThrone: TransformMonsterClass to 0x22f (monstats.txt 559 baalcrabstairs), its own AI
    // attached (BaalToStairs), STATE_changeclass set.
    CHECK(V(pMon->nClassId) == 0x22f);
    CHECK(D2Common::DATATBLS::ItemStats::StatsGetState(pMon, STATE_changeclass));
    D2AiGeneralStrc * pNew = AiOf(pMon);
    REQUIRE(pNew != nullptr);
    CHECK(V(pNew->fpFunction) == &AI::ThinkBaalToStairs);
    // ThinkBaalToStairs looks for a portal within 25 tiles; with none it only waits, staying put.
    const POINT tAt = Coords(pMon);
    f.Run(60);
    pMon = FindMonster(nGuid);
    REQUIRE(pMon != nullptr);
    CHECK(Coords(pMon).x == tAt.x);
    CHECK(Coords(pMon).y == tAt.y);
}

TEST_CASE("ai2 bosses: Baal's throne with a wave monster alive casts at its target or waits") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    Field f(1, "ai2thr3");
    REQUIRE(f.Ok());
    D2UnitStrc * pMon = f.Spawn(543, 6, 0, 0x2d12);
    REQUIRE(pMon != nullptr);
    D2AiGeneralStrc * pAi = AiOf(pMon);
    // A living monster within 64 tiles (the ForEach type 3 ally scan) holds the next wave back.
    D2UnitStrc * pAlly = f.Spawn(0, 8, 3, 0x2d13);
    REQUIRE(pAlly != nullptr);
    pAi->nArgs[0] = 1;
    pAi->nArgs[1] = 1;
    pAi->nArgs[2] = 0;
    f.Run(80);
    // No wave was sent: the wave counter and the announce bit stay.
    CHECK(V(pAi->nArgs[0]) == 1);
    CHECK((V(pAi->nArgs[1]) & 1) == 1);
}

TEST_CASE("ai2 bosses: a stored Diablo decision runs its skill on the next think") {
    UNITS_TEST_REQUIRE_WORLD();
    // ThinkDiablo (0x005e9170) takes DiabloDecideAction's pick, which is AiGeneral nArgs[0] when set:
    // 13 casts Skill6 (PrimeFirewall), 9 Skill7 (DiabPrison), both Sk*mode S3 (10) in monstats.txt
    // row 243; 1 walks to the target; 15 at a player without a town portal of its own only waits.
    struct Case {
        int nDecision;
        uint32_t eMode;
    };
    const Case kCases[] = {{13, 10}, {9, 10}, {1, eD2MonsterAnimMode_ns::Walk}, {15, eD2MonsterAnimMode_ns::Neutral}};
    for (const Case & c : kCases) {
        CAPTURE(c.nDecision);
        UnitScope tScope;
        Field f(1, "ai2diab");
        REQUIRE(f.Ok());
        D2UnitStrc * pDiablo = f.Spawn(243, 7, 0, 0x2d40 + (uint32_t)c.nDecision);
        REQUIRE(pDiablo != nullptr);
        const uint32_t nGuid = pDiablo->nUnitGUID;
        D2AiGeneralStrc * pAi = AiOf(pDiablo);
        REQUIRE(V(pAi->fpFunction) == &AI::ThinkDiablo);
        pAi->nArgs[0] = c.nDecision;
        uint32_t eSeen = eD2MonsterAnimMode_ns::Neutral;
        for (int i = 0; i < 40 && pAi->nArgs[0] == c.nDecision; i++) {
            d2game_units::Tick();
            f.UpdateClient();
            MakeSturdy(f.Player());
            D2UnitStrc * p = FindMonster(nGuid);
            REQUIRE(p != nullptr);
            MakeSturdy(p);
            eSeen = Mode(p);
        }
        // The decision is used once: nArgs[0] back to 0 (bKeepDecision only for the waiting picks).
        CHECK(V(pAi->nArgs[0]) != c.nDecision);
        CHECK(eSeen == c.eMode);
    }
}
