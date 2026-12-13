// Redivivus' own code, not recovered from any Blizzard binary.
//
// Shared helpers of the items4 cases: the d2game_items3 fixture (player packets, the object fixture,
// lookups by class and level) and a tile distance. Every case frees what it adds.
#pragma once

#include "Redivivus/Server/test/engine/d2game_items3/items3_fixture.h"

#include "Source/D2Client/Game/Game/SGAMEDATA.h"
#include "Source/D2Game/D2Game.h"
#include "Source/D2Game/D2ObjectOperateFnArg.h"
#include "Source/D2Game/Objects/ObjectsRgn.h"
#include "Source/D2Common/Seed.h"

namespace items4 {

using D2GamePlayer2Msg::Pkt;
using D2GamePlayer2Msg::Send;
using D2GamePlayer2Msg::FindCarried;
using D2GamePlayer2Msg::HandItem;
using D2GamePlayersTest::TestPlayer;
using d2game_units::UnitScope;
using d2game_items3::kOk;
using d2game_items3::kBadTarget;
using d2game_items3::kBadData;
using d2game_items3::kBadParams;
using d2game_items3::LevelOf;

// The larger of the x and y distance in subtiles.
inline int Distance(D2UnitStrc * a, D2UnitStrc * b) {
    const int dx = D2Common::Units::GetXPosFromDynamicPathUnit(a) - D2Common::Units::GetXPosFromDynamicPathUnit(b);
    const int dy = D2Common::Units::GetYPosFromDynamicPathUnit(a) - D2Common::Units::GetYPosFromDynamicPathUnit(b);
    const int ax = dx < 0 ? -dx : dx;
    const int ay = dy < 0 ? -dy : dy;
    return ax > ay ? ax : ay;
}

// The operate-function argument InteractWithObject builds: the game, the object, the player and the
// room's object seed.
inline D2ObjectOperateFnArg OperateArg(D2UnitStrc * pPlayer, D2UnitStrc * pObject) {
    D2ObjectOperateFnArg t;
    memset(&t, 0, sizeof(t));
    t.sArg.pGame = d2game_items::Town().pGame;
    t.sArg.pVictim = pObject;
    t.pAttacker = pPlayer;
    t.pSeed = D2Game::Objects::ObjectsRgn::GetObjectControlSeed(t.sArg.pGame, D2Common::Units::UnitGetRoom(pObject));
    t.nObjectClassId = pObject ? (int)pObject->nClassId : -1;
    return t;
}

}  // namespace items4
