// The dialog widgets: UIWidget and the classes derived from it, as the C++ classes they are in
// 1.14d. Each control is a wrapper that owns an implementation, and both derive from UIWidget.
// The image has the compiler's virtual tables for all nine (006da6c0 onward) and their RTTI type
// records (.?AVUIWidget@@, .?AVButtonWrapper@@, ...: classes in the global namespace), so the
// compiler writes the tables, the vfptr stores, the deleting destructors and the type records.
//
// Slot order is the declaration order below (UIWidget's twelve slots first). The fields keep the
// offsets of the plain structs these classes replace.

#pragma once
#if defined(D2_MODULE_LIBRARIES) && defined(D2_MODULE_STRICT) && !defined(D2_GATE_FROM_ROOT) && !defined(D2_SEES_D2Client)
#error "D2Client header included by a module that may not use D2Client (original DLL import graph; see module-gates.tsv)"
#endif
#if defined(D2_MODULE_LIBRARIES) && defined(D2_MODULE_STRICT) && !defined(D2_GATE_FROM_ROOT) && !defined(D2_MODULE_D2Client) && !defined(D2_LOADS_D2Client)
#error "internal D2Client header included from another module; include D2Client's public header (see module-gates.tsv)"
#endif

#include <cstdint>
#include <cstddef>
#include "Source/D2Headers/d2_platform.h"
#include "Source/Storm/Storm.h"

struct D2UIMouseMsgStrc;
struct DC6;

#ifndef D2_DEFINED_D2ListBoxItemStrc
#define D2_DEFINED_D2ListBoxItemStrc
D2_PACKED_BEGIN __pragma(pack(push, 1)) struct D2ListBoxItemStrc {
    /* 0x0000 */ uint16_t wszText[6][1024]; // 6 columns of 0x400 WCHAR. strncpy(row, src, 0x3ff) then a NUL word at index 0x3ff (LISTBOX_AddItem @004be500).
    /* 0x3000 */ uint16_t field_0x3000; // not observed in any access
    /* 0x3002 */ uint32_t dwItemData; // 004be525 MOV [i*0x300e+0x300a+this]
    /* 0x3006 */ uint32_t dwValue; // 004be6d9/004be6f0 MOV [(i+1)*0x300e+this] - dwValue, or the list default when bUseDefaultValue
    /* 0x300A */ uint32_t dwAuxData; // 004be703 MOV [i*0x300e+0x3012+this]
}; __pragma(pack(pop)) D2_PACKED_END
#endif // D2_DEFINED_D2ListBoxItemStrc

#ifndef D2_DEFINED_UIWidget
#define D2_DEFINED_UIWidget
// UIWidget: the abstract base (vftable 006da6c0, every slot _purecall, the destructor's too). The
// destructor is pure and has a body (004be080): a derived destructor calls it, and the list box
// sources expand it (ListBoxImplementation.h).
//
// The blocks come from Storm: STORM.H's inline operator new allocates with the "new" tag. The
// widgets get it as a class member here, so `new` of a widget allocates the same way in every
// build. Other compilers also get the matching operator delete as a member; under VC8 the
// deleting destructors expand STORM.H's inline global operator delete instead (UIWidgetClasses.h),
// and the unwind funclet of a `new` frees through its out-of-line copy (004053f0).
class UIWidget {
public:
    virtual ~UIWidget() = 0;
    virtual void Draw() = 0;
    virtual int OnMouseWheel(D2UIMouseMsgStrc * pMsg) = 0;
    virtual int OnMouseDown(D2UIMouseMsgStrc * pMsg) = 0;
    virtual int OnMouseUp(D2UIMouseMsgStrc * pMsg) = 0;
    virtual int OnMouseMove(D2UIMouseMsgStrc * pMsg) = 0;
    virtual int OnChar(D2UIMouseMsgStrc * pMsg) = 0;
    virtual int OnUpArrow(D2UIMouseMsgStrc * pMsg) = 0;
    virtual int OnDownArrow(D2UIMouseMsgStrc * pMsg) = 0;
    virtual int OnRightArrow(D2UIMouseMsgStrc * pMsg) = 0;
    virtual int OnLeftArrow(D2UIMouseMsgStrc * pMsg) = 0;
    virtual int GetValue() = 0;

    static void * operator new(size_t nSize) {
      return Storm::Source::SMem::SMemAlloc(nSize, "new", -1, 0);
    }
#if !(defined(_MSC_VER) && _MSC_VER < 1800)
    static void operator delete(void * pMem) {
      if (pMem) {
        Storm::Source::SMem::SMemFree(pMem, "delete", -1, 0);
      }
    }
#endif

    /* 0x04 */ int (__fastcall *pfnCharFilter)(::UIWidget *, struct D2UIMouseMsgStrc *);
};
#endif // D2_DEFINED_UIWidget

#ifndef D2_DEFINED_ButtonImplementation
#define D2_DEFINED_ButtonImplementation
// ButtonImplementation (vftable 006da6f4). The destructor is declared: VC8 resets the vfptr only
// in a declared destructor, and both its expansion in the deleting destructor (004bafd0) and the
// out-of-line copy (004babf0) store 006da6f4 before calling UIWidget's.
D2_PACKED_BEGIN __pragma(pack(push, 1)) class ButtonImplementation : public UIWidget {
public:
    ButtonImplementation(int nPosX, int nPosY, int nButtonKind, int (*pfnOnActivate)());
    virtual ~ButtonImplementation() {
    }
    virtual void Draw();
    virtual int OnMouseWheel(D2UIMouseMsgStrc * pMsg);
    virtual int OnMouseDown(D2UIMouseMsgStrc * pMsg);
    virtual int OnMouseUp(D2UIMouseMsgStrc * pMsg);
    virtual int OnMouseMove(D2UIMouseMsgStrc * pMsg);
    virtual int OnChar(D2UIMouseMsgStrc * pMsg);
    virtual int OnUpArrow(D2UIMouseMsgStrc * pMsg);
    virtual int OnDownArrow(D2UIMouseMsgStrc * pMsg);
    virtual int OnRightArrow(D2UIMouseMsgStrc * pMsg);
    virtual int OnLeftArrow(D2UIMouseMsgStrc * pMsg);
    virtual int GetValue();
    virtual void SetAccelerator(BOOL bEnable);
    BOOL IsMouseInBounds(D2UIMouseMsgStrc * pMsg);

    /* 0x08 */ int nPosX;
    /* 0x0C */ int nPosY;
    /* 0x10 */ uint32_t nUnused10;
    /* 0x14 */ uint32_t nUnused14;
    /* 0x18 */ int nHeight;
    /* 0x1C */ int nWidth;
    /* 0x20 */ int bPressed;
    /* 0x24 */ int bAcceptEnterKey;
    /* 0x28 */ int (*pfnOnActivate)();
    /* 0x2C */ int nActivationState;
    /* 0x30 */ uint16_t nFrameBase;
    /* 0x32 */ int nButtonKind;
}; __pragma(pack(pop)) D2_PACKED_END
#endif // D2_DEFINED_ButtonImplementation

#ifndef D2_DEFINED_ButtonWrapper
#define D2_DEFINED_ButtonWrapper
// ButtonWrapper (vftable 006da72c): forwards every slot to its implementation.
class ButtonWrapper : public UIWidget {
public:
    ButtonWrapper(int nPosX, int nPosY, int nButtonKind, int (*pfnOnActivate)());
    virtual ~ButtonWrapper();
    virtual void Draw();
    virtual int OnMouseWheel(D2UIMouseMsgStrc * pMsg);
    virtual int OnMouseDown(D2UIMouseMsgStrc * pMsg);
    virtual int OnMouseUp(D2UIMouseMsgStrc * pMsg);
    virtual int OnMouseMove(D2UIMouseMsgStrc * pMsg);
    virtual int OnChar(D2UIMouseMsgStrc * pMsg);
    virtual int OnUpArrow(D2UIMouseMsgStrc * pMsg);
    virtual int OnDownArrow(D2UIMouseMsgStrc * pMsg);
    virtual int OnRightArrow(D2UIMouseMsgStrc * pMsg);
    virtual int OnLeftArrow(D2UIMouseMsgStrc * pMsg);
    virtual int GetValue();
    virtual void SetAccelerator(BOOL bEnable);

    /* 0x08 */ ::ButtonImplementation * pImplementation;
};
#endif // D2_DEFINED_ButtonWrapper

#ifndef D2_DEFINED_EditBoxImplementation
#define D2_DEFINED_EditBoxImplementation
// EditBoxImplementation (vftable 006da77c). Its destructor frees the two text buffers (004bb170).
D2_PACKED_BEGIN __pragma(pack(push, 1)) class EditBoxImplementation : public UIWidget {
public:
    EditBoxImplementation(int nPosX, int nPosY, int nWidth, int nMaxLines, int nMaxValue, uint16_t nMaxLength, int (*pfnOnEnter)(), int nFont);
    virtual ~EditBoxImplementation();
    virtual void Draw();
    virtual int OnMouseWheel(D2UIMouseMsgStrc * pMsg);
    virtual int OnMouseDown(D2UIMouseMsgStrc * pMsg);
    virtual int OnMouseUp(D2UIMouseMsgStrc * pMsg);
    virtual int OnMouseMove(D2UIMouseMsgStrc * pMsg);
    virtual int OnChar(D2UIMouseMsgStrc * pMsg);
    virtual int OnUpArrow(D2UIMouseMsgStrc * pMsg);
    virtual int OnDownArrow(D2UIMouseMsgStrc * pMsg);
    virtual int OnRightArrow(D2UIMouseMsgStrc * pMsg);
    virtual int OnLeftArrow(D2UIMouseMsgStrc * pMsg);
    virtual int GetValue();
    virtual void GetText(char * szBuffer);
    virtual int GetRepeatDelta();
    virtual void SetText(char * szText);
    virtual void SetNumber(int nNumber);
    virtual void SetWidth(int nWidth);
    virtual void SetKeyRepeat(BOOL bAllow);
    virtual void SetNumericOnly(BOOL bNumericOnly);
    void SetCharFilter(int (__fastcall *pfnCharFilter)(::UIWidget *, struct D2UIMouseMsgStrc *));

    /* 0x08 */ int nPosX;
    /* 0x0C */ int nPosY;
    /* 0x10 */ int nTextX;
    /* 0x14 */ int nTextY;
    /* 0x18 */ int nWidth;
    /* 0x1C */ int nMaxLines;
    /* 0x20 */ int bNumericOnly;
    /* 0x24 */ int bAllowKeyRepeat;
    /* 0x28 */ uint16_t * wszString;
    /* 0x2C */ uint16_t * wszScratch;
    /* 0x30 */ int nMaxValue;
    /* 0x34 */ uint16_t nMaxLength;
    /* 0x36 */ int nCursorPos;
    /* 0x3A */ int nTextLength;
    /* 0x3E */ uint32_t bHasFocus;
    /* 0x42 */ int (*pfnOnEnter)();
    /* 0x46 */ uint32_t nBlinkTick;
    /* 0x4A */ uint32_t bCursorVisible;
    /* 0x4E */ int nFont;
    /* 0x52 */ int * pDC6;
    /* 0x56 */ int bDrawFrame;
}; __pragma(pack(pop)) D2_PACKED_END
#endif // D2_DEFINED_EditBoxImplementation

#ifndef D2_DEFINED_EditBoxWrapper
#define D2_DEFINED_EditBoxWrapper
// EditBoxWrapper (vftable 006da7cc). Its slots after GetValue are in another order than the
// implementation's.
class EditBoxWrapper : public UIWidget {
public:
    EditBoxWrapper(int nPosX, int nPosY, int nWidth, int nMaxLines, int nMaxValue, uint16_t nMaxLength, int (*pfnOnEnter)(), int nFont);
    virtual ~EditBoxWrapper();
    virtual void Draw();
    virtual int OnMouseWheel(D2UIMouseMsgStrc * pMsg);
    virtual int OnMouseDown(D2UIMouseMsgStrc * pMsg);
    virtual int OnMouseUp(D2UIMouseMsgStrc * pMsg);
    virtual int OnMouseMove(D2UIMouseMsgStrc * pMsg);
    virtual int OnChar(D2UIMouseMsgStrc * pMsg);
    virtual int OnUpArrow(D2UIMouseMsgStrc * pMsg);
    virtual int OnDownArrow(D2UIMouseMsgStrc * pMsg);
    virtual int OnRightArrow(D2UIMouseMsgStrc * pMsg);
    virtual int OnLeftArrow(D2UIMouseMsgStrc * pMsg);
    virtual int GetValue();
    virtual int GetRepeatDelta(int nUnused);
    virtual void SetText(char * szText);
    virtual void SetNumber(int nNumber);
    virtual void GetText(char * szBuffer);
    virtual void SetWidth(int nWidth);
    virtual void SetKeyRepeat(BOOL bAllow);
    virtual void SetNumericOnly(BOOL bNumericOnly);
    void SetCharFilter(int (__fastcall *pfnCharFilter)(::UIWidget *, struct D2UIMouseMsgStrc *));

    /* 0x08 */ ::EditBoxImplementation * pImplementation;
};
#endif // D2_DEFINED_EditBoxWrapper

#ifndef D2_DEFINED_SpinnerImplementation
#define D2_DEFINED_SpinnerImplementation
// SpinnerImplementation (vftable 006da83c). Its destructor is out of line (004bbe10).
class SpinnerImplementation : public UIWidget {
public:
    SpinnerImplementation(int nPosX, int nPosY, BOOL bHorizontal, void (*pfnRepeatAction)());
    virtual ~SpinnerImplementation();
    virtual void Draw();
    virtual int OnMouseWheel(D2UIMouseMsgStrc * pMsg);
    virtual int OnMouseDown(D2UIMouseMsgStrc * pMsg);
    virtual int OnMouseUp(D2UIMouseMsgStrc * pMsg);
    virtual int OnMouseMove(D2UIMouseMsgStrc * pMsg);
    virtual int OnChar(D2UIMouseMsgStrc * pMsg);
    virtual int OnUpArrow(D2UIMouseMsgStrc * pMsg);
    virtual int OnDownArrow(D2UIMouseMsgStrc * pMsg);
    virtual int OnRightArrow(D2UIMouseMsgStrc * pMsg);
    virtual int OnLeftArrow(D2UIMouseMsgStrc * pMsg);
    virtual int GetValue();
    virtual int GetRepeatDelta();
    BOOL IsMouseOnUpButton(D2UIMouseMsgStrc * pMsg);
    BOOL IsMouseOnDownButton(D2UIMouseMsgStrc * pMsg);

    /* 0x08 */ uint32_t nX;
    /* 0x0C */ uint32_t nY;
    /* 0x10 */ int nUpButtonX; // IsMouseOnUpButton compares mouseX against this and this+nButtonWidth; Draw draws the up image here
    /* 0x14 */ int nUpButtonY; // bottom edge of the up button; IsMouseOnUpButton tests nUpButtonY-nButtonHeight < mouseY <= nUpButtonY
    /* 0x18 */ int nDownButtonX; // IsMouseOnDownButton / OnMouseDown second hit-test
    /* 0x1C */ int nDownButtonY;
    /* 0x20 */ int bSingleStep;
    /* 0x24 */ int nButtonHeight; // subtracted from nUpButtonY/nDownButtonY in both hit tests
    /* 0x28 */ int nButtonWidth; // added to nUpButtonX/nDownButtonX in both hit tests
    /* 0x2C */ uint32_t bHorizontal;
    /* 0x30 */ int bMouseCaptured; // set by OnMouseDown, required and cleared by OnMouseUp
    /* 0x34 */ int bUpPressed; // Draw uses it as the up-image frame index (frame = this*2)
    /* 0x38 */ int bDownPressed; // Draw frame = this*2+1
    /* 0x3C */ void (*pfnRepeatAction)(); // called with no pushed arguments by Draw (004bbe8c) and OnMouseDown
    /* 0x40 */ int nRepeatStep; // incremented by Draw before each pfnRepeatAction call; GetRepeatDelta scales it by the hold duration
    /* 0x44 */ uint32_t dwPressStartTick; // GetTickCount at OnMouseDown; GetRepeatDelta measures the hold against it
    /* 0x48 */ uint32_t dwLastRepeatTick; // GetTickCount of the last repeat; GetRepeatDelta rate-limits to 0x46 ms
    /* 0x4C */ int bInRepeatAction; // reentrancy guard set around the pfnRepeatAction call in OnMouseDown
    /* 0x50 */ struct DC6 * pDC6; // image handed to DrawImage as sGfxData.pDC6 by Draw
};
#endif // D2_DEFINED_SpinnerImplementation

#ifndef D2_DEFINED_SpinnerWrapper
#define D2_DEFINED_SpinnerWrapper
// SpinnerWrapper (vftable 006da874).
class SpinnerWrapper : public UIWidget {
public:
    SpinnerWrapper(int nPosX, int nPosY, BOOL bHorizontal, void (*pfnRepeatAction)());
    virtual ~SpinnerWrapper();
    virtual void Draw();
    virtual int OnMouseWheel(D2UIMouseMsgStrc * pMsg);
    virtual int OnMouseDown(D2UIMouseMsgStrc * pMsg);
    virtual int OnMouseUp(D2UIMouseMsgStrc * pMsg);
    virtual int OnMouseMove(D2UIMouseMsgStrc * pMsg);
    virtual int OnChar(D2UIMouseMsgStrc * pMsg);
    virtual int OnUpArrow(D2UIMouseMsgStrc * pMsg);
    virtual int OnDownArrow(D2UIMouseMsgStrc * pMsg);
    virtual int OnRightArrow(D2UIMouseMsgStrc * pMsg);
    virtual int OnLeftArrow(D2UIMouseMsgStrc * pMsg);
    virtual int GetValue();
    virtual int GetRepeatDelta(int nUnused);

    /* 0x08 */ ::SpinnerImplementation * pImplementation;
};
#endif // D2_DEFINED_SpinnerWrapper

#ifndef D2_DEFINED_ListBoxImplementation
#define D2_DEFINED_ListBoxImplementation
D2_PACKED_BEGIN __pragma(pack(push, 1)) struct D2ListBoxScrollBarStrc {
    /* 0x00 */ int nX; // hit-test left and drawing origin
    /* 0x04 */ int nY; // hit-test top and drawing origin
    /* 0x08 */ uint32_t nTileCount; // 004be790 IsMouseOnScrollDown / 004bef2d Draw
}; __pragma(pack(pop)) D2_PACKED_END

// ListBoxImplementation (vftable 006daaec). Its destructor is the implicit one.
D2_PACKED_BEGIN __pragma(pack(push, 1)) class ListBoxImplementation : public UIWidget {
public:
    ListBoxImplementation(int nPosX, int nPosY, int nWidth, int nHeight, int nItemSpacing, int nDefaultColor, int nDefaultFont, void (*pfnOnItemActivated)(), bool bTallRows);
    virtual void Draw();
    virtual int OnMouseWheel(D2UIMouseMsgStrc * pMsg);
    virtual int OnMouseDown(D2UIMouseMsgStrc * pMsg);
    virtual int OnMouseUp(D2UIMouseMsgStrc * pMsg);
    virtual int OnMouseMove(D2UIMouseMsgStrc * pMsg);
    virtual int OnChar(D2UIMouseMsgStrc * pMsg);
    virtual int OnUpArrow(D2UIMouseMsgStrc * pMsg);
    virtual int OnDownArrow(D2UIMouseMsgStrc * pMsg);
    virtual int OnRightArrow(D2UIMouseMsgStrc * pMsg);
    virtual int OnLeftArrow(D2UIMouseMsgStrc * pMsg);
    virtual int GetValue();
    virtual void DrawScrollbar();
    virtual int GetItemCount();
    virtual void Clear();
    virtual void AddItem(uint16_t * wszLine0, uint16_t * wszLine1, uint16_t * wszLine2, uint16_t * wszLine3, uint16_t * wszLine4, uint16_t * wszLine5, uint32_t dwItemData, int nValue, BOOL bUseDefaultValue, int nAuxData);
    int GetVisibleItemCount();
    void DrawTruncatedText(uint16_t * wszText, int nX, int nY, int nColor);
    BOOL IsMouseOnScrollUp(D2UIMouseMsgStrc * pMsg);
    BOOL IsMouseOnScrollDown(D2UIMouseMsgStrc * pMsg);
    BOOL IsMouseOnScrollTrack(D2UIMouseMsgStrc * pMsg);
    BOOL IsMouseInBounds(D2UIMouseMsgStrc * pMsg);
    void EnsureSelectionVisible();
    int HitTestItem(D2UIMouseMsgStrc * pMsg);
    uint32_t GetItemUserData(int nIndex);
    int HandleScrollTrackClick(D2UIMouseMsgStrc * pMsg);

    /* 0x000008 */ D2ListBoxItemStrc aItems[128]; // 128 entries of 0x300e
    /* 0x180708 */ int nPosX;
    /* 0x18070C */ int nPosY;
    /* 0x180710 */ int nWidth;
    /* 0x180714 */ int nHeight;
    /* 0x180718 */ int32_t nScrollTrackSegments; // 004be206 DrawScrollbar
    /* 0x18071C */ uint32_t bMouseDown; // 004bf483 OnMouseDown
    /* 0x180720 */ uint32_t bScrollUpPressed; // 004beeff Draw
    /* 0x180724 */ uint32_t bScrollDownPressed; // scroll-down pending flag
    /* 0x180728 */ uint32_t bScrollTrackPressed; // scroll-track pending flag
    /* 0x18072C */ uint32_t nTrackPressMouseY; // 004bf502 OnMouseDown
    /* 0x180730 */ int32_t nFirstVisibleIndex; // 004be11a DrawScrollbar
    /* 0x180734 */ int nPressedItemIndex; // OnMouseDown stores the hit-tested index; OnMouseUp compares it and resets it to -1
    /* 0x180738 */ int nSelectedIndex; // GetValue returns it; compared against -1 in AddItem/OnChar
    /* 0x18073C */ uint32_t nTotalLineCount; // AddItem increments it once per non-null column
    /* 0x180740 */ uint32_t nDefaultTextColor; // AddItem: the value used when bUseDefaultValue
    /* 0x180744 */ uint32_t nDefaultFont; // 004beed2 Draw
    /* 0x180748 */ uint16_t nItemCount; // GetItemCount; AddItem guards < 0x80
    /* 0x18074A */ void (*pfnOnItemActivated)(); // called with no arguments by OnChar
    /* 0x18074E */ int nVisibleRows;
    /* 0x180752 */ int32_t nThumbStartSegment; // 004be12c DrawScrollbar
    /* 0x180756 */ int32_t nThumbEndSegment; // 004be132 DrawScrollbar
    /* 0x18075A */ D2ListBoxScrollBarStrc tScrollBar;
    /* 0x180766 */ int nLineHeight;
    /* 0x18076A */ int nItemSpacing;
    /* 0x18076E */ uint32_t nScrollRepeatCount; // 004bf252 Draw
    /* 0x180772 */ uint32_t nDrawCount; // 004bebe7 OnChar: guards the pfnOnItemActivated dispatch
}; __pragma(pack(pop)) D2_PACKED_END
#endif // D2_DEFINED_ListBoxImplementation

#ifndef D2_DEFINED_ListBoxWrapper
#define D2_DEFINED_ListBoxWrapper
// ListBoxWrapper (vftable 006daaa4).
class ListBoxWrapper : public UIWidget {
public:
    ListBoxWrapper(int nPosX, int nPosY, int nWidth, int nHeight, int nItemSpacing, int nDefaultColor, int nDefaultFont, void (*pfnOnItemActivated)(), bool bTallRows);
    virtual ~ListBoxWrapper();
    virtual void Draw();
    virtual int OnMouseWheel(D2UIMouseMsgStrc * pMsg);
    virtual int OnMouseDown(D2UIMouseMsgStrc * pMsg);
    virtual int OnMouseUp(D2UIMouseMsgStrc * pMsg);
    virtual int OnMouseMove(D2UIMouseMsgStrc * pMsg);
    virtual int OnChar(D2UIMouseMsgStrc * pMsg);
    virtual int OnUpArrow(D2UIMouseMsgStrc * pMsg);
    virtual int OnDownArrow(D2UIMouseMsgStrc * pMsg);
    virtual int OnRightArrow(D2UIMouseMsgStrc * pMsg);
    virtual int OnLeftArrow(D2UIMouseMsgStrc * pMsg);
    virtual int GetValue();
    virtual void AddItem(uint16_t * wszLine0, uint16_t * wszLine1, uint16_t * wszLine2, uint16_t * wszLine3, uint16_t * wszLine4, uint16_t * wszLine5, uint32_t dwItemData, int nValue, BOOL bUseDefaultValue, int nAuxData);
    virtual uint32_t GetItemUserData(int nIndex);
    virtual int GetItemCount();
    virtual void Clear();

    /* 0x08 */ ::ListBoxImplementation * pImplementation;
};
#endif // D2_DEFINED_ListBoxWrapper
