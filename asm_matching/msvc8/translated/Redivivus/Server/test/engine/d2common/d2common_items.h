// Redivivus' own code, not recovered from any Blizzard binary.
//
// What the d2common_items, items2, items3 and items4 cases share: items.txt codes written as
// strings, their class and txt row, item flags, and an item as the game has it (item data and a
// root stat list) by class or code, built on d2common_fixtures.h.
#pragma once

#include "Source/globals/globals.h"
#include "Source/D2Common/D2Common.h"
#include "Source/D2Common/D2UnitStrc.h"
#include "Source/D2Common/Items/Items.h"
#include "Source/D2Common/DataTbls/DataTbls.h"
#include "Source/D2Common/DataTbls/ItemTbls.h"
#include "Redivivus/Server/test/engine/d2common/d2common_fixtures.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <stdint.h>

namespace {

// An items.txt code as the tables key it: up to four characters, padded with spaces.
inline uint32_t D2cItemCode(const char * sz) {
    uint32_t n = 0x20202020;
    for (int i = 0; i < 4 && sz[i]; ++i) {
        n &= ~(0xffu << (8 * i));
        n |= (uint32_t)(uint8_t)sz[i] << (8 * i);
    }
    return n;
}

inline int32_t D2cItemClassOf(const char * sz) {
    return D2cItemClassOfCode(D2cItemCode(sz));
}

inline const D2ItemsTxt * D2cItemTxt(const char * sz) {
    return D2Common::DATATBLS::ItemTbls::ItemsGetLine((uint32_t)D2cItemClassOf(sz));
}

inline D2DataTableTxtStrc * D2cTables() {
    return D2Common::ITEMS::Items::sgptDataTable;
}

inline void D2cItemFlag(D2UnitStrc * pItem, eD2ItemFlag eFlag, bool bSet = true) {
    D2Common::ITEMS::Items::EditItemDataItemFlag(pItem, eFlag, bSet ? TRUE : FALSE);
}

// An item of this items.txt class with item data and a root stat list, as every game item has
// (needs the tables). Free it with D2cFreeItem.
inline D2UnitStrc * D2cNewItemOfClass(int32_t nClass, eD2ItemQuality eQuality = QUALITY_NORMAL) {
    REQUIRE(nClass >= 0);
    return D2cNewItem(nClass, 1, eQuality, true);
}

inline D2UnitStrc * D2cNewItemOfCode(const char * szCode, eD2ItemQuality eQuality = QUALITY_NORMAL) {
    return D2cNewItemOfClass(D2cItemClassOf(szCode), eQuality);
}

}  // namespace
