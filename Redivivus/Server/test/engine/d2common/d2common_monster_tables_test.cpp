// Redivivus' own code, not recovered from any Blizzard binary.
//
// D2Common's monster tables (DataTbls/MonsterTbls.cpp, Monsters/MONSTERS.cpp; cases of
// redivivus_engine_test): monstats.txt, superuniques.txt, hireling.txt, npc.txt and the
// treasure-class lookups, checked against the vanilla 1.13c/1.14d rows, plus the table-free
// monster helpers (direction tables, merc types, death modes).
#include "Source/globals/globals.h"
#include "Source/D2Common/D2Common.h"
#include "Source/D2Common/D2UnitStrc.h"
#include "Source/D2Common/Items/Items.h"
#include "Source/D2Common/DataTbls/MonsterTbls.h"
#include "Source/D2Common/DataTbls/MonsterTbls.inline.h"
#include "Source/D2Common/Monsters/MONSTERS.h"
#include "Source/D2Common/Monsters/MONSTERS.inline.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <string.h>

namespace MonTbls = D2Common::DATATBLS::MonsterTbls;
namespace Mon = D2Common::Monsters::MONSTERS;

namespace {

// monstats.txt hcIdx (row) of the monsters used here (1.13c/1.14d).
const int kSkeleton = 0;     // skeleton1
const int kZombie = 7;       // zombie1
const int kFallen = 19;      // fallen1, then fallen2..fallen5 at 20..23
const int kSandLeaper = 78;  // sandleaper1, then sandleaper2..5 at 79..82
const int kAkara = 148;
const int kAndariel = 156;
const int kDuriel = 211;
const int kMephisto = 242;
const int kDiablo = 243;
const int kRogueHire = 271;
const int kAct2Hire = 338;
const int kAct3Hire = 359;
const int kBaal = 544;
const int kAct5Hire1 = 560;
const int kAct5Hire2 = 561;

D2UnitStrc MakeMonster(int nClassId) {
    D2UnitStrc u;
    memset(&u, 0, sizeof(u));
    u.eUnitType = UNIT_MONSTER;
    u.nClassId = nClassId;
    return u;
}

}  // namespace

TEST_CASE("d2common: monster direction tables round 64 directions to 16, 8 and back") {
    for (int d = 0; d < 64; ++d) {
        CAPTURE(d);
        // 64 directions to 16: nearest sixteenth, 62 and 63 wrap to 0.
        CHECK(Mon::GetGfxOffsetTable1((uint8_t)d) == (((d + 2) >> 2) & 15));
        // 64 directions to 8: nearest eighth, 60..63 wrap to 0.
        CHECK(Mon::GetGfxOffsetTable2((uint8_t)d) == (((d + 4) >> 3) & 7));
    }
    // 8 directions back to 64: the middle of each eighth.
    for (int i = 0; i < 8; ++i) {
        CHECK(Mon::GetGfxOffsetTable3((uint8_t)i) == i * 8 + 4);
    }
}

// GetMercType: monstats rows roguehire 271, act2hire 338, act3hire 359, act5hire1/2 560/561.
TEST_CASE("d2common: the four hireling classes are told apart without the tables") {
    D2UnitStrc u = MakeMonster(kRogueHire);
    CHECK(Mon::GetMercType(&u) == 1);
    u.nClassId = kAct2Hire;
    CHECK(Mon::GetMercType(&u) == 2);
    u.nClassId = kAct3Hire;
    CHECK(Mon::GetMercType(&u) == 3);
    u.nClassId = kAct5Hire1;
    CHECK(Mon::GetMercType(&u) == 4);
    u.nClassId = kAct5Hire2;
    CHECK(Mon::GetMercType(&u) == 4);
    u.nClassId = kAndariel;
    CHECK(Mon::GetMercType(&u) == 0);
    u.eUnitType = UNIT_PLAYER;
    u.nClassId = kRogueHire;
    CHECK(Mon::GetMercType(&u) == 0);
    CHECK(Mon::GetMercType(nullptr) == 0);
}

TEST_CASE("d2common: a monster is dead in its death and dead modes") {
    D2UnitStrc u = MakeMonster(kZombie);
    // MonMode.txt: 0 DT (death), 12 DD (dead).
    for (int nMode = 0; nMode < 16; ++nMode) {
        u.eAnimMode.field_1c = nMode;
        CAPTURE(nMode);
        CHECK(Mon::CheckIfMonsterIsDead(&u) == (nMode == 0 || nMode == 12));
    }
    u.eUnitType = UNIT_PLAYER;
    u.eAnimMode.field_1c = 0;
    CHECK(Mon::CheckIfMonsterIsDead(&u) == 0);
    CHECK(Mon::CheckIfMonsterIsDead(nullptr) == 0);
}

// monstats.txt, columns Level / Level(N) / Level(H) (1.13c/1.14d).
TEST_CASE("d2common: the act bosses' monster levels per difficulty") {
    ENGINE_TEST_REQUIRE_DATA();
    struct Row {
        int nId;
        short aLevel[3];
    };
    const Row aRows[] = {
        { kAndariel, { 12, 49, 75 } },
        { kDuriel, { 22, 55, 88 } },
        { kMephisto, { 26, 59, 87 } },
        { kDiablo, { 40, 62, 94 } },
        { kBaal, { 60, 75, 99 } },
    };
    for (size_t i = 0; i < sizeof(aRows) / sizeof(aRows[0]); ++i) {
        D2MonStatsTxt * p = MonTbls::MonStatsGetLine(aRows[i].nId);
        REQUIRE(p != nullptr);
        CAPTURE(aRows[i].nId);
        CHECK(p->Id == aRows[i].nId);
        for (int d = 0; d < 3; ++d) {
            CHECK(p->aLevel[d] == aRows[i].aLevel[d]);
        }
    }
    CHECK(MonTbls::MonStatsGetLine(-1) == nullptr);
    CHECK(MonTbls::MonStatsGetLine(D2Common::ITEMS::Items::sgptDataTable->nTxtMonStatsSize) == nullptr);
}

// monstats.txt baseid / NextInClass: fallen1..fallen5 are rows 19..23 of one class.
TEST_CASE("d2common: a monster class chains its variants by difficulty") {
    ENGINE_TEST_REQUIRE_DATA();
    for (int i = 0; i < 5; ++i) {
        D2MonStatsTxt * p = MonTbls::MonStatsGetLine(kFallen + i);
        REQUIRE(p != nullptr);
        CHECK(p->BaseId == kFallen);
        if (i < 4) {
            CHECK(p->NextInClass == kFallen + i + 1);
        }
    }
    CHECK(Mon::GetMonsterClassByDifficulty(kFallen, 0) == kFallen);
    CHECK(Mon::GetMonsterClassByDifficulty(kFallen, 1) == kFallen + 1);
    CHECK(Mon::GetMonsterClassByDifficulty(kFallen, 2) == kFallen + 2);
    CHECK(Mon::GetMonsterClassByDifficulty(kFallen + 2, 0) == kFallen);
    CHECK(Mon::GetMonsterClassByDifficulty(-1, 0) == -1);

    // Every row's monstats2 line exists (monstats.txt MonStatsEx).
    CHECK(MonTbls::MonStatsGetMonStats2(kZombie) != nullptr);
    CHECK(MonTbls::MonStatsGetMonStats2(-1) == nullptr);
}

// monstats.txt flags: demon (fallen, Andariel), lUndead/hUndead (skeleton, zombie), boss
// (Andariel), npc (Akara).
TEST_CASE("d2common: monster flags for demons, undead, bosses and townsfolk") {
    ENGINE_TEST_REQUIRE_DATA();
    D2UnitStrc zombie = MakeMonster(kZombie);
    D2UnitStrc skeleton = MakeMonster(kSkeleton);
    D2UnitStrc fallen = MakeMonster(kFallen);
    D2UnitStrc andy = MakeMonster(kAndariel);
    D2UnitStrc akara = MakeMonster(kAkara);
    CHECK(Mon::IsMonsterUndead(&zombie) == 1);
    CHECK(Mon::IsMonsterUndead(&skeleton) == 1);
    CHECK(Mon::IsMonsterUndead(&fallen) == 0);
    CHECK(Mon::IsDemon(&fallen) == 1);
    CHECK(Mon::IsDemon(&andy) == 1);
    CHECK(Mon::IsDemon(&zombie) == 0);
    CHECK(Mon::UnitIsMarkedBoss(nullptr, &andy) != 0);
    CHECK(Mon::UnitIsMarkedBoss(nullptr, &zombie) == 0);
    CHECK(Mon::UnitIsMarkedBoss(MonTbls::MonStatsGetLine(kAndariel), &zombie) != 0);
    CHECK(Mon::CanBeInTown(&akara) == 1);
    CHECK(Mon::CanBeInTown(&andy) == 0);
    zombie.eUnitFlags = (eD2UnitFlags)0x80000000u;   // a revived monster may enter town
    CHECK(Mon::CanBeInTown(&zombie) == 1);
    zombie.eUnitFlags = (eD2UnitFlags)0;

    // Out-of-range classes and non-monsters have no flags.
    D2UnitStrc bad = MakeMonster(-5);
    CHECK(Mon::IsMonsterUndead(&bad) == 0);
    CHECK(Mon::IsDemon(&bad) == 0);
    CHECK(Mon::CanBeInTown(&bad) == 0);
    D2UnitStrc player = MakeMonster(kZombie);
    player.eUnitType = UNIT_PLAYER;
    CHECK(Mon::IsMonsterUndead(&player) == 0);
    CHECK(Mon::IsDemon(&player) == 0);
    CHECK(Mon::CanBeInTown(&player) == 0);
    CHECK(Mon::UnitIsMarkedBoss(nullptr, &player) == 0);
}

// IsSandLeaper compares the base class with sandleaper1 (row 78), whose variants are 78..82.
TEST_CASE("d2common: every sand leaper variant counts as a sand leaper") {
    ENGINE_TEST_REQUIRE_DATA();
    for (int i = 0; i < 5; ++i) {
        D2UnitStrc u = MakeMonster(kSandLeaper + i);
        CAPTURE(i);
        CHECK(Mon::IsSandLeaper(&u, 0) == 1);
        CHECK(Mon::IsSandLeaper(&u, 1) == 0);
    }
    D2UnitStrc z = MakeMonster(kZombie);
    CHECK(Mon::IsSandLeaper(&z, 0) == 0);
}

// superuniques.txt rows and their Class (monstats row): 10 Radament (radament, 229),
// 18 The Summoner (summoner, 250), 5 Griswold (griswold, 365), 20 The Smith (smith, 402).
TEST_CASE("d2common: superunique rows name their monster class") {
    ENGINE_TEST_REQUIRE_DATA();
    struct Row {
        int nRow;
        int nClass;
    };
    const Row aRows[] = { { 10, 229 }, { 18, 250 }, { 5, 365 }, { 20, 402 } };
    for (size_t i = 0; i < sizeof(aRows) / sizeof(aRows[0]); ++i) {
        D2SuperUniquesTxt * p = MonTbls::SuperUniquesGetLine(aRows[i].nRow);
        REQUIRE(p != nullptr);
        CAPTURE(aRows[i].nRow);
        CHECK(p->Superunique == aRows[i].nRow);
        CHECK(p->Class == aRows[i].nClass);
    }
    const int nCount = MonTbls::GetSuperUniquesTxtCount();
    CHECK(nCount > 20);
    CHECK(MonTbls::SuperUniquesGetLine(nCount) == nullptr);
    CHECK(MonTbls::SuperUniquesGetLine(nCount - 1) != nullptr);

    // MapSuperUniqueId offsets type 2 by the monstats count and type 0 by both counts.
    const int nMonStats = D2Common::ITEMS::Items::sgptDataTable->nTxtMonStatsSize;
    CHECK(MonTbls::MapSuperUniqueId(2, 5) == 5 + nMonStats);
    CHECK(MonTbls::MapSuperUniqueId(0, 5) == 5 + nMonStats + nCount);
    CHECK(MonTbls::MapSuperUniqueId(1, 5) == 5);
}

TEST_CASE("d2common: hireling, npc and sound rows are found by their keys") {
    ENGINE_TEST_REQUIRE_DATA();
    // hireling.txt: expansion rows carry version 100; the rogues are class roguehire.
    D2HirelingTxt * pRogue = MonTbls::GetHirelingEntryByClassId(TRUE, kRogueHire, nullptr);
    REQUIRE(pRogue != nullptr);
    CHECK(pRogue->classId == kRogueHire);
    CHECK(pRogue->version == 100);
    CHECK(pRogue->act == 1);
    D2HirelingTxt * pNext = MonTbls::GetHirelingEntryByClassId(TRUE, kRogueHire, pRogue);
    if (pNext) {
        CHECK(pNext > pRogue);
        CHECK(pNext->classId == kRogueHire);
    }
    D2HirelingTxt * pClassic = MonTbls::GetHirelingEntryByClassId(FALSE, kRogueHire, nullptr);
    REQUIRE(pClassic != nullptr);
    CHECK(pClassic->version == 0);
    CHECK(MonTbls::GetHirelingEntryByClassId(TRUE, kAndariel, nullptr) == nullptr);

    // GetHirelingText: the highest row of that id at or below the level.
    D2HirelingTxt * pByLevel = MonTbls::GetHirelingText(TRUE, pRogue->id, 50);
    REQUIRE(pByLevel != nullptr);
    // The txt structs are packed: fields are copied before CHECK takes them by reference.
    const int nRogueId = pRogue->id;
    const int nRogueLevel = pRogue->level;
    const int nFoundLevel = pByLevel->level;
    CHECK(pByLevel->id == nRogueId);
    CHECK(nFoundLevel <= 50);
    CHECK(nFoundLevel >= nRogueLevel);
    CHECK(MonTbls::GetHirelingText(TRUE, 0x100, 1) == nullptr);

    // npc.txt is keyed by the vendor's monstats row.
    D2NpcTxt * pNpc = MonTbls::NpcGetLine(kAkara);
    REQUIRE(pNpc != nullptr);
    CHECK(pNpc->npc == kAkara);
    CHECK(MonTbls::NpcGetLine(kAndariel) == nullptr);

    CHECK(MonTbls::TxtGetMonSoundsLine(-1) == nullptr);
    CHECK(MonTbls::GetMonSoundsTxtRecord(D2Common::ITEMS::Items::sgptDataTable->nTxtMonStatsSize) == nullptr);
}

// treasureclassex.txt has a row per act boss ("Andariel", "Duriel", ...).
TEST_CASE("d2common: treasure classes are found by name") {
    ENGINE_TEST_REQUIRE_DATA();
    char szAndariel[] = "Andariel";
    char szBaal[] = "Baal";
    char szNone[] = "No Such Treasure Class";
    D2ParsedTreasureClassStrc * pAndy = MonTbls::TcFindTreasureClassByName(szAndariel);
    D2ParsedTreasureClassStrc * pBaal = MonTbls::TcFindTreasureClassByName(szBaal);
    CHECK(pAndy != nullptr);
    CHECK(pBaal != nullptr);
    CHECK(pAndy != pBaal);
    CHECK(MonTbls::TcFindTreasureClassByName(szNone) == nullptr);
    CHECK(MonTbls::TcGetParsedTreasureClassByLevel(0, 1) == nullptr);
}
