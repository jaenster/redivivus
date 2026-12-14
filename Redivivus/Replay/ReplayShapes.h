// Redivivus' own code, not recovered from any Blizzard binary.
//
// Records the game state holds whose type the game declares only inside one source file. The
// replay schema walks them under these names; each copies its original's layout exactly.
#pragma once

#include <stdint.h>

// D2ObjectTimerNodeStrc (Source/D2Game/Objects/Objects.cpp): a node of D2TimerArgStrc.pTimerList,
// allocated by AllocTimer (the -1 sentinel) and freed by FrreeTimer through pNext.
struct ReplayObjectTimerNode {
    /* 0x00 */ int nId;
    /* 0x04 */ ReplayObjectTimerNode * pNext;
};
