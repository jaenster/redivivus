// The level-up buttons beside the belt (new stat and skill points): their own 1.14d object
// (004a6460..004a7080), between the control-configuration screen and the character screen, far
// outside ui.cpp's run (00452000..00457440). The object never expanded SetUIFlag, which ui.cpp
// marks inline: UI_UpdateNewStatSkillIcons, INPUT_StatScreenButtonUp and INPUT_SkillTreeButtonUp
// call 00455f20. The name is from the content; no __FILE__ names it.

#include "Source/D2Client/UI/ui.h"
#include "Source/D2Client/D2Client.globals.h"
#include "Source/D2Headers/d2_platform.h"
#include "Source/D2Client/UI/ui.data.h"
#include "Source/D2CMP/Src/CelCmp.h"
#include "Source/D2Client/Core/Archive.h"
#include "Source/D2Client/D2GfxDataStrc.h"
#include "Source/D2Client/Engine/Cursor.h"
#include "Source/D2Client/Sound/Sound.h"
#include "Source/D2Client/UI/EscMenu.h"
#include "Source/D2Client/UI/Inv.h"
#include "Source/D2Client/UI/Path.h"
#include "Source/D2Client/UI/npcmenu.h"
#include "Source/D2Client/Unit/Player.h"
#include "Source/D2Common/Stats/StatsEx.h"
#include "Source/D2Lang/StrTable/strtable.h"
#include "Source/D2Win/Src/D2WinFont.h"
#include "Source/D2gfx/Src/D2GFX.h"
#include "Source/Storm/Storm.h"

namespace D2Client { namespace UI { namespace ui {

static BOOL gbUIStatButtonHovered = 0; D2_STATIC_GUARD(gbUIStatButtonHovered, "gbUIStatButtonHovered");
static BOOL gbUISkillButtonHovered = 0; D2_STATIC_GUARD(gbUISkillButtonHovered, "gbUISkillButtonHovered");


// 1.14d mac: 000bf3a7
void __stdcall UI_LoadLevelUpPanelImages() {
    gpUIStatLevelUpPanelImages = ARCHIVE_LoadOverlayImageUsedInGame("Panel\\Level");
    gpUIStatLevelUpButtonImages = ARCHIVE_LoadOverlayImageUsedInGame("Panel\\Levelsocket");
}

void __stdcall UI_FreeLevelUpPanelImages() {
    if (gpUIStatLevelUpPanelImages) {
      Core::Archive::DC6_FreeAndDelete(gpUIStatLevelUpPanelImages);
      gpUIStatLevelUpPanelImages = 0;
    }
    if (!gpUIStatLevelUpButtonImages) {
      return;
    }

    Core::Archive::DC6_FreeAndDelete(gpUIStatLevelUpButtonImages);
    gpUIStatLevelUpButtonImages = 0;
}

// 1.14d mac: 000bf429
void __stdcall UI_UpdateNewStatSkillIcons() {
    int32_t nPointsAvailable;
    eD2UIvarsSetType neD2UIvarsSetType;
    BOOL bUIFlag;
    bUIFlag = GetUIFlag(UI_CONFIG);
    if (bUIFlag) {
      return;
    }

    D2UnitStrc* pUnit;
    pUnit = UNIT::Player::GetPlayerUnit_UI();
    bUIFlag = GetUIFlag(UI_NEWSTATS);
    if (bUIFlag) {
      nPointsAvailable = D2Common::Stats::StatsEx::SERVER_GetUnitStat(pUnit, UNITSTAT_statpts, 0);
      if (nPointsAvailable) {
        goto update_new_skills_icon;
      }

      neD2UIvarsSetType = UI_RESET;
    } else {
      nPointsAvailable = D2Common::Stats::StatsEx::SERVER_GetUnitStat(pUnit, UNITSTAT_statpts, 0);
      if (!nPointsAvailable || (bUIFlag = GetUIFlag(UI_STATSCREEN) , bUIFlag != 0)) {
        goto update_new_skills_icon;
      }

      neD2UIvarsSetType = UI_SET;
    }

    SetUIFlag(UI_NEWSTATS, neD2UIvarsSetType, 0);
    update_new_skills_icon:
    bUIFlag = GetUIFlag(UI_NEWSKILLS);
    if (bUIFlag) {
      nPointsAvailable = D2Common::Stats::StatsEx::SERVER_GetUnitStat(pUnit, UNITSTAT_newskills, 0);
      if (nPointsAvailable <= 0) {
        SetUIFlag(UI_NEWSKILLS, UI_RESET, 0);
        return;
      }
    } else {
      nPointsAvailable = D2Common::Stats::StatsEx::SERVER_GetUnitStat(pUnit, UNITSTAT_newskills, 0);
      if (nPointsAvailable > 0) {
        bUIFlag = GetUIFlag(UI_SKILLTREE);
        if (!bUIFlag) {
          SetUIFlag(UI_NEWSKILLS, UI_SET, 0);
        }
      }
    }
}

// 1.14d mac: 000bf533
BOOL __fastcall UI_IsMouseOnStatButton(int32_t nPanelMode, int32_t nMouseX, int32_t nMouseY) {
    if (nPanelMode == 2) {
      if (nMouseX <= ScreenSizeX / 2 + 0x28) {
        return 0;
      }
      if (nMouseX >= ScreenSizeX / 2 + 0x4a) {
        return 0;
      }
    } else if (nMouseX - 0x29U > 0x20) {
      return 0;
    }
    if (!(nMouseY > Inv::ScreenSizeY - 0x8b && nMouseY < Inv::ScreenSizeY - 0x66)) {
      return 0;
    }

    return 1;
}

// 1.14d mac: 000bf59a
int __stdcall UI_GetNewStatPointsCount() {
    int nMouseX = Cursor::GetMouseX();
    int nMouseY = Cursor::GetMouseY();
    if (nMouseX > ScreenSizeX / 2 - 0xc2 && nMouseX < ScreenSizeX / 2 - 0xa0 && nMouseY > Inv::ScreenSizeY - 0x2a && nMouseY < Inv::ScreenSizeY - 8) {
      return 1;
    }

    return 0;
}

// 1.14d mac: 000bf5f9
BOOL __fastcall UI_IsMouseOnSkillButton(int32_t nPanelMode, int32_t nMouseX, int32_t nMouseY) {
    switch (nPanelMode) {
      case 1:
        if (nMouseX > (ScreenSizeX - ScreenSizeX / 2) - 0x49 && nMouseX < (ScreenSizeX - ScreenSizeX / 2) - 0x28 && nMouseY > Inv::ScreenSizeY - 0x8a && nMouseY < Inv::ScreenSizeY - 0x66) {
          return 1;
        }
        return 0;
      default:
        if (nMouseX > ScreenSizeX - 0x49 && nMouseX < ScreenSizeX - 0x28 && nMouseY > Inv::ScreenSizeY - 0x8a && nMouseY < Inv::ScreenSizeY - 0x66) {
          return 1;
        }
        return 0;
    }
}

// 1.14d mac: 000bf662
int __stdcall UI_GetNewSkillPointsCount() {
    int nMouseX = Cursor::GetMouseX();
    int nMouseY = Cursor::GetMouseY();
    if (nMouseX > ScreenSizeX / 2 + 0xa3 && nMouseX < ScreenSizeX / 2 + 0xc5 && nMouseY > Inv::ScreenSizeY - 0x2a && nMouseY < Inv::ScreenSizeY - 8) {
      return 1;
    }

    return 0;
}

// 1.14d mac: 000bf6c1
void __stdcall INPUT_StatScreenButtonDown(D2UIMouseMsgStrc * pMsg) {
    int nMouseX = pMsg->uLParam.sMousePos.nMouseX;
    int nMouseY = pMsg->uLParam.sMousePos.nMouseY;
    DWORD eResMode = D2gfx::D2GFX::D2GFX_GetResolutionMode();
    if (eResMode == 2 && GetUIFlag(UI_ESCMENU)) {
      return;
    }

    uint32_t eBorderType = Path::DRAW_GetTypeOfBorder();
    if (D2gfx::D2GFX::D2GFX_GetResolutionMode() != 2) {
      if (UI_IsMouseOnStatButton(eBorderType, nMouseX, nMouseY)) {
        gbUIStatButtonHovered = 1;
        Sound::SOUND_PlaySound(SOUND_CURSOR_BUTTON_CLICK, nullptr, 0, 0, 0);
        Cursor::UI_HandleCursorMouseMove(pMsg);
        if (eBorderType == 2 && npcmenu::NPCMENU_IsNpcMenuStateActive()) {
          return;
        }
        pMsg->bHandled = 1;
        pMsg->dwResult = 0;
        Storm::SMsgBreakHandlerChain(pMsg);
        return;
      }
    } else {
      if (UI_GetNewStatPointsCount()) {
        gbUIStatButtonHovered = 1;
        Sound::SOUND_PlaySound(SOUND_CURSOR_BUTTON_CLICK, nullptr, 0, 0, 0);
        Cursor::UI_HandleCursorMouseMove(pMsg);
        if (eBorderType == 2 && npcmenu::NPCMENU_IsNpcMenuStateActive()) {
          return;
        }
        pMsg->bHandled = 1;
        pMsg->dwResult = 0;
        Storm::SMsgBreakHandlerChain(pMsg);
        return;
      }
    }
    pMsg->bHandled = 0;
}

// 1.14d mac: 000bf7a0
void __stdcall INPUT_SkillTreeButtonDown(D2UIMouseMsgStrc * pMsg) {
    int nMouseX = pMsg->uLParam.sMousePos.nMouseX;
    int nMouseY = pMsg->uLParam.sMousePos.nMouseY;
    DWORD eResMode = D2gfx::D2GFX::D2GFX_GetResolutionMode();
    if (eResMode == 2 && GetUIFlag(UI_ESCMENU)) {
      return;
    }

    uint32_t eBorderType = Path::DRAW_GetTypeOfBorder();
    if (D2gfx::D2GFX::D2GFX_GetResolutionMode() != 2) {
      if (UI_IsMouseOnSkillButton(eBorderType, nMouseX, nMouseY)) {
        gbUISkillButtonHovered = 1;
        Sound::SOUND_PlaySound(SOUND_CURSOR_BUTTON_CLICK, nullptr, 0, 0, 0);
        Cursor::UI_HandleCursorMouseMove(pMsg);
        if (eBorderType == 1 && npcmenu::NPCMENU_IsNpcMenuStateActive()) {
          return;
        }
        pMsg->bHandled = 1;
        pMsg->dwResult = 0;
        Storm::SMsgBreakHandlerChain(pMsg);
        return;
      }
    } else {
      if (UI_GetNewSkillPointsCount()) {
        gbUISkillButtonHovered = 1;
        Sound::SOUND_PlaySound(SOUND_CURSOR_BUTTON_CLICK, nullptr, 0, 0, 0);
        Cursor::UI_HandleCursorMouseMove(pMsg);
        if (eBorderType == 1 && npcmenu::NPCMENU_IsNpcMenuStateActive()) {
          return;
        }
        pMsg->bHandled = 1;
        pMsg->dwResult = 0;
        Storm::SMsgBreakHandlerChain(pMsg);
        return;
      }
    }
    pMsg->bHandled = 0;
}

// 1.14d mac: 000bf87f
void __stdcall INPUT_StatScreenButtonUp(D2UIMouseMsgStrc * pMsg) {
    BOOL bEscMenuOpen;
    uint32_t eBorderType;
    uint32_t nMouseX = (uint32_t)pMsg->uLParam.sMousePos.nMouseX;
    uint32_t nMouseY = (uint32_t)pMsg->uLParam.sMousePos.nMouseY;
    DWORD eResMode = D2gfx::D2GFX::D2GFX_GetResolutionMode();
    if (eResMode == 2) {
      bEscMenuOpen = GetUIFlag(UI_ESCMENU);
      if (bEscMenuOpen) {
        return;
      }
    }

    Cursor::UI_HandleCursorMouseUp(pMsg);
    eResMode = D2gfx::D2GFX::D2GFX_GetResolutionMode();
    if (eResMode != 2) {
      if (gbUIStatButtonHovered) {
        eBorderType = Path::DRAW_GetTypeOfBorder();
        bEscMenuOpen = UI_IsMouseOnStatButton(eBorderType, nMouseX, nMouseY);
        if (bEscMenuOpen) {
          gbUIStatButtonHovered = 0;
          SetUIFlag(UI_NEWSTATS, UI_RESET, 0);
          SetUIFlag(UI_STATSCREEN, UI_SET, 0);
          pMsg->bHandled = 1;
          pMsg->dwResult = 0;
          Storm::SMsgBreakHandlerChain(pMsg);
          return;
        }
      }
    } else {
      int nNewStatPoints;
      if (gbUIStatButtonHovered) {
        nNewStatPoints = UI_GetNewStatPointsCount();
        if (nNewStatPoints) {
          gbUIStatButtonHovered = 0;
          SetUIFlag(UI_STATSCREEN, UI_SET, 0);
          pMsg->bHandled = 1;
          pMsg->dwResult = 0;
          Storm::SMsgBreakHandlerChain(pMsg);
          return;
        }
      }
    }

    gbUIStatButtonHovered = 0;
    pMsg->bHandled = 0;
}

// 1.14d mac: 000bf98c
void __stdcall INPUT_SkillTreeButtonUp(D2UIMouseMsgStrc * pMsg) {
    BOOL bEscMenuOpen;
    uint32_t eBorderType;
    int nMouseX = pMsg->uLParam.sMousePos.nMouseX;
    int nMouseY = pMsg->uLParam.sMousePos.nMouseY;
    DWORD eResMode = D2gfx::D2GFX::D2GFX_GetResolutionMode();
    if (eResMode == 2) {
      bEscMenuOpen = GetUIFlag(UI_ESCMENU);
      if (bEscMenuOpen) {
        return;
      }
    }

    Cursor::UI_HandleCursorMouseUp(pMsg);
    eResMode = D2gfx::D2GFX::D2GFX_GetResolutionMode();
    if (eResMode != 2) {
      if (gbUISkillButtonHovered) {
        eBorderType = Path::DRAW_GetTypeOfBorder();
        bEscMenuOpen = UI_IsMouseOnSkillButton(eBorderType, (uint32_t)nMouseX, (uint32_t)nMouseY);
        if (bEscMenuOpen) {
          gbUISkillButtonHovered = 0;
          SetUIFlag(UI_NEWSKILLS, UI_RESET, 0);
          SetUIFlag(UI_SKILLTREE, UI_SET, 0);
          pMsg->bHandled = 1;
          pMsg->dwResult = 0;
          Storm::SMsgBreakHandlerChain(pMsg);
          return;
        }
      }
    } else {
      int nNewSkillPoints;
      if (gbUISkillButtonHovered) {
        nNewSkillPoints = UI_GetNewSkillPointsCount();
        if (nNewSkillPoints) {
          gbUISkillButtonHovered = 0;
          SetUIFlag(UI_SKILLTREE, UI_SET, 0);
          pMsg->bHandled = 1;
          pMsg->dwResult = 0;
          Storm::SMsgBreakHandlerChain(pMsg);
          return;
        }
      }
    }

    gbUISkillButtonHovered = 0;
    pMsg->bHandled = 0;
}

bool __stdcall UI_CanAllocateStatPoint(int32_t nBorderType) {
    if (nBorderType == 3) {
      return true;
    }

    BOOL bUIFlag = GetUIFlag(UI_STATSCREEN);
    if (bUIFlag) {
      return true;
    }

    bUIFlag = GetUIFlag(UI_PARTYSCREEN);
    if (bUIFlag) {
      bUIFlag = GetUIFlag(UI_INVENTORY);
      if (bUIFlag) {
        return true;
      }
    }

    bUIFlag = GetUIFlag(UI_PARTYSCREEN);
    if (bUIFlag) {
      bUIFlag = GetUIFlag(UI_SKILLTREE);
      if (bUIFlag) {
        return true;
      }
    }

    bUIFlag = GetUIFlag(UI_NPCSHOP);
    return bUIFlag;
}

// 1.14d mac: 000bfa99
void __stdcall UI_DrawLevelUpButtonLeft() {
    D2GfxDataStrc sGfxData;
    DWORD eResMode = D2gfx::D2GFX::D2GFX_GetResolutionMode();
    if (eResMode != 2) {
      return;
    }

    memset(&sGfxData, 0, sizeof(sGfxData));
    sGfxData.nDirection = 0;
    sGfxData.pDC6 = gpUIStatLevelUpPanelImages;
    sGfxData.nFrameNumber = 2;
    int bHasPoints = UI_GetNewStatPointsCount();
    if (bHasPoints) {
      BOOL bEscMenuOpen;
      bEscMenuOpen = GetUIFlag(UI_ESCMENU);
      if (!bEscMenuOpen) {
        D2Win::Src::D2WinFont::TEXT_TooltipSetAttributes(D2Lang::StrTable::strtable::GetLocaleString(0xf92), ScreenSizeX / 2 - 0xb3, Inv::ScreenSizeY - 0x32, bEscMenuOpen, true);
      }
    }

    D2gfx::D2GFX::D2GFX_DrawImage(&sGfxData, ScreenSizeX / 2 - 0xc2, Inv::ScreenSizeY - 8, -1, DRAW_SOLID, nullptr);
}

// 1.14d mac: 000bfb96
void __stdcall DRAW_UI_NewStatPoints_II() {
    uint32_t eBorderType = Path::DRAW_GetTypeOfBorder();
    if (D2gfx::D2GFX::D2GFX_GetResolutionMode() != 2 && UI_CanAllocateStatPoint(eBorderType)) {
      gbUIStatButtonHovered = 0;
      return;
    }

    int nButtonX;
    if (eBorderType == 2) {
      nButtonX = ScreenSizeX / 2 + 0x28;
    } else {
      nButtonX = 0x28;
    }

    D2GfxDataStrc sGfxData;
    memset(&sGfxData, 0, sizeof(sGfxData));
    sGfxData.nDirection = 0;
    sGfxData.pDC6 = gpUIStatLevelUpButtonImages;
    sGfxData.nFrameNumber = 0;
    int nButtonWidth = D2CMP::SRC::CelCmp::GetDC6Width(D2CMP::SRC::CelCmp::CELCMP_GetDC6BlockFromGfxData(&sGfxData));
    int nTextWidth = D2Win::Src::D2WinFont::DRAW_text0(D2Lang::StrTable::strtable::GetLocaleString(0xf92));
    if (D2gfx::D2GFX::D2GFX_GetResolutionMode() != 2) {
      D2Win::Src::D2WinFont::DRAW_text(D2Lang::StrTable::strtable::GetLocaleString(0xf92), nButtonWidth / 2 - nTextWidth / 2 + nButtonX + 1, Inv::ScreenSizeY - 0x8e, 0, 0);
      D2gfx::D2GFX::D2GFX_DrawImage(&sGfxData, nButtonX, Inv::ScreenSizeY - 0x69, -1, DRAW_SOLID, nullptr);
    }

    memset(&sGfxData, 0, sizeof(sGfxData));
    sGfxData.nDirection = 0;
    sGfxData.pDC6 = gpUIStatLevelUpPanelImages;
    if (D2gfx::D2GFX::D2GFX_GetResolutionMode() != 2) {
      if (gbUIStatButtonHovered && UI_IsMouseOnStatButton(eBorderType, Cursor::GetMouseX(), Cursor::GetMouseY())) {
        sGfxData.nFrameNumber = 1;
      } else {
        sGfxData.nFrameNumber = 0;
      }
    } else {
      if (gbUIStatButtonHovered && UI_GetNewStatPointsCount()) {
        sGfxData.nFrameNumber = 1;
      } else {
        sGfxData.nFrameNumber = 0;
      }
    }
    D2CMP::SRC::CelCmp::GetDC6Width(D2CMP::SRC::CelCmp::CELCMP_GetDC6BlockFromGfxData(&sGfxData));
    D2Win::Src::D2WinFont::DRAW_text0(D2Lang::StrTable::strtable::GetLocaleString(0xf92));
    if (D2gfx::D2GFX::D2GFX_GetResolutionMode() != 2) {
      D2gfx::D2GFX::D2GFX_DrawImage(&sGfxData, nButtonX + 3, Inv::ScreenSizeY - 0x6d, -1, DRAW_SOLID, nullptr);
      return;
    }

    if (UI_GetNewStatPointsCount() && !GetUIFlag(UI_ESCMENU)) {
      D2Win::Src::D2WinFont::TEXT_TooltipSetAttributes(D2Lang::StrTable::strtable::GetLocaleString(0xf92), ScreenSizeX / 2 - 0xb3, Inv::ScreenSizeY - 0x32, 0, 1);
    }
    D2gfx::D2GFX::D2GFX_DrawImage(&sGfxData, ScreenSizeX / 2 - 0xc2, Inv::ScreenSizeY - 8, -1, DRAW_SOLID, nullptr);
}

// Returns a byte in AL (callers test AL); EAX is not an argument.
bool __stdcall UI_GetNewSkillPointsForClass(int32_t nCharClass) {
    if (nCharClass == 3) {
      return true;
    }

    if (GetUIFlag(UI_SKILLTREE)) {
      return true;
    }

    if (GetUIFlag(UI_NPCSHOP)) {
      return true;
    }

    if (GetUIFlag(UI_PARTYSCREEN) && GetUIFlag(UI_INVENTORY)) {
      return true;
    }

    return false;
}

// 1.14d mac: 000bfeb5
void __stdcall UI_DrawLevelUpButtonRight() {
    D2GfxDataStrc sGfxData;
    DWORD eResMode = D2gfx::D2GFX::D2GFX_GetResolutionMode();
    if (eResMode != 2) {
      return;
    }

    memset(&sGfxData, 0, sizeof(sGfxData));
    sGfxData.nDirection = 0;
    sGfxData.pDC6 = gpUIStatLevelUpPanelImages;
    sGfxData.nFrameNumber = 2;
    int bHasPoints = UI_GetNewSkillPointsCount();
    if (bHasPoints) {
      BOOL bEscMenuOpen;
      bEscMenuOpen = GetUIFlag(UI_ESCMENU);
      if (!bEscMenuOpen) {
        D2Win::Src::D2WinFont::TEXT_TooltipSetAttributes(D2Lang::StrTable::strtable::GetLocaleString(0xf93), ScreenSizeX / 2 + 0xb2, Inv::ScreenSizeY - 0x32, bEscMenuOpen, true);
      }
    }

    D2gfx::D2GFX::D2GFX_DrawImage(&sGfxData, ScreenSizeX / 2 + 0xa3, Inv::ScreenSizeY - 8, -1, DRAW_SOLID, nullptr);
}

// 1.14d mac: 000bffb2
void __stdcall Draw_UI_NewStatPoints() {
    uint32_t eBorderType = Path::DRAW_GetTypeOfBorder();
    if (D2gfx::D2GFX::D2GFX_GetResolutionMode() != 2 && UI_GetNewSkillPointsForClass(eBorderType)) {
      gbUISkillButtonHovered = 0;
      return;
    }

    int nButtonX;
    if (eBorderType == 1) {
      nButtonX = ScreenSizeX - ScreenSizeX / 2 - 0x49;
    } else {
      nButtonX = ScreenSizeX - 0x49;
    }

    D2GfxDataStrc sGfxData;
    memset(&sGfxData, 0, sizeof(sGfxData));
    sGfxData.nDirection = 0;
    sGfxData.pDC6 = gpUIStatLevelUpButtonImages;
    sGfxData.nFrameNumber = 0;
    int nButtonWidth = D2CMP::SRC::CelCmp::GetDC6Width(D2CMP::SRC::CelCmp::CELCMP_GetDC6BlockFromGfxData(&sGfxData));
    int nTextWidth = D2Win::Src::D2WinFont::DRAW_text0(D2Lang::StrTable::strtable::GetLocaleString(0xf93));
    if (D2gfx::D2GFX::D2GFX_GetResolutionMode() != 2) {
      D2Win::Src::D2WinFont::DRAW_text(D2Lang::StrTable::strtable::GetLocaleString(0xf93), nButtonWidth / 2 - nTextWidth / 2 + nButtonX + 1, Inv::ScreenSizeY - 0x8e, 0, 0);
      D2gfx::D2GFX::D2GFX_DrawImage(&sGfxData, nButtonX, Inv::ScreenSizeY - 0x69, -1, DRAW_SOLID, nullptr);
    }

    memset(&sGfxData, 0, sizeof(sGfxData));
    sGfxData.nDirection = 0;
    sGfxData.pDC6 = gpUIStatLevelUpPanelImages;
    if (D2gfx::D2GFX::D2GFX_GetResolutionMode() != 2) {
      if (gbUISkillButtonHovered && UI_IsMouseOnSkillButton(eBorderType, Cursor::GetMouseX(), Cursor::GetMouseY())) {
        sGfxData.nFrameNumber = 1;
      } else {
        sGfxData.nFrameNumber = 0;
      }
    } else {
      if (gbUISkillButtonHovered && UI_GetNewSkillPointsCount()) {
        sGfxData.nFrameNumber = 1;
      } else {
        sGfxData.nFrameNumber = 0;
      }
    }
    D2CMP::SRC::CelCmp::GetDC6Width(D2CMP::SRC::CelCmp::CELCMP_GetDC6BlockFromGfxData(&sGfxData));
    D2Win::Src::D2WinFont::DRAW_text0(D2Lang::StrTable::strtable::GetLocaleString(0xf93));
    if (D2gfx::D2GFX::D2GFX_GetResolutionMode() != 2) {
      D2gfx::D2GFX::D2GFX_DrawImage(&sGfxData, nButtonX + 3, Inv::ScreenSizeY - 0x6d, -1, DRAW_SOLID, nullptr);
      return;
    }

    if (UI_GetNewSkillPointsCount() && !GetUIFlag(UI_ESCMENU)) {
      D2Win::Src::D2WinFont::TEXT_TooltipSetAttributes(D2Lang::StrTable::strtable::GetLocaleString(0xf93), ScreenSizeX / 2 + 0xb2, Inv::ScreenSizeY - 0x32, 0, 1);
    }
    D2gfx::D2GFX::D2GFX_DrawImage(&sGfxData, ScreenSizeX / 2 + 0xa3, Inv::ScreenSizeY - 8, -1, DRAW_SOLID, nullptr);
}

}}} // namespace D2Client::UI::ui
