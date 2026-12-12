// Redivivus' own code, not recovered from any Blizzard binary.
//
// Units built by hand for the D2Common cases that need no game: one zeroed block holding a unit
// and everything it may point to (a dynamic path for players, monsters and missiles, a static
// one otherwise, player data, object data with an objects.txt line of its own, an anim data
// record), and the same with a root stat list and, on request, a skill list and an inventory.
// Shared by the d2common_units, path2, units2, stats, stats2 and skills cases.
#pragma once

#include "Source/globals/globals.h"
#include "Source/D2Common/D2Common.h"
#include "Source/D2Common/D2UnitStrc.h"
#include "Source/D2Common/D2DynamicPathStrc.h"
#include "Source/D2Common/Unit.h"
#include "Source/D2Common/DataTbls/ObjectTbls.h"
#include "Source/D2Common/Inventory/Inventory.h"
#include "Source/D2Common/Skills/Skills.h"
#include "Source/D2Common/Stats/StatsEx.h"

#include <stdint.h>
#include <stdlib.h>

namespace {

struct D2cTestUnit {
    D2UnitStrc u;
    D2DynamicPathStrc dyn;
    D2StaticPathStrc stat;
    D2UnitDataPlayerStrc player;
    D2UnitDataObjectStrc obj;
    D2ObjectsTxt objTxt;
    D2AnimDataRecordStrc anim;
};

inline bool D2cHasDynamicPath(eD2UnitType eType) {
    return eType == UNIT_PLAYER || eType == UNIT_MONSTER || eType == UNIT_MISSILE;
}

// A zeroed unit of this type and class with its path and unit data wired up. Free it with free()
// or D2cFreeUnit.
inline D2cTestUnit * D2cMakeUnit(eD2UnitType eType, int nClass = 0, uint32_t nGUID = 0) {
    D2cTestUnit * t = (D2cTestUnit *)calloc(1, sizeof(D2cTestUnit));
    t->u.eUnitType = eType;
    t->u.nClassId = nClass;
    t->u.nUnitGUID = nGUID;
    if (D2cHasDynamicPath(eType)) {
        t->u.pPath.pDynamicPath = &t->dyn;
        t->dyn.pOwner = &t->u;
    } else {
        t->u.pPath.pStaticPath = &t->stat;
    }
    if (eType == UNIT_PLAYER) {
        t->u.pUnitData.pUnitDataPlayer = &t->player;
    }
    if (eType == UNIT_OBJECT) {
        t->u.pUnitData.pUnitDataObject = &t->obj;
        t->obj.pTxtObjectsLine = &t->objTxt;
    }
    return t;
}

// The same, standing at the centre of tile (nX, nY).
inline D2cTestUnit * D2cMakeUnitAt(eD2UnitType eType, int nX, int nY) {
    D2cTestUnit * t = D2cMakeUnit(eType);
    if (D2cHasDynamicPath(eType)) {
        t->dyn.Coords.tFixed.x = (nX << 16) | 0x8000;
        t->dyn.Coords.tFixed.y = (nY << 16) | 0x8000;
    } else {
        t->stat.nPosX = nX;
        t->stat.nPosY = nY;
    }
    return t;
}

inline D2cTestUnit * D2cTestUnitOf(D2UnitStrc * pUnit) {
    return reinterpret_cast<D2cTestUnit *>(pUnit);
}

// What D2cNewUnit adds beside the root stat list.
const uint32_t kD2cSkills = 1;
const uint32_t kD2cInventory = 2;

// A unit with a root stat list (AllocStatListEx, with this change callback) and, as fParts asks,
// an empty skill list and a player inventory. These need the tables. Free it with D2cFreeUnit.
inline D2UnitStrc * D2cNewUnit(eD2UnitType eType, int nClass, uint32_t nGUID = 1, uint32_t fParts = 0,
                               fpStatListExChangeCb pfnCb = nullptr) {
    D2cTestUnit * t = D2cMakeUnit(eType, nClass, nGUID);
    D2Common::Stats::StatsEx::AllocStatListEx(&t->u, 0, pfnCb, nullptr);
    if (fParts & kD2cSkills) {
        t->u.pSkillsList = D2Common::Skills::CreateSkillsList(nullptr);
    }
    if (fParts & kD2cInventory) {
        D2Common::INVENTORY::Inventory::CreatePlayerInventory(nullptr, &t->u);
    }
    return &t->u;
}

// Frees the inventory, skill list and stat list the unit has, then the unit.
inline void D2cFreeUnit(D2UnitStrc * pUnit) {
    if (pUnit->pInventory) {
        D2Common::INVENTORY::Inventory::FreeInventory(pUnit->pInventory);
    }
    if (pUnit->pSkillsList) {
        D2Common::Skills::FreeSkillList(pUnit);
    }
    D2Common::Stats::StatsEx::FreeStatListMemory(pUnit);
    free(D2cTestUnitOf(pUnit));
}

}  // namespace
