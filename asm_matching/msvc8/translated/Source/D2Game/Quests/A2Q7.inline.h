#pragma once
#if defined(D2_MODULE_LIBRARIES) && defined(D2_MODULE_STRICT) && !defined(D2_GATE_FROM_ROOT) && !defined(D2_SEES_D2Game)
#error "D2Game header included by a module that may not use D2Game (original DLL import graph; see module-gates.tsv)"
#endif
#if defined(D2_MODULE_LIBRARIES) && defined(D2_MODULE_STRICT) && !defined(D2_GATE_FROM_ROOT) && !defined(D2_MODULE_D2Game) && !defined(D2_LOADS_D2Game)
#error "internal D2Game header included from another module; include D2Game's public header (see module-gates.tsv)"
#endif

#include "Source/D2Game/Quests/QUESTS.h"
#include "Source/D2Game/D2QuestDataStrc.h"
#include "Source/D2Client/Game/Game/SGAMEDATA.h"

// Q14_IsSevenTombsNotStarted (0059d7c0) as the Act II quest code expands it: the Mac calls it from
// Q16_Callback00_NpcActivate, Q16_ActiveFilter, ReplaceJerhyn, PlaceJerhyn and
// QUEST_PlaceGuardInFrontOfJerhyn, which the Windows build all expand. Included only by those TUs.

namespace D2Game { namespace Quests { namespace QUESTS { namespace A2Q7 {

// Q14 predicate (used as a quest-display/state filter): true if The Seven Tombs is NOT yet started (no quest record, or introduced and stateFlag < 2). nStateFlag<2 == still in step 0/1.
// 1.14d mac: 002268ff
D2_INLINE uint8_t __fastcall Q14_IsSevenTombsNotStarted(::SGAMEDATA * pGame) {
    D2QuestDataStrc* pQuestData = GetQuestDataByQuestNoInternal(pGame, QUESTINT_TheSevenTombs);
    if (pQuestData && pQuestData->bIsNotIntroduction != '\0' && pQuestData->nStateFlag < 2) {
      return '\0';
    }

    return '\x01';
}

}}}} // namespace D2Game::Quests::QUESTS::A2Q7
