#pragma once

// The most players one game holds: eight in 1.14d. The engine's limits, lists and tables that
// follow the players of a game are written in the names below, so a build that holds more players
// defines D2_MAX_PLAYERS and the rest follows; at eight the code is the original's. Plain
// preprocessor, for C and C++ alike.
#ifndef D2_MAX_PLAYERS
#define D2_MAX_PLAYERS 8
#endif
#define MAX_PLAYERS_PER_GAME D2_MAX_PLAYERS // the original's name

// The game's unit target lists (SGAMEDATA::pUnitNodes, GAME/Targets.cpp): one list per player slot
// (the player and what follows it: its summons, its hireling), then two lists without an owner,
// the good-aligned units (8 in 1.14d) and the neutral ones (9). The monster AI walks the players'
// lists and goes on into these two. A unit in no list holds TARGET_LISTNO_NULL (0xB in 1.14d).
#define D2_UNIT_NODES_GOOD    (D2_MAX_PLAYERS)
#define D2_UNIT_NODES_NEUTRAL (D2_MAX_PLAYERS + 1)
#define TARGET_LISTNO_TOTAL    (D2_MAX_PLAYERS + 2)
#define TARGET_LISTNO_NULL    (D2_MAX_PLAYERS + 3)

// The Forgotten Tower's two lists of players (A1Q5): twelve entries each in 1.14d, more than the
// eight players of a game; they grow only past twelve.
#define D2_A1Q5_PLAYER_LIST (D2_MAX_PLAYERS > 12 ? D2_MAX_PLAYERS : 12)
