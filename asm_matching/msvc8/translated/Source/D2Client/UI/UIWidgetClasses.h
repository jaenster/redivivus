// The dialog widgets as the C++ classes they are. Each widget is a wrapper that owns an
// implementation, and both derive from UIWidget. Written as classes with real constructors, a
// constructor that throws destroys the UIWidget base after the body, and `new` frees its block when
// the implementation's constructor throws, so VC8 gives the constructors the C++ EH frames, handlers
// and unwind funclets the original has.
//
// Each class has the layout of the plain struct the rest of the game uses (::ButtonWrapper, ...),
// which the static_asserts in the defining TUs hold to.

#pragma once

#include "Source/D2Client/D2Client.h"
#include "Source/D2Client/D2Client.globals.h"
#include "Source/D2Client/UI/UIWidget.h"
#include "Source/Storm/Source/SMem.h"
#include "Source/D2Headers/d2_platform.h"

#if defined(_MSC_VER) && _MSC_VER < 1800
// STORM.H's inline global operator delete, Game.exe's replacement of the C runtime's (004053f0).
// The widgets' scalar deleting destructors expand it (SMemFree with the "delete" tag, skipped for
// null), while the unwind funclet of a `new` that throws calls its out-of-line copy, as funclets
// never expand a call. Units that do not include this header (Storm, D2Hell, D2Common, crashy and
// the C runtime) call that copy too. Only VC8 gets the replacement, as with Game::Main's operator
// new; a replacement global operator delete may not be inline in later C++, and elsewhere it would
// free every block of the program through Storm.
inline void __cdecl operator delete(void * pMem) {
    if (pMem) {
      Storm::Source::SMem::SMemFree(pMem, "delete", -1, 0);
    }
}
#endif

// UIWidget: the base of every widget. Each derived constructor installs its own vtable once the base
// is built, as the compiler stores a real vfptr (UIWidget's own constructor store is dead there). Its
// destructor is UIWidget's (004be080), which a constructor's unwind funclet calls.
//
// The blocks come from Storm: its header's inline operator new allocates with the "new" tag. The
// widgets get it as a class member here, so `new` of a widget allocates the same way in every build;
// the operator delete that frees the block when a constructor throws stays the global one
// (above). Packed like the packed widgets that derive from it, so GCC does not round their size
// up to the base's alignment.
D2_PACKED_BEGIN __pragma(pack(push, 1)) struct UIWidgetBase {
    UIWidgetVtable* pVtable;
    int (__fastcall *pfnCharFilter)(::UIWidget *, struct D2UIMouseMsgStrc *);

    ~UIWidgetBase();

    static void* operator new(size_t nSize) {
      return Storm::Source::SMem::SMemAlloc(nSize, "new", -1, 0);
    }
}; __pragma(pack(pop)) D2_PACKED_END

// ButtonImplementation: same layout as ::ButtonImplementation.
D2_PACKED_BEGIN __pragma(pack(push, 1)) struct ButtonImplementationClass : UIWidgetBase {
    int nPosX;
    int nPosY;
    uint32_t nUnused10;
    uint32_t nUnused14;
    int nHeight;
    int nWidth;
    int bPressed;
    int bAcceptEnterKey;
    int (*pfnOnActivate)();
    int nActivationState;
    uint16_t nFrameBase;
    int nButtonKind;

    ButtonImplementationClass(int nPosX, int nPosY, int nButtonKind, int (*pfnOnActivate)());
    ~ButtonImplementationClass();
}; __pragma(pack(pop)) D2_PACKED_END

// ButtonWrapper: same layout as ::ButtonWrapper.
struct ButtonWrapperClass : UIWidgetBase {
    ::ButtonImplementation* pImplementation;

    ButtonWrapperClass(int nPosX, int nPosY, int nButtonKind, int (*pfnOnActivate)());
};

// SpinnerImplementation: same layout as ::SpinnerImplementation.
struct SpinnerImplementationClass : UIWidgetBase {
    uint32_t nX;
    uint32_t nY;
    int nUpButtonX;
    int nUpButtonY;
    int nDownButtonX;
    int nDownButtonY;
    int bSingleStep;
    int nButtonHeight;
    int nButtonWidth;
    uint32_t bHorizontal;
    int bMouseCaptured;
    int bUpPressed;
    int bDownPressed;
    void (*pfnRepeatAction)();
    int nRepeatStep;
    uint32_t dwPressStartTick;
    uint32_t dwLastRepeatTick;
    int bInRepeatAction;
    struct DC6* pDC6;

    SpinnerImplementationClass(int nPosX, int nPosY, BOOL bHorizontal, void (*pfnRepeatAction)());
};

// SpinnerWrapper: same layout as ::SpinnerWrapper.
struct SpinnerWrapperClass : UIWidgetBase {
    ::SpinnerImplementation* pImplementation;

    SpinnerWrapperClass(int nPosX, int nPosY, BOOL bHorizontal, void (*pfnRepeatAction)());
};

// EditBoxImplementation: same layout as ::EditBoxImplementation.
D2_PACKED_BEGIN __pragma(pack(push, 1)) struct EditBoxImplementationClass : UIWidgetBase {
    int nPosX;
    int nPosY;
    int nTextX;
    int nTextY;
    int nWidth;
    int nMaxLines;
    int bNumericOnly;
    int bAllowKeyRepeat;
    uint16_t* wszString;
    uint16_t* wszScratch;
    int nMaxValue;
    uint16_t nMaxLength;
    int nCursorPos;
    int nTextLength;
    uint32_t bHasFocus;
    int (*pfnOnEnter)();
    uint32_t nBlinkTick;
    uint32_t bCursorVisible;
    int nFont;
    int* pDC6;
    int bDrawFrame;

    EditBoxImplementationClass(int nPosX, int nPosY, int nWidth, int nMaxLines, int nMaxValue, uint16_t nMaxLength, int (*pfnOnEnter)(), int nFont);
}; __pragma(pack(pop)) D2_PACKED_END

// EditBoxWrapper: same layout as ::EditBoxWrapper.
struct EditBoxWrapperClass : UIWidgetBase {
    ::EditBoxImplementation* pImplementation;

    EditBoxWrapperClass(int nPosX, int nPosY, int nWidth, int nMaxLines, int nMaxValue, uint16_t nMaxLength, int (*pfnOnEnter)(), int nFont);
};

// ListBoxImplementation: same layout as ::ListBoxImplementation.
D2_PACKED_BEGIN __pragma(pack(push, 1)) struct ListBoxImplementationClass : UIWidgetBase {
    D2ListBoxItemStrc aItems[128];
    int nPosX;
    int nPosY;
    int nWidth;
    int nHeight;
    int32_t nScrollTrackSegments;
    uint32_t bMouseDown;
    uint32_t bScrollUpPressed;
    uint32_t bScrollDownPressed;
    uint32_t bScrollTrackPressed;
    uint32_t nTrackPressMouseY;
    int32_t nFirstVisibleIndex;
    int nPressedItemIndex;
    int nSelectedIndex;
    uint32_t nTotalLineCount;
    uint32_t nDefaultTextColor;
    uint32_t nDefaultFont;
    uint16_t nItemCount;
    void (*pfnOnItemActivated)();
    int nVisibleRows;
    int32_t nThumbStartSegment;
    int32_t nThumbEndSegment;
    int nScrollBarX;
    int nScrollBarY;
    uint32_t nScrollBarTileCount;
    int nLineHeight;
    int nItemSpacing;
    uint32_t nScrollRepeatCount;
    uint32_t nDrawCount;

    ListBoxImplementationClass(int nPosX, int nPosY, int nWidth, int nHeight, int nItemSpacing, int nDefaultColor, int nDefaultFont, void (*pfnOnItemActivated)(), bool bTallRows);
}; __pragma(pack(pop)) D2_PACKED_END

// ListBoxWrapper: same layout as ::ListBoxWrapper.
struct ListBoxWrapperClass : UIWidgetBase {
    ::ListBoxImplementation* pImplementation;

    ListBoxWrapperClass(int nPosX, int nPosY, int nWidth, int nHeight, int nItemSpacing, int nDefaultColor, int nDefaultFont, void (*pfnOnItemActivated)(), bool bTallRows);
};
