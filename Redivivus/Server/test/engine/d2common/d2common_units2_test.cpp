// Redivivus' own code, not recovered from any Blizzard binary.
//
// More D2Common unit helpers (Units/Units.cpp), beside d2common_units_test.cpp: the player data
// and its skill slots, frame counters and action frames, anim modes and speeds, and the combat
// getters (defense, attack rating, block, melee range, hit class, life, healing cost) on units
// built here. Expected values are vanilla 1.13c/1.14d charstats.txt, monstats(2).txt,
// objects.txt and missiles.txt columns, or the decompiled code worked by hand.
#include "Source/globals/globals.h"
#include "Source/D2Common/D2Common.h"
#include "Source/D2Common/D2UnitStrc.h"
#include "Source/D2Common/D2SkillStrc.h"
#include "Source/D2Common/D2SkillsTxt.h"
#include "Source/D2Common/D2DynamicPathStrc.h"
#include "Source/D2Common/Unit.h"
#include "Source/D2Common/DataTbls/ObjectTbls.h"
#include "Source/D2Common/DataTbls/ItemStats.h"
#include "Source/D2Common/Skills/Skills.h"
#include "Source/D2Common/Stats/StatsEx.h"
#include "Source/D2Common/Units/Units.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <stdlib.h>
#include <string.h>

namespace Units = D2Common::Units;
namespace SK = D2Common::Skills;
namespace SE = D2Common::Stats::StatsEx;
namespace IS = D2Common::DATATBLS::ItemStats;

namespace {

// A unit of any type with everything it may point to: a dynamic path for players, monsters and
// missiles and a static one otherwise, player data, object data with an objects.txt line of its
// own, and an anim data record. Everything is zeroed.
struct TestUnit {
    D2UnitStrc u;
    D2DynamicPathStrc dyn;
    D2StaticPathStrc stat;
    D2UnitDataPlayerStrc player;
    D2UnitDataObjectStrc obj;
    D2ObjectsTxt objTxt;
    D2AnimDataRecordStrc anim;
};

TestUnit * MakeUnit(eD2UnitType eType, int nClass) {
    TestUnit * t = (TestUnit *)calloc(1, sizeof(TestUnit));
    t->u.eUnitType = eType;
    t->u.nClassId = nClass;
    t->u.nUnitGUID = 1;
    if (eType == UNIT_PLAYER || eType == UNIT_MONSTER || eType == UNIT_MISSILE) {
        t->u.pPath.pDynamicPath = &t->dyn;
        t->dyn.pOwner = &t->u;
    } else {
        t->u.pPath.pStaticPath = &t->stat;
    }
    if (eType == UNIT_PLAYER) {
        t->u.pUnitData.pUnitDataPlayer = &t->player;
    }
    if (eType == UNIT_OBJECT) {
        t->u.pUnitData.pUnitDataObject = &t->obj;
        t->obj.pTxtObjectsLine = &t->objTxt;
    }
    return t;
}

// The same with a root stat list and an empty skill list (these need the tables).
TestUnit * MakeStatUnit(eD2UnitType eType, int nClass) {
    TestUnit * t = MakeUnit(eType, nClass);
    SE::AllocStatListEx(&t->u, 0, nullptr, nullptr);
    t->u.pSkillsList = SK::CreateSkillsList(nullptr);
    return t;
}

void FreeStatUnit(TestUnit * t) {
    SK::FreeSkillList(&t->u);
    SE::FreeStatListMemory(&t->u);
    free(t);
}

void SetMode(TestUnit * t, int nMode) {
    t->u.eAnimMode.field_1c = nMode;
}

int32_t Stat(TestUnit * t, eD2UnitStat eStat) {
    return SE::StatsGetCurrentStat(&t->u, eStat, 0);
}

constexpr int kAmazon = 0;
constexpr int kSorceress = 1;
constexpr int kPaladin = 3;
constexpr int kBarbarian = 4;

}  // namespace

// ---------------------------------------------------------------------------------------
// Player data: no tables.
// ---------------------------------------------------------------------------------------

TEST_CASE("d2common: player name, portal flags and weapon guid live in the player data") {
    TestUnit * pl = MakeUnit(UNIT_PLAYER, kSorceress);
    char szName[] = "Tyrael";
    Units::SetNameInPlayerData(&pl->u, szName);
    CHECK(strcmp(Units::GetPlayerName(&pl->u), "Tyrael") == 0);
    CHECK(Units::GetPlayerName(&pl->u) == pl->player.szCharName);
    CHECK(Units::GetPlayerData(&pl->u) == &pl->player);
    Units::SetPlayerPortalFlags(&pl->u, 0x15);
    CHECK(Units::GetPlayerPortalFlags(&pl->u) == 0x15);
    int32_t nFlags = pl->player.nPortalFlags;
    CHECK(nFlags == 0x15);
    // SetWeaponGUID takes the item's guid, or 0 for none.
    TestUnit * it = MakeUnit(UNIT_ITEM, 0);
    it->u.nUnitGUID = 0x4242;
    Units::SetWeaponGUID(&pl->u, &it->u);
    CHECK(Units::GetWeaponGUID(&pl->u) == 0x4242);
    Units::SetWeaponGUID(&pl->u, nullptr);
    CHECK(Units::GetWeaponGUID(&pl->u) == 0);
    // Not a player: ignored.
    TestUnit * mo = MakeUnit(UNIT_MONSTER, 0);
    Units::SetWeaponGUID(&mo->u, &it->u);
    Units::SetWeaponGUID(nullptr, &it->u);
    free(pl);
    free(it);
    free(mo);
}

TEST_CASE("d2common: the switch skills swap in and reset the hands") {
    TestUnit * pl = MakeUnit(UNIT_PLAYER, kSorceress);
    eD2Skills eSkill = 0;
    int nOwner = 0;
    Units::SetShiftLeftSkillData(&pl->u, SKILL_FireBolt, 7);
    Units::SetShiftRightSkillData(&pl->u, SKILL_Teleport, -1);
    Units::GetShiftLeftSkillData(&pl->u, &eSkill, &nOwner);
    CHECK(eSkill == SKILL_FireBolt);
    CHECK(nOwner == 7);
    Units::GetShiftRightSkillData(&pl->u, &eSkill, &nOwner);
    CHECK(eSkill == SKILL_Teleport);
    CHECK(nOwner == -1);
    pl->player.eLeftSkillId = SKILL_IceBolt;
    pl->player.nLeftSkillOwnerGUID = 3;
    pl->player.eRightSkillId = SKILL_FrozenArmor;
    pl->player.nRightSkillOwnerGUID = 4;
    Units::GetLeftSkillData(&pl->u, &eSkill, &nOwner);
    CHECK(eSkill == SKILL_IceBolt);
    CHECK(nOwner == 3);
    Units::GetRightSkillData(&pl->u, &eSkill, &nOwner);
    CHECK(eSkill == SKILL_FrozenArmor);
    CHECK(nOwner == 4);
    // Taking the switch skills hands them out and puts Attack (no owner) in the hand.
    pl->player.nWeaponGUID = 9;
    Units::GetSwitchLeftSkillDataResetLeftSkill(&pl->u, &eSkill, &nOwner);
    CHECK(eSkill == SKILL_FireBolt);
    CHECK(nOwner == 7);
    eD2Skills eLeft = pl->player.eLeftSkillId;
    int32_t nLeftOwner = pl->player.nLeftSkillOwnerGUID;
    int32_t nWeapon = pl->player.nWeaponGUID;
    CHECK(eLeft == SKILL_Attack);
    CHECK(nLeftOwner == -1);
    CHECK(nWeapon == -1);
    Units::GetSwitchRightSkillDataResetRightSkill(&pl->u, &eSkill, &nOwner);
    CHECK(eSkill == SKILL_Teleport);
    CHECK(nOwner == -1);
    eD2Skills eRight = pl->player.eRightSkillId;
    int32_t nRightOwner = pl->player.nRightSkillOwnerGUID;
    eD2Skills eAux = pl->player.eUnknownSkill;
    CHECK(eRight == SKILL_Attack);
    CHECK(nRightOwner == -1);
    CHECK(eAux == SKILL_Attack);
    // Anything but a player reads Attack with no owner, and writes nothing.
    TestUnit * mo = MakeUnit(UNIT_MONSTER, 0);
    typedef void(__stdcall * GetFn)(D2UnitStrc *, eD2Skills *, int *);
    const GetFn aGet[6] = { Units::GetLeftSkillData, Units::GetRightSkillData,
                            Units::GetShiftLeftSkillData, Units::GetShiftRightSkillData,
                            Units::GetSwitchLeftSkillDataResetLeftSkill,
                            Units::GetSwitchRightSkillDataResetRightSkill };
    for (int i = 0; i < 6; ++i) {
        eSkill = SKILL_FireBolt;
        nOwner = 5;
        aGet[i](&mo->u, &eSkill, &nOwner);
        CAPTURE(i);
        CHECK(eSkill == SKILL_Attack);
        CHECK(nOwner == -1);
        eSkill = SKILL_FireBolt;
        aGet[i](nullptr, &eSkill, &nOwner);
        CHECK(eSkill == SKILL_Attack);
    }
    Units::SetShiftLeftSkillData(&mo->u, SKILL_FireBolt, 1);
    Units::SetShiftRightSkillData(nullptr, SKILL_FireBolt, 1);
    free(pl);
    free(mo);
}

TEST_CASE("d2common: the player data copies the hands' skills and owners") {
    TestUnit * pl = MakeUnit(UNIT_PLAYER, kSorceress);
    pl->u.pSkillsList = SK::CreateSkillsList(nullptr);
    D2SkillsTxt aTxt[2];
    memset(aTxt, 0, sizeof(aTxt));
    aTxt[0].skill = SKILL_FireBolt;
    aTxt[1].skill = SKILL_Teleport;
    D2SkillStrc aSkill[2];
    memset(aSkill, 0, sizeof(aSkill));
    aSkill[0].pRecord = &aTxt[0];
    aSkill[0].nOwnerGUID = -1;
    aSkill[1].pRecord = &aTxt[1];
    aSkill[1].nOwnerGUID = 77;
    pl->u.pSkillsList->pLeftSkill = &aSkill[0];
    pl->u.pSkillsList->pRightSkill = &aSkill[1];
    CHECK(Units::GetLeftSkill(&pl->u) == &aSkill[0]);
    CHECK(Units::GetRightSkill(&pl->u) == &aSkill[1]);
    Units::SetCurrentSkill(&pl->u, &aSkill[1]);
    CHECK(Units::GetCurrentSkill(&pl->u) == &aSkill[1]);
    CHECK(Units::GetFirstSkill(&pl->u) == nullptr);
    Units::InitLeftSkill(&pl->u);
    Units::InitRightSkill(&pl->u);
    eD2Skills eSkill = 0;
    int nOwner = 0;
    Units::GetLeftSkillData(&pl->u, &eSkill, &nOwner);
    CHECK(eSkill == SKILL_FireBolt);
    CHECK(nOwner == -1);
    Units::GetRightSkillData(&pl->u, &eSkill, &nOwner);
    CHECK(eSkill == SKILL_Teleport);
    CHECK(nOwner == 77);
    Units::InitSwitchLeftSkill(&pl->u);
    Units::InitSwitchRightSkill(&pl->u);
    Units::GetShiftLeftSkillData(&pl->u, &eSkill, &nOwner);
    CHECK(eSkill == SKILL_FireBolt);
    Units::GetShiftRightSkillData(&pl->u, &eSkill, &nOwner);
    CHECK(eSkill == SKILL_Teleport);
    CHECK(nOwner == 77);
    // Not a player: nothing to copy into.
    TestUnit * mo = MakeUnit(UNIT_MONSTER, 0);
    Units::InitLeftSkill(&mo->u);
    Units::InitRightSkill(&mo->u);
    Units::InitSwitchLeftSkill(nullptr);
    Units::InitSwitchRightSkill(&mo->u);
    pl->u.pSkillsList->pLeftSkill = nullptr;
    pl->u.pSkillsList->pRightSkill = nullptr;
    pl->u.pSkillsList->pCurrentSkill = nullptr;
    SK::FreeSkillList(&pl->u);
    free(pl);
    free(mo);
}

// ---------------------------------------------------------------------------------------
// Frames: no tables.
// ---------------------------------------------------------------------------------------

TEST_CASE("d2common: frame counters advance by the anim speed and wrap at the frame count") {
    TestUnit * mo = MakeUnit(UNIT_MONSTER, 0);
    // UpdateFrame (00190533): add the speed, subtract the count once past it.
    mo->u.nFrameCount = 10 << 8;
    mo->u.nAnimSpeed = 0x180;
    mo->u.nGfxCurrentFrame = 8 << 8;
    Units::UpdateFrame(&mo->u);
    int32_t nCur = mo->u.nGfxCurrentFrame;
    CHECK(nCur == (8 << 8) + 0x180);
    Units::UpdateFrame(&mo->u);
    nCur = mo->u.nGfxCurrentFrame;
    CHECK(nCur == (8 << 8) + 0x300 - (10 << 8));
    // IsAtEndOfFrameCycle: the next step reaches the count; with a sequence, the count ran out.
    mo->u.nGfxCurrentFrame = (10 << 8) - 0x180;
    CHECK(Units::IsAtEndOfFrameCycle(&mo->u) == 1);
    mo->u.nGfxCurrentFrame = (10 << 8) - 0x181;
    CHECK(Units::IsAtEndOfFrameCycle(&mo->u) == 0);
    mo->u.pAnimSeq = (D2MonSeqTxt *)&mo->stat;
    CHECK(Units::IsAtEndOfFrameCycle(&mo->u) == 0);
    mo->u.nFrameCount = 0;
    CHECK(Units::IsAtEndOfFrameCycle(&mo->u) == 1);
    mo->u.pAnimSeq = nullptr;
    // SetFrameNonRate (0019054d): past the fail frame, jump by (rate - fail) frames.
    mo->u.nGfxCurrentFrame = 0;
    mo->u.nAnimSpeed = 0x100;
    Units::SetFrameNonRate(&mo->u, 6, 4);
    nCur = mo->u.nGfxCurrentFrame;
    CHECK(nCur == 0x100);
    mo->u.nGfxCurrentFrame = 3 << 8;
    Units::SetFrameNonRate(&mo->u, 6, 4);
    nCur = mo->u.nGfxCurrentFrame;
    CHECK(nCur == (4 << 8) + (2 << 8));
    // SetSequenceFrame keeps the fraction and sets the whole frame.
    mo->u.nSeqFrame = (3 << 8) | 0x42;
    Units::SetSequenceFrame(&mo->u, 9);
    int32_t nSeq = mo->u.nSeqFrame;
    CHECK(nSeq == ((9 << 8) | 0x42));
    free(mo);
}

TEST_CASE("d2common: frame metrics, shifted or raw, and objects' frame counts per mode") {
    TestUnit * mo = MakeUnit(UNIT_MONSTER, 0);
    mo->u.nGfxCurrentFrame = 0x345;
    mo->u.nFrameCount = 0x1200;
    int nCur = -1;
    int nCount = -1;
    Units::GetShiftedFrameMetrics(&mo->u, &nCur, &nCount);
    CHECK(nCur == 3);
    CHECK(nCount == 0x12);
    Units::GetFrameMetrics(&mo->u, &nCur, &nCount);
    CHECK(nCur == 0x345);
    CHECK(nCount == 0x1200);
    Units::GetFrameMetrics(nullptr, &nCur, &nCount);
    CHECK(nCur == 0);
    CHECK(nCount == 0);
    // An object reads its frame count from its objects.txt line for its mode.
    TestUnit * ob = MakeUnit(UNIT_OBJECT, 0);
    ob->objTxt.FrameCnt[2] = 0x1500;
    ob->u.nGfxCurrentFrame = 0x234;
    SetMode(ob, 2);
    Units::GetShiftedFrameMetrics(&ob->u, &nCur, &nCount);
    CHECK(nCur == 2);
    CHECK(nCount == 0x1500);
    Units::GetFrameMetrics(&ob->u, &nCur, &nCount);
    CHECK(nCur == 0x234);
    CHECK(nCount == 0x1500);
    free(mo);
    free(ob);
}

TEST_CASE("d2common: action frames come from the anim data's frame flags") {
    TestUnit * pl = MakeUnit(UNIT_PLAYER, kAmazon);
    Units::SetAnimActionFrame(&pl->u, 3);   // no anim data: nothing
    CHECK(pl->u.nActionFrame == 0);
    Units::SetAnimActionFrame(nullptr, 3);
    pl->u.pAnimData = &pl->anim;
    for (int i = 1; i <= 4; ++i) {
        pl->anim.pFrameFlags[i * 10] = (uint8_t)i;
    }
    pl->anim.pFrameFlags[60] = 7;
    for (int i = 1; i <= 4; ++i) {
        pl->u.nActionFrame = 0;
        Units::SetAnimActionFrame(&pl->u, i * 10);
        CAPTURE(i);
        CHECK(pl->u.nActionFrame == i);
    }
    pl->u.nActionFrame = 9;
    Units::SetAnimActionFrame(&pl->u, 60);   // not an action value: kept
    CHECK(pl->u.nActionFrame == 9);
    Units::SetAnimActionFrame(&pl->u, 0x90);   // past the 144 flags
    CHECK(pl->u.nActionFrame == 9);
    // GetEventFrameInfo reads the same flags outside a sequence.
    SetMode(pl, 1);
    CHECK(Units::GetEventFrameInfo(&pl->u, 20) == 2);
    CHECK(Units::GetEventFrameInfo(&pl->u, 60) == 7);
    CHECK(Units::GetEventFrameInfo(&pl->u, 0x90) == 0);
    TestUnit * it = MakeUnit(UNIT_ITEM, 0);
    it->u.pAnimData = &pl->anim;
    CHECK(Units::GetEventFrameInfo(&it->u, 40) == 4);
    free(pl);
    free(it);
}

TEST_CASE("d2common: AdvanceAnimFrame steps, wraps and picks up the action frames crossed") {
    // A monster outside a sequence: frame bonus 0 (GetFrameBonus is for players).
    TestUnit * mo = MakeUnit(UNIT_MONSTER, 0);
    mo->u.pAnimData = &mo->anim;
    mo->anim.pFrameFlags[2] = 1;
    mo->anim.pFrameFlags[5] = 3;
    mo->u.nFrameCount = 6 << 8;
    mo->u.nAnimSpeed = 0x100;
    mo->u.nGfxCurrentFrame = 0;
    mo->u.nActionFrame = 9;
    Units::AdvanceAnimFrame(&mo->u);
    int32_t nCur = mo->u.nGfxCurrentFrame;
    CHECK(nCur == 0x100);
    CHECK(mo->u.nActionFrame == 0);
    Units::AdvanceAnimFrame(&mo->u);   // frame 2: an attack frame
    CHECK(mo->u.nActionFrame == 1);
    // From 2 by 4.5 frames: crosses frame 5 (3) and wraps at 6 to 0.5, with no frame bonus.
    mo->u.nAnimSpeed = 0x480;
    Units::AdvanceAnimFrame(&mo->u);
    nCur = mo->u.nGfxCurrentFrame;
    CHECK(nCur == 0x80);
    CHECK(mo->u.nActionFrame == 3);
    // Within the cycle, a step that crosses no flagged frame clears the action frame.
    Units::AdvanceAnimFrame(&mo->u);
    nCur = mo->u.nGfxCurrentFrame;
    CHECK(nCur == 0x500);
    CHECK(mo->u.nActionFrame == 3);   // frames 1..5 cross frame 5 again
    mo->u.nGfxCurrentFrame = 0;
    mo->u.nAnimSpeed = 0x80;
    Units::AdvanceAnimFrame(&mo->u);
    CHECK(mo->u.nActionFrame == 0);
    free(mo);
}

TEST_CASE("d2common: an item's anim mode sets its drop and ground frames") {
    // InitAnimMode (0018f4a4) for items: mode 3 (on the ground) is still at frame 16 of 17,
    // mode 5 (dropping) plays at full speed.
    TestUnit * it = MakeUnit(UNIT_ITEM, 0);
    SetMode(it, 3);
    CHECK(Units::InitAnimMode(&it->u) == 1);
    int32_t nCount = it->u.nFrameCount;
    int32_t nCur = it->u.nGfxCurrentFrame;
    CHECK(it->u.nAnimSpeed == 0);
    CHECK(nCount == 0x1100);
    CHECK(nCur == 0x1000);
    SetMode(it, 5);
    it->u.nActionFrame = 2;
    CHECK(Units::InitAnimMode(&it->u) == 1);
    CHECK(it->u.nAnimSpeed == 0x100);
    CHECK(it->u.nActionFrame == 0);
    // Other item modes leave the counters alone.
    SetMode(it, 0);
    it->u.nAnimSpeed = 7;
    CHECK(Units::InitAnimMode(&it->u) == 1);
    CHECK(it->u.nAnimSpeed == 7);
    free(it);
}

TEST_CASE("d2common: the frame bonus is for bare-handed amazons and sorceresses attacking") {
    // GetFrameBonus (0018f770): gaClassWeaponFrameBonus[weapon anim class * 7 + class]; without
    // an inventory the anim class is 0 (hand to hand), whose row is 1, 1, 0, 0, 0, 0, 0.
    TestUnit * pl = MakeUnit(UNIT_PLAYER, kAmazon);
    const uint32_t aHth[7] = { 1, 1, 0, 0, 0, 0, 0 };
    for (int nClass = 0; nClass < 7; ++nClass) {
        pl->u.nClassId = nClass;
        CAPTURE(nClass);
        SetMode(pl, 7);   // A1
        CHECK(Units::GetFrameBonus(&pl->u) == aHth[nClass]);
        SetMode(pl, 8);   // A2
        CHECK(Units::GetFrameBonus(&pl->u) == aHth[nClass]);
        SetMode(pl, 1);
        CHECK(Units::GetFrameBonus(&pl->u) == 0);
    }
    // S3/S4 count only for a class that dual wields; the barbarian's hand-to-hand entry is 0.
    pl->u.nClassId = kSorceress;
    SetMode(pl, 15);
    CHECK(Units::GetFrameBonus(&pl->u) == 0);
    TestUnit * mo = MakeUnit(UNIT_MONSTER, 0);
    SetMode(mo, 7);
    CHECK(Units::GetFrameBonus(&mo->u) == 0);
    // No weapon without an inventory: hit class 1 for a player, weapon class 0.
    CHECK(Units::GetHitClassForPlayerOrMonster(&pl->u) == 1);
    CHECK(Units::GetWeaponClass(&pl->u) == 0);
    CHECK(Units::GetHitClassForPlayerOrMonster(nullptr) == 0);
    TestUnit * it = MakeUnit(UNIT_ITEM, 0);
    CHECK(Units::GetHitClassForPlayerOrMonster(&it->u) == 0);
    CHECK(Units::GetEquippedWeapon(&mo->u) == nullptr);
    CHECK(Units::GetEquippedWeapon(&pl->u) == nullptr);
    CHECK(Units::GetWeaponBySkill(&pl->u, 0) == nullptr);
    Units::UpdateDualWieldStats(&pl->u, 0);   // a sorceress: nothing to do
    free(pl);
    free(mo);
    free(it);
}

TEST_CASE("d2common: sequence mode, direction and moving checks") {
    TestUnit * pl = MakeUnit(UNIT_PLAYER, kSorceress);
    // With an animation sequence the mode read and written is the sequence's.
    pl->u.pAnimSeq = (D2MonSeqTxt *)&pl->stat;
    SetMode(pl, 1);
    Units::SetAnimOrSeqMode(&pl->u, 6);
    uint32_t nSeqMode = pl->u.nSeqMode;
    CHECK(nSeqMode == 6);
    CHECK(pl->u.eAnimMode.field_1c == 1);
    CHECK(Units::GetAnimOrSeqMode(&pl->u) == 6);
    CHECK(Units::IsInMovingMode(&pl->u) == 1);   // TW
    pl->u.pAnimSeq = nullptr;
    CHECK(Units::GetAnimOrSeqMode(&pl->u) == 1);
    // An object's direction is its static path's.
    TestUnit * ob = MakeUnit(UNIT_OBJECT, 0);
    ob->stat.nDirection = 5;
    CHECK(Units::GetDirection(&ob->u) == 5);
    // The collision of anything but an object is on.
    CHECK(Units::HasCollision(&pl->u) == 1);
    ob->objTxt.HasCollision[0] = 1;
    SetMode(ob, 1);
    CHECK(Units::HasCollision(&ob->u) == 0);
    SetMode(ob, 0);
    CHECK(Units::HasCollision(&ob->u) == 1);
    // Melee range and corpses: null and non-monsters are refused.
    CHECK(Units::IsInMeleeRange(nullptr, &pl->u, 0) == 0);
    CHECK(Units::IsInMeleeRange(&pl->u, nullptr, 0) == 0);
    CHECK(Units::IsCorpseUseable(&pl->u) == 0);
    CHECK(Units::IsCorpseUseable(nullptr) == 0);
    CHECK(Units::GetOverlayHeight(&pl->u) == 1);
    CHECK(Units::GetOverlayHeight(&ob->u) == 0);
    CHECK(Units::GetOverlayHeight(nullptr) == 0);
    Units::Unknown7(&pl->u, 0);
    free(pl);
    free(ob);
}

// ---------------------------------------------------------------------------------------
// With the tables.
// ---------------------------------------------------------------------------------------

TEST_CASE("d2common: AllocPlayerData gives three acts of quests and waypoints, FreePlayerData frees them") {
    ENGINE_TEST_REQUIRE_DATA();
    TestUnit * pl = MakeUnit(UNIT_PLAYER, kSorceress);
    pl->u.pUnitData.pUnitDataPlayer = nullptr;
    Units::AllocPlayerData(&pl->u);
    D2UnitDataPlayerStrc * pData = pl->u.pUnitData.pUnitDataPlayer;
    REQUIRE(pData != nullptr);
    CHECK(pData->szCharName[0] == '\0');
    for (int i = 0; i < 3; ++i) {
        CAPTURE(i);
        CHECK(pData->pQuestRecord[i] != nullptr);
        CHECK(pData->pWaypoint[i] != nullptr);
    }
    CHECK(pData->bCutscenePending == 0);
    CHECK(pData->nPortalFlags != 0);   // the Rogue Encampment's portal flag
    CHECK(pData->nWeaponGUID == 0);
    Units::FreePlayerData(nullptr, &pl->u);
    CHECK(pl->u.pUnitData.pUnitDataPlayer == nullptr);
    free(pl);
}

TEST_CASE("d2common: attack rating is 5 per dexterity above 7 plus the class's to-hit factor") {
    ENGINE_TEST_REQUIRE_DATA();
    // charstats.txt ToHitFactor: amazon 5, sorceress -15, paladin 20.
    const int aClass[3] = { kAmazon, kSorceress, kPaladin };
    const int aFactor[3] = { 5, -15, 20 };
    for (int i = 0; i < 3; ++i) {
        TestUnit * pl = MakeStatUnit(UNIT_PLAYER, aClass[i]);
        SE::SetUnitStat(&pl->u, UNITSTAT_dexterity, 25, 0);
        CAPTURE(i);
        CHECK(Units::GetAttackRate(&pl->u) == 5 * 18 + aFactor[i]);
        SE::SetUnitStat(&pl->u, UNITSTAT_tohit, 100, 0);
        CHECK(Units::GetAttackRate(&pl->u) == 100 + 5 * 18 + aFactor[i]);
        FreeStatUnit(pl);
    }
    // charstats.txt WalkVelocity 6 and RunVelocity 9 for every class.
    int nWalk = 0;
    int nRun = 0;
    Units::GetRunAndWalkVelocityForPlayer(nullptr, kBarbarian, &nWalk, &nRun);
    CHECK(nWalk == 6);
    CHECK(nRun == 9);
}

TEST_CASE("d2common: defense adds a quarter of dexterity, then the armor percents") {
    ENGINE_TEST_REQUIRE_DATA();
    // GetDefense (00191715): (armorclass + dex/4) * (100 + skill% + item%) / 100, then
    // armor_override_percent on top.
    TestUnit * pl = MakeStatUnit(UNIT_PLAYER, kAmazon);
    CHECK(Units::GetDefense(&pl->u) == 0);
    SE::SetUnitStat(&pl->u, UNITSTAT_armorclass, 100, 0);
    SE::SetUnitStat(&pl->u, UNITSTAT_dexterity, 41, 0);
    CHECK(Units::GetDefense(&pl->u) == 110);
    SE::SetUnitStat(&pl->u, UNITSTAT_skill_armor_percent, 50, 0);
    SE::SetUnitStat(&pl->u, UNITSTAT_item_armor_percent, 20, 0);
    CHECK(Units::GetDefense(&pl->u) == 110 + 70 * 110 / 100);
    SE::SetUnitStat(&pl->u, UNITSTAT_armor_override_percent, 10, 0);
    CHECK(Units::GetDefense(&pl->u) == 187 + 187 * 10 / 100);
    SE::SetUnitStat(&pl->u, UNITSTAT_armor_override_percent, 0, 0);
    // A negative base moves toward 0 with a positive percent.
    SE::SetUnitStat(&pl->u, UNITSTAT_armorclass, -40, 0);
    SE::SetUnitStat(&pl->u, UNITSTAT_dexterity, 0, 0);
    CHECK(Units::GetDefense(&pl->u) == -40 + 70 * -40 / -100);
    FreeStatUnit(pl);
}

TEST_CASE("d2common: life percent, healing cost and gold limit from the stats") {
    ENGINE_TEST_REQUIRE_DATA();
    TestUnit * pl = MakeStatUnit(UNIT_PLAYER, kPaladin);
    CHECK(Units::GetCurrentLifePercentage(&pl->u) == 0);   // no max life
    SE::SetUnitStat(&pl->u, UNITSTAT_maxhp, 200 << 8, 0);
    SE::SetUnitStat(&pl->u, UNITSTAT_hitpoints, 50 << 8, 0);
    CHECK(Units::GetCurrentLifePercentage(&pl->u) == 25);
    // GetHealingCost (00192703): level * (missing life + missing mana) / 4.
    SE::SetUnitStat(&pl->u, UNITSTAT_level, 10, 0);
    SE::SetUnitStat(&pl->u, UNITSTAT_maxmana, 40 << 8, 0);
    SE::SetUnitStat(&pl->u, UNITSTAT_mana, 30 << 8, 0);
    CHECK(Units::GetHealingCost(&pl->u) == 10 * (150 + 10) / 4);
    SE::SetUnitStat(&pl->u, UNITSTAT_hitpoints, 200 << 8, 0);
    SE::SetUnitStat(&pl->u, UNITSTAT_mana, 40 << 8, 0);
    CHECK(Units::GetHealingCost(&pl->u) == 0);
    CHECK(Units::GetCurrentLifePercentage(&pl->u) == 100);
    // The inventory holds 10000 gold a level.
    CHECK(Units::GetInventoryGoldLimit(&pl->u) == 100000);
    FreeStatUnit(pl);
}

TEST_CASE("d2common: monsters' overlay height, melee range, hit class and softness from monstats2") {
    ENGINE_TEST_REQUIRE_DATA();
    // monstats2.txt (OverlayHeight, MeleeRng, HitClass, soft): skeleton1 (0) 2, -, 3, no;
    // zombie1 (5) 2, -, 12, yes; Andariel (156) 4, -, 3, yes; Duriel (211) 4, 2, 3, yes;
    // Diablo (243) 4, 3, 12, yes; wolf (430) 3, -, 3, no.
    const int aId[6] = { 0, 5, 156, 211, 243, 430 };
    const int aOverlay[6] = { 2, 2, 4, 4, 4, 3 };
    const int aMelee[6] = { 0, 0, 0, 2, 3, 0 };
    const uint32_t aHit[6] = { 3, 12, 3, 3, 12, 3 };
    const BOOL aSoft[6] = { 0, 1, 1, 1, 1, 0 };
    for (int i = 0; i < 6; ++i) {
        TestUnit * mo = MakeUnit(UNIT_MONSTER, aId[i]);
        CAPTURE(aId[i]);
        CHECK(Units::GetOverlayHeight(&mo->u) == aOverlay[i] - 1);
        CHECK(Units::GetMeleeRange(&mo->u) == aMelee[i]);
        CHECK(Units::GetHitClassForPlayerOrMonster(&mo->u) == aHit[i]);
        CHECK(Units::IsSoftMonster(&mo->u) == aSoft[i]);
        free(mo);
    }
    TestUnit * pl = MakeUnit(UNIT_PLAYER, kSorceress);
    CHECK(Units::IsSoftMonster(&pl->u) == 0);
    CHECK(Units::GetMeleeRange(&pl->u) == 0);   // no weapon
    free(pl);
    CHECK(Units::CanSwitchAI(-1) == 0);
    CHECK(Units::CanSwitchAI(100000) == 0);
}

TEST_CASE("d2common: block rate is capped at 75 and needs a shield or NoShldBlock") {
    ENGINE_TEST_REQUIRE_DATA();
    // HasShield (00191a17): Diablo always, the first wolf never.
    TestUnit * pDiablo = MakeUnit(UNIT_MONSTER, MonsterUnitDiablo);
    CHECK(Units::HasShield(&pDiablo->u) == 1);
    free(pDiablo);
    TestUnit * pWolf = MakeUnit(UNIT_MONSTER, MonsterUnitWolf1);
    CHECK(Units::HasShield(&pWolf->u) == 0);
    free(pWolf);
    // monstats.txt NoShldBlock: Andariel (156) blocks without a shield.
    TestUnit * pAndy = MakeStatUnit(UNIT_MONSTER, 156);
    SE::SetUnitStat(&pAndy->u, UNITSTAT_toblock, 30, 0);
    CHECK(Units::GetBlockRate(&pAndy->u, 1) == 30);
    SE::SetUnitStat(&pAndy->u, UNITSTAT_toblock, 90, 0);
    CHECK(Units::GetBlockRate(&pAndy->u, 0) == 75);
    FreeStatUnit(pAndy);
    // A player without a shield does not block; nor does anything else.
    TestUnit * pl = MakeStatUnit(UNIT_PLAYER, kPaladin);
    SE::SetUnitStat(&pl->u, UNITSTAT_toblock, 30, 0);
    CHECK(Units::GetBlockRate(&pl->u, 1) == 0);
    FreeStatUnit(pl);
    CHECK(Units::GetBlockRate(nullptr, 1) == 0);
}

TEST_CASE("d2common: a unit finds its skill by id in its own list") {
    ENGINE_TEST_REQUIRE_DATA();
    TestUnit * pl = MakeStatUnit(UNIT_PLAYER, kSorceress);
    CHECK(Units::GetSkillFromSkillId(&pl->u, SKILL_FireBolt) == nullptr);
    D2SkillStrc * pBolt = SK::AllocSkill(&pl->u, SKILL_FireBolt);
    D2SkillStrc * pTele = SK::AllocSkill(&pl->u, SKILL_Teleport);
    CHECK(Units::GetSkillFromSkillId(&pl->u, SKILL_FireBolt) == pBolt);
    CHECK(Units::GetSkillFromSkillId(&pl->u, SKILL_Teleport) == pTele);
    CHECK(Units::GetSkillFromSkillId(&pl->u, SKILL_IceBolt) == nullptr);
    CHECK(Units::GetFirstSkill(&pl->u) == pBolt);
    FreeStatUnit(pl);
}

TEST_CASE("d2common: missiles and objects take their anim speed from their txt line") {
    ENGINE_TEST_REQUIRE_DATA();
    // missiles.txt frozenorb (260): animrate 1024 (of 1024: full speed), AnimLen 16.
    TestUnit * mi = MakeUnit(UNIT_MISSILE, 260);
    CHECK(Units::InitAnimMode(&mi->u) == 1);
    int32_t nCount = mi->u.nFrameCount;
    CHECK(mi->u.nAnimSpeed == 0x100);
    CHECK(nCount == 16 << 8);
    mi->u.nClassId = 100000;
    CHECK(Units::InitAnimMode(&mi->u) == 0);
    free(mi);
    // objects.txt Shrine (2), mode 1: FrameCnt1 21, FrameDelta1 128, Start1 0, Sync 1.
    TestUnit * ob = MakeUnit(UNIT_OBJECT, 2);
    SetMode(ob, 1);
    ob->u.nGfxCurrentFrame = 0x777;
    CHECK(Units::InitAnimMode(&ob->u) == 1);
    nCount = ob->u.nFrameCount;
    int32_t nCur = ob->u.nGfxCurrentFrame;
    CHECK(nCount == 21 << 8);
    CHECK(nCur == 0);
    CHECK(ob->u.nAnimSpeed == 128);
    free(ob);
}

TEST_CASE("d2common: a player's anim speed by mode: cast, hit recovery, block, walk, attack") {
    ENGINE_TEST_REQUIRE_DATA();
    // UpdateAnimSpeed (0018f95b). The base is the AnimData record's speed for the mode.
    // The faster-rate stats are diminished: 120 * x / (120 + x) (150 for movement).
    TestUnit * pl = MakeStatUnit(UNIT_PLAYER, kSorceress);
    SetMode(pl, 10);   // SC: 100 + faster cast rate, at most 175
    Units::UpdateAnimSpeed(&pl->u, nullptr, 0);
    REQUIRE(pl->u.pAnimData != nullptr);
    int32_t nBase = (int32_t)pl->u.pAnimData->nAnimSpeed;
    CHECK(nBase == 256);   // AnimData.d2: player modes play at 256
    CHECK(pl->u.nAnimSpeed == nBase);
    uint32_t nSeqSpeed = pl->u.nSeqAnimSpeed;
    CHECK(nSeqSpeed == (uint32_t)nBase);
    SE::SetUnitStat(&pl->u, UNITSTAT_item_fastercastrate, 20, 0);
    Units::UpdateAnimSpeed(&pl->u, nullptr, 0);
    CHECK(pl->u.nAnimSpeed == (100 + 120 * 20 / 140) * nBase / 100);
    SE::SetUnitStat(&pl->u, UNITSTAT_item_fastercastrate, 1000, 0);
    Units::UpdateAnimSpeed(&pl->u, nullptr, 0);
    CHECK(pl->u.nAnimSpeed == 175 * nBase / 100);
    SetMode(pl, 4);    // GH: 50 + faster hit recovery
    SE::SetUnitStat(&pl->u, UNITSTAT_item_fastergethitrate, 30, 0);
    Units::UpdateAnimSpeed(&pl->u, nullptr, 0);
    nBase = (int32_t)pl->u.pAnimData->nAnimSpeed;
    CHECK(nBase == 256);
    CHECK(pl->u.nAnimSpeed == (50 + 120 * 30 / 150) * nBase / 100);
    SetMode(pl, 9);    // BL: 50 + faster block rate
    Units::UpdateAnimSpeed(&pl->u, nullptr, 0);
    nBase = (int32_t)pl->u.pAnimData->nAnimSpeed;
    CHECK(nBase == 256);
    CHECK(pl->u.nAnimSpeed == 50 * nBase / 100);
    SE::SetUnitStat(&pl->u, UNITSTAT_item_fasterblockrate, 40, 0);
    Units::UpdateAnimSpeed(&pl->u, nullptr, 0);
    CHECK(pl->u.nAnimSpeed == (50 + 120 * 40 / 160) * nBase / 100);
    SetMode(pl, 0);    // DT: a fixed speed
    Units::UpdateAnimSpeed(&pl->u, nullptr, 0);
    nBase = (int32_t)pl->u.pAnimData->nAnimSpeed;
    CHECK(nBase == 256);
    CHECK(pl->u.nAnimSpeed == nBase);
    SetMode(pl, 1);    // NU: other_animrate, 15 to 175 (the neutral anims have their own speed)
    Units::UpdateAnimSpeed(&pl->u, nullptr, 0);
    nBase = (int32_t)pl->u.pAnimData->nAnimSpeed;
    CHECK(nBase > 0);
    CHECK(pl->u.nAnimSpeed == 15 * nBase / 100);
    SE::SetUnitStat(&pl->u, UNITSTAT_other_animrate, 100, 0);
    Units::UpdateAnimSpeed(&pl->u, nullptr, 0);
    CHECK(pl->u.nAnimSpeed == nBase);
    SetMode(pl, 7);    // A1: faster attack rate + attackrate, 15 to 175
    Units::UpdateAnimSpeed(&pl->u, nullptr, 0);
    nBase = (int32_t)pl->u.pAnimData->nAnimSpeed;
    CHECK(nBase == 256);
    CHECK(pl->u.nAnimSpeed == 15 * nBase / 100);
    SE::SetUnitStat(&pl->u, UNITSTAT_attackrate, 100, 0);
    SE::SetUnitStat(&pl->u, UNITSTAT_item_fasterattackrate, 40, 0);
    SE::SetUnitStat(&pl->u, UNITSTAT_other_animrate, 0, 0);
    Units::UpdateAnimSpeed(&pl->u, nullptr, 0);
    CHECK(pl->u.nAnimSpeed == (100 + 120 * 40 / 160) * nBase / 100);
    nSeqSpeed = pl->u.nSeqAnimSpeed;
    CHECK(nSeqSpeed == (uint32_t)pl->u.nAnimSpeed);
    // WL: the walk frame time 0xd5 and charstats WalkVelocity 6 (<< 8), scaled by
    // velocitypercent + faster run/walk, at least 25%.
    SetMode(pl, 2);
    Units::UpdateAnimSpeed(&pl->u, nullptr, 0);
    CHECK(pl->u.nAnimSpeed == 25 * 0xd5 / 100);
    SE::SetUnitStat(&pl->u, UNITSTAT_velocitypercent, 100, 0);
    Units::UpdateAnimSpeed(&pl->u, nullptr, 0);
    CHECK(pl->u.nAnimSpeed == 0xd5);
    SE::SetUnitStat(&pl->u, UNITSTAT_item_fastermovevelocity, 30, 0);
    Units::UpdateAnimSpeed(&pl->u, nullptr, 0);
    CHECK(pl->u.nAnimSpeed == (100 + 150 * 30 / 180) * 0xd5 / 100);
    SetMode(pl, 3);    // RN: the run frame time 0x65
    Units::UpdateAnimSpeed(&pl->u, nullptr, 0);
    CHECK(pl->u.nAnimSpeed == (100 + 150 * 30 / 180) * 0x65 / 100);
    SetMode(pl, 19);   // KB: the fixed 0xd5
    Units::UpdateAnimSpeed(&pl->u, nullptr, 0);
    CHECK(pl->u.nAnimSpeed == 0xd5);
    // Items and warps are skipped.
    TestUnit * it = MakeUnit(UNIT_ITEM, 0);
    it->u.nAnimSpeed = 3;
    Units::UpdateAnimSpeed(&it->u, nullptr, 0);
    Units::UpdateAnimSpeed(nullptr, nullptr, 0);
    CHECK(it->u.nAnimSpeed == 3);
    free(it);
    FreeStatUnit(pl);
}
