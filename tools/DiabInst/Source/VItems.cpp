// DiabInst VItems.cpp (name inferred): the objects of the bitmap UI that VScript.cpp builds from
// the .vis files - buttons, texts, conditions, events, items and screens - and what the screen
// code (ScreenStack.cpp) calls on them: load, draw, hit tests, conditions, sounds and events.
//
// No __FILE__ of its own. It is a unit of its own, not the tail of VScript.cpp: VScript.cpp ends
// with its template instantiations (0x40ad50-0x40b0c5), and this unit ends with its own (the
// compiler-generated TItem destructor 0x40c280 and TSList's constructor 0x40c3b0); its strings
// ("Button missing image...", "TButton :: draw(): BitBlt", "Unrecognized condition specifier.")
// follow VScript.cpp's RTTI names in .data and come before STable.cpp's data. Attested names:
// TItem, TButton, TText, TCondition, TEvent (RTTI), TButton::draw (its BitBlt message).
#include <string.h>
#include "DiabInst.h"
#include "IScript.h"
#include "ScreenStack.h"

// 1.00 INSTALL: 0040b0d0
void TButton::Init() {
    m_pszNormal = NULL;
    m_pszTouched = NULL;
    m_pszPressed = NULL;
    m_nX = 0;
    m_nY = 0;
    m_nWidth = 0;
    m_nHeight = 0;
    m_pItem = NULL;
}

// The images are freed only when the owning item was loaded. 1.00 INSTALL: 0040b0f0
void TButton::Free() {
    SafeFree(m_pszNormal);
    SafeFree(m_pszTouched);
    SafeFree(m_pszPressed);
    if (m_pItem && m_pItem->m_bLoaded) {
        FreeDib(&m_bmNormal);
        FreeDib(&m_bmTouched);
        FreeDib(&m_bmPressed);
    }
    m_pItem = NULL;
}

// Loads the three images; the button takes the normal image's size, and the other two must
// match it. An image that does not load closes the setup window. 1.00 INSTALL: 0040b180
void TButton::Load() {
    if (!m_pszNormal)
        FatalError("Button missing image for normal state.");
    if (!m_pszTouched)
        FatalError("Button missing image for touched state.");
    if (!m_pszPressed)
        FatalError("Button missing image for pressed state.");

    if (!LoadBitmapDib(&m_bmNormal, m_pszNormal, 0))
        PostMessageA(g_hWndSetup, WM_CLOSE, 0, 0);
    m_nWidth = m_bmNormal.m_nWidth;
    m_nHeight = m_bmNormal.m_nHeight;
    SafeFree(m_pszNormal);

    if (!LoadBitmapDib(&m_bmTouched, m_pszTouched, 0))
        PostMessageA(g_hWndSetup, WM_CLOSE, 0, 0);
    if (m_bmTouched.m_nWidth != m_bmNormal.m_nWidth || m_bmTouched.m_nHeight != m_nHeight)
        FatalError("Button image for touched state differs in size from image for normal state.");
    SafeFree(m_pszTouched);

    if (!LoadBitmapDib(&m_bmPressed, m_pszPressed, 0))
        PostMessageA(g_hWndSetup, WM_CLOSE, 0, 0);
    if (m_bmPressed.m_nWidth != m_bmNormal.m_nWidth || m_bmPressed.m_nHeight != m_nHeight)
        FatalError("Button image for pressed state differs in size from image for normal state.");
    SafeFree(m_pszPressed);
}

// Copies the state's image to dest and returns the rectangle drawn. 1.00 INSTALL: 0040b2f0
void TButton::draw(DIBSURFACE *dest, int state, RECT *rect) {
    HDC source;
    if (state == STATE_NORMAL)
        source = m_bmNormal.m_hDC;
    else if (state == STATE_TOUCHED)
        source = m_bmTouched.m_hDC;
    else
        source = m_bmPressed.m_hDC;
    if (!BitBlt(dest->m_hDC, m_nX, m_nY, m_nWidth, m_nHeight, source, 0, 0, SRCCOPY))
        FatalError("TButton :: draw(): BitBlt");
    if (rect) {
        rect->left = m_nX;
        rect->top = m_nY;
        rect->right = m_nX + m_nWidth;
        rect->bottom = m_nY + m_nHeight;
    }
}

// 1.00 INSTALL: 0040b380
// Blizzard's bug, kept: the test includes the right and bottom edges, one pixel too many.
BOOL TButton::HitTest(int x, int y) {
    RECT rect = {m_nX, m_nY, m_nX + m_nWidth, m_nY + m_nHeight};
    return PtInRectIncl(x, y, rect);
}

// A zeroed button from Storm's list allocator, not linked. 1.00 INSTALL: 0040b3b0
TButton *NewButton() {
    TSList<TButton> list;
    return list.NewNode(0, 0, 0);
}

// 1.00 INSTALL: 0040b480
void DeleteButton(TButton *button) {
    if (button) {
        button->Free();
        SafeFree(button);
    }
}

// Copies the settings (not the images or the owner). 1.00 INSTALL: 0040b4b0
void CopyButton(TButton *dest, TButton *source) {
    VALIDATEBEGIN;
    VALIDATE(dest);
    VALIDATE(source);
    VALIDATEENDVOID;
    dest->m_pszNormal = StrDupOrNull(source->m_pszNormal);
    dest->m_pszTouched = StrDupOrNull(source->m_pszTouched);
    dest->m_pszPressed = StrDupOrNull(source->m_pszPressed);
    dest->m_nX = source->m_nX;
    dest->m_nY = source->m_nY;
    dest->m_nWidth = source->m_nWidth;
    dest->m_nHeight = source->m_nHeight;
}

// 1.00 INSTALL: 0040b520
TButton *CreateButton() {
    TButton *button = NewButton();
    button->Init();
    return button;
}

// Defaults: medium font, left aligned, colour sets 3, 4 and 7. 1.00 INSTALL: 0040b540
void TText::Init() {
    m_nFont = FONT_MED;
    m_pszText = NULL;
    m_nAlign = ALIGN_LEFT;
    m_nX = 0;
    m_nY = 0;
    m_pItem = NULL;
    m_bNormal = 3;
    m_bTouched = 4;
    m_bPressed = 7;
}

// 1.00 INSTALL: 0040b570
void TText::Free() {
    SafeFree(m_pszText);
    m_nFont = 0;
    m_nAlign = 0;
    m_pItem = NULL;
}

// Selects the font, turns '<' into the touched colour code and '>' into code 1 (the previous
// colour), and places the text's rectangle by its alignment. 1.00 INSTALL: 0040b5a0
void TText::Load() {
    FONT *font;
    if (m_nFont == FONT_BIG)
        font = g_pFontBig;
    else if (m_nFont == FONT_SMALL)
        font = g_pFontSmall;
    else
        font = g_pFontMed;
    m_pFont = font;
    FontSelect(font);
    for (LPSTR p = m_pszText; *p; ++p) {
        if (*p == '<')
            *p = m_bTouched;
        else if (*p == '>')
            *p = 1;
    }
    int width = TextWidth(m_pszText);
    int offset;
    if (m_nAlign == ALIGN_LEFT)
        offset = 0;
    else if (m_nAlign == ALIGN_RIGHT)
        offset = -width;
    else
        offset = -(width / 2);
    m_rect.left = m_nX + offset;
    m_rect.right = m_rect.left + width;
    m_rect.top = m_nY;
    m_rect.bottom = m_nY + m_pFont->m_bHeight;
}

// Draws the text in the state's colour set and returns its rectangle. 1.00 INSTALL: 0040b640
// Blizzard's bug, kept: the text is passed to TextPrintf as the format.
void TText::Draw(DIBSURFACE *dest, int state, RECT *rect) {
    FontSelect(m_pFont);
    g_pTextSurface = (TEXTSURFACE *)dest;
    g_bTextFlags = 0x11;
    g_bWordWrap = 1;
    BYTE color;
    if (state == STATE_NORMAL)
        color = m_bNormal;
    else if (state == STATE_TOUCHED)
        color = m_bTouched;
    else
        color = m_bPressed;
    TextSetColor(color);
    TextPrintf(m_rect.left, m_rect.top, m_pszText);
    *rect = m_rect;
}

// 1.00 INSTALL: 0040b6d0
BOOL TText::HitTest(int x, int y) {
    return PtInRectIncl(x, y, m_rect);
}

// 1.00 INSTALL: 0040b700
TText *NewText() {
    TSList<TText> list;
    return list.NewNode(0, 0, 0);
}

// 1.00 INSTALL: 0040b7d0
void DeleteText(TText *text) {
    if (text) {
        text->Free();
        SafeFree(text);
    }
}

// 1.00 INSTALL: 0040b800
void CopyText(TText *dest, TText *source) {
    VALIDATEBEGIN;
    VALIDATE(dest);
    VALIDATE(source);
    VALIDATEENDVOID;
    dest->m_pszText = StrDupOrNull(source->m_pszText);
    dest->m_nFont = source->m_nFont;
    dest->m_nAlign = source->m_nAlign;
    dest->m_nX = source->m_nX;
    dest->m_nY = source->m_nY;
    dest->m_bNormal = source->m_bNormal;
    dest->m_bTouched = source->m_bTouched;
    dest->m_bPressed = source->m_bPressed;
}

// 1.00 INSTALL: 0040b860
TText *CreateText() {
    TText *text = NewText();
    text->Init();
    return text;
}

// 1.00 INSTALL: 0040b880
void TCondition::Init() {
    m_bNot = FALSE;
    m_dwType = 0;
    m_pData = NULL;
}

// 1.00 INSTALL: 0040b890
// Blizzard's bug, kept: the binkperf and directdraw conditions the parser accepts are rejected
// here as unrecognized.
void TCondition::Free() {
    switch (m_dwType) {
    case COND_FILE:
    case COND_DIR:
    case COND_AFILE:
    case COND_ISCRIPT: {
        LPSTR path = (LPSTR)m_pData;
        SafeFree(path);
        m_pData = path;
        break;
    }
    case COND_REGKEY:
    case COND_REGVALUE:
    case COND_EQUAL:
        FreeRegData((REGDATA *)m_pData);
        break;
    case COND_TRUE:
    case COND_FALSE:
        break;
    default:
        FatalError("Unrecognized condition specifier.");
        break;
    }
}

// The condition's result, inverted when m_bNot. true and false (and the evaluated equalstr and
// equalval) ignore m_bNot. 1.00 INSTALL: 0040b920
// Blizzard's bug, kept: binkperf and directdraw are rejected as unrecognized.
BOOL TCondition::Evaluate() {
    switch (m_dwType) {
    case COND_FILE:
        return m_bNot != FileExists((LPCSTR)m_pData, "", FALSE);
    case COND_DIR:
        return m_bNot != IsDirectory((LPCSTR)m_pData);
    case COND_AFILE:
        return m_bNot != FileExistsInArchive((LPCSTR)m_pData);
    case COND_REGKEY: {
        REGDATA *reg = (REGDATA *)m_pData;
        return m_bNot != RegKeyExists(reg->m_hRoot, reg->m_pszSubKey);
    }
    case COND_REGVALUE: {
        REGDATA *reg = (REGDATA *)m_pData;
        return m_bNot != RegValueExists(reg->m_hRoot, reg->m_pszSubKey, reg->m_pszValue);
    }
    case COND_EQUAL: {
        REGDATA *reg = (REGDATA *)m_pData;
        DWORD size = 0x1000;
        DWORD type;
        BYTE data[0x1000];
        HKEY key = RegOpen(reg->m_hRoot, reg->m_pszSubKey, TRUE);
        if (!key)
            return m_bNot;
        if (!RegReadValue(key, reg->m_pszValue, &type, data, &size)) {
            RegClose(key);
            return m_bNot;
        }
        if (RegClose(key) && reg->m_dwType == type && reg->m_dwSize == size &&
            !memcmp(reg->m_pData, data, size))
            return m_bNot != TRUE;
        return m_bNot != FALSE;
    }
    case COND_ISCRIPT: {
        IScript script((LPCSTR)m_pData);
        BOOL result = script.Run();
        return m_bNot != result;
    }
    case COND_TRUE:
        return TRUE;
    case COND_FALSE:
        return FALSE;
    default:
        FatalError("Unrecognized condition specifier.");
        return FALSE;
    }
}

// 1.00 INSTALL: 0040bb60
void TEvent::Free() {
    SafeFree(m_pszArg);
}

// 1.00 INSTALL: 0040bb90
BOOL TEvent::Run() {
    return DoAction(m_dwAction, m_pszArg);
}

// 1.00 INSTALL: 0040bbb0
void TItem::Init() {
    m_pszTouchSound = NULL;
    m_pszPressSound = NULL;
    m_pTouchSound = NULL;
    m_pPressSound = NULL;
    m_bLoaded = FALSE;
    m_bEnabled = FALSE;
    m_nState = 0;
    m_pszHotkeys = NULL;
}

// Frees the sounds, the hotkeys and every button, text, condition and event.
// 1.00 INSTALL: 0040bbd0
void TItem::Free() {
    SafeFree(m_pszTouchSound);
    SafeFree(m_pszPressSound);
    if (m_pTouchSound && RCIsCached(m_pTouchSound))
        m_pTouchSound = NULL;
    if (m_pPressSound && RCIsCached(m_pPressSound))
        m_pPressSound = NULL;
    SafeFree(m_pszHotkeys);
    for (TButton *button = m_buttons.Head(); button; button = button->m_link.Next())
        button->Free();
    m_buttons.DeleteAll();
    for (TText *text = m_texts.Head(); text; text = text->m_link.Next())
        text->Free();
    m_texts.DeleteAll();
    for (TCondition *condition = m_conditions.Head(); condition; condition = condition->m_link.Next())
        condition->Free();
    m_conditions.DeleteAll();
    for (TEvent *event = m_touchEvents.Head(); event; event = event->m_link.Next())
        event->Free();
    m_touchEvents.DeleteAll();
    for (TEvent *event = m_pressEvents.Head(); event; event = event->m_link.Next())
        event->Free();
    m_pressEvents.DeleteAll();
    m_bLoaded = FALSE;
}

// Once: loads the two sounds through the file cache and the buttons' images and places the
// texts. 1.00 INSTALL: 0040bd90
void TItem::Load() {
    if (m_bLoaded)
        return;
    m_bLoaded = TRUE;
    if (m_pszTouchSound) {
        m_pTouchSound = RCLoad(m_pszTouchSound, NULL);
        SafeFree(m_pszTouchSound);
    }
    if (m_pszPressSound) {
        m_pPressSound = RCLoad(m_pszPressSound, NULL);
        SafeFree(m_pszPressSound);
    }
    for (TButton *button = m_buttons.Head(); button; button = button->m_link.Next())
        button->Load();
    for (TText *text = m_texts.Head(); text; text = text->m_link.Next())
        text->Load();
    m_nState = 0;
}

// The item is enabled when every condition holds; evaluation stops at the first that fails.
// 1.00 INSTALL: 0040be50
void TItem::EvalConditions() {
    for (TCondition *condition = m_conditions.Head(); condition; condition = condition->m_link.Next()) {
        if (!condition->Evaluate()) {
            m_bEnabled = FALSE;
            return;
        }
    }
    m_bEnabled = TRUE;
}

// 1.00 INSTALL: 0040be90
BOOL TItem::IsEnabled() {
    return m_bEnabled;
}

// 1.00 INSTALL: 0040bea0
BOOL TItem::HasHotkey(char key) {
    if (m_pszHotkeys && strchr(m_pszHotkeys, key))
        return TRUE;
    return FALSE;
}

// The pointer moved onto the item: the touch sound, then the touch events until one fails.
// 1.00 INSTALL: 0040bed0
void TItem::Touch() {
    if (m_pTouchSound)
        PlayWave(m_pTouchSound, TRUE, FALSE);
    for (TEvent *event = m_touchEvents.Head(); event; event = event->m_link.Next())
        if (!event->Run())
            break;
}

// The item was pressed: the press sound (not interruptible), then the press events until one
// fails. 1.00 INSTALL: 0040bf10
void TItem::Press() {
    if (m_pPressSound)
        PlayWave(m_pPressSound, FALSE, FALSE);
    for (TEvent *event = m_pressEvents.Head(); event; event = event->m_link.Next())
        if (!event->Run())
            break;
}

// Any of the item's buttons or texts. 1.00 INSTALL: 0040bf50
BOOL TItem::HitTest(int x, int y) {
    for (TButton *button = m_buttons.Head(); button; button = button->m_link.Next())
        if (button->HitTest(x, y))
            return TRUE;
    for (TText *text = m_texts.Head(); text; text = text->m_link.Next())
        if (text->HitTest(x, y))
            return TRUE;
    return FALSE;
}

// 1.00 INSTALL: 0040bfc0
TItem *NewItem() {
    TSList<TItem> list;
    return list.NewNode(0, 0, 0);
}

// 1.00 INSTALL: 0040c100
void DeleteItem(TItem *item) {
    if (item) {
        item->Free();
        SafeFree(item);
    }
}

// Copies the settings (not the lists or the state). 1.00 INSTALL: 0040c130
void CopyItem(TItem *dest, TItem *source) {
    VALIDATEBEGIN;
    VALIDATE(dest);
    VALIDATE(source);
    VALIDATEENDVOID;
    dest->m_pszTouchSound = StrDupOrNull(source->m_pszTouchSound);
    dest->m_pszPressSound = StrDupOrNull(source->m_pszPressSound);
    dest->m_pTouchSound = source->m_pTouchSound;
    dest->m_pPressSound = source->m_pPressSound;
    dest->m_nState = source->m_nState;
    dest->m_pszHotkeys = StrDupOrNull(source->m_pszHotkeys);
}

// 1.00 INSTALL: 0040c190
TItem *CreateItem() {
    TItem *item = NewItem();
    item->Init();
    return item;
}

// 1.00 INSTALL: 0040c1b0
void TScreen::Init() {
    m_pszTitle = NULL;
    m_pszBackground = NULL;
}

// 1.00 INSTALL: 0040c1c0
void TScreen::Free() {
    SafeFree(m_pszTitle);
    SafeFree(m_pszBackground);
    for (TItem *item = m_items.Head(); item; item = item->m_link.Next())
        item->Free();
    m_items.DeleteAll();
}

// 1.00 INSTALL: 0040c250
void DeleteScreen(TScreen *screen) {
    if (screen) {
        screen->Free();
        SafeFree(screen);
    }
}
