// DiabInst ScreenStack.cpp: the stack of visual-script screens shown in the setup window, mouse and
// key tracking over a screen's items, and DoAction, which runs the visual script's events. The
// file name is ours: the unit has no __FILE__. Its strings follow MediaEx.cpp's and precede
// CtrlUndo.cpp's in the data, and the dynamic initializer of the one ScreenStack object opens it.
#include <ctype.h>
#include <stdio.h>
#include "ScreenStack.h"
#include "IScript.h"

ScreenStack g_ScreenStack;                                     // 1.00 INSTALL: 014519a0

static WORD s_wMouseX;                                         // 1.00 INSTALL: 01451d2c
static WORD s_wMouseY;                                         // 1.00 INSTALL: 01451d2e
static TItem *s_pHotItem;                                      // 1.00 INSTALL: 01451d30

// Pops every screen, unloads every screen seen and frees the three fonts. 1.00 INSTALL: 00410a50
void ScreenStack::destroy() {
    while (!isEmpty())
        pop();
    while (--m_nScreens >= 0)
        unload(m_nScreens);
    FontFree(g_pFontBig);
    FontFree(g_pFontMed);
    FontFree(g_pFontSmall);
    g_pFontBig = NULL;
    g_pFontMed = NULL;
    g_pFontSmall = NULL;
}

// The index of the screen called `name`, or -1. 1.00 INSTALL: 00410ad0
int ScreenStack::find(LPCSTR name) {
    VALIDATEBEGIN;
    VALIDATE(name);
    VALIDATEEND;

    for (int i = 0; i < m_nScreens; i++)
        if (!lstrcmpA(m_aScreens[i].m_pszName, name))
            return i;
    return -1;
}

// Pushes the screen symbol `name`; a screen not seen before gets an entry, unloaded.
// 1.00 INSTALL: 00410b40
void ScreenStack::push(LPCSTR name) {
    VALIDATEBEGIN;
    VALIDATE(name);
    VALIDATEENDVOID;

    int index = find(name);
    if (index < 0) {
        SYMBOL *symbol = FindSymbol(name);
        if (!symbol)
            FatalError("ScreenStack :: push():  findSymbol() failed");
        // Bug kept: the stack depth is only checked when the screen is new, so pushing known
        // screens can run past m_aStack.
        if (isFull())
            FatalError("ScreenStack :: push():  ScreenArray full.");
        index = m_nScreens;
        m_aScreens[m_nScreens].m_bLoaded = FALSE;
        m_aScreens[m_nScreens].m_pszName = StrDup(name);
        m_aScreens[m_nScreens].m_pScreen = (TScreen *)symbol->m_pValue;
        m_nScreens++;
    }
    m_aStack[m_nDepth] = index;
    m_nDepth++;
}

// 1.00 INSTALL: 00410c20
void ScreenStack::pop() {
    if (isEmpty())
        FatalError("ScreenStack :: pop():  ScreenArray empty.");
    m_nDepth--;
}

// 1.00 INSTALL: 00410c50
BOOL ScreenStack::isLoaded(int index) {
    if (index >= 0 && index < SCREENSTACK_MAX)
        return m_aScreens[index].m_bLoaded;
    return FALSE;
}

// 1.00 INSTALL: 00410c70
BOOL ScreenStack::isTopLoaded() {
    // Bug kept: an empty stack passes the test and reads m_aStack[-1], which is m_nScreens.
    if (m_nDepth >= 0)
        return isLoaded(m_aStack[m_nDepth - 1]);
    return FALSE;
}

// Loads the top screen: its bitmap (a missing one closes setup), a work copy, its items, and the
// three fonts the first time. 1.00 INSTALL: 00410c90
void ScreenStack::load() {
    char filename[0x1000];

    if (isTopLoaded())
        return;
    top()->m_bLoaded = TRUE;
    if (!LoadBitmapDib(&top()->m_dibImage, top()->m_pScreen->m_pszBackground, FALSE))
        PostMessageA(g_hWndSetup, WM_CLOSE, 0, 0);
    CreateDib(&top()->m_dibWork, top()->m_dibImage.m_nWidth, top()->m_dibImage.m_nHeight);
    for (TItem *item = top()->m_pScreen->m_items.Head(); item; item = item->m_link.Next())
        if (!item->m_bLoaded)
            item->Load();

    if (!g_pFontBig) {
        LoadStr(1204, filename, sizeof(filename));
        g_pFontBig = FontLoad(filename, LoadMpqFile);
    }
    if (!g_pFontMed) {
        LoadStr(1205, filename, sizeof(filename));
        g_pFontMed = FontLoad(filename, LoadMpqFile);
    }
    if (!g_pFontSmall) {
        LoadStr(1206, filename, sizeof(filename));
        g_pFontSmall = FontLoad(filename, LoadMpqFile);
    }
}

// 1.00 INSTALL: 00410df0
void ScreenStack::unload(int index) {
    if (!isLoaded(index))
        return;
    SCREENENTRY *entry = &m_aScreens[index];
    entry->m_bLoaded = FALSE;
    SafeFree(entry->m_pszName);
    FreeDib(&entry->m_dibWork);
    FreeDib(&entry->m_dibImage);
}

// Redraws the top screen's work copy: the background, then every enabled item in its normal look.
// TRUE when an item's enabled state changed. 1.00 INSTALL: 00410e50
BOOL ScreenStack::build() {
    m_bBuilt = TRUE;
    DIBSURFACE *work = &top()->m_dibWork;
    if (!BitBlt(work->m_hDC, 0, 0, work->m_nWidth, work->m_nHeight, top()->m_dibImage.m_hDC, 0, 0, SRCCOPY))
        FatalError("ScreenStack :: build(): BitBlt");
    for (UINT i = 0; i < sizeof(g_abTextColors); i++)
        ((BYTE *)g_abTextColors)[i] = (BYTE)(i + 10);

    BOOL changed = FALSE;
    for (TItem *item = top()->m_pScreen->m_items.Head(); item; item = item->m_link.Next()) {
        BOOL enabled = item->IsEnabled();
        item->EvalConditions();
        if (item->IsEnabled() != enabled)
            changed = TRUE;
        if (item->IsEnabled()) {
            if (!item->m_bLoaded)
                item->Load();
            item->m_nState = 0;
            setItemState(item, STATE_NORMAL);
        }
    }
    return changed;
}

// Copies the work copy to the setup window's back buffer, all of it (and sets the caption) or
// only `rect`, and invalidates that part of the window. 1.00 INSTALL: 00410f30
void ScreenStack::realize(RECT *rect) {
    if (!isTopLoaded())
        load();
    if (!rect) {
        SetWindowTextA(g_hWndSetup, top()->m_pScreen->m_pszTitle);
        if (!BitBlt(g_BackBuffer.m_hDC, 0, 0, g_BackBuffer.m_nWidth, g_BackBuffer.m_nHeight, top()->m_dibWork.m_hDC, 0, 0, SRCCOPY))
            FatalError("ScreenStack :: realize(): BitBlt 1");
    } else {
        if (!BitBlt(g_BackBuffer.m_hDC, rect->left, rect->top, rect->right - rect->left, rect->bottom - rect->top,
                    top()->m_dibWork.m_hDC, rect->left, rect->top, SRCCOPY))
            FatalError("ScreenStack :: realize(): BitBlt 2");
    }
    InvalidateRect(g_hWndSetup, rect, FALSE);
}

// Draws `item` in look `state` and shows what changed. FALSE when it already looks so.
// 1.00 INSTALL: 00411000
BOOL ScreenStack::setItemState(TItem *item, int state) {
    RECT rect;

    VALIDATEBEGIN;
    VALIDATE(item);
    VALIDATE(state == STATE_NORMAL || state == STATE_TOUCHED || state == STATE_PRESSED);
    VALIDATEEND;

    if (item->m_nState == state)
        return FALSE;
    for (TButton *button = item->m_buttons.Head(); button; button = button->m_link.Next()) {
        button->draw(&top()->m_dibWork, state, &rect);
        realize(&rect);
    }
    for (TText *text = item->m_texts.Head(); text; text = text->m_link.Next()) {
        text->Draw(&top()->m_dibWork, state, &rect);
        realize(&rect);
    }
    item->m_nState = state;
    return TRUE;
}

// Moves the hot item to the enabled item under (x, y), touched or (with `pressed`) pressed; the
// one left goes back to normal. Returns the hot item. 1.00 INSTALL: 004110d0
TItem *ScreenStack::track(WORD x, WORD y, BOOL pressed) {
    SCREENENTRY *entry = top();
    TItem *hit = NULL;

    if (m_bBuilt) {
        s_pHotItem = NULL;
        m_bBuilt = FALSE;
    }
    if (!s_pHotItem || !s_pHotItem->HitTest(x, y)) {
        for (TItem *item = entry->m_pScreen->m_items.Head(); item; item = item->m_link.Next()) {
            if (item->IsEnabled() && item->HitTest(x, y)) {
                hit = item;
                break;
            }
        }
        if (s_pHotItem != hit) {
            if (hit && setItemState(hit, pressed ? STATE_PRESSED : STATE_TOUCHED))
                hit->Touch();
            if (s_pHotItem)
                setItemState(s_pHotItem, STATE_NORMAL);
            s_pHotItem = hit;
        }
    }
    s_wMouseX = x;
    s_wMouseY = y;
    return s_pHotItem;
}

// 1.00 INSTALL: 004111e0
void ScreenStack::mouseDown(WORD x, WORD y) {
    TItem *item = track(x, y, FALSE);
    if (item)
        setItemState(item, STATE_PRESSED);
}

// A release over a pressed item clicks it. 1.00 INSTALL: 00411210
void ScreenStack::mouseUp(WORD x, WORD y) {
    TItem *item = track(x, y, TRUE);
    if (item && setItemState(item, STATE_NORMAL))
        item->Press();
}

// The first enabled item with `ch` among its hotkeys. 1.00 INSTALL: 00411250
TItem *ScreenStack::findHotkey(char ch) {
    ch = (char)tolower(ch);
    for (TItem *item = top()->m_pScreen->m_items.Head(); item; item = item->m_link.Next())
        if (item->IsEnabled() && item->HasHotkey(ch))
            return item;
    return NULL;
}

// 1.00 INSTALL: 004112c0
void ScreenStack::keyDown(char ch) {
    TItem *item = findHotkey(ch);
    if (item)
        setItemState(item, STATE_PRESSED);
}

// 1.00 INSTALL: 004112e0
void ScreenStack::keyUp(char ch) {
    TItem *item = findHotkey(ch);
    if (item && setItemState(item, STATE_NORMAL))
        item->Press();
}

// 1.00 INSTALL: 00411310
BOOL ScreenStack::isFull() {
    return m_nDepth >= SCREENSTACK_MAX || m_nScreens >= SCREENSTACK_MAX;
}

// 1.00 INSTALL: 00411330
BOOL ScreenStack::isEmpty() {
    return m_nDepth <= 0;
}

// 1.00 INSTALL: 00411340
SCREENENTRY *ScreenStack::top() {
    if (m_nDepth > 0)
        return &m_aScreens[m_aStack[m_nDepth - 1]];
    return NULL;
}

// Runs one visual-script event. FALSE when the action failed or was refused; most actions return
// TRUE. An unknown action is fatal. 1.00 INSTALL: 00411360
BOOL DoAction(int action, LPCSTR argument) {
    switch (action) {
    case ACTION_NOP:
        break;

    case ACTION_SCREEN:
        g_ScreenStack.push(argument);
        g_ScreenStack.load();
        g_ScreenStack.build();
        g_ScreenStack.realize(NULL);
        break;

    case ACTION_BACK:
        g_ScreenStack.pop();
        g_ScreenStack.build();
        g_ScreenStack.realize(NULL);
        break;

    case ACTION_QUIT:
        StopWave();
        PostMessageA(g_hWndSetup, WM_CLOSE, 0, 0);
        break;

    case ACTION_UNFINISHED:
        MsgBoxPrintf("Unfinished", NULL, "This feature is not yet implemented.");
        break;

    case ACTION_LICENSE: {
        DWORD bytes;
        void *text = RCLoad(argument, &bytes);
        if (!text)
            return FALSE;
        return LicenseDialog((LPCSTR)text, NULL);
    }

    case ACTION_ASKREG:
        if (AskRegister(argument, NULL) && !OpenDocument(argument)) {
            char format[0x1000];
            char text[0x1000];
            LoadStr(906, format, sizeof(format));
            sprintf(text, format, argument);
            MsgBoxText(900, text, NULL);
            return FALSE;
        }
        break;

    case ACTION_REQUIRECD: {
        int priority;
        DWORD cdrom;
        if (!SFileGetArchiveInfo(g_hSetupArchive, &priority, &cdrom) || !cdrom) {
            MsgBoxIds(900, 201, NULL);
            return FALSE;
        }
        break;
    }

    case ACTION_DOREADME: {
        LPSTR text = LoadFile(argument, 0);
        if (!text)
            return FALSE;
        BOOL result = AskReadme(text, NULL);
        SafeFree(text);
        return result;
    }

    case ACTION_ISCRIPT:
        return IScript(argument).Run();

    case ACTION_VSCRIPT:
        return VScript(argument).Run();

    case ACTION_INSTALL: {
        IScript script(argument);
        if (!script.Run() || !script.Install())
            return FALSE;
        if (g_ScreenStack.build())
            g_ScreenStack.realize(NULL);
        break;
    }

    case ACTION_ASSIGN:
        AssignSymbol(argument);
        break;

    case ACTION_INC:
        IncSymbol(argument);
        break;

    case ACTION_EXEC: {
        LPCSTR arguments = NextStr(argument);
        return Exec(argument, arguments, NextStr(arguments), FALSE);
    }

    case ACTION_EXECWAIT: {
        LPCSTR arguments = NextStr(argument);
        return Exec(argument, arguments, NextStr(arguments), TRUE);
    }

    case ACTION_EXECMODAL: {
        LPCSTR arguments = NextStr(argument);
        if (!Exec(argument, arguments, NextStr(arguments), TRUE))
            return FALSE;
        while (PollExec())
            ;
        break;
    }

    case ACTION_BROWSE:
        if (!OpenDocument(argument)) {
            char format[0x1000];
            char text[0x1000];
            LoadStr(906, format, sizeof(format));
            sprintf(text, format, argument);
            MsgBoxText(900, text, NULL);
            return FALSE;
        }
        break;

    case ACTION_DIRECTX:
        if (CheckDirectXOnNT() && ConfirmInstallDirectX())
            InstallDirectX();
        break;

    case ACTION_PLAYSOUND: {
        void *wave = RCLoad(argument, NULL);
        if (!PlayWave(wave, TRUE, TRUE) && wave) {
            if (!RCIsCached(wave))
                SafeFree(wave);
        }
        break;
    }

    case ACTION_PLAYSOUND_NOINTERRUPT: {
        void *wave = RCLoad(argument, NULL);
        if (!PlayWave(wave, FALSE, TRUE) && wave) {
            if (!RCIsCached(wave))
                SafeFree(wave);
        }
        break;
    }

    case ACTION_PLAYFLIC:
        StopWave();
        return PlayFlic(argument);

    case ACTION_PLAYBINK:
        StopWave();
        return PlayBink(argument);

    default: {
        char text[0x1000];
        wsprintfA(text, "Unknown action (%d, %s).", action, argument);
        // Bug kept: the finished text is FatalError's format string.
        FatalError(text);
        break;
    }
    }
    return TRUE;
}
