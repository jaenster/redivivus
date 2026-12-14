// The animation-sequence functions of D2Common: the sequence a unit's current
// skill plays, its counters and the frames and events read from it, with the
// fixed player sequences that mercenaries use. The original compiled them as
// an object of its own, ahead of the mercenary functions in Merc.cpp:
// 006632c0..006634ea. Its .data starts with a language-name copy (007466a0)
// and holds the monseq tables and the two function statics up to 00748488,
// where Merc's own copy starts. The Mac build, whose DATATBLS files follow
// each other in alphabetical order, keeps these functions among them,
// between OverlayTbls and TokTbls (0014b05a..0014b27a), far from the
// mercenary file. No __FILE__ string names the file.

#include "Source/D2Common/Merc.h"
#include "Source/D2Common/Composit/Composit.h"
#include "Source/D2Common/D2UnitStrc.h"
#include "Source/D2Common/DataTbls/MonsterTbls.h"
#include "Source/D2Common/Skills/Skills.h"
#include "Source/D2Common/D2Common.globals.h"
#include "Source/D2Headers/d2_platform.h"
#include "Source/D2Headers/D2UnitAccess.h"

#define DEFAULT_SECURITY_COOKIE 0xBB40E64E


namespace D2Common { namespace Merc {

// Returns the animation index for the weapon currently held by a mercenary unit by walking the global gaMercWeaponAnimMap table (14 entries) and matching nWeaponClass. Returns -1 if no match found.
static int32_t sGetWeaponAnimIndex(D2UnitStrc * pUnit) {
    // Static local variables (originally global data)
    static D2MercWeaponAnimMapStrc gaMercWeaponAnimMap[14] = {
    {},
    {
        /* .nAnimIndex = */ 0x1,
        /* .nWeaponClass = */ 0x3
    },
    {
        /* .nAnimIndex = */ 0x2,
        /* .nWeaponClass = */ 0x6
    },
    {
        /* .nAnimIndex = */ 0x3,
        /* .nWeaponClass = */ 0x2
    },
    {
        /* .nAnimIndex = */ 0x4,
        /* .nWeaponClass = */ 0x5
    },
    {
        /* .nAnimIndex = */ 0x5,
        /* .nWeaponClass = */ 0x1
    },
    {
        /* .nAnimIndex = */ 0x6,
        /* .nWeaponClass = */ 0x7
    },
    {
        /* .nAnimIndex = */ 0x7,
        /* .nWeaponClass = */ 0x4
    },
    {
        /* .nAnimIndex = */ 0x8,
        /* .nWeaponClass = */ 0x8
    },
    {
        /* .nAnimIndex = */ 0x9,
        /* .nWeaponClass = */ 0x9
    },
    {
        /* .nAnimIndex = */ 0xa,
        /* .nWeaponClass = */ 0xa
    },
    {
        /* .nAnimIndex = */ 0xb,
        /* .nWeaponClass = */ 0xb
    },
    {
        /* .nAnimIndex = */ 0xc,
        /* .nWeaponClass = */ 0xc
    },
    {
        /* .nAnimIndex = */ 0xd,
        /* .nWeaponClass = */ 0xd
    }
}; D2_STATIC_GUARD(gaMercWeaponAnimMap, "D2Common::Merc::sGetWeaponAnimIndex::gaMercWeaponAnimMap");

    int nWeaponClass;
    COMPOSIT::Composit::GetWeaponClassWithTransform(pUnit, pUnit->pInventory, (uint32_t*)&nWeaponClass, -1, 1);
    int iMapIdx = 0;
    do {
      if (nWeaponClass == gaMercWeaponAnimMap[iMapIdx].nWeaponClass) {
        return gaMercWeaponAnimMap[iMapIdx].nAnimIndex;
      }

      iMapIdx++;
    } while (iMapIdx < 0xe);

    return -1;
}

// Returns the D2MonSeqMonsterTbls entry for the unit's current skill sequence. For player-type units (mercs), resolves via apFixedSequenceTable indexed by weapon anim index. For monster units, looks up the monster's MonStats entry then retrieves by sequence ID. Returns null if no current skill or sequence ID &lt; 1.
// 1.14d mac: 0014b077
static D2MonSeqMonsterTbls * __stdcall GetMonsterSequenceTable(D2UnitStrc * pUnit) {
    // Static local variables (originally global data)
    static D2MonSeqMonsterTbls * apFixedSequenceTable[24] = {
    nullptr,
    (D2MonSeqMonsterTbls*)&D2Common::Merc::gaPlayerSeqTblsJab,
    (D2MonSeqMonsterTbls*)&D2Common::Merc::D2MonSeqMonsterTbls_ARRAY_00746978,
    (D2MonSeqMonsterTbls*)&D2Common::Merc::D2MonSeqMonsterTbls_ARRAY_00746a80,
    (D2MonSeqMonsterTbls*)&D2Common::Merc::gaPlayerSeqTblsCharge,
    (D2MonSeqMonsterTbls*)&D2Common::Merc::D2MonSeqMonsterTbls_ARRAY_00746c58,
    (D2MonSeqMonsterTbls*)&D2Common::Merc::gaMonSeqMonsterTblData,
    (D2MonSeqMonsterTbls*)&D2Common::Merc::gaMonSeqMonsterTblsExtra,
    (D2MonSeqMonsterTbls*)&D2Common::Merc::gaPlayerSeqTblsImpale,
    (D2MonSeqMonsterTbls*)&D2Common::Merc::gaPlayerSeqTblsFend,
    (D2MonSeqMonsterTbls*)&D2Common::Merc::gaPlayerSeqTblsWhirlwind,
    (D2MonSeqMonsterTbls*)&D2Common::Merc::gaPlayerSeqTblsDoubleSwing,
    (D2MonSeqMonsterTbls*)&D2Common::Merc::gaPlayerSeqTblsLightning,
    (D2MonSeqMonsterTbls*)&D2Common::Merc::gaMonSeqMonsterTbls,
    (D2MonSeqMonsterTbls*)&D2Common::Merc::gaPlayerSeqTblsLeapAttack,
    (D2MonSeqMonsterTbls*)&D2Common::Merc::gaPlayerSeqTblsDoubleThrow,
    (D2MonSeqMonsterTbls*)&D2Common::Merc::D2MonSeqMonsterTbls_ARRAY_00747b58,
    (D2MonSeqMonsterTbls*)&D2Common::Merc::D2MonSeqMonsterTbls_ARRAY_00747c78,
    (D2MonSeqMonsterTbls*)&D2Common::Merc::gaPlayerSeqTblsArcticBlast,
    (D2MonSeqMonsterTbls*)&D2Common::Merc::gaPlayerSeqTblsDragonTalon,
    (D2MonSeqMonsterTbls*)&D2Common::Merc::D2MonSeqMonsterTbls_ARRAY_00747fb0,
    (D2MonSeqMonsterTbls*)&D2Common::Merc::gaPlayerSeqTblsDragonFlight,
    (D2MonSeqMonsterTbls*)&D2Common::Merc::gaPlayerSeqTblsShapeshift,
    (D2MonSeqMonsterTbls*)&D2Common::Merc::gaPlayerSeqTblsBladeFury
}; D2_STATIC_GUARD(apFixedSequenceTable, "D2Common::Merc::GetMonsterSequenceTable::apFixedSequenceTable");

    int32_t nWeaponClass;
    D2MonStatsTxt* pMonStatsTxt;
    D2MonSeqMonsterTbls* pFixedSeqTable;
    D2SkillStrc* pCurSkill = Units::GetCurrentSkill(pUnit);
    if (!pCurSkill) {
      return nullptr;
    }

    uint32_t nSequenceId = Skills::GetSequenceId(pUnit, pCurSkill);
    if ((int)nSequenceId <= 0) {
      return nullptr;
    }

    eD2UnitType eUnitType = UNIT_COUNT;
    if (pUnit) {
      eUnitType = UnitGetType(pUnit);
    }

    D2MonSeqMonsterTbls* pSeqTable = 0;
    if (eUnitType == UNIT_PLAYER) {
      pFixedSeqTable = apFixedSequenceTable[nSequenceId];
      nWeaponClass = sGetWeaponAnimIndex(pUnit);
      if (nWeaponClass == -1) {
        Fog::Src::ErrorManager::UnrecoverableInternalErrorHalt("", Fog::Src::ErrorManager::GetInstructionPointer(), 0x533);
        exit(-1);
      }

      pSeqTable = pFixedSeqTable + nWeaponClass;
    } else if (eUnitType == UNIT_MONSTER) {
      if (!pUnit) {
        nWeaponClass = -1;
      } else {
        nWeaponClass = UnitGetClass(pUnit);
      }

      pMonStatsTxt = DATATBLS::MonsterTbls::MonStatsGetLine(nWeaponClass);
      if (pMonStatsTxt) {
        pSeqTable = DATATBLS::MonsterTbls::GetMonsterSequenceTableByIndex(nSequenceId);
      }
    }

    return pSeqTable;
}

// 2022.01.09 - dzik
// 1.14d mac: 0014b05a
D2MonSeqTxt * __stdcall GetSequenceTxt(D2UnitStrc * pUnit) {
    D2MonSeqMonsterTbls* pSeqTable = GetMonsterSequenceTable(pUnit);
    if (!pSeqTable) {
      return nullptr;
    }

    return pSeqTable->pMonSeqTxt;
}

// 2022.01.09 - dzik
// 1.14d mac: 0014b17b
int32_t __stdcall GetCounter1(D2UnitStrc * pUnit) {
    D2MonSeqMonsterTbls* pSeqTable = GetMonsterSequenceTable(pUnit);
    if (!pSeqTable) {
      return 0;
    }

    return pSeqTable->nCounter1 << 8;
}

// 2022.01.09 - dzik
// 1.14d mac: 0014b19c
int32_t __stdcall GetCounter2(D2UnitStrc * pUnit) {
    D2MonSeqMonsterTbls* pSeqTable = GetMonsterSequenceTable(pUnit);
    if (!pSeqTable) {
      return 0;
    }

    return pSeqTable->nCounter2;
}

// 2022.01.09 - dzik
// 1.14d mac: 0014b1ba
void __stdcall AnimGetSequenceFrameInfo(D2MonSeqTxt * pSeqData, int32_t nStartFrame, int32_t nEndFrame, uint32_t * pnMode, uint32_t * pnFrame, uint32_t * pnDirection, uint32_t * pnEvent) {
    if (!pSeqData) {
      *pnMode = 0;
      *pnFrame = 0;
      *pnDirection = 0;
      *pnEvent = 0;
      return;
    }

    D2MonSeqTxt* pTargetSeq = &pSeqData[nStartFrame >> 8];
    *pnMode = pTargetSeq->mode;
    *pnFrame = pTargetSeq->frame;
    *pnDirection = pTargetSeq->dir;

    if (nStartFrame == nEndFrame) {
      *pnEvent = pTargetSeq->event;
      return;
    }

    *pnEvent = 0;
    int32_t nTargetIdx = nStartFrame >> 8;
    int32_t nIdx = (nEndFrame >> 8) + 1;
    D2MonSeqTxt* pSeq = &pSeqData[nIdx];
    for (; nIdx <= nTargetIdx; ++nIdx, ++pSeq) {
      if (pSeq->event) {
        *pnEvent = pSeq->event;
      }
    }
}

// 2022.01.09 - dzik
// 1.14d mac: 0014b258
void __stdcall AnimGetEventFrame(D2MonSeqTxt * pSeqData, int32_t nFrameIdx, int32_t * pnEvent) {
    if (!pSeqData) {
      *pnEvent = 0;
      return;
    }

    *pnEvent = pSeqData[nFrameIdx >> 8].event;
}

}} // namespace D2Common::Merc

// =============================================================================
// Co-located global data definitions
// =============================================================================

namespace D2Common { namespace Merc {

// Initialized data

D2MonSeqTxt D2MonSeqTxt_ARRAY_007466dc[7] = {
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x8,
        /* .frame = */ 0x0,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x8,
        /* .frame = */ 0x2,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x8,
        /* .frame = */ 0x4,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x8,
        /* .frame = */ 0x7,
        /* .dir = */ 0x0,
        /* .event = */ 0x1
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x8,
        /* .frame = */ 0x8,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x8,
        /* .frame = */ 0xa,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x8,
        /* .frame = */ 0xd,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    }
}; D2_GLOBAL_GUARD(D2MonSeqTxt_ARRAY_007466dc, "D2Common::Merc::D2MonSeqTxt_ARRAY_007466dc");

D2MonSeqTxt gaPlayerSeqJab[21] = {
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0x2,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0x7,
        /* .dir = */ 0x0,
        /* .event = */ 0x3
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0x9,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0xa,
        /* .dir = */ 0x0,
        /* .event = */ 0x1
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0xc,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0xd,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0xf,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x8,
        /* .frame = */ 0x4,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x8,
        /* .frame = */ 0x6,
        /* .dir = */ 0x0,
        /* .event = */ 0x3
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x8,
        /* .frame = */ 0x9,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x8,
        /* .frame = */ 0xa,
        /* .dir = */ 0x0,
        /* .event = */ 0x1
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0xc,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0xd,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0xf,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x8,
        /* .frame = */ 0x4,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x8,
        /* .frame = */ 0x6,
        /* .dir = */ 0x0,
        /* .event = */ 0x3
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x8,
        /* .frame = */ 0x9,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x8,
        /* .frame = */ 0xa,
        /* .dir = */ 0x0,
        /* .event = */ 0x1
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x8,
        /* .frame = */ 0xb,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x8,
        /* .frame = */ 0xd,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x8,
        /* .frame = */ 0xf,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    }
}; D2_GLOBAL_GUARD(gaPlayerSeqJab, "D2Common::Merc::gaPlayerSeqJab");

D2MonSeqTxt D2MonSeqTxt_ARRAY_00746948[8] = {
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0x0,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0x2,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0x4,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0x6,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0x8,
        /* .dir = */ 0x0,
        /* .event = */ 0x1
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0xa,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0xd,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0xf,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    }
}; D2_GLOBAL_GUARD(D2MonSeqTxt_ARRAY_00746948, "D2Common::Merc::D2MonSeqTxt_ARRAY_00746948");

D2MonSeqTxt D2MonSeqTxt_ARRAY_00746a20[16] = {
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0x3,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0x4,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0x5,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0x6,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0x7,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0x8,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0xa,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x8,
        /* .frame = */ 0x1,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x8,
        /* .frame = */ 0x2,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x8,
        /* .frame = */ 0x4,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x8,
        /* .frame = */ 0x6,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x8,
        /* .frame = */ 0x7,
        /* .dir = */ 0x0,
        /* .event = */ 0x1
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x8,
        /* .frame = */ 0x8,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x8,
        /* .frame = */ 0xa,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x8,
        /* .frame = */ 0xb,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x8,
        /* .frame = */ 0xd,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    }
}; D2_GLOBAL_GUARD(D2MonSeqTxt_ARRAY_00746a20, "D2Common::Merc::D2MonSeqTxt_ARRAY_00746a20");

D2MonSeqTxt gaPlayerSeqCharge[16] = {
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x3,
        /* .frame = */ 0x0,
        /* .dir = */ 0x0,
        /* .event = */ 0x1
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x3,
        /* .frame = */ 0x1,
        /* .dir = */ 0x0,
        /* .event = */ 0x1
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x3,
        /* .frame = */ 0x2,
        /* .dir = */ 0x0,
        /* .event = */ 0x1
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x3,
        /* .frame = */ 0x3,
        /* .dir = */ 0x0,
        /* .event = */ 0x1
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x3,
        /* .frame = */ 0x4,
        /* .dir = */ 0x0,
        /* .event = */ 0x1
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x3,
        /* .frame = */ 0x5,
        /* .dir = */ 0x0,
        /* .event = */ 0x1
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x3,
        /* .frame = */ 0x6,
        /* .dir = */ 0x0,
        /* .event = */ 0x1
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x3,
        /* .frame = */ 0x7,
        /* .dir = */ 0x0,
        /* .event = */ 0x1
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0x1,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0x4,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0x5,
        /* .dir = */ 0x0,
        /* .event = */ 0x3
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0x6,
        /* .dir = */ 0x0,
        /* .event = */ 0x1
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0x8,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0xa,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0xc,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {}
}; D2_GLOBAL_GUARD(gaPlayerSeqCharge, "D2Common::Merc::gaPlayerSeqCharge");

D2MonSeqTxt D2MonSeqTxt_ARRAY_00746c30[6] = {
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x8,
        /* .frame = */ 0x5,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x8,
        /* .frame = */ 0x6,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x8,
        /* .frame = */ 0x7,
        /* .dir = */ 0x0,
        /* .event = */ 0x1
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x8,
        /* .frame = */ 0x8,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x8,
        /* .frame = */ 0xa,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x8,
        /* .frame = */ 0xc,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    }
}; D2_GLOBAL_GUARD(D2MonSeqTxt_ARRAY_00746c30, "D2Common::Merc::D2MonSeqTxt_ARRAY_00746c30");

D2MonSeqTxt gaPlayerSeqInferno[16] = {
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xa,
        /* .frame = */ 0x0,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xa,
        /* .frame = */ 0x1,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xa,
        /* .frame = */ 0x2,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xa,
        /* .frame = */ 0x3,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xa,
        /* .frame = */ 0x4,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xa,
        /* .frame = */ 0x5,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xa,
        /* .frame = */ 0x6,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xa,
        /* .frame = */ 0x7,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xa,
        /* .frame = */ 0x8,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xa,
        /* .frame = */ 0x9,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xa,
        /* .frame = */ 0x9,
        /* .dir = */ 0x0,
        /* .event = */ 0x1
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xa,
        /* .frame = */ 0xa,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xa,
        /* .frame = */ 0xb,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xa,
        /* .frame = */ 0xc,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xa,
        /* .frame = */ 0xd,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {}
}; D2_GLOBAL_GUARD(gaPlayerSeqInferno, "D2Common::Merc::gaPlayerSeqInferno");

D2MonSeqTxt D2MonSeqTxt_ARRAY_00746e08[33] = {
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0x0,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0x1,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0x2,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0x3,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0x4,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0x6,
        /* .dir = */ 0x0,
        /* .event = */ 0x1
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0x7,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0x8,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0x9,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0xa,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0xb,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0xc,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0xd,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x0,
        /* .frame = */ 0x0,
        /* .dir = */ 0x7,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x0,
        /* .frame = */ 0x0,
        /* .dir = */ 0x7,
        /* .event = */ 0x1
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x0,
        /* .frame = */ 0x0,
        /* .dir = */ 0x7,
        /* .event = */ 0x2
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x0,
        /* .frame = */ 0x0,
        /* .dir = */ 0x7,
        /* .event = */ 0x3
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x0,
        /* .frame = */ 0x0,
        /* .dir = */ 0x7,
        /* .event = */ 0x4
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x0,
        /* .frame = */ 0x0,
        /* .dir = */ 0x7,
        /* .event = */ 0x5
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x0,
        /* .frame = */ 0x0,
        /* .dir = */ 0x7,
        /* .event = */ 0x6
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x0,
        /* .frame = */ 0x0,
        /* .dir = */ 0x7,
        /* .event = */ 0x7
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x0,
        /* .frame = */ 0x0,
        /* .dir = */ 0x7,
        /* .event = */ 0x8
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x0,
        /* .frame = */ 0x0,
        /* .dir = */ 0x7,
        /* .event = */ 0x9
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x0,
        /* .frame = */ 0x0,
        /* .dir = */ 0x7,
        /* .event = */ 0xa
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x0,
        /* .frame = */ 0x0,
        /* .dir = */ 0x7,
        /* .event = */ 0xb
    },
    {
        /* .sequence = */ 0x100,
        /* .mode = */ 0x0,
        /* .frame = */ 0x0,
        /* .dir = */ 0x7,
        /* .event = */ 0xc
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x0,
        /* .frame = */ 0x0,
        /* .dir = */ 0x7,
        /* .event = */ 0xd
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x0,
        /* .frame = */ 0x0,
        /* .dir = */ 0x7,
        /* .event = */ 0xe
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x0,
        /* .frame = */ 0x0,
        /* .dir = */ 0x7,
        /* .event = */ 0xf
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x0,
        /* .frame = */ 0x0,
        /* .dir = */ 0x7,
        /* .event = */ 0x10
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x0,
        /* .frame = */ 0x0,
        /* .dir = */ 0x7,
        /* .event = */ 0x11
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x0,
        /* .frame = */ 0x0,
        /* .dir = */ 0x7,
        /* .event = */ 0x12
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x0,
        /* .frame = */ 0x0,
        /* .dir = */ 0x7,
        /* .event = */ 0x13
    }
}; D2_GLOBAL_GUARD(D2MonSeqTxt_ARRAY_00746e08, "D2Common::Merc::D2MonSeqTxt_ARRAY_00746e08");

D2MonSeqTxt gaPlayerSeqImpale[45] = {
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0x0,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0x1,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0x1,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0x1,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0x2,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0x2,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0x2,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0x3,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0x3,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0x4,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0x4,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0x5,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0x6,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0x7,
        /* .dir = */ 0x0,
        /* .event = */ 0x1
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0x8,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0x9,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0xa,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0xb,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0xc,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0xd,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0xe,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x0,
        /* .frame = */ 0x0,
        /* .dir = */ 0x7,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x0,
        /* .frame = */ 0x0,
        /* .dir = */ 0x7,
        /* .event = */ 0x1
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x0,
        /* .frame = */ 0x0,
        /* .dir = */ 0x7,
        /* .event = */ 0x1
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x0,
        /* .frame = */ 0x0,
        /* .dir = */ 0x7,
        /* .event = */ 0x1
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x0,
        /* .frame = */ 0x0,
        /* .dir = */ 0x7,
        /* .event = */ 0x2
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x0,
        /* .frame = */ 0x0,
        /* .dir = */ 0x7,
        /* .event = */ 0x2
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x0,
        /* .frame = */ 0x0,
        /* .dir = */ 0x7,
        /* .event = */ 0x2
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x0,
        /* .frame = */ 0x0,
        /* .dir = */ 0x7,
        /* .event = */ 0x3
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x0,
        /* .frame = */ 0x0,
        /* .dir = */ 0x7,
        /* .event = */ 0x3
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x0,
        /* .frame = */ 0x0,
        /* .dir = */ 0x7,
        /* .event = */ 0x4
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x0,
        /* .frame = */ 0x0,
        /* .dir = */ 0x7,
        /* .event = */ 0x4
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x0,
        /* .frame = */ 0x0,
        /* .dir = */ 0x7,
        /* .event = */ 0x5
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x0,
        /* .frame = */ 0x0,
        /* .dir = */ 0x7,
        /* .event = */ 0x6
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x0,
        /* .frame = */ 0x0,
        /* .dir = */ 0x7,
        /* .event = */ 0x7
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x0,
        /* .frame = */ 0x0,
        /* .dir = */ 0x7,
        /* .event = */ 0x8
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x0,
        /* .frame = */ 0x0,
        /* .dir = */ 0x7,
        /* .event = */ 0x9
    },
    {
        /* .sequence = */ 0x100,
        /* .mode = */ 0x0,
        /* .frame = */ 0x0,
        /* .dir = */ 0x7,
        /* .event = */ 0xa
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x0,
        /* .frame = */ 0x0,
        /* .dir = */ 0x7,
        /* .event = */ 0xb
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x0,
        /* .frame = */ 0x0,
        /* .dir = */ 0x7,
        /* .event = */ 0xc
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x0,
        /* .frame = */ 0x0,
        /* .dir = */ 0x7,
        /* .event = */ 0xd
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x0,
        /* .frame = */ 0x0,
        /* .dir = */ 0x7,
        /* .event = */ 0xe
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x0,
        /* .frame = */ 0x0,
        /* .dir = */ 0x7,
        /* .event = */ 0xf
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x0,
        /* .frame = */ 0x0,
        /* .dir = */ 0x7,
        /* .event = */ 0x10
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x0,
        /* .frame = */ 0x0,
        /* .dir = */ 0x7,
        /* .event = */ 0x11
    }
}; D2_GLOBAL_GUARD(gaPlayerSeqImpale, "D2Common::Merc::gaPlayerSeqImpale");

D2MonSeqTxt gaPlayerSeqFend[32] = {
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0x0,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0x1,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0x2,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0x3,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0x4,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0x5,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0x6,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x8,
        /* .frame = */ 0x6,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0x8,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x8,
        /* .frame = */ 0x8,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0x9,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x8,
        /* .frame = */ 0x9,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0xc,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x8,
        /* .frame = */ 0xc,
        /* .dir = */ 0x0,
        /* .event = */ 0x1
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0xd,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0xe,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0x0,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0x1,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0x2,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x8,
        /* .frame = */ 0x2,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0x6,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x8,
        /* .frame = */ 0x6,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0x9,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x8,
        /* .frame = */ 0x9,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0xc,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x8,
        /* .frame = */ 0xa,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0xe,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x8,
        /* .frame = */ 0xe,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0xf,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0x10,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0x11,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {}
}; D2_GLOBAL_GUARD(gaPlayerSeqFend, "D2Common::Merc::gaPlayerSeqFend");

D2MonSeqTxt gaPlayerSeqWhirlwind[8] = {
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0x0,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0x1,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0x2,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0x3,
        /* .dir = */ 0x0,
        /* .event = */ 0x1
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0x3,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0x4,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0x5,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0x6,
        /* .dir = */ 0x0,
        /* .event = */ 0x1
    }
}; D2_GLOBAL_GUARD(gaPlayerSeqWhirlwind, "D2Common::Merc::gaPlayerSeqWhirlwind");

D2MonSeqTxt gaPlayerSeqDoubleSwing[17] = {
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0x1,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0x2,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0x4,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0x6,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0x7,
        /* .dir = */ 0x0,
        /* .event = */ 0x1
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0x9,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0xb,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0xd,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0xe,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xf,
        /* .frame = */ 0x2,
        /* .dir = */ 0x0,
        /* .event = */ 0x1
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xf,
        /* .frame = */ 0x4,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xf,
        /* .frame = */ 0x5,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xf,
        /* .frame = */ 0x6,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xf,
        /* .frame = */ 0x8,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xf,
        /* .frame = */ 0x9,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xf,
        /* .frame = */ 0xa,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xf,
        /* .frame = */ 0xb,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    }
}; D2_GLOBAL_GUARD(gaPlayerSeqDoubleSwing, "D2Common::Merc::gaPlayerSeqDoubleSwing");

D2MonSeqTxt gaPlayerSeqLightning[20] = {
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xa,
        /* .frame = */ 0x0,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xa,
        /* .frame = */ 0x1,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xa,
        /* .frame = */ 0x3,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xa,
        /* .frame = */ 0x4,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xa,
        /* .frame = */ 0x5,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xa,
        /* .frame = */ 0x7,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xa,
        /* .frame = */ 0x8,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xa,
        /* .frame = */ 0x9,
        /* .dir = */ 0x0,
        /* .event = */ 0x1
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xa,
        /* .frame = */ 0x9,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xa,
        /* .frame = */ 0x9,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xa,
        /* .frame = */ 0x9,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xa,
        /* .frame = */ 0xa,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xa,
        /* .frame = */ 0x9,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xa,
        /* .frame = */ 0x9,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xa,
        /* .frame = */ 0x9,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xa,
        /* .frame = */ 0xa,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xa,
        /* .frame = */ 0xb,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xa,
        /* .frame = */ 0xc,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xa,
        /* .frame = */ 0xd,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {}
}; D2_GLOBAL_GUARD(gaPlayerSeqLightning, "D2Common::Merc::gaPlayerSeqLightning");

D2MonSeqTxt gaPlayerSeqLeap[16] = {
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0x0,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0x1,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0x2,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0x3,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0x4,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0x5,
        /* .dir = */ 0x0,
        /* .event = */ 0x1
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0x6,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0x7,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0x8,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0x9,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0xa,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0xb,
        /* .dir = */ 0x0,
        /* .event = */ 0x1
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0xc,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0xd,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0xe,
        /* .dir = */ 0x0,
        /* .event = */ 0x1
    },
    {}
}; D2_GLOBAL_GUARD(gaPlayerSeqLeap, "D2Common::Merc::gaPlayerSeqLeap");

D2MonSeqTxt gaPlayerSeqLeapAttack[104] = {
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0x0,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0x1,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0x2,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0x3,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0x4,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0x5,
        /* .dir = */ 0x0,
        /* .event = */ 0x1
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0x6,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0x7,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0x8,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0x9,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0xa,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0xb,
        /* .dir = */ 0x0,
        /* .event = */ 0x1
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0xc,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0xd,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0xe,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0x5,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0x6,
        /* .dir = */ 0x0,
        /* .event = */ 0x1
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0x7,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0x8,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0x9,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0xa,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0xb,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {},
    {
        /* .sequence = */ 0xd,
        /* .mode = */ 0x0,
        /* .frame = */ 0x0,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x10d,
        /* .mode = */ 0x0,
        /* .frame = */ 0x0,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x20d,
        /* .mode = */ 0x0,
        /* .frame = */ 0x0,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x30d,
        /* .mode = */ 0x0,
        /* .frame = */ 0x0,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x40d,
        /* .mode = */ 0x0,
        /* .frame = */ 0x0,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x50d,
        /* .mode = */ 0x0,
        /* .frame = */ 0x1,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x60d,
        /* .mode = */ 0x0,
        /* .frame = */ 0x0,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x70d,
        /* .mode = */ 0x0,
        /* .frame = */ 0x0,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x80d,
        /* .mode = */ 0x0,
        /* .frame = */ 0x0,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x90d,
        /* .mode = */ 0x0,
        /* .frame = */ 0x0,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0xa0d,
        /* .mode = */ 0x0,
        /* .frame = */ 0x0,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0xb0d,
        /* .mode = */ 0x0,
        /* .frame = */ 0x1,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0xc0d,
        /* .mode = */ 0x0,
        /* .frame = */ 0x0,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0xd0d,
        /* .mode = */ 0x0,
        /* .frame = */ 0x0,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0xe0d,
        /* .mode = */ 0x0,
        /* .frame = */ 0x0,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x607,
        /* .mode = */ 0x0,
        /* .frame = */ 0x0,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x707,
        /* .mode = */ 0x0,
        /* .frame = */ 0x1,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x807,
        /* .mode = */ 0x0,
        /* .frame = */ 0x0,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x907,
        /* .mode = */ 0x0,
        /* .frame = */ 0x0,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0xa07,
        /* .mode = */ 0x0,
        /* .frame = */ 0x0,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0xb07,
        /* .mode = */ 0x0,
        /* .frame = */ 0x0,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0xc07,
        /* .mode = */ 0x0,
        /* .frame = */ 0x0,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0xd07,
        /* .mode = */ 0x0,
        /* .frame = */ 0x0,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0xe07,
        /* .mode = */ 0x0,
        /* .frame = */ 0x0,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0xf07,
        /* .mode = */ 0x0,
        /* .frame = */ 0x0,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0x0,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0x1,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0x2,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0x3,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0x4,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0x5,
        /* .dir = */ 0x0,
        /* .event = */ 0x1
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0x6,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0x7,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0x8,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0x9,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0xa,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0xb,
        /* .dir = */ 0x0,
        /* .event = */ 0x1
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0xc,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0xd,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0xe,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0x6,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0x7,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0x8,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0x9,
        /* .dir = */ 0x0,
        /* .event = */ 0x1
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0xa,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0xb,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0xc,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0xd,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0xe,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0xf,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0x10,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0x11,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0x12,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0x0,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0x1,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0x2,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0x3,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0x4,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0x5,
        /* .dir = */ 0x0,
        /* .event = */ 0x1
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0x6,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0x7,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0x8,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0x9,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0xa,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0xb,
        /* .dir = */ 0x0,
        /* .event = */ 0x1
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0xc,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0xd,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0xe,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0x6,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0x7,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0x8,
        /* .dir = */ 0x0,
        /* .event = */ 0x1
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0x9,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0xa,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0xb,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0xc,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0xd,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0xe,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0xf,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0x10,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x7,
        /* .frame = */ 0x11,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {}
}; D2_GLOBAL_GUARD(gaPlayerSeqLeapAttack, "D2Common::Merc::gaPlayerSeqLeapAttack");

D2MonSeqTxt gaPlayerSeqDoubleThrow[12] = {
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xb,
        /* .frame = */ 0x2,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xb,
        /* .frame = */ 0x3,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xb,
        /* .frame = */ 0x4,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xb,
        /* .frame = */ 0x6,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xb,
        /* .frame = */ 0x7,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xb,
        /* .frame = */ 0x8,
        /* .dir = */ 0x0,
        /* .event = */ 0x1
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xf,
        /* .frame = */ 0x2,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xf,
        /* .frame = */ 0x4,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xf,
        /* .frame = */ 0x5,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xf,
        /* .frame = */ 0x7,
        /* .dir = */ 0x0,
        /* .event = */ 0x1
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xf,
        /* .frame = */ 0x8,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xf,
        /* .frame = */ 0xa,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    }
}; D2_GLOBAL_GUARD(gaPlayerSeqDoubleThrow, "D2Common::Merc::gaPlayerSeqDoubleThrow");

D2MonSeqTxt D2MonSeqTxt_ARRAY_00747ab0[28] = {
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x8,
        /* .frame = */ 0x0,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x8,
        /* .frame = */ 0x1,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x8,
        /* .frame = */ 0x2,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x8,
        /* .frame = */ 0x3,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x8,
        /* .frame = */ 0x4,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x8,
        /* .frame = */ 0x5,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x8,
        /* .frame = */ 0x6,
        /* .dir = */ 0x0,
        /* .event = */ 0x1
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x8,
        /* .frame = */ 0x7,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x8,
        /* .frame = */ 0x8,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x8,
        /* .frame = */ 0x9,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x8,
        /* .frame = */ 0xa,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x8,
        /* .frame = */ 0xb,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x8,
        /* .frame = */ 0x0,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x8,
        /* .frame = */ 0x1,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x8,
        /* .frame = */ 0x2,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x8,
        /* .frame = */ 0x3,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x8,
        /* .frame = */ 0x4,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x8,
        /* .frame = */ 0x5,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x8,
        /* .frame = */ 0x6,
        /* .dir = */ 0x0,
        /* .event = */ 0x1
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x10,
        /* .frame = */ 0x3,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x10,
        /* .frame = */ 0x4,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x10,
        /* .frame = */ 0x5,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x10,
        /* .frame = */ 0x6,
        /* .dir = */ 0x0,
        /* .event = */ 0x1
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x10,
        /* .frame = */ 0x7,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x10,
        /* .frame = */ 0x8,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x10,
        /* .frame = */ 0x9,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x10,
        /* .frame = */ 0xa,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0x10,
        /* .frame = */ 0xb,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    }
}; D2_GLOBAL_GUARD(D2MonSeqTxt_ARRAY_00747ab0, "D2Common::Merc::D2MonSeqTxt_ARRAY_00747ab0");

D2MonSeqTxt D2MonSeqTxt_ARRAY_00747c00[20] = {
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xa,
        /* .frame = */ 0x0,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xa,
        /* .frame = */ 0x1,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xa,
        /* .frame = */ 0x2,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xa,
        /* .frame = */ 0x3,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xa,
        /* .frame = */ 0x4,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xa,
        /* .frame = */ 0x5,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xa,
        /* .frame = */ 0x6,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xa,
        /* .frame = */ 0x7,
        /* .dir = */ 0x0,
        /* .event = */ 0x1
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xa,
        /* .frame = */ 0x8,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xa,
        /* .frame = */ 0x9,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xa,
        /* .frame = */ 0xa,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xa,
        /* .frame = */ 0xb,
        /* .dir = */ 0x0,
        /* .event = */ 0x1
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xa,
        /* .frame = */ 0xd,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xa,
        /* .frame = */ 0xe,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xa,
        /* .frame = */ 0xf,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xa,
        /* .frame = */ 0x10,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xa,
        /* .frame = */ 0x11,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xa,
        /* .frame = */ 0x12,
        /* .dir = */ 0x0,
        /* .event = */ 0x1
    },
    {},
    {}
}; D2_GLOBAL_GUARD(D2MonSeqTxt_ARRAY_00747c00, "D2Common::Merc::D2MonSeqTxt_ARRAY_00747c00");

D2MonSeqTxt gaPlayerSeqDragonTalon[20] = {
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xc,
        /* .frame = */ 0x0,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xc,
        /* .frame = */ 0x1,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xc,
        /* .frame = */ 0x2,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xc,
        /* .frame = */ 0x3,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xc,
        /* .frame = */ 0x4,
        /* .dir = */ 0x0,
        /* .event = */ 0x1
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xc,
        /* .frame = */ 0x5,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xc,
        /* .frame = */ 0x2,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xc,
        /* .frame = */ 0x3,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xc,
        /* .frame = */ 0x4,
        /* .dir = */ 0x0,
        /* .event = */ 0x1
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xc,
        /* .frame = */ 0x5,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xc,
        /* .frame = */ 0x2,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xc,
        /* .frame = */ 0x3,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xc,
        /* .frame = */ 0x4,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xc,
        /* .frame = */ 0x5,
        /* .dir = */ 0x0,
        /* .event = */ 0x1
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xc,
        /* .frame = */ 0x6,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xc,
        /* .frame = */ 0x7,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xc,
        /* .frame = */ 0x8,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xc,
        /* .frame = */ 0x9,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xc,
        /* .frame = */ 0xa,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xc,
        /* .frame = */ 0xb,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    }
}; D2_GLOBAL_GUARD(gaPlayerSeqDragonTalon, "D2Common::Merc::gaPlayerSeqDragonTalon");

D2MonSeqTxt gaPlayerSeqArcticBlast[16] = {
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0x0,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0x1,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0x2,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0x3,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0x4,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0x5,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0x6,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0x7,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0x8,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0x9,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0x9,
        /* .dir = */ 0x0,
        /* .event = */ 0x1
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0xa,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0xb,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0xc,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0xd,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {}
}; D2_GLOBAL_GUARD(gaPlayerSeqArcticBlast, "D2Common::Merc::gaPlayerSeqArcticBlast");

D2MonSeqTxt D2MonSeqTxt_ARRAY_00747f48[17] = {
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0x0,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0x1,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0x2,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0x3,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0x4,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0x5,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0x6,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0x7,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0x8,
        /* .dir = */ 0x0,
        /* .event = */ 0x1
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0x9,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0xa,
        /* .dir = */ 0x0,
        /* .event = */ 0x1
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0xb,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0xc,
        /* .dir = */ 0x0,
        /* .event = */ 0x1
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0xc,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0xd,
        /* .dir = */ 0x0,
        /* .event = */ 0x1
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0xd,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0xe,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    }
}; D2_GLOBAL_GUARD(D2MonSeqTxt_ARRAY_00747f48, "D2Common::Merc::D2MonSeqTxt_ARRAY_00747f48");

D2MonSeqTxt gaPlayerSeqDragonFlight[24] = {
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xa,
        /* .frame = */ 0x0,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xa,
        /* .frame = */ 0x1,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xa,
        /* .frame = */ 0x2,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xa,
        /* .frame = */ 0x3,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xa,
        /* .frame = */ 0x4,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xa,
        /* .frame = */ 0x5,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xa,
        /* .frame = */ 0x6,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xa,
        /* .frame = */ 0x7,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xa,
        /* .frame = */ 0x8,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xa,
        /* .frame = */ 0x9,
        /* .dir = */ 0x0,
        /* .event = */ 0x1
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xc,
        /* .frame = */ 0x0,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xc,
        /* .frame = */ 0x1,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xc,
        /* .frame = */ 0x2,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xc,
        /* .frame = */ 0x3,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xc,
        /* .frame = */ 0x4,
        /* .dir = */ 0x0,
        /* .event = */ 0x1
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xc,
        /* .frame = */ 0x5,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xc,
        /* .frame = */ 0x6,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xc,
        /* .frame = */ 0x7,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xc,
        /* .frame = */ 0x8,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xc,
        /* .frame = */ 0x9,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xc,
        /* .frame = */ 0xa,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xc,
        /* .frame = */ 0xb,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xc,
        /* .frame = */ 0xc,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {}
}; D2_GLOBAL_GUARD(gaPlayerSeqDragonFlight, "D2Common::Merc::gaPlayerSeqDragonFlight");

D2MonSeqTxt gaPlayerSeqShapeshift[16] = {
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0xf,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0xe,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0xd,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0xc,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0xb,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0xa,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0x9,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0x8,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0x7,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0x6,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0x5,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0x4,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0x3,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0x2,
        /* .dir = */ 0x0,
        /* .event = */ 0x1
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0x1,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xd,
        /* .frame = */ 0x0,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    }
}; D2_GLOBAL_GUARD(gaPlayerSeqShapeshift, "D2Common::Merc::gaPlayerSeqShapeshift");

D2MonSeqTxt gaPlayerSeqBladeFury[20] = {
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xa,
        /* .frame = */ 0x0,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xa,
        /* .frame = */ 0x1,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xa,
        /* .frame = */ 0x2,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xa,
        /* .frame = */ 0x3,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xa,
        /* .frame = */ 0x4,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xa,
        /* .frame = */ 0x5,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xa,
        /* .frame = */ 0x6,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xa,
        /* .frame = */ 0x7,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xa,
        /* .frame = */ 0x8,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xa,
        /* .frame = */ 0x9,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xa,
        /* .frame = */ 0x9,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xa,
        /* .frame = */ 0x9,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xa,
        /* .frame = */ 0xa,
        /* .dir = */ 0x0,
        /* .event = */ 0x1
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xa,
        /* .frame = */ 0xb,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xa,
        /* .frame = */ 0xc,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xa,
        /* .frame = */ 0xd,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xa,
        /* .frame = */ 0xe,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xa,
        /* .frame = */ 0xf,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {
        /* .sequence = */ 0x0,
        /* .mode = */ 0xa,
        /* .frame = */ 0x10,
        /* .dir = */ 0x0,
        /* .event = */ 0x0
    },
    {}
}; D2_GLOBAL_GUARD(gaPlayerSeqBladeFury, "D2Common::Merc::gaPlayerSeqBladeFury");

}} // namespace D2Common::Merc
