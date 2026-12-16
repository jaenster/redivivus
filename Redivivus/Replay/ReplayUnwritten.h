// Redivivus' own code, not recovered from any Blizzard binary.
//
// Memory 1.14d reads that nothing wrote: the bytes a caller never stored in a stack struct before a
// callee copies the whole struct into game state, and pool memory a node is allocated in and never
// initialised there. What the original holds there is whatever its stack or pool held, so a replay
// cannot compute it; like a clock read it is an input. The recording logs those bytes where the
// original takes them (kUnwritten, ReplayLog.h: the 1.14d site and the bytes), and a replay hands
// them to its game at the same point, so the state that follows is the recording's.
//
// The game marks each such point with D2Game::gpfnUnwrittenHook (Source/D2Game/Unwritten.h): the
// site (a 1.14d address: the return address of the copying call, or of the allocation), the whole
// region the original copies or allocates (pBase, nSize) and the part of it the original never
// writes there ([nFrom, nTo); empty where every byte is written). A recording logs the whole region
// as the original holds it; a replay writes the logged bytes of the unwritten part into its own
// region and leaves the rest to its game. Sites and regions, with the asm, are in Unwritten.h.
//
// Recorder and Player install the hook themselves (Recorder from FrameZero to End, Player for each
// frame from NextFrame to EndFrame) through the slot the game side of the replay gives here
// (ReplayGame.cpp); a build without the game (the recorder DLL) has no slot, and its host logs the
// bytes with rr_unwritten.
#pragma once

#include <stdint.h>

namespace Replay::Unwritten {

using Hook = void (*)(uint32_t nSite, void * pBase, uint32_t nSize, uint32_t nFrom, uint32_t nTo);

// The game's hook pointer; null when this build has no game.
extern Hook * gppfnSlot;

// The header key a recording that logs these records carries (any non-empty value: the sites, or
// "hook" for this tree's recorder). A log without it was made by a recorder that logged none: a
// replay of it leaves its game's own bytes there.
constexpr const char * kHeaderKey = "unwritten";

}  // namespace Replay::Unwritten
