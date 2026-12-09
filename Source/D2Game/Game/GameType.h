#pragma once

// A closed single-player game: hosted locally (SGAMETYPE_BNET_HOST, 0) and of game type
// GAMETYPE_SINGLEPLAYER. It picks the single-player columns of monlvl.txt and monstats.txt and
// keeps ladder-only uniques and recipes out. Every caller tests the same two fields, often in the
// compiler's comma form `nGameType != 0 || (b = 0, eGameType != 0)`, so the original wrote it once.
// A macro, like the unit accessors: the caller's expression is the test itself.
#ifndef GAME_IsSinglePlayer
#define GAME_IsSinglePlayer(pGame) ((pGame)->nGameType == SGAMETYPE_BNET_HOST && (pGame)->eGameType == GAMETYPE_SINGLEPLAYER)
#endif
