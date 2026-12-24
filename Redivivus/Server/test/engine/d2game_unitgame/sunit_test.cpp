// Redivivus' own code, not recovered from any Blizzard binary.
//
// Unit helpers in D2Game Unit/SUnit.cpp: rescheduling a unit's animation events, moving a unit to a
// spot in a room, the teleport check, party-only skills and the unit-table iterator.
#include "Redivivus/Server/test/engine/d2game_units/units_world.h"
#include "Redivivus/Server/test/engine/d2game_players/player_fixture.h"

#include "Source/D2Common/D2DynamicPathStrc.h"
#include "Source/D2Game/Game/Event.h"
#include "Source/D2Game/Unit/Party.h"
#include "Source/D2Game/Unit/SUnitDmg.h"
#include "Source/D2Headers/D2OriginalModes.h"

using namespace d2game_units;

namespace unitgame_sunit {

namespace SUnit = D2Game::UNIT::SUnit;
namespace Event = D2Game::GAME::Event;
using D2GamePlayersTest::TestPlayer;

constexpr int kSkeleton = 0;
constexpr int kCasket = 1;

int X(UNIT * p) {
    return D2Common::Units::UnitGetGameX(p);
}

int Y(UNIT * p) {
    return D2Common::Units::UnitGetGameY(p);
}

// The anim-event loop of InitAnimTimerEvents* (SUnit.cpp, 0027a4a4 and siblings): from a start
// position of nStart whole frames it steps one game frame per nSpeed while the next position is
// still inside nCount, then ENDANIM goes one frame past the last step (and never on the current
// frame itself).
uint32_t ExpectedEnd(uint32_t nNow, int32_t nStart, int32_t nSpeed, int32_t nCount) {
    uint32_t nFrame = nNow;
    for (int32_t n = nStart << 8; n + nSpeed < nCount; n += nSpeed) {
        nFrame++;
    }
    if (nFrame == nNow) {
        nFrame++;
    }
    return nFrame + 1;
}

struct Lookup {
    uint32_t nGuid = 0;
    int nVisited = 0;
};

BOOL __fastcall FindByGuid(::SGAMEDATA *, UNIT * pUnit, void * pArg) {
    Lookup * p = (Lookup *)pArg;
    p->nVisited++;
    return pUnit->dwId == p->nGuid ? 1 : 0;
}

}  // namespace unitgame_sunit

using namespace unitgame_sunit;

TEST_CASE("unitgame: animation events are rescheduled from a percent, a frame or a delay") {
    UNITS_TEST_REQUIRE_WORLD();
    World * w = GetWorld();
    UnitScope tScope;
    ResetSeed(0xf001);
    UNIT * pMon = D2Game::Monsters::Spawn::SpawnMonster(w->pGame, w->pRoom, kSkeleton, w->nX, w->nY, MMODE_NEUTRAL);
    REQUIRE(pMon != nullptr);
    REQUIRE(pMon->hAnimSequence == nullptr);
    const int32_t nSpeed = pMon->nAnimSpeed;
    const int32_t nCount = pMon->nFrameCount;
    REQUIRE(nSpeed > 0);
    REQUIRE(nCount > nSpeed);
    const uint32_t nNow = w->pGame->dwGameFrame;

    // From frame 0: nGfxCurrentFrame = (now - 0) << 8, the whole animation still ahead.
    SUnit::InitAnimTimerEventsFromFrame(w->pGame, pMon, 0);
    CHECK(pMon->nGfxCurrentFrame == (int32_t)(nNow << 8));
    CHECK(Event::GetTimerFrame(w->pGame, pMon, UNITEVENTCALLBACK_ENDANIM) == ExpectedEnd(nNow, 0, nSpeed, nCount));
    // From frame 2: started two frames ago.
    SUnit::InitAnimTimerEventsFromFrame(w->pGame, pMon, 2);
    CHECK(pMon->nGfxCurrentFrame == (int32_t)((nNow - 2) << 8));
    CHECK(Event::GetTimerFrame(w->pGame, pMon, UNITEVENTCALLBACK_ENDANIM) == ExpectedEnd(nNow, 2, nSpeed, nCount));

    // From a percent: elapsed = (100 - pct) * (now - start) / 100, measured from the start just set.
    SUnit::InitAnimTimerEventsFromFrame(w->pGame, pMon, 4);
    SUnit::InitAnimTimerEventsFromPercent(w->pGame, pMon, 50);
    CHECK(pMon->nGfxCurrentFrame == (int32_t)((nNow - 2) << 8));
    CHECK(Event::GetTimerFrame(w->pGame, pMon, UNITEVENTCALLBACK_ENDANIM) == ExpectedEnd(nNow, 2, nSpeed, nCount));
    SUnit::InitAnimTimerEventsFromPercent(w->pGame, pMon, 100);
    CHECK(pMon->nGfxCurrentFrame == (int32_t)(nNow << 8));

    // With a delay: elapsed = now - start - delay. Started 6 frames ago, delay 2 -> 4 frames in.
    SUnit::InitAnimTimerEventsFromFrame(w->pGame, pMon, 6);
    SUnit::InitAnimTimerEventsWithDelay(w->pGame, pMon, 2);
    CHECK(pMon->nGfxCurrentFrame == (int32_t)((nNow - 4) << 8));
    CHECK(Event::GetTimerFrame(w->pGame, pMon, UNITEVENTCALLBACK_ENDANIM) == ExpectedEnd(nNow, 4, nSpeed, nCount));
    // A delay of zero or less changes nothing.
    SUnit::InitAnimTimerEventsWithDelay(w->pGame, pMon, 0);
    CHECK(pMon->nGfxCurrentFrame == (int32_t)((nNow - 4) << 8));

    // Without an animation speed only the end event is set, for the next frame.
    pMon->nAnimSpeed = 0;
    SUnit::InitAnimTimerEventsFromFrame(w->pGame, pMon, 0);
    CHECK(Event::GetTimerFrame(w->pGame, pMon, UNITEVENTCALLBACK_ENDANIM) == nNow + 1);
    pMon->nAnimSpeed = nSpeed;
}

// RelocateUnitToRoom restores a unit the room freeing kept alive (SUnitInactive RoomInit): such a
// unit was taken off its room with DrlgRoomClearUnitRoomLink, as SaveOrFreeUnit does, and is added
// back here.
TEST_CASE("unitgame: RelocateUnitToRoom moves a monster and an object to the given spot") {
    UNITS_TEST_REQUIRE_WORLD();
    World * w = GetWorld();
    UnitScope tScope;
    ResetSeed(0xf002);
    UNIT * pMon = D2Game::Monsters::Spawn::SpawnMonster(w->pGame, w->pRoom, kSkeleton, w->nX, w->nY, MMODE_NEUTRAL);
    REQUIRE(pMon != nullptr);
    pMon->eUnitFlagsEx |= UNITFLAGEX_HASBEENDELETED;
    D2Common::Unit::DrlgRoomClearUnitRoomLink(pMon);
    SUnit::RelocateUnitToRoom(w->pGame, pMon, w->pRoom, w->nX + 3, w->nY + 1);
    CHECK(X(pMon) == w->nX + 3);
    CHECK(Y(pMon) == w->nY + 1);
    CHECK(D2Common::Units::UnitGetRoom(pMon) == w->pRoom);
    // The Blood Moor is in act 1 (index 0).
    CHECK(pMon->nAct == 0);
    CHECK(pMon->pDrlgAct == w->pGame->pAct[0]);
    CHECK((pMon->eUnitFlagsEx & UNITFLAGEX_HASBEENDELETED) == 0);

    // A dead monster comes back as a corpse.
    UNIT * pDead = D2Game::Monsters::Spawn::SpawnMonster(w->pGame, w->pRoom, kSkeleton, w->nX + 6, w->nY, MMODE_NEUTRAL);
    REQUIRE(pDead != nullptr);
    D2Game::UNIT::SUnitDmg::KillMonster(w->pGame, pDead, nullptr, 1);
    D2Common::Unit::DrlgRoomClearUnitRoomLink(pDead);
    SUnit::RelocateUnitToRoom(w->pGame, pDead, w->pRoom, w->nX + 6, w->nY + 2);
    CHECK(Y(pDead) == w->nY + 2);

    UNIT * pObj = SUnit::SpawnUnitByType(w->pGame, w->pRoom, UNIT_OBJECT, kCasket, w->nX + 8, w->nY + 8, 0, 1);
    REQUIRE(pObj != nullptr);
    D2Common::Unit::DrlgRoomClearUnitRoomLink(pObj);
    SUnit::RelocateUnitToRoom(w->pGame, pObj, w->pRoom, w->nX + 9, w->nY + 7);
    REQUIRE(pObj->pPath.pStaticPath != nullptr);
    CHECK(pObj->pPath.pStaticPath->nPosX == w->nX + 9);
    CHECK(pObj->pPath.pStaticPath->nPosY == w->nY + 7);
}

TEST_CASE("unitgame: RelocateUnit accepts a free spot, flags the teleport and refuses no room") {
    UNITS_TEST_REQUIRE_WORLD();
    World * w = GetWorld();
    UnitScope tScope;
    ResetSeed(0xf003);
    UNIT * pMon = D2Game::Monsters::Spawn::SpawnMonster(w->pGame, w->pRoom, kSkeleton, w->nX, w->nY, MMODE_NEUTRAL);
    REQUIRE(pMon != nullptr);
    pMon->eUnitFlagsEx &= ~(UNITFLAGEX_TELEPORTED | 0x800);
    CHECK(SUnit::RelocateUnit(w->pGame, pMon, w->pRoom, w->nX + 2, w->nY + 2, 0, 0) == 1);
    CHECK((pMon->eUnitFlagsEx & UNITFLAGEX_TELEPORTED) != 0);
    CHECK(SUnit::RelocateUnit(w->pGame, pMon, w->pRoom, w->nX + 2, w->nY + 2, 0, 1) == 1);
    CHECK((pMon->eUnitFlagsEx & 0x800) != 0);
    // No room given and none at the coordinates: refused.
    CHECK(SUnit::RelocateUnit(w->pGame, pMon, nullptr, 1, 1, 1, 0) == 0);
}

TEST_CASE("unitgame: RelocateUnit on a player records the spot in its position history") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tP(0, "HopAma");
    REQUIRE(tP.Ok());
    UNIT * p = tP.pUnit;
    D2UnitDataPlayerStrc * pData = D2Common::Units::UnitGetPlayerInfo(p);
    REQUIRE(pData != nullptr);
    const uint8_t nIndex = pData->nPosHistoryIndex;
    const int nX = X(p);
    const int nY = Y(p);
    REQUIRE(SUnit::RelocateUnit(tP.pGame, p, D2Common::Units::UnitGetRoom(p), nX, nY, 0, 0) == 1);
    // The 20-entry ring (0x14) gets the target and advances.
    CHECK(pData->nPosHistoryIndex == (uint8_t)((nIndex + 1) % 0x14));
    const int nTX = pData->aPosHistory[nIndex].nX;
    const int nTY = pData->aPosHistory[nIndex].nY;
    CHECK(pData->nRevealingMapRelated == nTX);
    CHECK(pData->nRevealingMapRelated2 == nTY);
    // A free spot found near the asked one.
    CHECK(abs(nTX - nX) <= 3);
    CHECK(abs(nTY - nY) <= 3);
    CHECK((p->eUnitFlagsEx & UNITFLAGEX_TELEPORTED) != 0);
}

TEST_CASE("unitgame: party-cast skills reach only members of the caster's party") {
    ENGINE_TEST_REQUIRE_DATA();
    // The first skills.txt row with flags4 bit 2 (the party-target flag CanUseSkillOnTarget reads).
    int nPartySkill = -1;
    int nOtherSkill = -1;
    for (int i = 0; i < 400 && (nPartySkill < 0 || nOtherSkill < 0); i++) {
        D2SkillsTxt * pTxt = D2Common::Skills::GetLine(i);
        if (!pTxt) {
            continue;
        }
        if (pTxt->aFlagBytes[3] & 4) {
            if (nPartySkill < 0) {
                nPartySkill = i;
            }
        } else if (nOtherSkill < 0) {
            nOtherSkill = i;
        }
    }
    REQUIRE(nPartySkill >= 0);
    REQUIRE(nOtherSkill >= 0);
    TestPlayer tA(3, "CastPal");
    REQUIRE(tA.Ok());
    TestPlayer tB(4, "CastBarb", tA);
    REQUIRE(tB.Ok());
    ::SGAMEDATA * pGame = tA.pGame;
    CHECK(SUnit::CanUseSkillOnTarget(pGame, tA.pUnit, tB.pUnit, nPartySkill) == 0u);
    namespace Party = D2Game::UNIT::Party;
    const int16_t nParty = Party::CreateParty(pGame);
    Party::AddUnitToParty(pGame, nParty, tA.pUnit);
    Party::AddUnitToParty(pGame, nParty, tB.pUnit);
    CHECK(SUnit::CanUseSkillOnTarget(pGame, tA.pUnit, tB.pUnit, nPartySkill) == 1u);
    CHECK(SUnit::CanUseSkillOnTarget(pGame, tA.pUnit, tB.pUnit, nOtherSkill) == 0u);
    CHECK(SUnit::CanUseSkillOnTarget(pGame, tA.pUnit, nullptr, nPartySkill) == 0u);
    Party::RemoveUnitFromParty(pGame, tB.pUnit);
    CHECK(SUnit::CanUseSkillOnTarget(pGame, tA.pUnit, tB.pUnit, nPartySkill) == 0u);
    Party::RemoveUnitFromParty(pGame, tA.pUnit);
}

TEST_CASE("unitgame: the player and monster table iterator stops at the first unit accepted") {
    UNITS_TEST_REQUIRE_WORLD();
    World * w = GetWorld();
    UnitScope tScope;
    ResetSeed(0xf004);
    UNIT * pMon = D2Game::Monsters::Spawn::SpawnMonster(w->pGame, w->pRoom, kSkeleton, w->nX, w->nY, MMODE_NEUTRAL);
    REQUIRE(pMon != nullptr);
    Lookup t;
    t.nGuid = pMon->dwId;
    CHECK(SUnit::IteratePlayerOrMonsterUnits(w->pGame, UNIT_MONSTER, &t, FindByGuid) == pMon);
    CHECK(t.nVisited >= 1);
    // A GUID nobody has: every monster visited, nothing returned.
    Lookup u;
    u.nGuid = 0x7ffffff0u;
    CHECK(SUnit::IteratePlayerOrMonsterUnits(w->pGame, UNIT_MONSTER, &u, FindByGuid) == nullptr);
    CHECK(u.nVisited == (int)UnitsOfType(UNIT_MONSTER).size());
    // Only players (0) and monsters (1) have a table to walk.
    Lookup v;
    CHECK(SUnit::IteratePlayerOrMonsterUnits(w->pGame, UNIT_OBJECT, &v, FindByGuid) == nullptr);
    CHECK(v.nVisited == 0);
}
