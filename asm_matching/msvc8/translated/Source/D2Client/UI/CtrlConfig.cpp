// The control-configuration screen: its own 1.14d object (004a43e0..004a6460), between the quest
// log and the level-up buttons, far outside ui.cpp's run (00452000..00457440). Its static
// initializer sits apart from ui.cpp's too (006cace0, after other objects' initializers). The
// object never expanded SetUIFlag, which ui.cpp marks inline: CONTROLCONFIG_SaveAndCancel,
// CONTROLCONFIG_RevertAndClose and INPUT_ConfigCancel call 00455f20. The name is from the content;
// no __FILE__ names it.

#include "Source/D2Client/UI/ui.h"
#include "Source/D2Client/D2Client.globals.h"
#include "Source/D2Headers/d2_platform.h"
#include "Source/D2Client/UI/ui.data.h"
#include "Source/D2Client/Core/Archive.h"
#include "Source/D2Client/D2GfxDataStrc.h"
#include "Source/D2Client/Engine/Cursor.h"
#include "Source/D2Client/Engine/Gfx.h"
#include "Source/D2Client/Game/Game.h"
#include "Source/D2Client/Game/Select.h"
#include "Source/D2Client/Message.h"
#include "Source/D2Client/Sound/Sound.h"
#include "Source/D2Client/UI/CmdTbl.h"
#include "Source/D2Client/UI/EscMenu.h"
#include "Source/D2Lang/StrTable/strtable.h"
#include "Source/D2Win/Src/D2WinFont.h"
#include "Source/D2gfx/Src/D2GFX.h"
#include "Source/Storm/Storm.h"

namespace D2Client { namespace UI { namespace ui {

static D2ConfigControlDescStrc * gpStatDescriptorTable = (D2ConfigControlDescStrc *)&gaConfigControlBindings; D2_STATIC_GUARD(gpStatDescriptorTable, "gpStatDescriptorTable");
static int nConfigControlSelected = 0x1; D2_STATIC_GUARD(nConfigControlSelected, "nConfigControlSelected");
static D2UIConfigTabEntryStrc g_UIConfigTabTable[3] = {
    {
        /* .nLabelStringId = */ 0xf86,
        /* .pfnAction = */ &D2Client::UI::ui::CONTROLCONFIG_RevertAndClose,
        /* .nTabId = */ 0x1,
        /* .aBounds = */ { 0, 0, 0, 0 }
    },
    {
        /* .nLabelStringId = */ 0xf84,
        /* .pfnAction = */ (pfnUIConfigTabAction)&D2Client::UI::ui::UIAction_ResetKeyBindingsToDefaults,
        /* .nTabId = */ 0x3,
        /* .aBounds = */ { 0, 0, 0, 0 }
    },
    {
        /* .nLabelStringId = */ 0xf85,
        /* .pfnAction = */ &D2Client::UI::ui::CONTROLCONFIG_SaveAndCancel,
        /* .nTabId = */ 0x2,
        /* .aBounds = */ { 0, 0, 0, 0 }
    }
}; D2_STATIC_GUARD(g_UIConfigTabTable, "g_UIConfigTabTable");
static uint32_t gnConfigBindingFirstClick = 0x1; D2_STATIC_GUARD(gnConfigBindingFirstClick, "gnConfigBindingFirstClick");
static D2UIFlagInitStrc gsUIFlagInit1 = {
    /* .eEventType = */ 0x0,
    /* .nMessageOrKeyCode = */ 0x207,
    /* .pfHandler = */ &D2Client::UI::ui::INPUT_ConfigMouseClick
}; D2_STATIC_GUARD(gsUIFlagInit1, "gsUIFlagInit1");
static D2UIFlagInitStrc gsUIFlagInit0[6] = {
    {
        /* .eEventType = */ 0x0,
        /* .nMessageOrKeyCode = */ 0x201,
        /* .pfHandler = */ &D2Client::UI::ui::INPUT_ConfigScreenOpen
    },
    {
        /* .eEventType = */ 0x0,
        /* .nMessageOrKeyCode = */ 0x204,
        /* .pfHandler = */ &D2Client::UI::ui::INPUT_ConfigScreenOpen
    },
    {
        /* .eEventType = */ 0x0,
        /* .nMessageOrKeyCode = */ 0x100,
        /* .pfHandler = */ &D2Client::UI::ui::INPUT_ConfigKeyBind
    },
    {
        /* .eEventType = */ 0x0,
        /* .nMessageOrKeyCode = */ 0x104,
        /* .pfHandler = */ &D2Client::UI::ui::INPUT_ConfigKeyBind
    },
    {
        /* .eEventType = */ 0x0,
        /* .nMessageOrKeyCode = */ 0x101,
        /* .pfHandler = */ &D2Client::UI::ui::INPUT_ConfigKeyBindAlternate
    },
    {
        /* .eEventType = */ 0x0,
        /* .nMessageOrKeyCode = */ 0x105,
        /* .pfHandler = */ &D2Client::UI::ui::INPUT_ConfigKeyBindAlternate
    }
}; D2_STATIC_GUARD(gsUIFlagInit0, "gsUIFlagInit0");
static D2UIFlagInitStrc gsUIFlagInit2 = {
    /* .eEventType = */ 0x0,
    /* .nMessageOrKeyCode = */ 0x20b,
    /* .pfHandler = */ &D2Client::UI::ui::INPUT_ConfigMouseButtonHandler
}; D2_STATIC_GUARD(gsUIFlagInit2, "gsUIFlagInit2");
static D2UIFlagInitStrc gsUIFlagInit3 = {
    /* .eEventType = */ 0x0,
    /* .nMessageOrKeyCode = */ 0x20a,
    /* .pfHandler = */ &D2Client::UI::ui::INPUT_ConfigMouseWheelScroll
}; D2_STATIC_GUARD(gsUIFlagInit3, "gsUIFlagInit3");
static int gnUICtrlConfigTotalRows = 0; D2_STATIC_GUARD(gnUICtrlConfigTotalRows, "gnUICtrlConfigTotalRows");
static int gnUICtrlConfigScrollMaxLines = 0; D2_STATIC_GUARD(gnUICtrlConfigScrollMaxLines, "gnUICtrlConfigScrollMaxLines");
static int gnUICtrlConfigColumnWidth = 0; D2_STATIC_GUARD(gnUICtrlConfigColumnWidth, "gnUICtrlConfigColumnWidth");
static uint32_t gnUICtrlConfigMouseButtonState = 0; D2_STATIC_GUARD(gnUICtrlConfigMouseButtonState, "gnUICtrlConfigMouseButtonState");
static uint32_t gnUICtrlConfigButton3State = 0; D2_STATIC_GUARD(gnUICtrlConfigButton3State, "gnUICtrlConfigButton3State");
static int gaControlConfigRegionMouseState[7] = {0}; D2_STATIC_GUARD(gaControlConfigRegionMouseState, "gaControlConfigRegionMouseState");
static int gnUICtrlConfigScrollOffset = 0; D2_STATIC_GUARD(gnUICtrlConfigScrollOffset, "gnUICtrlConfigScrollOffset");
static int g_ControlConfigUIState = 0; D2_STATIC_GUARD(g_ControlConfigUIState, "g_ControlConfigUIState");
static int gnUICtrlConfigActiveButton = 0; D2_STATIC_GUARD(gnUICtrlConfigActiveButton, "gnUICtrlConfigActiveButton");
static BOOL gbUICtrlConfigKeyBindMode = 0; D2_STATIC_GUARD(gbUICtrlConfigKeyBindMode, "gbUICtrlConfigKeyBindMode");
static DC6 * gpUICtrlConfigScrollbarDC6 = 0; D2_STATIC_GUARD(gpUICtrlConfigScrollbarDC6, "gpUICtrlConfigScrollbarDC6");
static int gnUICtrlConfigPendingKeyStrId = 0; D2_STATIC_GUARD(gnUICtrlConfigPendingKeyStrId, "gnUICtrlConfigPendingKeyStrId");
static unsigned int gdwUICtrlConfigKeyBindTimestamp = {0}; D2_STATIC_GUARD(gdwUICtrlConfigKeyBindTimestamp, "gdwUICtrlConfigKeyBindTimestamp");
static int gnUICtrlConfigScrollPosition = 0; D2_STATIC_GUARD(gnUICtrlConfigScrollPosition, "gnUICtrlConfigScrollPosition");


static inline int UI_GetConfigListTop() {
    return (WindowSizeY - 0x1a4) / 2;
}

// The key-binding list's row count, the rows it shows and the scroll track's cell count. The
// binary keeps the list-top arithmetic these expand to instead of folding it to a constant.
static inline int UI_GetConfigListRows() {
    return ((UI_GetConfigListTop() + 0x16c) - (UI_GetConfigListTop() + 0x28)) / 0x12;
}

static inline int UI_GetConfigVisibleLines() {
    return UI_GetConfigListRows() - 3;
}

static inline int UI_GetConfigTrackCels() {
    return (UI_GetConfigListRows() * 0x12 - 0x4e) / 0xc + 1;
}

void __stdcall UI_InitializeStatDescriptionPointers() {
    // Static local variables (originally global data)
    static D2ConfigControlDescStrc gaConfigControlBindingsExpansion[62] = {
    {
        /* .nCmdIndex = */ 0x0,
        /* .wStrId = */ 0xf54,
        /* ._pad = */ { '\x00', '\x00', '\x00', '\x00' }
    },
    {
        /* .nCmdIndex = */ 0x1,
        /* .wStrId = */ 0xf55,
        /* ._pad = */ { '\x00', '\x00', '\x00', '\x00' }
    },
    {
        /* .nCmdIndex = */ 0x2,
        /* .wStrId = */ 0xf56,
        /* ._pad = */ { '\x00', '\x00', '\x00', '\x00' }
    },
    {
        /* .nCmdIndex = */ 0x36,
        /* .wStrId = */ 0x58c7,
        /* ._pad = */ { '\x00', '\x00', '\x00', '\x00' }
    },
    {
        /* .nCmdIndex = */ 0x3,
        /* .wStrId = */ 0xf57,
        /* ._pad = */ { '\x00', '\x00', '\x00', '\x00' }
    },
    {
        /* .nCmdIndex = */ 0x4,
        /* .wStrId = */ 0xf58,
        /* ._pad = */ { '\x00', '\x00', '\x00', '\x00' }
    },
    {
        /* .nCmdIndex = */ 0x6,
        /* .wStrId = */ 0xf5d,
        /* ._pad = */ { '\x00', '\x00', '\x00', '\x00' }
    },
    {
        /* .nCmdIndex = */ 0x39,
        /* .wStrId = */ 0x0,
        /* ._pad = */ { '\x00', '\x00', '\x00', '\x00' }
    },
    {
        /* .nCmdIndex = */ 0xc,
        /* .wStrId = */ 0xf5e,
        /* ._pad = */ { '\x00', '\x00', '\x00', '\x00' }
    },
    {
        /* .nCmdIndex = */ 0xd,
        /* .wStrId = */ 0x2a51,
        /* ._pad = */ { '\x00', '\x00', '\x00', '\x00' }
    },
    {
        /* .nCmdIndex = */ 0xe,
        /* .wStrId = */ 0xf60,
        /* ._pad = */ { '\x00', '\x00', '\x00', '\x00' }
    },
    {
        /* .nCmdIndex = */ 0xf,
        /* .wStrId = */ 0xf61,
        /* ._pad = */ { '\x00', '\x00', '\x00', '\x00' }
    },
    {
        /* .nCmdIndex = */ 0x10,
        /* .wStrId = */ 0xf62,
        /* ._pad = */ { '\x00', '\x00', '\x00', '\x00' }
    },
    {
        /* .nCmdIndex = */ 0x11,
        /* .wStrId = */ 0xf63,
        /* ._pad = */ { '\x00', '\x00', '\x00', '\x00' }
    },
    {
        /* .nCmdIndex = */ 0x12,
        /* .wStrId = */ 0xf64,
        /* ._pad = */ { '\x00', '\x00', '\x00', '\x00' }
    },
    {
        /* .nCmdIndex = */ 0x13,
        /* .wStrId = */ 0xf65,
        /* ._pad = */ { '\x00', '\x00', '\x00', '\x00' }
    },
    {
        /* .nCmdIndex = */ 0x14,
        /* .wStrId = */ 0xf66,
        /* ._pad = */ { '\x00', '\x00', '\x00', '\x00' }
    },
    {
        /* .nCmdIndex = */ 0x15,
        /* .wStrId = */ 0xf67,
        /* ._pad = */ { '\x00', '\x00', '\x00', '\x00' }
    },
    {
        /* .nCmdIndex = */ 0x2e,
        /* .wStrId = */ 0x58bd,
        /* ._pad = */ { '\x00', '\x00', '\x00', '\x00' }
    },
    {
        /* .nCmdIndex = */ 0x2f,
        /* .wStrId = */ 0x58be,
        /* ._pad = */ { '\x00', '\x00', '\x00', '\x00' }
    },
    {
        /* .nCmdIndex = */ 0x30,
        /* .wStrId = */ 0x58bf,
        /* ._pad = */ { '\x00', '\x00', '\x00', '\x00' }
    },
    {
        /* .nCmdIndex = */ 0x31,
        /* .wStrId = */ 0x58c0,
        /* ._pad = */ { '\x00', '\x00', '\x00', '\x00' }
    },
    {
        /* .nCmdIndex = */ 0x32,
        /* .wStrId = */ 0x58c1,
        /* ._pad = */ { '\x00', '\x00', '\x00', '\x00' }
    },
    {
        /* .nCmdIndex = */ 0x33,
        /* .wStrId = */ 0x58c2,
        /* ._pad = */ { '\x00', '\x00', '\x00', '\x00' }
    },
    {
        /* .nCmdIndex = */ 0x34,
        /* .wStrId = */ 0x58c3,
        /* ._pad = */ { '\x00', '\x00', '\x00', '\x00' }
    },
    {
        /* .nCmdIndex = */ 0x35,
        /* .wStrId = */ 0x58c4,
        /* ._pad = */ { '\x00', '\x00', '\x00', '\x00' }
    },
    {
        /* .nCmdIndex = */ 0x27,
        /* .wStrId = */ 0xf68,
        /* ._pad = */ { '\x00', '\x00', '\x00', '\x00' }
    },
    {
        /* .nCmdIndex = */ 0x28,
        /* .wStrId = */ 0xf69,
        /* ._pad = */ { '\x00', '\x00', '\x00', '\x00' }
    },
    {
        /* .nCmdIndex = */ 0x39,
        /* .wStrId = */ 0x0,
        /* ._pad = */ { '\x00', '\x00', '\x00', '\x00' }
    },
    {
        /* .nCmdIndex = */ 0x16,
        /* .wStrId = */ 0xf6a,
        /* ._pad = */ { '\x00', '\x00', '\x00', '\x00' }
    },
    {
        /* .nCmdIndex = */ 0x17,
        /* .wStrId = */ 0xf6b,
        /* ._pad = */ { '\x00', '\x00', '\x00', '\x00' }
    },
    {
        /* .nCmdIndex = */ 0x18,
        /* .wStrId = */ 0xf6c,
        /* ._pad = */ { '\x00', '\x00', '\x00', '\x00' }
    },
    {
        /* .nCmdIndex = */ 0x19,
        /* .wStrId = */ 0xf6d,
        /* ._pad = */ { '\x00', '\x00', '\x00', '\x00' }
    },
    {
        /* .nCmdIndex = */ 0x1a,
        /* .wStrId = */ 0xf6e,
        /* ._pad = */ { '\x00', '\x00', '\x00', '\x00' }
    },
    {
        /* .nCmdIndex = */ 0x2c,
        /* .wStrId = */ 0x58c6,
        /* ._pad = */ { '\x00', '\x00', '\x00', '\x00' }
    },
    {
        /* .nCmdIndex = */ 0x39,
        /* .wStrId = */ 0x0,
        /* ._pad = */ { '\x00', '\x00', '\x00', '\x00' }
    },
    {
        /* .nCmdIndex = */ 0x5,
        /* .wStrId = */ 0xf59,
        /* ._pad = */ { '\x00', '\x00', '\x00', '\x00' }
    },
    {
        /* .nCmdIndex = */ 0x22,
        /* .wStrId = */ 0xf7e,
        /* ._pad = */ { '\x00', '\x00', '\x00', '\x00' }
    },
    {
        /* .nCmdIndex = */ 0x23,
        /* .wStrId = */ 0xf7f,
        /* ._pad = */ { '\x00', '\x00', '\x00', '\x00' }
    },
    {
        /* .nCmdIndex = */ 0x24,
        /* .wStrId = */ 0xf80,
        /* ._pad = */ { '\x00', '\x00', '\x00', '\x00' }
    },
    {
        /* .nCmdIndex = */ 0x25,
        /* .wStrId = */ 0xf81,
        /* ._pad = */ { '\x00', '\x00', '\x00', '\x00' }
    },
    {
        /* .nCmdIndex = */ 0x2b,
        /* .wStrId = */ 0xf8e,
        /* ._pad = */ { '\x00', '\x00', '\x00', '\x00' }
    },
    {
        /* .nCmdIndex = */ 0x39,
        /* .wStrId = */ 0x0,
        /* ._pad = */ { '\x00', '\x00', '\x00', '\x00' }
    },
    {
        /* .nCmdIndex = */ 0x7,
        /* .wStrId = */ 0xf5a,
        /* ._pad = */ { '\x00', '\x00', '\x00', '\x00' }
    },
    {
        /* .nCmdIndex = */ 0x8,
        /* .wStrId = */ 0xf5b,
        /* ._pad = */ { '\x00', '\x00', '\x00', '\x00' }
    },
    {
        /* .nCmdIndex = */ 0x9,
        /* .wStrId = */ 0xf8f,
        /* ._pad = */ { '\x00', '\x00', '\x00', '\x00' }
    },
    {
        /* .nCmdIndex = */ 0xa,
        /* .wStrId = */ 0xf91,
        /* ._pad = */ { '\x00', '\x00', '\x00', '\x00' }
    },
    {
        /* .nCmdIndex = */ 0xb,
        /* .wStrId = */ 0xf90,
        /* ._pad = */ { '\x00', '\x00', '\x00', '\x00' }
    },
    {
        /* .nCmdIndex = */ 0x2d,
        /* .wStrId = */ 0x58c5,
        /* ._pad = */ { '\x00', '\x00', '\x00', '\x00' }
    },
    {
        /* .nCmdIndex = */ 0x39,
        /* .wStrId = */ 0x0,
        /* ._pad = */ { '\x00', '\x00', '\x00', '\x00' }
    },
    {
        /* .nCmdIndex = */ 0x1b,
        /* .wStrId = */ 0xf77,
        /* ._pad = */ { '\x00', '\x00', '\x00', '\x00' }
    },
    {
        /* .nCmdIndex = */ 0x1c,
        /* .wStrId = */ 0xf78,
        /* ._pad = */ { '\x00', '\x00', '\x00', '\x00' }
    },
    {
        /* .nCmdIndex = */ 0x1d,
        /* .wStrId = */ 0xf79,
        /* ._pad = */ { '\x00', '\x00', '\x00', '\x00' }
    },
    {
        /* .nCmdIndex = */ 0x1e,
        /* .wStrId = */ 0xf7a,
        /* ._pad = */ { '\x00', '\x00', '\x00', '\x00' }
    },
    {
        /* .nCmdIndex = */ 0x1f,
        /* .wStrId = */ 0xf7b,
        /* ._pad = */ { '\x00', '\x00', '\x00', '\x00' }
    },
    {
        /* .nCmdIndex = */ 0x20,
        /* .wStrId = */ 0xf7c,
        /* ._pad = */ { '\x00', '\x00', '\x00', '\x00' }
    },
    {
        /* .nCmdIndex = */ 0x21,
        /* .wStrId = */ 0xf7d,
        /* ._pad = */ { '\x00', '\x00', '\x00', '\x00' }
    },
    {
        /* .nCmdIndex = */ 0x37,
        /* .wStrId = */ 0x2b4b,
        /* ._pad = */ { '\x00', '\x00', '\x00', '\x00' }
    },
    {
        /* .nCmdIndex = */ 0x39,
        /* .wStrId = */ 0x0,
        /* ._pad = */ { '\x00', '\x00', '\x00', '\x00' }
    },
    {
        /* .nCmdIndex = */ 0x2a,
        /* .wStrId = */ 0xf83,
        /* ._pad = */ { '\x00', '\x00', '\x00', '\x00' }
    },
    {
        /* .nCmdIndex = */ 0x26,
        /* .wStrId = */ 0xf82,
        /* ._pad = */ { '\x00', '\x00', '\x00', '\x00' }
    },
    {
        /* .nCmdIndex = */ 0x29,
        /* .wStrId = */ 0xf8d,
        /* ._pad = */ { '\x00', '\x00', '\x00', '\x00' }
    }
}; D2_STATIC_GUARD(gaConfigControlBindingsExpansion, "D2Client::UI::ui::UI_InitializeStatDescriptionPointers::gaConfigControlBindingsExpansion");

    if (GAME::Game::CLIENT_CheckExpansion()) {
      gpStatDescriptorTable = gaConfigControlBindingsExpansion;
      gnUICtrlConfigTotalRows = 0x3e;
      gnUICtrlConfigScrollMaxLines = UI_GetConfigTrackCels() * UI_GetConfigVisibleLines() / gnUICtrlConfigTotalRows;
      gnUICtrlConfigColumnWidth = gnUICtrlConfigTotalRows - UI_GetConfigVisibleLines();
    } else {
      gpStatDescriptorTable = gaConfigControlBindings;
      gnUICtrlConfigTotalRows = 0x33;
      gnUICtrlConfigScrollMaxLines = UI_GetConfigTrackCels() * UI_GetConfigVisibleLines() / gnUICtrlConfigTotalRows;
      gnUICtrlConfigColumnWidth = gnUICtrlConfigTotalRows - UI_GetConfigVisibleLines();
    }
}

// Control-configuration panel geometry: the list box, its scroll track and the visible line count.
#define UI_CTRLCFG_LIST_TOP() ((WindowSizeY - 0x1a4) / 2)
#define UI_CTRLCFG_TRACK_TOP() (UI_CTRLCFG_LIST_TOP() + 0x2f)
#define UI_CTRLCFG_TRACK_BOTTOM() (UI_CTRLCFG_LIST_TOP() + 0x125)
#define UI_CTRLCFG_THUMB_HEIGHT() (gnUICtrlConfigScrollMaxLines * 12)
#define UI_CTRLCFG_TRACK_SPAN() (UI_CTRLCFG_TRACK_BOTTOM() - UI_CTRLCFG_TRACK_TOP() - UI_CTRLCFG_THUMB_HEIGHT())
#define UI_CTRLCFG_VISIBLE_LINES() (((UI_CTRLCFG_LIST_TOP() + 0x136) - (UI_CTRLCFG_LIST_TOP() + 0x28)) / 0x12)

inline int __stdcall UI_GetControlConfigRowCount() {
    int nRows = gnUICtrlConfigTotalRows;
    for (int i = 0; i < UI_CTRLCFG_VISIBLE_LINES(); i++) {
      if (--nRows <= 0) {
        return 0;
      }
    }

    return nRows;
}

// 1.14d mac: 000cdbd0
D2_INLINE void __fastcall UI_ScrollConfigListVertical(int32_t nSteps) {
    if (nSteps < -1) {
      for (int32_t i = nSteps; i < 0; i++) {
        UI_ScrollConfigListVertical(-1);
      }

      return;
    }
    if (nSteps > 1) {
      for (int32_t i = 0; i < nSteps; i++) {
        UI_ScrollConfigListVertical(1);
      }

      return;
    }

    const int nMaxOffset = UI_GetControlConfigRowCount();
    if (nSteps < 0) {
      const int nNewOffset = gnUICtrlConfigScrollOffset <= 0 ? gnUICtrlConfigScrollOffset : gnUICtrlConfigScrollOffset - 1;
      if (nNewOffset >= 0) {
        gnUICtrlConfigScrollOffset = nNewOffset;
      }
    } else if (nSteps > 0) {
      const int nNewOffset = gnUICtrlConfigScrollOffset >= nMaxOffset ? gnUICtrlConfigScrollOffset : gnUICtrlConfigScrollOffset + 1;
      if (nNewOffset <= nMaxOffset) {
        gnUICtrlConfigScrollOffset = nNewOffset;
      }
    }

    gnUICtrlConfigScrollPosition = UI_CTRLCFG_TRACK_SPAN() * gnUICtrlConfigScrollOffset / nMaxOffset + UI_CTRLCFG_TRACK_TOP();
}

// 1.14d mac: 000cdd36
void __fastcall UI_ScrollConfigListHorizontal(int32_t nSteps) {
    if (!nSteps) {
      return;
    }
    if (nSteps < -1) {
      for (int32_t i = nSteps; i < 0; i++) {
        UI_ScrollConfigListHorizontal(-1);
      }

      return;
    }
    if (nSteps > 1) {
      for (int32_t i = 0; i < nSteps; i++) {
        UI_ScrollConfigListHorizontal(1);
      }

      return;
    }

    const int nRowCount = gnUICtrlConfigTotalRows;
    if (nSteps < 0) {
      const int nNewRow = g_ControlConfigUIState <= 0 ? g_ControlConfigUIState : g_ControlConfigUIState - 1;
      if (nNewRow >= 0) {
        g_ControlConfigUIState = nNewRow;
      }
    } else if (nSteps > 0 && g_ControlConfigUIState < nRowCount) {
      const int nNewRow = g_ControlConfigUIState + 1;
      if (nNewRow < nRowCount) {
        g_ControlConfigUIState = nNewRow;
      }
    }

    const int nSelectedRow = g_ControlConfigUIState;
    int nScrollOffset = gnUICtrlConfigScrollOffset;
    if (nSelectedRow < nScrollOffset) {
      gnUICtrlConfigScrollOffset = nSelectedRow;
      gnUICtrlConfigScrollPosition = UI_CTRLCFG_TRACK_SPAN() * nSelectedRow / UI_GetControlConfigRowCount() + UI_CTRLCFG_TRACK_TOP();
      return;
    }

    while (true) {
      int nLastVisibleRow = nScrollOffset;
      for (int nLine = 0; nLastVisibleRow < nRowCount && nLine < UI_CTRLCFG_VISIBLE_LINES(); nLine++) {
        nLastVisibleRow++;
      }

      if (g_ControlConfigUIState < nLastVisibleRow) {
        break;
      }

      const int nMaxOffset = UI_GetControlConfigRowCount();
      const int nNewOffset = nScrollOffset >= nMaxOffset ? nScrollOffset : nScrollOffset + 1;
      if (nNewOffset <= nMaxOffset) {
        nScrollOffset = nNewOffset;
      }

      gnUICtrlConfigScrollPosition = UI_CTRLCFG_TRACK_SPAN() * nScrollOffset / nMaxOffset + UI_CTRLCFG_TRACK_TOP();
    }

    gnUICtrlConfigScrollOffset = nScrollOffset;
}

// 1.14d mac: 000ce8ba
static int32_t UI_GetControlConfigRowAtY(int32_t nMouseY) {
    int nCurRow = gnUICtrlConfigScrollOffset;
    const int nRowCount = gnUICtrlConfigTotalRows;
    int nLine = 0;
    if (nCurRow < nRowCount) {
      int nRowY = UI_CTRLCFG_LIST_TOP() + 0x3a;
      do {
        if (nLine >= UI_CTRLCFG_VISIBLE_LINES()) {
          break;
        }
        if (nMouseY <= nRowY) {
          return nCurRow;
        }

        nCurRow++;
        nLine++;
        nRowY += 0x12;
      } while (nCurRow < nRowCount);

      if (nCurRow < nRowCount) {
        return nCurRow;
      }
    }

    return nRowCount < 0 ? nRowCount : nRowCount - 1;
}

uint32_t __stdcall UI_IsMouseInRightColumn(int32_t nMouseX) {
    int nScreenLeftMargin = (ScreenSizeX - 0x26c) / 2;
    return (uint32_t)(nMouseX < nScreenLeftMargin + 0x12 + (ScreenSizeX + nScreenLeftMargin * -2 - 0x31) / 3 * 2);
}

// Returns the index (0-2) of the control-config tab whose bounds contain
// (nMouseX, nMouseY), or 3 when none does. ECX is the table offset, zeroed
// at 004a47c2, not a parameter; ESI is compared with the x bounds and EDX
// with the y bounds (1.14d asm 004a47c4-004a47dc).
// 1.14d mac: 000ce7ff
static int32_t UI_GetControlConfigTabIndex(int32_t nMouseX, int32_t nMouseY) {
    int nMatchedTabIndex = 0;
    uint32_t nTabByteOffset = 0;
    while (nMouseX < *(int*)((char*)g_UIConfigTabTable[0].aBounds + nTabByteOffset) || nMouseX > *(int*)((char*)g_UIConfigTabTable[0].aBounds + nTabByteOffset + 4) || nMouseY < *(int*)((char*)g_UIConfigTabTable[0].aBounds + nTabByteOffset + 8) || nMouseY > *(int*)((char*)g_UIConfigTabTable[0].aBounds + nTabByteOffset + 0xc)) {
      nTabByteOffset += sizeof(D2UIConfigTabEntryStrc);
      nMatchedTabIndex++;
      if (nTabByteOffset >= sizeof(g_UIConfigTabTable)) {
        return nMatchedTabIndex;
      }
    }

    return nMatchedTabIndex;
}

// 1.14d mac: 000ce830
static int UI_IsMouseInControlConfigArea(int32_t nMouseX, int32_t nMouseY) {
    int nScreenLeftMargin = (ScreenSizeX - 0x26c) / 2;
    if (nMouseX >= nScreenLeftMargin + 0x12 && nMouseX <= nScreenLeftMargin + ((ScreenSizeX + nScreenLeftMargin * -2 - 0x31) / 3 + 6) * 3) {
      nScreenLeftMargin = (WindowSizeY - 0x1a4) / 2;
      if (nMouseY >= nScreenLeftMargin + 0x28 && nMouseY <= nScreenLeftMargin + 0x136) {
        return 1;
      }
    }

    return 0;
}

// The control-config panel geometry, recomputed at each use.
static inline int UI_GetConfigPanelLeft() {
    return (ScreenSizeX - 0x26c) / 2;
}

static inline int UI_GetConfigPanelRight() {
    return UI_GetConfigPanelLeft() + (ScreenSizeX - UI_GetConfigPanelLeft() * 2);
}

// 1.14d mac: 000cd820
static inline int UI_IsMouseOnUpArrow(int32_t nMouseX, int32_t nMouseY) {
    if (nMouseX >= UI_GetConfigPanelRight() - 0x1f && nMouseX <= UI_GetConfigPanelRight() - 0x12) {
      const int nTop = UI_GetConfigListTop();
      if (nMouseY >= nTop + 0x23 && nMouseY <= nTop + 0x2f) {
        return 1;
      }
    }

    return 0;
}

// 1.14d mac: 000cd89c
static inline int UI_IsMouseOnDownArrow(int32_t nMouseX, int32_t nMouseY) {
    if (nMouseX >= UI_GetConfigPanelRight() - 0x1f && nMouseX <= UI_GetConfigPanelRight() - 0x12) {
      const int nTop = UI_GetConfigListTop();
      if (nMouseY >= nTop + 0x125 && nMouseY <= nTop + 0x131) {
        return 1;
      }
    }

    return 0;
}

static int UI_IsMouseOnScrollBar(int32_t nMouseX, int32_t nMouseY) {
    if (nMouseX >= UI_GetConfigPanelRight() - 0x1f && nMouseX <= UI_GetConfigPanelRight() - 0x12) {
      if (nMouseY > UI_GetConfigListTop() + 0x2f && nMouseY < gnUICtrlConfigScrollPosition) {
        return 1;
      }
    }

    return 0;
}

static int UI_IsMouseOnScrollThumb(int32_t nMouseX, int32_t nMouseY) {
    if (nMouseX >= UI_GetConfigPanelRight() - 0x1f && nMouseX <= UI_GetConfigPanelRight() - 0x12) {
      if (nMouseY >= gnUICtrlConfigScrollPosition && nMouseY <= gnUICtrlConfigScrollPosition + gnUICtrlConfigScrollMaxLines * 0xc) {
        return 1;
      }
    }

    return 0;
}

static int UI_IsMouseBelowScrollThumb(int32_t nMouseX, int32_t nMouseY) {
    if (nMouseX >= UI_GetConfigPanelRight() - 0x1f && nMouseX <= UI_GetConfigPanelRight() - 0x12) {
      if (nMouseY < UI_GetConfigListTop() + 0x125 && nMouseY > gnUICtrlConfigScrollPosition + gnUICtrlConfigScrollMaxLines * 0xc) {
        return 1;
      }
    }

    return 0;
}

// Returns TRUE when (nMouseX, nMouseY) is over one of the control-config tabs: UI_GetControlConfigTabIndex(nMouseX@ESI, nMouseY@EDX) != 3 (SETNZ at 004a4a0a).
// Was code outside any function; no direct reference reaches it in 1.14d.
static BOOL UI_IsMouseOverControlConfigTab(int32_t nMouseX, int32_t nMouseY) {
    int32_t nTabIndex = UI_GetControlConfigTabIndex(nMouseX, nMouseY);
    return (uint32_t)(nTabIndex != 3);
}

static uint32_t UI_IsControlConfigCellClickable(int32_t nMousePosX, int32_t nMousePosY) {
    int bInArea = UI_IsMouseInControlConfigArea(nMousePosX, nMousePosY);
    if (bInArea) {
      int32_t nRowIndex;
      nRowIndex = UI_GetControlConfigRowAtY(nMousePosY);
      if (nRowIndex == g_ControlConfigUIState) {
        bInArea = (ScreenSizeX - 0x26c) / 2;
        if ((uint32_t)(nMousePosX < bInArea + 0x12 + (ScreenSizeX + bInArea * -2 - 0x31) / 3 * 2) == nConfigControlSelected) {
          return 1;
        }
      }
    }

    return 0;
}

// Returns TRUE when gnUICtrlConfigActiveButton is not 3 (none) and the tab under (nMouseX@ESI, nMouseY@EDX) is that button (004a4a87, 004a4a91); the same test UI_ConfigHandleMouseClick makes inline at 004a5ead.
// Was code outside any function; no direct reference reaches it in 1.14d.
static BOOL UI_IsMouseOverActiveControlConfigButton(int32_t nMouseX, int32_t nMouseY) {
    int nActiveButton = gnUICtrlConfigActiveButton;
    if (gnUICtrlConfigActiveButton != 3) {
      int32_t nTabIndex;
      nTabIndex = UI_GetControlConfigTabIndex(nMouseX, nMouseY);
      if (nTabIndex == nActiveButton) {
        return 1;
      }
    }

    return 0;
}

D2_INLINE uint32_t __fastcall Unreferenced_004a4aa0(int32_t nIgnoredRegion) {
    int iVar1 = 0;
    while (!gaControlConfigRegionMouseState[iVar1] || iVar1 == nIgnoredRegion) {
      iVar1++;
      if (iVar1 >= 7) {
        return 1;
      }
    }

    return 0;
}

// Control config mouse handler. Tracks g_nControlConfigMouseButtonState array for each UI region (scroll up/down, list drag, buttons). Dispatches scroll/selection based on mouse state. Main mouse logic for config UI.
// 1.14d mac: 000cd19f
void __stdcall UI_UpdateConfigControlsState(int32_t nMouseXStack, int32_t nMouseYStack) {
    // Static local variables (originally global data)
    static int32_t gnUICtrlConfigHoveredControl; D2_STATIC_GUARD_BSS(gnUICtrlConfigHoveredControl, "D2Client::UI::ui::UI_UpdateConfigControlsState::gnUICtrlConfigHoveredControl");
    static int gbUICtrlConfigNeedRefresh; D2_STATIC_GUARD_BSS(gbUICtrlConfigNeedRefresh, "D2Client::UI::ui::UI_UpdateConfigControlsState::gbUICtrlConfigNeedRefresh");
    static int gbUICtrlConfigPendingKey; D2_STATIC_GUARD_BSS(gbUICtrlConfigPendingKey, "D2Client::UI::ui::UI_UpdateConfigControlsState::gbUICtrlConfigPendingKey");

    gnUICtrlConfigActiveButton = 3;
    if (gnUICtrlConfigButton3State) {
      return;
    }

    int bInList = UI_IsMouseInControlConfigArea(nMouseXStack, nMouseYStack);
    int bOnUpArrow = UI_IsMouseOnUpArrow(nMouseXStack, nMouseYStack);
    int bOnDownArrow = UI_IsMouseOnDownArrow(nMouseXStack, nMouseYStack);
    int bAboveThumb = UI_IsMouseOnScrollBar(nMouseXStack, nMouseYStack);
    int bOnThumb = UI_IsMouseOnScrollThumb(nMouseXStack, nMouseYStack);
    int bBelowThumb = UI_IsMouseBelowScrollThumb(nMouseXStack, nMouseYStack);
    int bOnButton = UI_GetControlConfigTabIndex(nMouseXStack, nMouseYStack) != 3;
    if (Unreferenced_004a4aa0(7) && !bInList && !bOnUpArrow && !bOnDownArrow && !bAboveThumb && !bOnThumb && !bBelowThumb && !bOnButton) {
      gnUICtrlConfigButton3State = gnUICtrlConfigMouseButtonState;
      return;
    }

    if (Unreferenced_004a4aa0(0) && (bInList || gaControlConfigRegionMouseState[0])) {
      gaControlConfigRegionMouseState[0] = gnUICtrlConfigMouseButtonState;
      if (gnUICtrlConfigMouseButtonState) {
        int nListTop = UI_CTRLCFG_LIST_TOP();
        if (nMouseYStack < nListTop + 0x28) {
          UI_ScrollConfigListHorizontal(-1);
        }
        if (nMouseYStack > nListTop + 0x136) {
          UI_ScrollConfigListHorizontal(1);
        }

        int nPrevColumn = nConfigControlSelected;
        int nPrevRow = g_ControlConfigUIState;
        int nRow = UI_GetControlConfigRowAtY(nMouseYStack);
        g_ControlConfigUIState = nRow;
        nConfigControlSelected = UI_IsMouseInRightColumn(nMouseXStack);
        if (gpStatDescriptorTable[nRow].nCmdIndex == 0x39) {
          nConfigControlSelected = nPrevColumn;
          g_ControlConfigUIState = nPrevRow;
        }
      }
    }

    if (Unreferenced_004a4aa0(1) && bOnUpArrow) {
      gaControlConfigRegionMouseState[1] = gnUICtrlConfigMouseButtonState;
      if (gnUICtrlConfigMouseButtonState && GetTickCount() > gbUICtrlConfigPendingKey + 0x32U) {
        gbUICtrlConfigPendingKey = GetTickCount();
        UI_ScrollConfigListVertical(-1);
      }
    }

    if (Unreferenced_004a4aa0(2) && bOnDownArrow) {
      gaControlConfigRegionMouseState[2] = gnUICtrlConfigMouseButtonState;
      if (gnUICtrlConfigMouseButtonState && GetTickCount() > gbUICtrlConfigPendingKey + 0x32U) {
        gbUICtrlConfigPendingKey = GetTickCount();
        UI_ScrollConfigListVertical(1);
      }
    }

    if (Unreferenced_004a4aa0(3) && bAboveThumb) {
      gaControlConfigRegionMouseState[3] = gnUICtrlConfigMouseButtonState;
      if (gnUICtrlConfigMouseButtonState && GetTickCount() > gbUICtrlConfigPendingKey + 0x32U) {
        gbUICtrlConfigPendingKey = GetTickCount();
        UI_ScrollConfigListVertical(1 - UI_CTRLCFG_VISIBLE_LINES());
      }
    }

    if (Unreferenced_004a4aa0(4) && (bOnThumb || gaControlConfigRegionMouseState[4])) {
      if (bOnThumb && !gaControlConfigRegionMouseState[4] && gnUICtrlConfigMouseButtonState) {
        gnUICtrlConfigHoveredControl = gnUICtrlConfigScrollPosition;
        gbUICtrlConfigNeedRefresh = nMouseYStack;
      }

      gaControlConfigRegionMouseState[4] = gnUICtrlConfigMouseButtonState;
      if (gnUICtrlConfigMouseButtonState) {
        UI_ScrollConfigListVertical((gnUICtrlConfigHoveredControl - UI_CTRLCFG_LIST_TOP() - gbUICtrlConfigNeedRefresh + nMouseYStack - 0x2f) * (gnUICtrlConfigColumnWidth + 1) / UI_CTRLCFG_TRACK_SPAN() - gnUICtrlConfigScrollOffset);
      }
    }

    if (Unreferenced_004a4aa0(5) && bBelowThumb) {
      gaControlConfigRegionMouseState[5] = gnUICtrlConfigMouseButtonState;
      if (gnUICtrlConfigMouseButtonState && GetTickCount() > gbUICtrlConfigPendingKey + 0x32U) {
        gbUICtrlConfigPendingKey = GetTickCount();
        UI_ScrollConfigListVertical(UI_CTRLCFG_VISIBLE_LINES() - 1);
      }
    }

    if (Unreferenced_004a4aa0(6) && bOnButton) {
      gaControlConfigRegionMouseState[6] = gnUICtrlConfigMouseButtonState;
      gnUICtrlConfigActiveButton = UI_GetControlConfigTabIndex(nMouseXStack, nMouseYStack);
    }
}

// UI controls config: returns text color index for a control entry based on binding state. Returns 3 (highlighted) if selected and not in bind mode, 5 (bound) or 4 (unbound) based on whether keys are assigned via CMD_IsCommandBound.
static int32_t UI_GetConfigControlTextColor(int32_t nRow, int32_t nColumn) {
    if (nRow == g_ControlConfigUIState && (gbUICtrlConfigKeyBindMode || nColumn == nConfigControlSelected)) {
      return 3;
    }

    uint32_t bIsBound = CmdTbl::CMD_IsCommandBound(gpStatDescriptorTable[nRow].nCmdIndex, 1);
    if (!bIsBound) {
      bIsBound = CmdTbl::CMD_IsCommandBound(gpStatDescriptorTable[nRow].nCmdIndex, 0);
      if (!bIsBound) {
        return 1;
      }
    }

    bIsBound = CmdTbl::CMD_IsCommandBound(gpStatDescriptorTable[nRow].nCmdIndex, nColumn);
    return bIsBound != 0 ? 0x4U : 0x5U;
}

// 1.14d mac: 000ce919
void __fastcall UIAction_ResetKeyBindingsToDefaults() {
    CmdTbl::CMD_ResetKeyBindingsToDefaults(0);
}

// 1.14d mac: 000ce930
void CONTROLCONFIG_SaveAndCancel() {
    CmdTbl::CMD_SaveKeyBindings();
    SetUIFlag(UI_CONFIG, UI_RESET, 0);
    EscMenu::ESCMENU_RestoreUIState(1);
}

// 1.14d mac: 000ce245
void CONTROLCONFIG_RevertAndClose() {
    CmdTbl::CMD_RevertKeyBindings();
    SetUIFlag(UI_CONFIG, UI_RESET, 0);
    EscMenu::ESCMENU_ShowMenu(0, 1);
}

// 1.14d mac: 000cc609
void __stdcall CONTROLCONFIG_CalculateColumnBounds() {
    int32_t nTextWidth;
    uint32_t nColumnWidth;
    int nColumnCenterX;
    int nLeftEdge;
    int32_t nPrevFont = D2Win::Src::D2WinFont::SetAndReturnLastFont(0xd);
    uint32_t nColumnByteOffset = 0;
    int nColumnIndex = 0;
    do {
      uint16_t* pwColumnLabel;
      pwColumnLabel = D2Lang::StrTable::strtable::GetLocaleString(g_UIConfigTabTable[nColumnByteOffset].nLabelStringId);
      nTextWidth = D2Win::Src::D2WinFont::DRAW_text0(pwColumnLabel);
      nLeftEdge = (ScreenSizeX - 0x26c) / 2;
      nColumnWidth = (uint32_t)(ScreenSizeX + nLeftEdge * -2) / 3;
      nColumnCenterX = nColumnWidth * nColumnIndex + nLeftEdge + nColumnWidth / 2;
      g_UIConfigTabTable[nColumnByteOffset].aBounds[1] = nTextWidth / 2 + 10 + nColumnCenterX;
      nLeftEdge = WindowSizeY - 0x1a4;
      g_UIConfigTabTable[nColumnByteOffset].aBounds[0] = nColumnCenterX - nTextWidth / 2 - 10;
      nLeftEdge /= 2;
      g_UIConfigTabTable[nColumnByteOffset].aBounds[2] = nLeftEdge + 0x149;
      g_UIConfigTabTable[nColumnByteOffset].aBounds[3] = nLeftEdge + 0x16f;
      nColumnByteOffset++;
      nColumnIndex++;
    } while (nColumnByteOffset < 3);

    D2Win::Src::D2WinFont::SetAndReturnLastFont(nPrevFont);
    nLeftEdge = 0;
    nColumnIndex = gnUICtrlConfigTotalRows;
    do {
      nColumnIndex--;
      if (nColumnIndex <= 0) {
        nColumnIndex = 0;
        break;
      }

      nLeftEdge++;
    } while (nLeftEdge < 0xf);

    gnUICtrlConfigScrollPosition = (gnUICtrlConfigScrollMaxLines * -0xc + 0xf6) * gnUICtrlConfigScrollOffset / nColumnIndex + 0x2f + (WindowSizeY - 0x1a4) / 2;
}

// 1.14d mac: 000cc533
void __stdcall CONTROLCONFIG_Initialize() {
    char szDc6Path[260];
    UI_InitializeStatDescriptionPointers();
    sprintf(szDc6Path, "%s\\UI\\Menu\\TextSlid", "DATA\\GLOBAL");
    gpUICtrlConfigScrollbarDC6 = Core::Archive::IMAGE_LoadDC6Ex(szDc6Path, 0);
    CONTROLCONFIG_CalculateColumnBounds();
    gnUICtrlConfigScrollOffset = 0;
    g_ControlConfigUIState = 0;
}

// 1.14d mac: 000cc6fc
void __stdcall CONTROLCONFIG_Cleanup() {
    if (!gpUICtrlConfigScrollbarDC6) {
      return;
    }

    Core::Archive::DC6_FreeAndDelete(gpUICtrlConfigScrollbarDC6);
    gpUICtrlConfigScrollbarDC6 = 0;
}

// 1.14d mac: 000cc729
void __fastcall CONTROLCONFIG_OnToggleUI(int32_t bClose) {
    UI_InitializeStatDescriptionPointers();
    if (bClose) {
      if (!gbUICtrlConfigKeyBindMode) {
        CmdTbl::CMD_AcceptKeyBindings();
        CmdTbl::CMD_ToggleKeyConfigMode(0, 0);
        GAME::Game::ClearInGameUIFlags();
        GAME::Select::SELECT_UpdateUnitSelection(nullptr);
      }

      gnUICtrlConfigScrollOffset = 0;
      g_ControlConfigUIState = 0;
    } else {
      if (!gbUICtrlConfigKeyBindMode) {
        CmdTbl::CMD_ToggleKeyConfigMode(1, 0);
        GAME::Game::GAMEDATA_RegisterEventHandlers();
        GAME::Select::ClearSelectedUnit();
      }
    }

    CONTROLCONFIG_CalculateColumnBounds();
}

// The control-config panel geometry.
#define UI_CONFIG_PANEL_LEFT ((ScreenSizeX - 0x26c) / 2)
#define UI_CONFIG_PANEL_TOP ((WindowSizeY - 0x1a4) / 2)
#define UI_CONFIG_PANEL_RIGHT (UI_CONFIG_PANEL_LEFT + (ScreenSizeX - UI_CONFIG_PANEL_LEFT * 2))
#define UI_CONFIG_PANEL_BOTTOM (UI_CONFIG_PANEL_TOP + 0x171)
#define UI_CONFIG_PANEL_HEIGHT (UI_CONFIG_PANEL_BOTTOM - UI_CONFIG_PANEL_TOP)

// 1.14d mac: 000cc803
void __stdcall DRAW_ConfigControlsMenu() {
    // Static local variables (originally global data)
    static uint32_t gnUICtrlConfigAnimationFrame; D2_STATIC_GUARD_BSS(gnUICtrlConfigAnimationFrame, "D2Client::UI::ui::DRAW_ConfigControlsMenu::gnUICtrlConfigAnimationFrame");
    static int gnUICtrlConfigLastMouseY; D2_STATIC_GUARD_BSS(gnUICtrlConfigLastMouseY, "D2Client::UI::ui::DRAW_ConfigControlsMenu::gnUICtrlConfigLastMouseY");
    static int gnUICtrlConfigLastMouseX; D2_STATIC_GUARD_BSS(gnUICtrlConfigLastMouseX, "D2Client::UI::ui::DRAW_ConfigControlsMenu::gnUICtrlConfigLastMouseX");

    int nMouseX = Cursor::GetMouseX();
    int nMouseY = Cursor::GetMouseY();
    UI_InitializeStatDescriptionPointers();
    if (gnUICtrlConfigLastMouseX != nMouseX || gnUICtrlConfigLastMouseY != nMouseY || gnUICtrlConfigMouseButtonState) {
      gnUICtrlConfigLastMouseX = nMouseX;
      gnUICtrlConfigLastMouseY = nMouseY;
      UI_UpdateConfigControlsState(nMouseX, nMouseY);
    }

    int nPrevFont = D2Win::Src::D2WinFont::SetAndReturnLastFont(0xd);
    Engine::Gfx::D2GFX_DrawSolidRectExBySize(UI_CONFIG_PANEL_LEFT, UI_CONFIG_PANEL_TOP, ScreenSizeX - UI_CONFIG_PANEL_LEFT * 2, UI_CONFIG_PANEL_HEIGHT, 0, DRAW_TRANSPARENT);

    RECT rcFrame;
    rcFrame.left = UI_CONFIG_PANEL_LEFT;
    rcFrame.top = UI_CONFIG_PANEL_TOP + 3;
    rcFrame.right = ScreenSizeX - UI_CONFIG_PANEL_LEFT - 3;
    rcFrame.bottom = UI_CONFIG_PANEL_TOP + 0x170;
    DRAW_Direct_RectFrame(&rcFrame);
    rcFrame.top = UI_CONFIG_PANEL_TOP + 0x143;
    DRAW_Direct_RectFrame(&rcFrame);

    D2Win::Src::D2WinFont::DRAW_text(D2Lang::StrTable::strtable::GetLocaleString(0xf51), UI_CONFIG_PANEL_LEFT + 0x12, UI_CONFIG_PANEL_TOP + 0x1e, 4, 0);
    D2Win::Src::D2WinFont::DRAW_text(D2Lang::StrTable::strtable::GetLocaleString(0xf52), UI_CONFIG_PANEL_LEFT + 0x12 + (ScreenSizeX - UI_CONFIG_PANEL_LEFT * 2 - 0x31) / 3, UI_CONFIG_PANEL_TOP + 0x1e, 4, 0);
    D2Win::Src::D2WinFont::DRAW_text(D2Lang::StrTable::strtable::GetLocaleString(0xf53), UI_CONFIG_PANEL_LEFT + 0x12 + (ScreenSizeX - UI_CONFIG_PANEL_LEFT * 2 - 0x31) / 3 * 2, UI_CONFIG_PANEL_TOP + 0x1e, 4, 0);

    int nRow = 0;
    while (nRow < ((UI_CONFIG_PANEL_TOP + 0x136) - (UI_CONFIG_PANEL_TOP + 0x28)) / 0x12 && nRow < gnUICtrlConfigTotalRows) {
      int nRowY = nRow * 0x12 + UI_CONFIG_PANEL_TOP + 0x22;
      int nIndex = gnUICtrlConfigScrollOffset + nRow;
      BOOL bShowKeyBind;
      if (gbUICtrlConfigKeyBindMode && nIndex == g_ControlConfigUIState && (gnUICtrlConfigAnimationFrame & 0xf) <= 4) {
        bShowKeyBind = 0;
      } else {
        bShowKeyBind = 1;
      }

      nRow++;
      if (gpStatDescriptorTable[nIndex].nCmdIndex == 0x39) {
        continue;
      }

      if (nIndex == g_ControlConfigUIState) {
        Engine::Gfx::D2GFX_DrawSolidRectExBySize(UI_CONFIG_PANEL_LEFT + 0x12, nRowY + 1, (ScreenSizeX - UI_CONFIG_PANEL_LEFT * 2 - 0x31) / 3 * 3, 0x12, 0, DRAW_TRANSPARENT);
        D2Win::Src::D2WinFont::DRAW_text(D2Lang::StrTable::strtable::GetLocaleString(gpStatDescriptorTable[nIndex].wStrId), UI_CONFIG_PANEL_LEFT + 0x1e, nRowY + 0x12, gbUICtrlConfigKeyBindMode ? 3 : 0, 0);
      } else {
        D2Win::Src::D2WinFont::DRAW_text(D2Lang::StrTable::strtable::GetLocaleString(gpStatDescriptorTable[nIndex].wStrId), UI_CONFIG_PANEL_LEFT + 0x1e, nRowY + 0x12, 0, 0);
      }

      if (bShowKeyBind || !nConfigControlSelected) {
        D2Win::Src::D2WinFont::DRAW_text(CmdTbl::CMD_GetKeyNameForCommand(gpStatDescriptorTable[nIndex].nCmdIndex, 1), UI_CONFIG_PANEL_LEFT + 0x1e + (ScreenSizeX - UI_CONFIG_PANEL_LEFT * 2 - 0x31) / 3, nRowY + 0x12, UI_GetConfigControlTextColor(nIndex, 1), 0);
      }
      if (bShowKeyBind || nConfigControlSelected) {
        D2Win::Src::D2WinFont::DRAW_text(CmdTbl::CMD_GetKeyNameForCommand(gpStatDescriptorTable[nIndex].nCmdIndex, 0), UI_CONFIG_PANEL_LEFT + 0x1e + (ScreenSizeX - UI_CONFIG_PANEL_LEFT * 2 - 0x31) / 3 * 2, nRowY + 0x12, UI_GetConfigControlTextColor(nIndex, 0), 0);
      }
    }

    D2GfxDataStrc sGfxData;
    memset(&sGfxData, 0, sizeof(sGfxData));
    sGfxData.pDC6 = gpUICtrlConfigScrollbarDC6;
    sGfxData.nFrameNumber = 0xd;
    for (int i = 0; i < ((UI_CONFIG_PANEL_TOP + 0x131) - (UI_CONFIG_PANEL_TOP + 0x2f)) / 0xc; i++) {
      D2gfx::D2GFX::D2GFX_DrawImage(&sGfxData, UI_CONFIG_PANEL_RIGHT - 0x1f, UI_CONFIG_PANEL_TOP + 0x3b + i * 0xc, -1, DRAW_SOLID, nullptr);
    }

    sGfxData.nFrameNumber = 0xe;
    for (int i = 0; i < gnUICtrlConfigScrollMaxLines; i++) {
      D2gfx::D2GFX::D2GFX_DrawImage(&sGfxData, UI_CONFIG_PANEL_RIGHT - 0x20, gnUICtrlConfigScrollPosition + 0xc + i * 0xc, -1, DRAW_SOLID, nullptr);
    }

    if (gaControlConfigRegionMouseState[1] && UI_IsMouseOnUpArrow(nMouseX, nMouseY)) {
      sGfxData.nFrameNumber = 9;
    } else {
      sGfxData.nFrameNumber = 0xb;
    }
    D2gfx::D2GFX::D2GFX_DrawImage(&sGfxData, UI_CONFIG_PANEL_RIGHT - 0x1f, UI_CONFIG_PANEL_TOP + 0x2f, -1, DRAW_SOLID, nullptr);

    if (gaControlConfigRegionMouseState[2] && UI_IsMouseOnDownArrow(nMouseX, nMouseY)) {
      sGfxData.nFrameNumber = 8;
    } else {
      sGfxData.nFrameNumber = 10;
    }
    D2gfx::D2GFX::D2GFX_DrawImage(&sGfxData, UI_CONFIG_PANEL_RIGHT - 0x1f, UI_CONFIG_PANEL_TOP + UI_CONFIG_PANEL_HEIGHT - 0x40, -1, DRAW_SOLID, nullptr);

    for (uint32_t nButton = 0; nButton < 3; nButton++) {
      int nColor;
      if (nButton == (uint32_t)gnUICtrlConfigActiveButton) {
        nColor = g_UIConfigTabTable[nButton].nTabId;
      } else {
        nColor = 4;
      }

      D2Win::Src::D2WinFont::DRAW_text(D2Lang::StrTable::strtable::GetLocaleString(g_UIConfigTabTable[nButton].nLabelStringId), g_UIConfigTabTable[nButton].aBounds[0] + 10, UI_CONFIG_PANEL_TOP + UI_CONFIG_PANEL_HEIGHT - 0x12, nColor, 0);
    }

    if (GetTickCount() < gdwUICtrlConfigKeyBindTimestamp + 2000) {
      int nCenterX = ScreenSizeX / 2;
      int nTextY = UI_CONFIG_PANEL_TOP + UI_CONFIG_PANEL_HEIGHT + 0x1e;
      int nTextX = nCenterX - D2Win::Src::D2WinFont::DRAW_text0(D2Lang::StrTable::strtable::GetLocaleString((uint16_t)gnUICtrlConfigPendingKeyStrId)) / 2;
      D2Win::Src::D2WinFont::DRAW_text(D2Lang::StrTable::strtable::GetLocaleString((uint16_t)gnUICtrlConfigPendingKeyStrId), nTextX, nTextY, 1, 1);
    }

    D2Win::Src::D2WinFont::SetAndReturnLastFont(nPrevFont);
    gnUICtrlConfigAnimationFrame++;
}

// 1.14d mac: 000cd91e
void __stdcall InitConfigUiFlags(D2UIMouseMsgStrc * pMsg) {
    BOOL bExitFlag = GAME::Game::GAMEDATA_GetExitFlag3();
    if (bExitFlag) {
      pMsg->bHandled = 0;
      return;
    }

    gnUICtrlConfigMouseButtonState = 1;
    UI_UpdateConfigControlsState((uint32_t)pMsg->uLParam.sMousePos.nMouseX, (uint32_t)pMsg->uLParam.sMousePos.nMouseY);
    pMsg->bHandled = 1;
    pMsg->dwResult = 0;
    Storm::SMsgBreakHandlerChain(pMsg);
}

// 1.14d mac: 000cdb3d
void __stdcall INPUT_SkillTreeScroll(D2UIMouseMsgStrc * pMsg) {
    BOOL bExitFlag = GAME::Game::GAMEDATA_GetExitFlag3();
    if (bExitFlag) {
      pMsg->bHandled = 0;
      return;
    }

    int nScrollDelta = (int)*(short int*)((intptr_t)&pMsg->nWParam + 2) / 0x78;
    if (nScrollDelta) {
      UI_ScrollConfigListVertical(nScrollDelta * -2);
      Sound::SOUND_PlaySound(SOUND_CURSOR_PASS, nullptr, 0, 0, 0);
    }

    pMsg->bHandled = 1;
    pMsg->dwResult = 0;
    Storm::SMsgBreakHandlerChain(pMsg);
}

// 1.14d mac: 000cdc9d
void __stdcall INPUT_SkillTreeNavigateUp(D2UIMouseMsgStrc * pMsg) {
    BOOL bExitFlag = GAME::Game::GAMEDATA_GetExitFlag3();
    D2ConfigControlDescStrc* pStatTable = gpStatDescriptorTable;
    if (bExitFlag) {
      pMsg->bHandled = 0;
      return;
    }

    int nPrevRow = g_ControlConfigUIState;
    do {
      UI_ScrollConfigListHorizontal(-1);
    } while (pStatTable[g_ControlConfigUIState].nCmdIndex == 0x39);

    if (nPrevRow != g_ControlConfigUIState) {
      Sound::SOUND_PlaySound(SOUND_CURSOR_PASS, nullptr, 0, 0, 0);
    }

    pMsg->bHandled = 1;
    pMsg->dwResult = 0;
    Storm::SMsgBreakHandlerChain(pMsg);
    return;
}

// 1.14d mac: 000cde14
void __stdcall INPUT_SkillTreeNavigateDown(D2UIMouseMsgStrc * pMsg) {
    BOOL bExitFlag = GAME::Game::GAMEDATA_GetExitFlag3();
    D2ConfigControlDescStrc* pStatTable = gpStatDescriptorTable;
    if (bExitFlag) {
      pMsg->bHandled = 0;
      return;
    }

    int nPrevRow = g_ControlConfigUIState;
    do {
      UI_ScrollConfigListHorizontal(1);
    } while (pStatTable[g_ControlConfigUIState].nCmdIndex == 0x39);

    if (nPrevRow != g_ControlConfigUIState) {
      Sound::SOUND_PlaySound(SOUND_CURSOR_PASS, nullptr, 0, 0, 0);
    }

    pMsg->bHandled = 1;
    pMsg->dwResult = 0;
    Storm::SMsgBreakHandlerChain(pMsg);
    return;
}

// 1.14d mac: 000cdead
void __stdcall INPUT_ConfigToggleLeft(D2UIMouseMsgStrc * pMsg) {
    BOOL bExitFlag = GAME::Game::GAMEDATA_GetExitFlag3();
    if (bExitFlag) {
      pMsg->bHandled = 0;
      return;
    }
    if (!nConfigControlSelected) {
      nConfigControlSelected = 1;
      Sound::SOUND_PlaySound(SOUND_CURSOR_PASS, nullptr, 0, 0, 0);
    }

    pMsg->bHandled = 1;
    pMsg->dwResult = 0;
    Storm::SMsgBreakHandlerChain(pMsg);
}

// 1.14d mac: 000cdf30
void __stdcall INPUT_ConfigToggleRight(D2UIMouseMsgStrc * pMsg) {
    BOOL bExitFlag = GAME::Game::GAMEDATA_GetExitFlag3();
    if (bExitFlag) {
      pMsg->bHandled = 0;
      return;
    }
    if (nConfigControlSelected == 1) {
      nConfigControlSelected = 0;
      Sound::SOUND_PlaySound(SOUND_CURSOR_PASS, nullptr, 0, 0, 0);
    }

    pMsg->bHandled = 1;
    pMsg->dwResult = 0;
    Storm::SMsgBreakHandlerChain(pMsg);
}

// 1.14d mac: 000ce105
void __stdcall INPUT_ConfigAcceptBinding(D2UIMouseMsgStrc * pMsg) {
    BOOL bExitFlag = GAME::Game::GAMEDATA_GetExitFlag3();
    if (bExitFlag) {
      pMsg->bHandled = 0;
      return;
    }
    if (gnConfigBindingFirstClick) {
      if (!(pMsg->uLParam.nLParam & 0x40000000U)) {
        CmdTbl::CMD_UnbindCommand(gpStatDescriptorTable[g_ControlConfigUIState].nCmdIndex, nConfigControlSelected);
        Sound::SOUND_PlaySound(SOUND_CURSOR_SELECT, nullptr, 0, 0, 0);
      }
    } else {
      gnConfigBindingFirstClick = 1;
    }

    pMsg->bHandled = 1;
    pMsg->dwResult = 0;
    Storm::SMsgBreakHandlerChain(pMsg);
}

// 1.14d mac: 000ce1b5
void __stdcall INPUT_ConfigCancel(D2UIMouseMsgStrc * pMsg) {
    BOOL bExitFlag = GAME::Game::GAMEDATA_GetExitFlag3();
    if (bExitFlag) {
      pMsg->bHandled = 0;
      return;
    }
    if (gnConfigBindingFirstClick) {
      if (!(pMsg->uLParam.nLParam & 0x40000000U)) {
        CmdTbl::CMD_RevertKeyBindings();
        SetUIFlag(UI_CONFIG, UI_RESET, 0);
        EscMenu::ESCMENU_ShowMenu(0, 1);
        Sound::SOUND_PlaySound(SOUND_CURSOR_PASS, nullptr, 0, 0, 0);
      }
    } else {
      gnConfigBindingFirstClick = 1;
    }

    pMsg->bHandled = 1;
    pMsg->dwResult = 0;
    Storm::SMsgBreakHandlerChain(pMsg);
}

// 1.14d mac: 000ce063
void __stdcall UI_ConfigKeyBindModeEnable() {
    gbUICtrlConfigKeyBindMode = 1;
    UI_UnregisterHandlersForPanel(UI_CONFIG);
    _Message::MESSAGE_RegisterEventHandlerBatch(D2gfx::D2GFX::GetHwnd(), gsUIFlagInit0, 6);
    _Message::MESSAGE_RegisterEventHandlerBatch(D2gfx::D2GFX::GetHwnd(), &gsUIFlagInit1, 1);
    _Message::MESSAGE_RegisterEventHandlerBatch(D2gfx::D2GFX::GetHwnd(), &gsUIFlagInit2, 1);
    _Message::MESSAGE_RegisterEventHandlerBatch(D2gfx::D2GFX::GetHwnd(), &gsUIFlagInit3, 1);
}

// 1.14d mac: 000ce2d2
inline void __stdcall UI_ConfigKeyBindModeDisable(int32_t bRestoreDrawHandlers) {
    _Message::MESSAGE_UnregisterEventHandlerBatch(D2gfx::D2GFX::GetHwnd(), gsUIFlagInit0, 6);
    _Message::MESSAGE_UnregisterEventHandlerBatch(D2gfx::D2GFX::GetHwnd(), &gsUIFlagInit3, 1);
    _Message::MESSAGE_UnregisterEventHandlerBatch(D2gfx::D2GFX::GetHwnd(), &gsUIFlagInit2, 1);
    _Message::MESSAGE_UnregisterEventHandlerBatch(D2gfx::D2GFX::GetHwnd(), &gsUIFlagInit1, 1);
    if (!bRestoreDrawHandlers) {
      return;
    }

    DRAW_RegisterDrawHandlers();
    gbUICtrlConfigKeyBindMode = 0;
}

// 1.14d mac: 000ce285
void __stdcall UI_ConfigKeyBindModeCancelAndRevert() {
    if (!gbUICtrlConfigKeyBindMode) {
      return;
    }

    _Message::MESSAGE_UnregisterEventHandlerBatch(D2gfx::D2GFX::GetHwnd(), gsUIFlagInit0, 6);
    _Message::MESSAGE_UnregisterEventHandlerBatch(D2gfx::D2GFX::GetHwnd(), &gsUIFlagInit3, 1);
    _Message::MESSAGE_UnregisterEventHandlerBatch(D2gfx::D2GFX::GetHwnd(), &gsUIFlagInit2, 1);
    _Message::MESSAGE_UnregisterEventHandlerBatch(D2gfx::D2GFX::GetHwnd(), &gsUIFlagInit1, 1);
    CmdTbl::CMD_RevertKeyBindings();
    CmdTbl::CMD_ToggleKeyConfigMode(1, 0);
    GAME::Game::GAMEDATA_RegisterEventHandlers();
    GAME::Select::ClearSelectedUnit();
    gbUICtrlConfigKeyBindMode = 0;
}

// Control config click handler. Reads mouse button from params, updates g_nControlConfigMouseButtonState[0] to track primary button state. Entry point for config UI mouse interaction.
// ECX is not an argument: first written at 004a5e6e (MOV ECX,EBX) before any read.
static void UI_ConfigHandleMouseClick(int32_t nMouseX, int32_t nMouseY) {
    int32_t nTabIndex;
    if (gaControlConfigRegionMouseState[0]) {
      uint32_t bCellClickable;
      bCellClickable = UI_IsControlConfigCellClickable(nMouseX, nMouseY);
      if (bCellClickable && gpStatDescriptorTable[g_ControlConfigUIState].nCmdIndex != 0x39) {
        UI_ConfigKeyBindModeEnable();
        Sound::SOUND_PlaySound(SOUND_CURSOR_SELECT, nullptr, 0, 0, 0);
      }
    }

    int nActiveButton = gnUICtrlConfigActiveButton;
    if (gaControlConfigRegionMouseState[6] && gnUICtrlConfigActiveButton != 3) {
      nTabIndex = UI_GetControlConfigTabIndex(nMouseX, nMouseY);
      if (nTabIndex == nActiveButton) {
        g_UIConfigTabTable[nActiveButton].pfnAction();
        Sound::SOUND_PlaySound(SOUND_CURSOR_SELECT, nullptr, 0, 0, 0);
      }
    }

    gnUICtrlConfigButton3State = 0;
    gaControlConfigRegionMouseState[0] = 0;
    gaControlConfigRegionMouseState[1] = 0;
    gaControlConfigRegionMouseState[2] = 0;
    gaControlConfigRegionMouseState[3] = 0;
    gaControlConfigRegionMouseState[4] = 0;
    gaControlConfigRegionMouseState[5] = 0;
    gaControlConfigRegionMouseState[6] = 0;
}

// 1.14d mac: 000cd96d
void __stdcall INPUT_ConfigMouseDown(D2UIMouseMsgStrc * pMsg) {
    BOOL bExitFlag = GAME::Game::GAMEDATA_GetExitFlag3();
    if (bExitFlag) {
      pMsg->bHandled = 0;
      return;
    }

    uint32_t nMouseX = (uint32_t)pMsg->uLParam.sMousePos.nMouseX;
    uint32_t nMouseY = (uint32_t)pMsg->uLParam.sMousePos.nMouseY;
    UI_ConfigHandleMouseClick(nMouseX, nMouseY);
    gnUICtrlConfigMouseButtonState = 0;
    UI_UpdateConfigControlsState(nMouseX, nMouseY);
    pMsg->bHandled = 1;
    pMsg->dwResult = 0;
    Storm::SMsgBreakHandlerChain(pMsg);
}

// 1.14d mac: 000cdfb3
void __stdcall INPUT_ConfigConfirmEntry(D2UIMouseMsgStrc * pMsg) {
    BOOL bExitFlag = GAME::Game::GAMEDATA_GetExitFlag3();
    if (bExitFlag) {
      pMsg->bHandled = 0;
      return;
    }
    if (gnConfigBindingFirstClick) {
      if (!(pMsg->uLParam.nLParam & 0x40000000U) && gpStatDescriptorTable[g_ControlConfigUIState].nCmdIndex != 0x39) {
        UI_ConfigKeyBindModeEnable();
        Sound::SOUND_PlaySound(SOUND_CURSOR_SELECT, nullptr, 0, 0, 0);
        gnConfigBindingFirstClick = 0;
      }
    } else {
      gnConfigBindingFirstClick = 1;
    }

    pMsg->bHandled = 1;
    pMsg->dwResult = 0;
    Storm::SMsgBreakHandlerChain(pMsg);
}

// 1.14d mac: 000ce54a
void __stdcall INPUT_ConfigScreenOpen(D2UIMouseMsgStrc * pMsg) {
    BOOL bExitFlag = GAME::Game::GAMEDATA_GetExitFlag3();
    if (bExitFlag) {
      pMsg->bHandled = 0;
      return;
    }

    uint32_t nMouseX = pMsg->uLParam.sMousePos.nMouseX;
    uint32_t nMouseY = pMsg->uLParam.sMousePos.nMouseY;
    _Message::MESSAGE_UnregisterEventHandlerBatch(D2gfx::D2GFX::GetHwnd(), gsUIFlagInit0, 6);
    _Message::MESSAGE_UnregisterEventHandlerBatch(D2gfx::D2GFX::GetHwnd(), &gsUIFlagInit3, 1);
    _Message::MESSAGE_UnregisterEventHandlerBatch(D2gfx::D2GFX::GetHwnd(), &gsUIFlagInit2, 1);
    _Message::MESSAGE_UnregisterEventHandlerBatch(D2gfx::D2GFX::GetHwnd(), &gsUIFlagInit1, 1);
    DRAW_RegisterDrawHandlers();
    gbUICtrlConfigKeyBindMode = 0;
    gnUICtrlConfigMouseButtonState = 1;
    UI_UpdateConfigControlsState(nMouseX, nMouseY);
    pMsg->bHandled = 1;
    pMsg->dwResult = 0;
    Storm::SMsgBreakHandlerChain(pMsg);
}

// 1.14d mac: 000ce5af
void __stdcall INPUT_ConfigKeyBind(D2UIMouseMsgStrc * pMsg) {
    BOOL bExitFlag;
    bExitFlag = GAME::Game::GAMEDATA_GetExitFlag3();
    if (bExitFlag) {
      pMsg->bHandled = 0;
      return;
    }

    int nPendingKeyStrId;
    nPendingKeyStrId = 0;
    if (!(pMsg->uLParam.nLParam & 0x40000000U)) {
      WPARAM pTargetKey;
      if (pMsg->nWParam == 0x1b) {
        UI_ConfigKeyBindModeDisable(1);
        Sound::SOUND_PlaySound(SOUND_CURSOR_PASS, nullptr, 0, 0, 0);
        gnConfigBindingFirstClick = 0;
      } else {
        bExitFlag = CmdTbl::CMD_SetKeyBinding(gpStatDescriptorTable[g_ControlConfigUIState].nCmdIndex, nConfigControlSelected, (uint32_t)(uint16_t)pMsg->nWParam, (uint16_t*)&nPendingKeyStrId);
        if (bExitFlag) {
          UI_ConfigKeyBindModeDisable(1);
          Sound::SOUND_PlaySound(SOUND_CURSOR_SELECT, nullptr, 0, 0, 0);
          pTargetKey = pMsg->nWParam;
          if (pTargetKey == 0xd || pTargetKey == 0x2e || pTargetKey == 8 || pTargetKey == 0x20) {
            gnConfigBindingFirstClick = 0;
            goto record_bind_message;
          }
        }

        gnConfigBindingFirstClick = 1;
      }

      record_bind_message:
      if ((short int)nPendingKeyStrId) {
        *(uint16_t*)(char*)&gnUICtrlConfigPendingKeyStrId = (short int)nPendingKeyStrId;
        gdwUICtrlConfigKeyBindTimestamp = GetTickCount();
      }
    }

    pMsg->bHandled = 1;
    pMsg->dwResult = 0;
    Storm::SMsgBreakHandlerChain(pMsg);
}

// 1.14d mac: 000ce713
void __stdcall INPUT_ConfigKeyBindAlternate(D2UIMouseMsgStrc * pMsg) {
    if (GAME::Game::GAMEDATA_GetExitFlag3()) {
      pMsg->bHandled = 0;
      return;
    }
    int nPendingKeyStrId = 0;
    if (gnConfigBindingFirstClick) {
      if (CmdTbl::CMD_SetKeyBinding(gpStatDescriptorTable[g_ControlConfigUIState].nCmdIndex, nConfigControlSelected, (uint32_t)(uint16_t)pMsg->nWParam, (uint16_t*)&nPendingKeyStrId)) {
        UI_ConfigKeyBindModeDisable(1);
        Sound::SOUND_PlaySound(SOUND_CURSOR_SELECT, nullptr, 0, 0, 0);
      }
    } else {
      gnConfigBindingFirstClick = 1;
    }

    if ((short int)nPendingKeyStrId) {
      *(uint16_t*)(char*)&gnUICtrlConfigPendingKeyStrId = (short int)nPendingKeyStrId;
      gdwUICtrlConfigKeyBindTimestamp = GetTickCount();
    }

    pMsg->bHandled = 1;
    pMsg->dwResult = 0;
    Storm::SMsgBreakHandlerChain(pMsg);
}

// 1.14d mac: 000ce3b5
static void __fastcall UI_ConfigSetKeyBinding(uint32_t nKeyCode) {
    int nPendingKeyStrId = 0;
    if (CmdTbl::CMD_SetKeyBinding(gpStatDescriptorTable[g_ControlConfigUIState].nCmdIndex, nConfigControlSelected, nKeyCode, (uint16_t*)&nPendingKeyStrId)) {
      UI_ConfigKeyBindModeDisable(1);
    } else if ((short int)nPendingKeyStrId) {
      *(uint16_t*)(char*)&gnUICtrlConfigPendingKeyStrId = (short int)nPendingKeyStrId;
      gdwUICtrlConfigKeyBindTimestamp = GetTickCount();
    }
}

// 1.14d mac: 000ce375
void __stdcall INPUT_ConfigMouseClick(D2UIMouseMsgStrc * pMsg) {
    BOOL bExitFlag = GAME::Game::GAMEDATA_GetExitFlag3();
    if (bExitFlag) {
      pMsg->bHandled = 0;
      return;
    }

    UI_ConfigSetKeyBinding(0x100);
    pMsg->bHandled = 1;
    pMsg->dwResult = 0;
    Storm::SMsgBreakHandlerChain(pMsg);
}

// 1.14d mac: 000ce42b
void __stdcall INPUT_ConfigMouseButtonHandler(D2UIMouseMsgStrc * pMsg) {
    uint32_t nKeyCode;
    BOOL bExitFlag;
    bExitFlag = GAME::Game::GAMEDATA_GetExitFlag3();
    if (bExitFlag) {
      pMsg->bHandled = 0;
      return;
    }

    uint16_t nMouseButton;
    nMouseButton = *(short int*)((intptr_t)&pMsg->nWParam + 2);
    switch (nMouseButton) {
      case 1:
        {
          nKeyCode = 0x101;
          break;
        }
      default:
        {
          goto consume_click;
        }
      case 2:
        {
          nKeyCode = 0x102;
          break;
        }
    }

    UI_ConfigSetKeyBinding(nKeyCode);
    consume_click:
    pMsg->bHandled = 1;
    pMsg->dwResult = 0;
    Storm::SMsgBreakHandlerChain(pMsg);
}

// 1.14d mac: 000ce482
void __stdcall INPUT_ConfigMouseWheelScroll(D2UIMouseMsgStrc * pMsg) {
    if (GAME::Game::GAMEDATA_GetExitFlag3()) {
      pMsg->bHandled = 0;
      return;
    }

    int nScrollTicks = GET_WHEEL_DELTA_WPARAM(pMsg->nWParam) / WHEEL_DELTA;
    if (nScrollTicks) {
      int nPendingKeyStrId = 0;
      if (CmdTbl::CMD_SetKeyBinding(gpStatDescriptorTable[g_ControlConfigUIState].nCmdIndex, nConfigControlSelected, nScrollTicks < 0 ? 0x104 : 0x103, (uint16_t*)&nPendingKeyStrId)) {
        UI_ConfigKeyBindModeDisable(1);
      } else if ((uint16_t)nPendingKeyStrId) {
        *(uint16_t*)(char*)&gnUICtrlConfigPendingKeyStrId = (uint16_t)nPendingKeyStrId;
        gdwUICtrlConfigKeyBindTimestamp = GetTickCount();
      }
    }

    pMsg->bHandled = 1;
    pMsg->dwResult = 0;
    Storm::SMsgBreakHandlerChain(pMsg);
}

void StaticInit_gnUICtrlConfigScrollPosition() {
    gnUICtrlConfigScrollPosition = (WindowSizeY - 0x1a4) / 2 + 0x2f;
}

static void * keep_004a4a00 = (0 ? (UI_IsMouseOverControlConfigTab(*(int32_t *)0, *(int32_t *)0), (void *)0) : (void *)0);
static void * keep_004a4a80 = (0 ? (UI_IsMouseOverActiveControlConfigButton(*(int32_t *)0, *(int32_t *)0), (void *)0) : (void *)0);
static void * keep_004a4aa0 = (0 ? (Unreferenced_004a4aa0(*(int32_t *)0), (void *)0) : (void *)0);

}}} // namespace D2Client::UI::ui
