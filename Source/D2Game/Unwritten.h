// Redivivus' own code, not recovered from any Blizzard binary.
//
// Memory 1.14d reads that nothing wrote, marked for a replay (Redivivus/Replay/ReplayUnwritten.h):
// a host that records or replays a game points gpfnUnwrittenHook at itself; null otherwise (and
// the VC8 build never sees it), so the game runs exactly as without it.
//
// At each mark the hook gets the 1.14d site, the region the original copies or allocates there and
// the part of it the original never writes. A recording logs the region as the game holds it, a
// replay writes the recording's bytes of that part into it, so a game replayed from a recording of
// 1.14d holds what 1.14d's stack or pool held there.
//
// The sites, each proven from the asm:
// - AI command arguments. CreateMinion 0x58f730 (to each minion) and CreateAiCmdAndFill 0x58ef40
//   (to the unit) copy all five nCmdArg of the caller's D2MonsterAiCmdStrc (+8..+0x18, MOVs at
//   0x58f7c9..0x58f7e7 and 0x58ef4b..0x58ef6e) into a new command node, but the callers store only
//   some of them in their stack struct; the rest is the caller's stack. ThinkMinion 0x5e1b60 reads
//   arguments 1..3 of such a node (0x5e1b9a compares arg 3 with the game frame, 0x5e1bae looks up
//   the unit of args 1..2), so the bytes decide what a minion does. Site: the call's return
//   address; region: nCmdArg[0..4] (20 bytes).
// - NPC interaction. AddPlayerInteraction 0x536cb0 allocates a D2NpcPlayerInteractionStrc from the
//   game's pool (AllocServerMemory at 0x536cef, not zeroed) and writes +0 and +8 only; bGambling
//   (+4) is pool memory until ProcessNpcAction stores byte 0 (0x578b83, 0x578bb8), and
//   OpenTradeScreen (0x57939a) and SellItem (0x57970e) read byte 0. Site 0x536cf4 (the allocation's
//   return address); region: bGambling (4 bytes), none of it written.
#pragma once

#include <stdint.h>

namespace D2Game {

#if !defined(_MSC_VER) || _MSC_VER >= 1900
extern void (*gpfnUnwrittenHook)(uint32_t nSite, void * pBase, uint32_t nSize, uint32_t nFrom, uint32_t nTo);
#define D2_UNWRITTEN(nSite, pBase, nSize, nFrom, nTo)                                    \
    do {                                                                                 \
        if (::D2Game::gpfnUnwrittenHook) {                                               \
            ::D2Game::gpfnUnwrittenHook((nSite), (void *)(pBase), (nSize), (nFrom), (nTo)); \
        }                                                                                \
    } while (0)
#else
#define D2_UNWRITTEN(nSite, pBase, nSize, nFrom, nTo) ((void)0)
#endif

// An AI command struct before CreateMinion or CreateAiCmdAndFill copies it at site nSite (the
// call's return address): arguments nFirst..nLast are never written by the caller (nFirst > nLast:
// every one is).
#define D2_UNWRITTEN_CMD_ARGS(nSite, tCmd, nFirst, nLast) \
    D2_UNWRITTEN((nSite), &(tCmd).nCmdArg[0], 20u, 4u * (nFirst), (nFirst) > (nLast) ? 4u * (nFirst) : 4u * ((nLast) + 1))

}  // namespace D2Game
