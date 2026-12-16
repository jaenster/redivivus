// Redivivus' own code, not recovered from any Blizzard binary.
//
// Reads through a pointer the replay schema labels `stale` (Redivivus/Replay/ReplayStale.h): a
// pointer 1.14d keeps after its pointee is freed. The replay compares such a pointer by address
// only and points ours at the object the recording names, which is right only while nothing reads
// through it. A host that replays a game points the hooks below at itself; null otherwise (and the
// VC8 build never sees them), so the game runs exactly as without them.
//
// gpfnUnitLifetimeHook: every unit allocated (AllocUnit, bAlive 1) and freed (Free, bAlive 0), so
// the host knows which addresses hold a freed unit.
//
// gpfnStaleReadHook: a reader about to read through a stale-labelled pointer: the field (as the
// schema names it), the reader, the unit that owns the record, the pointer's slot and the identity
// the record stored with it (type and GUID; ~0u where the record stores none). The host reports a
// read through a pointer that holds a freed unit, a unit other than the stored one, or no unit at
// all (where the recording's address held none).
//
// The sites, each a read through D2DynamicPathStrc.pTargetUnit (+0x58), are the readers listed in
// the field's schema comment that dereference it: CalcPath 0x649970 with sResolveTargetPosition and
// AimAtDoorSide, sBuildDirectPathToTarget, ApplyMissileOffset, GetMissileTargetPosition 0x679250,
// FindPathKnockback, sCheckIfTargetReached 0x6503f0, HasReachedTarget 0x650540, and
// sCheckSwitchTarget 0x5dd553, whose restore (SetTarget 0x648b90) reads the saved target's type and
// GUID. D2MonsterPathParamStrc.pLastTarget (compared by address at 0x5a62bc only) and
// D2DynamicPathStrc.pRoomNext (compared with the act's rooms by GetTargetRoom 0x5545c0 only) have
// no reader that dereferences them, so no site.
#pragma once

#include <stdint.h>

#include "Source/D2Common/D2DynamicPathStrc.h"

namespace D2Common {

#if !defined(_MSC_VER) || _MSC_VER >= 1900
extern void (*gpfnUnitLifetimeHook)(const void * pUnit, int bAlive);
extern void (*gpfnStaleReadHook)(const char * szField, const char * szReader, const void * pOwner, const void * const * ppSlot,
    uint32_t nType, uint32_t nGuid);
#define D2_UNIT_LIFETIME(pUnit, bAlive)                                  \
    do {                                                                 \
        if (::D2Common::gpfnUnitLifetimeHook) {                          \
            ::D2Common::gpfnUnitLifetimeHook((const void *)(pUnit), (bAlive)); \
        }                                                                \
    } while (0)
// A read through pPath->pTargetUnit by szReader (a no-op for a null target).
#define D2_STALE_TARGET_READ(szReader, pPath)                                                                          \
    do {                                                                                                               \
        const D2DynamicPathStrc * pStalePath_ = (pPath);                                                               \
        if (::D2Common::gpfnStaleReadHook && pStalePath_ && pStalePath_->pTargetUnit) {                                \
            ::D2Common::gpfnStaleReadHook("D2DynamicPathStrc.pTargetUnit", (szReader), (const void *)pStalePath_->pOwner, \
                (const void * const *)&pStalePath_->pTargetUnit, (uint32_t)pStalePath_->eTargetType,                   \
                (uint32_t)pStalePath_->nTargetGUID);                                                                   \
        }                                                                                                              \
    } while (0)
#else
#define D2_UNIT_LIFETIME(pUnit, bAlive) ((void)0)
#define D2_STALE_TARGET_READ(szReader, pPath) ((void)0)
#endif

}  // namespace D2Common
