// DiabInst ScreenStack.h (ours): the stack of visual-script screens the setup window shows, and
// the action dispatcher. ScreenStack and its push, pop, build and realize are attested by their
// error texts; every other name is ours.
#pragma once
#include "DiabInst.h"
#include "MediaEx.h"
#include "VScript.h"


#define SCREENSTACK_MAX 16


// One screen the stack has seen. 0x34 bytes.
struct SCREENENTRY {
/*0x00*/ TScreen *m_pScreen;            // the "screen" symbol's value
/*0x04*/ BOOL m_bLoaded;
/*0x08*/ LPSTR m_pszName;               // the symbol name
/*0x0c*/ DIBSURFACE m_dibImage;         // the background bitmap
/*0x20*/ DIBSURFACE m_dibWork;          // the background with the items drawn on it
};

class ScreenStack {                     // 0x38c bytes
public:
/*0x000*/ SCREENENTRY m_aScreens[SCREENSTACK_MAX];
/*0x340*/ int m_nScreens;
/*0x344*/ int m_aStack[SCREENSTACK_MAX];  // indices into m_aScreens
/*0x384*/ int m_nDepth;
/*0x388*/ BOOL m_bBuilt;                // set by build; the next track forgets the hot item

    ScreenStack() {                     // 1.00 INSTALL: 00410a20
        m_nScreens = 0;
        m_nDepth = 0;
        m_bBuilt = FALSE;
    }
    ~ScreenStack() { destroy(); }       // 1.00 INSTALL: 00410a40

    void destroy();                                                 // 1.00 INSTALL: 00410a50
    int find(LPCSTR name);                                          // 1.00 INSTALL: 00410ad0
    void push(LPCSTR name);                                         // 1.00 INSTALL: 00410b40
    void pop();                                                     // 1.00 INSTALL: 00410c20
    BOOL isLoaded(int index);                                       // 1.00 INSTALL: 00410c50
    BOOL isTopLoaded();                                             // 1.00 INSTALL: 00410c70
    void load();                                                    // 1.00 INSTALL: 00410c90
    void unload(int index);                                         // 1.00 INSTALL: 00410df0
    BOOL build();                                                   // 1.00 INSTALL: 00410e50
    void realize(RECT *rect);                                       // 1.00 INSTALL: 00410f30
    BOOL setItemState(TItem *item, int state);                      // 1.00 INSTALL: 00411000
    TItem *track(WORD x, WORD y, BOOL pressed);                     // 1.00 INSTALL: 004110d0
    void mouseDown(WORD x, WORD y);                                 // 1.00 INSTALL: 004111e0
    void mouseUp(WORD x, WORD y);                                   // 1.00 INSTALL: 00411210
    TItem *findHotkey(char ch);                                     // 1.00 INSTALL: 00411250
    void keyDown(char ch);                                          // 1.00 INSTALL: 004112c0
    void keyUp(char ch);                                            // 1.00 INSTALL: 004112e0
    BOOL isFull();                                                  // 1.00 INSTALL: 00411310
    BOOL isEmpty();                                                 // 1.00 INSTALL: 00411330
    SCREENENTRY *top();                                             // 1.00 INSTALL: 00411340
};

extern ScreenStack g_ScreenStack;                                   // 1.00 INSTALL: 014519a0


BOOL DoAction(int action, LPCSTR argument);                         // 1.00 INSTALL: 00411360
