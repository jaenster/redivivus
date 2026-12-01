#pragma once
#if defined(D2_MODULE_LIBRARIES) && defined(D2_MODULE_STRICT) && !defined(D2_GATE_FROM_ROOT) && !defined(D2_SEES_D2Common)
#error "D2Common header included by a module that may not use D2Common (original DLL import graph; see module-gates.tsv)"
#endif
#if defined(D2_MODULE_LIBRARIES) && defined(D2_MODULE_STRICT) && !defined(D2_GATE_FROM_ROOT) && !defined(D2_MODULE_D2Common) && !defined(D2_LOADS_D2Common)
#error "internal D2Common header included from another module; include D2Common's public header (see module-gates.tsv)"
#endif

#include "Source/D2Headers/d2_platform.h"
#include "Source/D2Common/Drlg/D2DrlgLevelStrc.h"
#include "Source/D2Common/Drlg/Drlg.h"
#include "Source/D2Common/Drlg/DrlgGrid.h"
#include "Source/D2Common/Drlg/D2DrlgFileStrc.h"

namespace D2Common { namespace Drlg {

// DRLGOUTDOOR_GetSecondaryFloorGridFlags (0066f350) as the game expands it in DRLGOUTDOOR_MatchSubTileTypes.
static inline int DRLGOUTDOOR_GetSecondaryFloorGridFlagsInline(int32_t nGridX, int32_t nGridY, D2LvlSubTxt * pLvlSub) {
    if (pLvlSub->pDrlgFile->nFloorLayers) {
      return DrlgGrid::GetGridFlags(&pLvlSub->pFloorGrid, nGridX, nGridY);
    }

    return 0;
}

}} // namespace D2Common::Drlg

namespace D2Common { namespace Drlg { namespace Outdoors {

// DRLGOUTDOOR_GetPrimaryWallGridFlags (0066f380) as the game expands it in DRLGOUTDOOR_MatchSubTileTypes.
static inline int DRLGOUTDOOR_GetPrimaryWallGridFlagsInline(int32_t nGridX, int32_t nGridY, D2LvlSubTxt * pLvlSub) {
    if (pLvlSub->pDrlgFile->nWallLayers) {
      return DrlgGrid::GetGridFlags(&pLvlSub->pWallGrid[0], nGridX, nGridY);
    }

    return 0;
}


// DRLGOUTDOOR_IsGridCellEmpty (00674200) as the game expands it in TestOutdoorLevelPreset.
static inline BOOL DRLGOUTDOOR_IsGridCellEmptyInline(D2DrlgLevelStrc * pLevel, int32_t nX, int32_t nY) {
    D2DrlgLevelDataWildernessLevel* pOutdoors = pLevel->pDrlgLevelData.pDrlgLevelOutdoorsData;
    return !(DrlgGrid::GetGridFlags(&pOutdoors->sGridOutdoor, nX, nY) & 0x1b81);
}

}}} // namespace D2Common::Drlg::Outdoors
