#pragma once
#include "Source/D2Headers/d2_enums.h"

// Redivivus' own file. Original names of modes, tile types and trade states that d2_enums.h does not carry:
// VC8 numbers every declaration a source file sees, and more of them in a header every file includes change
// the registers it picks in functions that do not use them. Include this where the names are used.

using eD2MonsterAnimMode_ns::MMODE_NEUTRAL;
using eD2MonsterAnimMode_ns::MMODE_GETHIT;
using eD2MonsterAnimMode_ns::MMODE_ATTACK1;
using eD2MonsterAnimMode_ns::MMODE_ATTACK2;
using eD2MonsterAnimMode_ns::MMODE_BLOCK;
using eD2MonsterAnimMode_ns::MMODE_CAST;
using eD2MonsterAnimMode_ns::MMODE_SKILL1;
using eD2MonsterAnimMode_ns::MMODE_SKILL2;
using eD2MonsterAnimMode_ns::MMODE_SKILL3;
using eD2MonsterAnimMode_ns::MMODE_SKILL4;
using eD2MonsterAnimMode_ns::MMODE_DEAD;
using eD2MonsterAnimMode_ns::MMODE_SEQUENCE;
using eD2MonsterAnimMode_ns::MMODE_RUN;

using eD2ObjectAnimMode_ns::OBJECT_MODE_NEUTRAL;

using eD2PlayerAnimMode_ns::PMODE_DEATH;
using eD2PlayerAnimMode_ns::PMODE_NEUTRAL;
using eD2PlayerAnimMode_ns::PMODE_WALK;
using eD2PlayerAnimMode_ns::PMODE_RUN;
using eD2PlayerAnimMode_ns::PMODE_GETHIT;
using eD2PlayerAnimMode_ns::PMODE_ATTACK1;
using eD2PlayerAnimMode_ns::PMODE_ATTACK2;
using eD2PlayerAnimMode_ns::PMODE_BLOCK;
using eD2PlayerAnimMode_ns::PMODE_CAST;
using eD2PlayerAnimMode_ns::PMODE_SKILL1;
using eD2PlayerAnimMode_ns::PMODE_SKILL2;
using eD2PlayerAnimMode_ns::PMODE_SKILL3;
using eD2PlayerAnimMode_ns::PMODE_SKILL4;
using eD2PlayerAnimMode_ns::PMODE_DEAD;
using eD2PlayerAnimMode_ns::PMODE_SEQUENCE;

// The type of a map tile (eTileType, and nOrientation in a DT1 tile).
typedef int32_t eD2TileType;
namespace eD2TileType_ns {
constexpr eD2TileType TILETYPE_FLOOR = 0;
constexpr eD2TileType TILETYPE_LEFTWALL = 1;
constexpr eD2TileType TILETYPE_RIGHTWALL = 2;
constexpr eD2TileType TILETYPE_ULCORNER_RIGHT = 3;
constexpr eD2TileType TILETYPE_ULCORNER_LEFT = 4;
constexpr eD2TileType TILETYPE_URCORNER = 5;
constexpr eD2TileType TILETYPE_LLCORNER = 6;
constexpr eD2TileType TILETYPE_LRCORNER = 7;
constexpr eD2TileType TILETYPE_LEFTDOOR = 8;
constexpr eD2TileType TILETYPE_RIGHTDOOR = 9;
constexpr eD2TileType TILETYPE_LEFTEXIT = 10;
constexpr eD2TileType TILETYPE_RIGHTEXIT = 11;
constexpr eD2TileType TILETYPE_COLUMN = 12;
constexpr eD2TileType TILETYPE_SHADOW = 13;
constexpr eD2TileType TILETYPE_TREE = 14;
constexpr eD2TileType TILETYPE_ROOF = 15;
constexpr eD2TileType TILETYPE_LEFTWALLDOWN = 16;
constexpr eD2TileType TILETYPE_RIGHTWALLDOWN = 17;
constexpr eD2TileType TILETYPE_FULLWALLDOWN = 18;
constexpr eD2TileType TILETYPE_FRONTWALLDOWN = 19;
constexpr eD2TileType TILETYPE_INVALID = 20;
}
using eD2TileType_ns::TILETYPE_FLOOR;
using eD2TileType_ns::TILETYPE_LEFTWALL;
using eD2TileType_ns::TILETYPE_RIGHTWALL;
using eD2TileType_ns::TILETYPE_ULCORNER_RIGHT;
using eD2TileType_ns::TILETYPE_ULCORNER_LEFT;
using eD2TileType_ns::TILETYPE_URCORNER;
using eD2TileType_ns::TILETYPE_LLCORNER;
using eD2TileType_ns::TILETYPE_LRCORNER;
using eD2TileType_ns::TILETYPE_LEFTDOOR;
using eD2TileType_ns::TILETYPE_RIGHTDOOR;
using eD2TileType_ns::TILETYPE_LEFTEXIT;
using eD2TileType_ns::TILETYPE_RIGHTEXIT;
using eD2TileType_ns::TILETYPE_COLUMN;
using eD2TileType_ns::TILETYPE_SHADOW;
using eD2TileType_ns::TILETYPE_TREE;
using eD2TileType_ns::TILETYPE_ROOF;
using eD2TileType_ns::TILETYPE_LEFTWALLDOWN;
using eD2TileType_ns::TILETYPE_RIGHTWALLDOWN;
using eD2TileType_ns::TILETYPE_FULLWALLDOWN;
using eD2TileType_ns::TILETYPE_FRONTWALLDOWN;
using eD2TileType_ns::TILETYPE_INVALID;

// The client's trade window (g_nTradeWindowState); the server's side is eD2TradeState.
typedef int32_t eD2ClientTradeState;
namespace eD2ClientTradeState_ns {
constexpr eD2ClientTradeState TRADE_IDLE = 0;
constexpr eD2ClientTradeState TRADE_INITIATED_HERE = 1;
constexpr eD2ClientTradeState TRADE_RECEIVED_REQUEST = 2;
constexpr eD2ClientTradeState TRADE_WE_NO_THEY_NO = 3;
constexpr eD2ClientTradeState TRADE_WE_APPROVED_THEY_NO = 4;
constexpr eD2ClientTradeState TRADE_WE_NO_THEY_APPROVED = 5;
constexpr eD2ClientTradeState TRADE_WE_APPROVED_THEY_APPROVED = 6;
constexpr eD2ClientTradeState TRADE_WAITING_FOR_SERVER = 7;
}
using eD2ClientTradeState_ns::TRADE_IDLE;
using eD2ClientTradeState_ns::TRADE_INITIATED_HERE;
using eD2ClientTradeState_ns::TRADE_RECEIVED_REQUEST;
using eD2ClientTradeState_ns::TRADE_WE_NO_THEY_NO;
using eD2ClientTradeState_ns::TRADE_WE_APPROVED_THEY_NO;
using eD2ClientTradeState_ns::TRADE_WE_NO_THEY_APPROVED;
using eD2ClientTradeState_ns::TRADE_WE_APPROVED_THEY_APPROVED;
using eD2ClientTradeState_ns::TRADE_WAITING_FOR_SERVER;
