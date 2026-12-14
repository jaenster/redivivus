#pragma once

// A closed Battle.net non-ladder game: hosted on Battle.net (SGAMETYPE_BNET_HOST, 0) with the
// ladder flag clear (eGameType == 0, aliased to GAMETYPE_SINGLEPLAYER in eD2GSGameType). Local
// single-player uses SGAMETYPE_SINGLEPLAYER (3), so this macro is false for single-player, LAN,
// Open Battle.net, and Battle.net ladder games. Closed non-ladder games pick the non-ladder
// columns of monlvl.txt and monstats.txt and keep ladder-only uniques and recipes out. Every
// caller tests the same two fields, often in the compiler's comma form
// `nGameType != 0 || (b = 0, eGameType != 0)`, so the original wrote it once. A macro, like the
// unit accessors: the caller's expression is the test itself.
#ifndef GAME_IsSinglePlayer
#define GAME_IsSinglePlayer(pGame) ((pGame)->nGameType == SGAMETYPE_BNET_HOST && (pGame)->eGameType == GAMETYPE_SINGLEPLAYER)
#endif
