// The monster-region header inlines: the MonStats2 accessor the original's callers expand.

#pragma once

#include "Source/D2Common/D2UnitStrc.h"
#include "Source/D2Common/DataTbls/MonsterTbls.twin.inline.h"
#include "Source/D2Game/Monster/MonsterRegion.h"
#include "Source/D2Headers/d2_platform.h"

namespace D2Game { namespace Monster { namespace MonsterRegion {

// The unit's MonStats2.txt line; null for no unit or no line.
static inline D2MonStats2Txt * GetMonStats2TxtFromUnitInline(D2UnitStrc * pUnit) {
    if (pUnit) {
      return D2Common::DATATBLS::MonsterTbls::TXT_MonStats_GetMonStats2Inline(pUnit->nClassId);
    }

    return nullptr;
}

}}} // namespace D2Game::Monster::MonsterRegion
