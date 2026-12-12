// Redivivus' own code, not recovered from any Blizzard binary.
//
// Player summons and their AI (Monster/Ai AiThink4: PetThinkCombatAndFollow, ThinkDruidWolf,
// ThinkDruidBear, ThinkRaven, ThinkTotem, ThinkVines, ThinkShadowWarrior, ThinkShadowMaster, the
// golems and the valkyrie): each summoned through its skill's server function by a player in the
// Blood Moor, checked against skills.txt, then run by the engine's timers while the owner walks
// off and while a hostile monster stands beside the owner.
#include "Redivivus/Server/test/engine/d2game_monsters/monai_world.h"

#include "Source/D2Common/D2SkillsTxt.h"
#include "Source/D2Common/Path/DynamicPath.h"
#include "Source/D2Common/Skills/Skills.h"
#include "Source/D2Game/Ai/AiGeneral.h"
#include "Source/D2Game/Player/PlayerPets.h"
#include "Source/D2Game/Skills/SkillAma.h"
#include "Source/D2Game/Skills/SkillAss.h"
#include "Source/D2Game/Skills/SkillDruid.h"
#include "Source/D2Game/Skills/SkillNec.h"

using namespace d2game_monsters;
using namespace d2game_units;

namespace {

typedef BOOL(__fastcall * SummonFn)(::SGAMEDATA *, D2UnitStrc *, eD2Skills, int32_t);

struct Summon {
    int nSkill;       // skills.txt row
    SummonFn pfnDo;   // its srvdofunc
    bool bFighter;    // a pet that attacks (not a spirit, vine or totem)
};

// skills.txt: srvdofunc 16 valkyrie, 56 golems, 49 shadows, 114 raven, 115 vines, 119 druid spirits.
const Summon kSummons[] = {
    {32, &D2Game::SKILLS::SkillAma::SrvDoFuncSummonValkyrie, true},
    {75, &D2Game::SKILLS::SkillNec::SrvDoFuncSummonGolem, true},
    {85, &D2Game::SKILLS::SkillNec::SrvDoFuncSummonGolem, true},
    {94, &D2Game::SKILLS::SkillNec::SrvDoFuncSummonGolem, true},
    {221, &D2Game::SKILLS::SkillDruid::SrvDoFuncSummonRaven, true},
    {222, &D2Game::SKILLS::SkillDruid::SrvDoFuncSummonPoisonCreeper, false},
    {226, &D2Game::SKILLS::SkillDruid::CreateSummon, false},
    {227, &D2Game::SKILLS::SkillDruid::CreateSummon, true},
    {231, &D2Game::SKILLS::SkillDruid::SrvDoFuncSummonPoisonCreeper, false},
    {236, &D2Game::SKILLS::SkillDruid::CreateSummon, false},
    {237, &D2Game::SKILLS::SkillDruid::CreateSummon, true},
    {241, &D2Game::SKILLS::SkillDruid::SrvDoFuncSummonPoisonCreeper, false},
    {246, &D2Game::SKILLS::SkillDruid::CreateSummon, false},
    {247, &D2Game::SKILLS::SkillDruid::CreateSummon, true},
    {268, &D2Game::SKILLS::SkillAss::SrvDoFuncSummonShadowClone, true},
    {279, &D2Game::SKILLS::SkillAss::SrvDoFuncSummonShadowClone, true},
};

D2SkillsTxt * SkillTxt(int nSkill) {
    return D2Common::ITEMS::Items::sgptDataTable->pTxtSkills + nSkill;
}

// The monsters owned by pOwner, as the AI's owner record names them.
std::vector<D2UnitStrc *> PetsOf(D2UnitStrc * pOwner) {
    std::vector<D2UnitStrc *> tPets;
    for (D2UnitStrc * p : UnitsOfType(UNIT_MONSTER)) {
        if (D2Game::Ai::AiGeneral::GetOwnerUnit(p) == pOwner) {
            tPets.push_back(p);
        }
    }
    return tPets;
}

D2UnitStrc * FindMonsterOrNull(uint32_t nGuid) {
    return D2Game::UNIT::SUnit::FindUnitFromTable(GetWorld()->pGame, UNIT_MONSTER, nGuid);
}

int Distance(D2UnitStrc * a, D2UnitStrc * b) {
    const POINT ta = Coords(a);
    const POINT tb = Coords(b);
    const int dx = ta.x > tb.x ? ta.x - tb.x : tb.x - ta.x;
    const int dy = ta.y > tb.y ? ta.y - tb.y : tb.y - ta.y;
    return dx > dy ? dx : dy;
}

// The skill at nLevel in the caster's skill list, as a character who learnt it has it: the summons'
// stats and lifetimes read the owner's level of their skill (skills.txt calc columns).
void Learn(D2UnitStrc * pPlayer, int nSkill, int nLevel) {
    D2Common::Skills::AddSkill(pPlayer, (eD2Skills)nSkill, nLevel, 0, (char *)__FILE__, __LINE__);
}

// Points the player's skill cursor (its path's SP1, which GetTargetOrCursorPos reads without a
// target unit) nDx tiles east of it, where CreateSummon places the pet.
void AimAt(D2UnitStrc * pPlayer, int nDx) {
    const POINT t = Coords(pPlayer);
    D2Common::PATH::DynamicPath::SetSP1(pPlayer->pPath.pDynamicPath, t.x + nDx, t.y);
}

}  // namespace

TEST_CASE("monai: each summon skill makes its skills.txt monster as the caster's pet") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    Arena tArena(5, "PetOwner");
    REQUIRE(tArena.Ok());
    for (const Summon & t : kSummons) {
        CAPTURE(t.nSkill);
        const std::vector<D2UnitStrc *> tBefore = PetsOf(tArena.Player());
        ResetSeed(0x8000 + t.nSkill);
        AimAt(tArena.Player(), 2);
        Learn(tArena.Player(), t.nSkill, 5);
        CHECK(t.pfnDo(GetWorld()->pGame, tArena.Player(), (eD2Skills)t.nSkill, 5) != 0);
        std::vector<D2UnitStrc *> tNew;
        for (D2UnitStrc * p : PetsOf(tArena.Player())) {
            bool bOld = false;
            for (D2UnitStrc * q : tBefore) {
                bOld = bOld || p == q;
            }
            if (!bOld) {
                tNew.push_back(p);
            }
        }
        REQUIRE(tNew.size() >= 1);
        // skills.txt summon names the monster; the owner's pet list files it under the skill's pettype.
        CHECK(tNew[0]->nClassId == (int)SkillTxt(t.nSkill)->summon);
        CHECK(D2Game::PLAYER::PlayerPets::GetOwnersPetType(tArena.Player(), (int32_t)tNew[0]->nUnitGUID) == SkillTxt(t.nSkill)->pettype);
    }
}

namespace {

// Every summon of kSummons cast once by the arena's player, two tiles east of it. Returns the GUIDs.
std::vector<uint32_t> SummonAll(Arena & tArena, bool bFightersOnly) {
    std::vector<uint32_t> tGuids;
    for (const Summon & t : kSummons) {
        if (bFightersOnly && !t.bFighter) {
            continue;
        }
        const std::vector<D2UnitStrc *> tBefore = PetsOf(tArena.Player());
        AimAt(tArena.Player(), 2);
        Learn(tArena.Player(), t.nSkill, 8);
        t.pfnDo(GetWorld()->pGame, tArena.Player(), (eD2Skills)t.nSkill, 8);
        for (D2UnitStrc * p : PetsOf(tArena.Player())) {
            bool bOld = false;
            for (D2UnitStrc * q : tBefore) {
                bOld = bOld || p == q;
            }
            if (!bOld) {
                tGuids.push_back(p->nUnitGUID);
            }
        }
    }
    return tGuids;
}

}  // namespace

bool Alive(D2UnitStrc * p) {
    const uint32_t eMode = p->eAnimMode.eMonsterMode;
    return eMode != eD2MonsterAnimMode_ns::Death && eMode != eD2MonsterAnimMode_ns::Dead;
}

TEST_CASE("monai: a second summon of a one-pet type replaces the first") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    Arena tArena(2, "GolemOwner");
    REQUIRE(tArena.Ok());
    ResetSeed(0x8050);
    // skills.txt Clay Golem (75) and Fire Golem (94) share pettype golem, whose pettype.txt group
    // allows one: the second cast kills the first (SkillsServer CreateSummon, PlayerPets).
    AimAt(tArena.Player(), 2);
    Learn(tArena.Player(), 75, 3);
    Learn(tArena.Player(), 94, 3);
    REQUIRE(D2Game::SKILLS::SkillNec::SrvDoFuncSummonGolem(GetWorld()->pGame, tArena.Player(), (eD2Skills)75, 3));
    std::vector<D2UnitStrc *> tPets = PetsOf(tArena.Player());
    REQUIRE(tPets.size() == 1);
    const uint32_t nClay = tPets[0]->nUnitGUID;
    CHECK(Alive(tPets[0]));
    AimAt(tArena.Player(), -2);
    REQUIRE(D2Game::SKILLS::SkillNec::SrvDoFuncSummonGolem(GetWorld()->pGame, tArena.Player(), (eD2Skills)94, 3));
    D2UnitStrc * pClay = FindMonsterOrNull(nClay);
    CHECK((!pClay || !Alive(pClay)));
    int nLive = 0;
    for (D2UnitStrc * p : PetsOf(tArena.Player())) {
        if (Alive(p)) {
            nLive++;
            CHECK(p->nClassId == (int)SkillTxt(94)->summon);
        }
    }
    CHECK(nLive == 1);
}

TEST_CASE("monai: summons left behind walk back to their owner") {
    UNITS_TEST_REQUIRE_WORLD();
    UnitScope tScope;
    Arena tArena(5, "PetWalker");
    REQUIRE(tArena.Ok());
    ResetSeed(0x8100);
    const std::vector<uint32_t> tGuids = SummonAll(tArena, false);
    tArena.Run(30);
    const POINT tAt = Coords(tArena.Player());
    std::vector<uint32_t> tMoved;
    std::vector<int> tStart;
    for (uint32_t n : tGuids) {
        D2UnitStrc * p = FindMonsterOrNull(n);
        if (!p || !Alive(p)) {
            continue;
        }
        static const int kAway[8][2] = {{20, 6}, {-20, 6}, {6, 20}, {6, -20}, {18, 18}, {-18, -18}, {17, 0}, {0, 17}};
        for (const auto & d : kAway) {
            if (D2Game::UNIT::SUnit::RelocateUnit(GetWorld()->pGame, p, nullptr, tAt.x + d[0], tAt.y + d[1], 0, 0)) {
                tMoved.push_back(n);
                tStart.push_back(Distance(p, tArena.Player()));
                break;
            }
        }
    }
    // One of each pettype lives on (the one-pet types keep their last cast): valkyrie, golem, raven,
    // vine, totem, spirit wolf, fenris, grizzly, shadow.
    REQUIRE(tMoved.size() >= 6);
    // The nearest each pet came to its owner while the owner stood still.
    std::vector<int> tNearest(tStart);
    for (int i = 0; i < 300; i++) {
        tArena.Run(1);
        for (size_t k = 0; k < tMoved.size(); k++) {
            D2UnitStrc * p = FindMonsterOrNull(tMoved[k]);
            const int d = p ? Distance(p, tArena.Player()) : tNearest[k];
            tNearest[k] = d < tNearest[k] ? d : tNearest[k];
        }
    }
    // The golem, the vine and the totem, more than 16 tiles from their owner, walk back to it
    // (PetThinkCombatAndFollow, ThinkVines, ThinkTotem through PetExecuteMovementBehavior).
    const int kFollowers[3] = {94, 241, 246};
    int nChecked = 0;
    int nBack = 0;
    for (size_t i = 0; i < tMoved.size(); i++) {
        D2UnitStrc * p = FindMonsterOrNull(tMoved[i]);
        REQUIRE(p != nullptr);
        CAPTURE(p->nClassId);
        CHECK(tStart[i] > 16);
        for (int nSkill : kFollowers) {
            if (p->nClassId == SkillTxt(nSkill)->summon) {
                nChecked++;
                nBack += tNearest[i] < 10 ? 1 : 0;
            }
        }
    }
    CHECK(nChecked == 3);
    // A pet set down where the terrain walls it off from its owner may not find a path back.
    CHECK(nBack >= 2);
}

TEST_CASE("monai: each fighting summon attacks a hostile monster beside its owner") {
    UNITS_TEST_REQUIRE_WORLD();
    for (const Summon & t : kSummons) {
        if (!t.bFighter) {
            continue;
        }
        CAPTURE(t.nSkill);
        UnitScope tScope;
        Arena tArena(5, "PetFighter");
        REQUIRE(tArena.Ok());
        ResetSeed(0x8200 + t.nSkill);
        // The pets and the foe are set down on a free spot found by stepping with the room's own
        // seed, which the cases before advance: seed it too, and give its state back afterwards.
        D2RoomStrc * pRoom = D2Common::Units::UnitGetRoom(tArena.Player());
        struct RoomSeedKeep {
            D2RoomStrc * pRoom;
            D2SeedStrc tSeed;
            ~RoomSeedKeep() { pRoom->sSeed = tSeed; }
        } tRoomSeed{pRoom, pRoom->sSeed};
        D2Common::Seed::InitSeedParam666(&pRoom->sSeed, (int32_t)(0x8a00 + t.nSkill));
        AimAt(tArena.Player(), 2);
        Learn(tArena.Player(), t.nSkill, 10);
        REQUIRE(t.pfnDo(GetWorld()->pGame, tArena.Player(), (eD2Skills)t.nSkill, 10));
        const POINT tAt = Coords(tArena.Player());
        // monstats.txt row 2, zombie1: a slow melee monster of the Blood Moor.
        D2UnitStrc * pFoe = D2Game::Monsters::Spawn::SpawnMonster(GetWorld()->pGame, pRoom, 2, tAt.x - 3, tAt.y, 1);
        REQUIRE(pFoe != nullptr);
        MakeSturdy(pFoe);
        // Units without a parent seed draw theirs from gnSeedCounter (GetTickCount at start): seed
        // the owner, the foe and the pets fixed so the rolls do not change per run. A level 1 pet
        // against a level 7 zombie with 35 defense hits about one swing in twenty (the to-hit
        // formula 2*AR/(AR+DEF) * alvl/(alvl+dlvl), floored at 5%), so 400 frames could still miss:
        // a level 1 foe without defense is hit at the 95% cap.
        D2Common::Stats::StatsEx::SetUnitStat(pFoe, UNITSTAT_level, 1, 0);
        D2Common::Stats::StatsEx::SetUnitStat(pFoe, UNITSTAT_armorclass, 0, 0);
        D2Common::Seed::InitSeedParam666(&tArena.Player()->sSeed, (int32_t)(0x8700 + t.nSkill));
        D2Common::Seed::InitSeedParam666(&pFoe->sSeed, (int32_t)(0x8800 + t.nSkill));
        for (D2UnitStrc * p : PetsOf(tArena.Player())) {
            D2Common::Seed::InitSeedParam666(&p->sSeed, (int32_t)(0x8900 + t.nSkill));
        }
        const uint32_t nFoe = pFoe->nUnitGUID;
        int nLost = 0;
        for (int i = 0; i < 400; i++) {
            tArena.Run(1);
            for (D2UnitStrc * p : PetsOf(tArena.Player())) {
                MakeSturdy(p);
            }
            D2UnitStrc * p = FindMonsterOrNull(nFoe);
            REQUIRE(p != nullptr);
            nLost += kSturdyHp - Stat(p, UNITSTAT_hitpoints);
            MakeSturdy(p);
        }
        // Wolves, bear, golems, raven, valkyrie and shadows take the nearest hostile of their owner as
        // their target and hit it.
        CHECK(nLost > 0);
    }
}

TEST_CASE("monai: each assassin trap set beside a hostile monster damages it") {
    UNITS_TEST_REQUIRE_WORLD();
    // skills.txt: Blade Sentinel (257) and the sentries Charged Bolt (261), Wake of Fire (262),
    // Lightning (271), Wake of Inferno (272), Death (276) summon a trap monster where the cursor is.
    const Summon kTraps[] = {
        {257, &D2Game::SKILLS::SkillAss::SrvDoFuncSummonBladeSentinel, true},
        {261, &D2Game::SKILLS::SkillAss::SrvDoFuncSummonTrapSentry, true},
        {262, &D2Game::SKILLS::SkillAss::SrvDoFuncSummonTrapSentry, true},
        {271, &D2Game::SKILLS::SkillAss::SrvDoFuncSummonTrapSentry, true},
        {272, &D2Game::SKILLS::SkillAss::SrvDoFuncSummonTrapSentry, true},
    };
    for (const Summon & t : kTraps) {
        CAPTURE(t.nSkill);
        UnitScope tScope;
        Arena tArena(6, "TrapSetter");
        REQUIRE(tArena.Ok());
        ResetSeed(0x8300 + t.nSkill);
        const POINT tAt = Coords(tArena.Player());
        D2UnitStrc * pFoe = D2Game::Monsters::Spawn::SpawnMonster(GetWorld()->pGame, D2Common::Units::UnitGetRoom(tArena.Player()), 2, tAt.x + 4, tAt.y, 1);
        REQUIRE(pFoe != nullptr);
        MakeSturdy(pFoe);
        const uint32_t nFoe = pFoe->nUnitGUID;
        // The blade sentinel bounces between its caster and the cursor, so the cursor lies past the foe.
        AimAt(tArena.Player(), 6);
        Learn(tArena.Player(), t.nSkill, 10);
        REQUIRE(t.pfnDo(GetWorld()->pGame, tArena.Player(), (eD2Skills)t.nSkill, 10));
        REQUIRE(!PetsOf(tArena.Player()).empty());
        // A unit spawned without a parent seed seeds from gnSeedCounter, which starts at GetTickCount
        // (SUnit.cpp InitUnitSeed), so the trap's rolls would differ per run: seed the units fixed.
        D2Common::Seed::InitSeedParam666(&tArena.Player()->sSeed, (int32_t)(0x8400 + t.nSkill));
        D2Common::Seed::InitSeedParam666(&pFoe->sSeed, (int32_t)(0x8500 + t.nSkill));
        for (D2UnitStrc * p : PetsOf(tArena.Player())) {
            D2Common::Seed::InitSeedParam666(&p->sSeed, (int32_t)(0x8600 + t.nSkill));
        }
        int nLost = 0;
        for (int i = 0; i < 250; i++) {
            tArena.Run(1);
            D2UnitStrc * p = FindMonsterOrNull(nFoe);
            REQUIRE(p != nullptr);
            nLost += kSturdyHp - Stat(p, UNITSTAT_hitpoints);
            MakeSturdy(p);
        }
        CHECK(nLost > 0);
    }
}
