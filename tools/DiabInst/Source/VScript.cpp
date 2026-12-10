// DiabInst VScript.cpp: the visual script, the .vis files that describe the setup screens.
// Attested by __FILE__ (lines 478, 489, 522, 542, 775). The unit runs 0x408c30-0x40b0c5: its
// first functions (0x408c30-0x408d70) follow IScript.cpp, and
// 0x40ad50-0x40b0c5 are the TSList<T>::NewNode instantiations for TButton, TText, TCondition and
// TEvent that MSVC emits after the unit's own functions (stpl.h).
#include <ctype.h>
#include <string.h>
#include "DiabInst.h"
#include "IScript.h"
#include "ScreenStack.h"

// The keywords, one table in .rdata (0x43f4a8-0x43f5e8) indexed by the KW_ constants. The
// repeated words are separate entries.
enum {
    KW_SCREEN, KW_DEFAULT, KW_EVENT, KW_FONTS, KW_PRELOAD,
    KW_TITLE, KW_BACKGROUND, KW_ITEM,
    KW_TOUCHSOUND, KW_PRESSSOUND, KW_TOUCHEVENT, KW_PRESSEVENT, KW_HOTKEY, KW_CONDITION,
    KW_BUTTON, KW_TEXT, KW_NOSOUND,
    KW_NOT, KW_EXISTS, KW_EQUAL, KW_FILE, KW_DIR, KW_AFILE, KW_REGKEY, KW_REGVALUE, KW_ISCRIPT,
    KW_TRUE, KW_FALSE, KW_EQUALSTR, KW_EQUALVAL, KW_BINKPERF, KW_DIRECTDRAW,
    KW_ESC, KW_BACKSPACE, KW_SPACE, KW_ENTER,
    KW_STRING, KW_DWORD, KW_BINARY,
    KW_NORMAL, KW_TOUCHED, KW_PRESSED, KW_LOCATION, KW_TEXT_TEXT, KW_FONT, KW_ALIGN,
    KW_LEFT, KW_RIGHT, KW_CENTER, KW_BIG, KW_MED, KW_SMALL,
    KW_COLOR_NORMAL, KW_COLOR_BUTTON, KW_COLOR_SELECTED, KW_COLOR_GRAYED, KW_COLOR_GAME,
    KW_COLOR_ALT,
    KW_NOP, KW_ACT_SCREEN, KW_BACK, KW_UNFINISHED, KW_LICENSE, KW_ASKREG, KW_QUIT,
    KW_ACT_ISCRIPT, KW_VSCRIPT, KW_INSTALL, KW_EXEC, KW_EXECWAIT, KW_EXECMODAL, KW_BROWSE,
    KW_DIRECTX, KW_PLAYSOUND, KW_PLAYFLIC, KW_REQUIRECD, KW_NOINTERRUPT, KW_ASSIGN,
    KW_DOREADME, KW_INC, KW_PLAYBINK,
};

static const char *const s_apszKeywords[] = {
    "screen", "default", "event", "fonts", "preload",
    "title", "background", "item",
    "touchsound", "presssound", "touchevent", "pressevent", "hotkey", "condition",
    "button", "text", "nosound",
    "not", "exists", "equal", "file", "dir", "afile", "regkey", "regvalue", "iscript",
    "true", "false", "equalstr", "equalval", "binkperf", "directdraw",
    "esc", "backspace", "space", "enter",
    "string", "dword", "binary",
    "normal", "touched", "pressed", "location", "text", "font", "align",
    "left", "right", "center", "big", "med", "small",
    "normal", "button", "selected", "grayed", "game",
    "alt",
    "nop", "screen", "back", "unfinished", "license", "askreg", "quit",
    "iscript", "vscript", "install", "exec", "execwait", "execmodal", "browse",
    "directx", "playsound", "playflic", "requirecd", "nointerrupt", "assign",
    "doreadme", "inc", "playbink",
};

























































































































































// Frees a condition's registry operand: its strings, its data, the block. 1.00 INSTALL: 00408c30
void FreeRegData(REGDATA *data) {
    SafeFree(data->m_pszSubKey);
    SafeFree(data->m_pszValue);
    SafeFree(data->m_pData);
    SafeFree(data);
}

// 1.00 INSTALL: 00408cb0
VScript::VScript(LPCSTR filename)
    : CScript(filename) {
}

// Inside the destructor the CloseAll call is direct, through a jump stub (00408d50).
// 1.00 INSTALL: 00408d00
VScript::~VScript() {
    CloseAll();
}

// 1.00 INSTALL: 00408d60
void VScript::ErrEvent() {
    Error("unrecognized event.");
}

// = word ; after a keyword. 1.00 INSTALL: 00408d70
void VScript::ParseAssign(LPSTR *value) {
    Expect('=');
    *value = GetString();
    Expect(';');
}

// "= x;" or, with y, "= x, y;". 1.00 INSTALL: 00408da0
void VScript::ParsePoint(int *x, int *y) {
    Expect('=');
    *x = GetInt();
    if (y) {
        Expect(',');
        *y = GetInt();
    }
    Expect(';');
}

// "= <action> [<argument>];" of an event. An unknown action is reported (ErrEvent) and leaves
// the statement's ';' unread. 1.00 INSTALL: 00408de0
// Blizzard's bug, kept: a playsound option other than nointerrupt is accepted and ignored.
void VScript::ParseEvent(DWORD *action, LPSTR *arg) {
    char szAction[SCRIPT_MAXTOKEN];
    char szOption[SCRIPT_MAXTOKEN];
    Expect('=');
    ExpectToken(TOKEN_WORD, szAction, sizeof(szAction));
    _strlwr(szAction);
    if (!lstrcmpA(szAction, s_apszKeywords[KW_NOP])) {
        *action = ACTION_NOP;
        *arg = NULL;
    } else if (!lstrcmpA(szAction, s_apszKeywords[KW_ACT_SCREEN])) {
        *action = ACTION_SCREEN;
        *arg = GetString();
    } else if (!lstrcmpA(szAction, s_apszKeywords[KW_BACK])) {
        *action = ACTION_BACK;
        *arg = NULL;
    } else if (!lstrcmpA(szAction, s_apszKeywords[KW_QUIT])) {
        *action = ACTION_QUIT;
        *arg = NULL;
    } else if (!lstrcmpA(szAction, s_apszKeywords[KW_UNFINISHED])) {
        *action = ACTION_UNFINISHED;
        *arg = NULL;
    } else if (!lstrcmpA(szAction, s_apszKeywords[KW_LICENSE])) {
        *action = ACTION_LICENSE;
        *arg = GetString();
    } else if (!lstrcmpA(szAction, s_apszKeywords[KW_ASKREG])) {
        *action = ACTION_ASKREG;
        *arg = GetString();
    } else if (!lstrcmpA(szAction, s_apszKeywords[KW_REQUIRECD])) {
        *action = ACTION_REQUIRECD;
        *arg = NULL;
    } else if (!lstrcmpA(szAction, s_apszKeywords[KW_ACT_ISCRIPT])) {
        *action = ACTION_ISCRIPT;
        *arg = GetString();
    } else if (!lstrcmpA(szAction, s_apszKeywords[KW_VSCRIPT])) {
        *action = ACTION_VSCRIPT;
        *arg = GetString();
    } else if (!lstrcmpA(szAction, s_apszKeywords[KW_INSTALL])) {
        *action = ACTION_INSTALL;
        *arg = GetString();
    } else if (!lstrcmpA(szAction, s_apszKeywords[KW_EXEC])) {
        *action = ACTION_EXEC;
        *arg = GetStrList();
        return;
    } else if (!lstrcmpA(szAction, s_apszKeywords[KW_EXECWAIT])) {
        *action = ACTION_EXECWAIT;
        *arg = GetStrList();
        return;
    } else if (!lstrcmpA(szAction, s_apszKeywords[KW_EXECMODAL])) {
        *action = ACTION_EXECMODAL;
        *arg = GetStrList();
        return;
    } else if (!lstrcmpA(szAction, s_apszKeywords[KW_BROWSE])) {
        *action = ACTION_BROWSE;
        *arg = GetString();
    } else if (!lstrcmpA(szAction, s_apszKeywords[KW_DIRECTX])) {
        *action = ACTION_DIRECTX;
        *arg = NULL;
    } else if (!lstrcmpA(szAction, s_apszKeywords[KW_PLAYSOUND])) {
        *action = ACTION_PLAYSOUND;
        *arg = GetString();
        int token = GetToken(szOption, sizeof(szOption));
        if (token == ';')
            return;
        if (token == TOKEN_WORD && !strcmp(szOption, s_apszKeywords[KW_NOINTERRUPT]))
            *action = ACTION_PLAYSOUND_NOINTERRUPT;
    } else if (!lstrcmpA(szAction, s_apszKeywords[KW_PLAYFLIC])) {
        *action = ACTION_PLAYFLIC;
        *arg = GetStrList();
        return;
    } else if (!lstrcmpA(szAction, s_apszKeywords[KW_PLAYBINK])) {
        *action = ACTION_PLAYBINK;
        *arg = GetStrList();
        return;
    } else if (!lstrcmpA(szAction, s_apszKeywords[KW_ASSIGN])) {
        *action = ACTION_ASSIGN;
        *arg = GetStrList();
        return;
    } else if (!lstrcmpA(szAction, s_apszKeywords[KW_DOREADME])) {
        *action = ACTION_DOREADME;
        *arg = GetString();
    } else if (!lstrcmpA(szAction, s_apszKeywords[KW_INC])) {
        *action = ACTION_INC;
        *arg = GetStrList();
        return;
    } else {
        *action = ACTION_NOP;
        *arg = NULL;
        ErrEvent();
        return;
    }
    Expect(';');
}

// "{ ... }" of a button: the _default_button settings, then normal, touched, pressed (image
// files) and location. 1.00 INSTALL: 004093f0
void VScript::ParseButton(TButton *button, TItem *item) {
    char szToken[SCRIPT_MAXTOKEN];
    Expect('{');
    CopyButton(button, (TButton *)FindSymbol(g_szDefaultButton)->m_pValue);
    int token = GetToken(szToken, sizeof(szToken));
    while (token != '}') {
        if (token != TOKEN_WORD)
            ErrUnexpected();
        _strlwr(szToken);
        if (!lstrcmpA(szToken, s_apszKeywords[KW_NORMAL])) {
            SafeFree(button->m_pszNormal);
            ParseAssign(&button->m_pszNormal);
        } else if (!lstrcmpA(szToken, s_apszKeywords[KW_TOUCHED])) {
            SafeFree(button->m_pszTouched);
            ParseAssign(&button->m_pszTouched);
        } else if (!lstrcmpA(szToken, s_apszKeywords[KW_PRESSED])) {
            SafeFree(button->m_pszPressed);
            ParseAssign(&button->m_pszPressed);
        } else if (!lstrcmpA(szToken, s_apszKeywords[KW_LOCATION])) {
            ParsePoint(&button->m_nX, &button->m_nY);
        } else {
            ErrUnexpected();
        }
        token = GetToken(szToken, sizeof(szToken));
    }
    button->m_pItem = item;
}

// "= big|med|small;". 1.00 INSTALL: 00409550
void VScript::ParseFont(int *font) {
    LPSTR pszFont;
    ParseAssign(&pszFont);
    _strlwr(pszFont);
    if (!lstrcmpA(pszFont, s_apszKeywords[KW_BIG]))
        *font = FONT_BIG;
    else if (!lstrcmpA(pszFont, s_apszKeywords[KW_MED]))
        *font = FONT_MED;
    else if (!lstrcmpA(pszFont, s_apszKeywords[KW_SMALL]))
        *font = FONT_SMALL;
    else
        ErrUnexpected();
    SafeFree(pszFont);
}

// "= left|right|center;". 1.00 INSTALL: 00409600
void VScript::ParseAlign(int *align) {
    LPSTR pszAlign;
    ParseAssign(&pszAlign);
    _strlwr(pszAlign);
    if (!lstrcmpA(pszAlign, s_apszKeywords[KW_LEFT]))
        *align = ALIGN_LEFT;
    else if (!lstrcmpA(pszAlign, s_apszKeywords[KW_RIGHT]))
        *align = ALIGN_RIGHT;
    else if (!lstrcmpA(pszAlign, s_apszKeywords[KW_CENTER]))
        *align = ALIGN_CENTER;
    else
        ErrUnexpected();
    SafeFree(pszAlign);
}

// "= normal|button|selected|grayed|game|alt;": the colour set, 2 to 7. 1.00 INSTALL: 004096b0
void VScript::ParseColor(BYTE *color) {
    char szToken[SCRIPT_MAXTOKEN];
    Expect('=');
    ExpectToken(TOKEN_WORD, szToken, sizeof(szToken));
    _strlwr(szToken);
    if (!strcmp(szToken, s_apszKeywords[KW_COLOR_NORMAL]))
        *color = 2;
    else if (!strcmp(szToken, s_apszKeywords[KW_COLOR_BUTTON]))
        *color = 3;
    else if (!strcmp(szToken, s_apszKeywords[KW_COLOR_SELECTED]))
        *color = 4;
    else if (!strcmp(szToken, s_apszKeywords[KW_COLOR_GRAYED]))
        *color = 5;
    else if (!strcmp(szToken, s_apszKeywords[KW_COLOR_GAME]))
        *color = 6;
    else if (!strcmp(szToken, s_apszKeywords[KW_COLOR_ALT]))
        *color = 7;
    else
        ErrUnexpected();
    Expect(';');
}

// "{ ... }" of a text: the _default_text settings, then text, font, align, location and the
// normal, touched and pressed colours. 1.00 INSTALL: 004098c0
void VScript::ParseText(TText *text, TItem *item) {
    char szToken[SCRIPT_MAXTOKEN];
    Expect('{');
    CopyText(text, (TText *)FindSymbol(g_szDefaultText)->m_pValue);
    int token = GetToken(szToken, sizeof(szToken));
    while (token != '}') {
        if (token != TOKEN_WORD)
            ErrUnexpected();
        _strlwr(szToken);
        if (!lstrcmpA(szToken, s_apszKeywords[KW_TEXT_TEXT])) {
            SafeFree(text->m_pszText);
            ParseAssign(&text->m_pszText);
        } else if (!lstrcmpA(szToken, s_apszKeywords[KW_FONT])) {
            ParseFont(&text->m_nFont);
        } else if (!lstrcmpA(szToken, s_apszKeywords[KW_ALIGN])) {
            ParseAlign(&text->m_nAlign);
        } else if (!lstrcmpA(szToken, s_apszKeywords[KW_LOCATION])) {
            ParsePoint(&text->m_nX, &text->m_nY);
        } else if (!lstrcmpA(szToken, s_apszKeywords[KW_NORMAL])) {
            ParseColor(&text->m_bNormal);
        } else if (!lstrcmpA(szToken, s_apszKeywords[KW_TOUCHED])) {
            ParseColor(&text->m_bTouched);
        } else if (!lstrcmpA(szToken, s_apszKeywords[KW_PRESSED])) {
            ParseColor(&text->m_bPressed);
        } else {
            ErrUnexpected();
        }
        token = GetToken(szToken, sizeof(szToken));
    }
    text->m_pItem = item;
}

// "exists file|dir|afile <path>", "exists regkey <root> <subkey>", "exists regvalue <root>
// <subkey> <value>", "exists binkperf", "exists directdraw", then ';'. 1.00 INSTALL: 00409a80
void VScript::ParseExists(TCondition *condition) {
    char szToken[SCRIPT_MAXTOKEN];
    ExpectToken(TOKEN_WORD, szToken, sizeof(szToken));
    _strlwr(szToken);
    if (!lstrcmpA(szToken, s_apszKeywords[KW_FILE])) {
        condition->m_dwType = COND_FILE;
        condition->m_pData = GetString();
    } else if (!lstrcmpA(szToken, s_apszKeywords[KW_DIR])) {
        condition->m_dwType = COND_DIR;
        condition->m_pData = GetString();
    } else if (!lstrcmpA(szToken, s_apszKeywords[KW_AFILE])) {
        condition->m_dwType = COND_AFILE;
        condition->m_pData = GetString();
    } else if (!lstrcmpA(szToken, s_apszKeywords[KW_REGKEY])) {
        condition->m_dwType = COND_REGKEY;
        REGDATA *reg = NEW REGDATA;
        condition->m_pData = reg;
        ExpectToken(TOKEN_WORD, szToken, sizeof(szToken));
        reg->m_hRoot = RegRootFromName(szToken);
        if (!reg->m_hRoot)
            ErrUnrecognized();
        reg->m_pszSubKey = GetString();
    } else if (!lstrcmpA(szToken, s_apszKeywords[KW_REGVALUE])) {
        condition->m_dwType = COND_REGVALUE;


        REGDATA *reg = NEW REGDATA;
        condition->m_pData = reg;
        ExpectToken(TOKEN_WORD, szToken, sizeof(szToken));
        reg->m_hRoot = RegRootFromName(szToken);
        if (!reg->m_hRoot)
            ErrUnrecognized();
        reg->m_pszSubKey = GetString();
        reg->m_pszValue = GetString();
    } else if (!lstrcmpA(szToken, s_apszKeywords[KW_BINKPERF])) {
        condition->m_dwType = COND_BINKPERF;
        condition->m_pData = NULL;
    } else if (!lstrcmpA(szToken, s_apszKeywords[KW_DIRECTDRAW])) {
        condition->m_dwType = COND_DIRECTDRAW;
        condition->m_pData = NULL;
    } else {
        ErrUnexpected();
    }
    Expect(';');
}

// "equal regvalue <root> <subkey> <value> string|dword|binary <data>;". 1.00 INSTALL: 00409ce0
void VScript::ParseEqual(TCondition *condition) {
    char szToken[SCRIPT_MAXTOKEN];
    ExpectToken(TOKEN_WORD, szToken, sizeof(szToken));
    _strlwr(szToken);
    if (!lstrcmpA(szToken, s_apszKeywords[KW_REGVALUE])) {
        condition->m_dwType = COND_EQUAL;






        REGDATA *reg = NEW REGDATA;
        condition->m_pData = reg;
        ExpectToken(TOKEN_WORD, szToken, sizeof(szToken));
        reg->m_hRoot = RegRootFromName(szToken);
        if (!reg->m_hRoot)
            ErrUnrecognized();
        reg->m_pszSubKey = GetString();
        reg->m_pszValue = GetString();
        ExpectToken(TOKEN_WORD, szToken, sizeof(szToken));
        _strlwr(szToken);
        if (!lstrcmpA(szToken, s_apszKeywords[KW_STRING])) {
            reg->m_dwType = REG_SZ;
            reg->m_pData = GetString();
            reg->m_dwSize = lstrlenA((LPCSTR)reg->m_pData) + 1;
        } else if (!lstrcmpA(szToken, s_apszKeywords[KW_DWORD])) {
            reg->m_dwType = REG_DWORD;




            reg->m_pData = SMemAlloc(sizeof(DWORD), __FILE__, __LINE__, 0);
            *(LONG *)reg->m_pData = GetInt();
            reg->m_dwSize = sizeof(DWORD);
        } else if (!lstrcmpA(szToken, s_apszKeywords[KW_BINARY])) {
            reg->m_dwType = REG_BINARY;
            ExpectToken(TOKEN_WORD, szToken, sizeof(szToken));
            reg->m_pData = HexToBin(szToken, &reg->m_dwSize);
        } else {
            ErrUnexpected();
        }
    } else {
        ErrUnexpected();
    }
    Expect(';');
}

// "equalstr <a> <b>;": true when a and b are the same text, or when a names a string symbol
// whose value is b. 1.00 INSTALL: 00409eb0
void VScript::ParseEqualStr(TCondition *condition) {
    char szName[SCRIPT_MAXTOKEN];
    char szValue[SCRIPT_MAXTOKEN];
    ExpectToken(TOKEN_WORD, szName, sizeof(szName));
    ExpectToken(TOKEN_WORD, szValue, sizeof(szValue));
    Expect(';');
    condition->m_dwType = COND_FALSE;
    LPSTR pszName = StrDup(szName);
    _strlwr(pszName);
    SYMBOL *symbol = FindSymbol(pszName);
    if (symbol && symbol->m_pValue && symbol->m_dwType == SYM_STRING &&
        !lstrcmpA((LPCSTR)GetSymbolValue(symbol), szValue))
        condition->m_dwType = COND_TRUE;
    SafeFree(pszName);
    if (!lstrcmpA(szName, szValue))
        condition->m_dwType = COND_TRUE;
}

// "equalval <a> <b>;": two numbers. 1.00 INSTALL: 00409f90
void VScript::ParseEqualVal(TCondition *condition) {
    LONG lValue1;
    LONG lValue2;
    GetNumber(TOKEN_NUMBER, &lValue1);
    GetNumber(TOKEN_NUMBER, &lValue2);
    Expect(';');
    condition->m_dwType = COND_FALSE;
    if (lValue1 == lValue2)
        condition->m_dwType = COND_TRUE;
}

// "iscript <file>;". 1.00 INSTALL: 00409ff0
void VScript::ParseIScript(TCondition *condition) {
    condition->m_dwType = COND_ISCRIPT;
    condition->m_pData = GetString();
    Expect(';');
}

// "true;" and "false;". 1.00 INSTALL: 0040a020
void VScript::ParseConst(TCondition *condition, BOOL value) {
    condition->m_pData = NULL;
    condition->m_dwType = value ? COND_TRUE : COND_FALSE;
    Expect(';');
}

// "= [not ...] <condition>": each not flips the result. 1.00 INSTALL: 0040a050
void VScript::ParseCondition(TCondition *condition) {
    char szToken[SCRIPT_MAXTOKEN];
    Expect('=');
    condition->Init();
    ExpectToken(TOKEN_WORD, szToken, sizeof(szToken));
    _strlwr(szToken);
    while (!lstrcmpA(szToken, s_apszKeywords[KW_NOT])) {
        condition->m_bNot = !condition->m_bNot;
        ExpectToken(TOKEN_WORD, szToken, sizeof(szToken));
        _strlwr(szToken);
    }
    if (!lstrcmpA(szToken, s_apszKeywords[KW_EXISTS]))
        ParseExists(condition);
    else if (!lstrcmpA(szToken, s_apszKeywords[KW_EQUAL]))
        ParseEqual(condition);
    else if (!lstrcmpA(szToken, s_apszKeywords[KW_ISCRIPT]))
        ParseIScript(condition);
    else if (!lstrcmpA(szToken, s_apszKeywords[KW_TRUE]))
        ParseConst(condition, TRUE);
    else if (!lstrcmpA(szToken, s_apszKeywords[KW_FALSE]))
        ParseConst(condition, FALSE);
    else if (!lstrcmpA(szToken, s_apszKeywords[KW_EQUALSTR]))
        ParseEqualStr(condition);
    else if (!lstrcmpA(szToken, s_apszKeywords[KW_EQUALVAL]))
        ParseEqualVal(condition);
    else
        ErrUnexpected();
}

// "= <key>, <key>, ...;": single characters (lowered) or esc, backspace, space, enter. Returns
// the keys as a string. 1.00 INSTALL: 0040a210
// Blizzard's bugs, kept: nothing bounds the 4096-byte key buffer, and an unknown key name is
// reported but still takes a slot, which stays 0 and ends the string there.
LPSTR VScript::ParseHotkey() {
    char szKeys[0x1000] = "";
    char szToken[SCRIPT_MAXTOKEN];
    LPSTR pszKey = szKeys;
    Expect('=');
    for (;;) {
        ExpectToken(TOKEN_WORD, szToken, sizeof(szToken));
        if (lstrlenA(szToken) > 1) {
            if (!lstrcmpA(szToken, s_apszKeywords[KW_ESC]))
                *pszKey = VK_ESCAPE;
            else if (!lstrcmpA(szToken, s_apszKeywords[KW_BACKSPACE]))
                *pszKey = VK_BACK;
            else if (!lstrcmpA(szToken, s_apszKeywords[KW_SPACE]))
                *pszKey = ' ';
            else if (!lstrcmpA(szToken, s_apszKeywords[KW_ENTER]))
                *pszKey = '\r';
            else
                ErrUnexpected();
        } else {
            *pszKey = (char)tolower(szToken[0]);
        }
        ++pszKey;
        int token = GetToken(szToken, sizeof(szToken));
        if (token == ';')
            break;
        if (token != ',')
            ErrUnexpected();
    }
    *pszKey = '\0';
    return StrDup(szKeys);
}

// "{ ... }" of an item: the _default_item settings, then sounds, events, conditions, the
// hotkeys, buttons and texts. "nosound" clears a sound. New nodes go to the tail of their list
// (link type 2). 1.00 INSTALL: 0040a340
void VScript::ParseItem(TItem *item) {
    char szToken[SCRIPT_MAXTOKEN];
    Expect('{');
    CopyItem(item, (TItem *)FindSymbol(g_szDefaultItem)->m_pValue);
    int token = GetToken(szToken, sizeof(szToken));
    while (token != '}') {
        if (token != TOKEN_WORD)
            ErrUnexpected();
        _strlwr(szToken);
        if (!lstrcmpA(szToken, s_apszKeywords[KW_TOUCHSOUND])) {
            SafeFree(item->m_pszTouchSound);
            ParseAssign(&item->m_pszTouchSound);
            if (!lstrcmpiA(s_apszKeywords[KW_NOSOUND], item->m_pszTouchSound)) {
                SafeFree(item->m_pszTouchSound);
                item->m_pszTouchSound = NULL;
            }
        } else if (!lstrcmpA(szToken, s_apszKeywords[KW_PRESSSOUND])) {
            SafeFree(item->m_pszPressSound);
            ParseAssign(&item->m_pszPressSound);
            if (!lstrcmpiA(s_apszKeywords[KW_NOSOUND], item->m_pszPressSound)) {
                SafeFree(item->m_pszPressSound);
                item->m_pszPressSound = NULL;
            }
        } else if (!lstrcmpA(szToken, s_apszKeywords[KW_TOUCHEVENT])) {
            TEvent *event = item->m_touchEvents.NewNode(2, 0, 0);
            ParseEvent(&event->m_dwAction, &event->m_pszArg);
        } else if (!lstrcmpA(szToken, s_apszKeywords[KW_PRESSEVENT])) {
            TEvent *event = item->m_pressEvents.NewNode(2, 0, 0);
            ParseEvent(&event->m_dwAction, &event->m_pszArg);
        } else if (!lstrcmpA(szToken, s_apszKeywords[KW_CONDITION])) {
            ParseCondition(item->m_conditions.NewNode(2, 0, 0));
        } else if (!lstrcmpA(szToken, s_apszKeywords[KW_HOTKEY])) {
            if (item->m_pszHotkeys)
                SafeFree(item->m_pszHotkeys);
            item->m_pszHotkeys = ParseHotkey();
        } else if (!lstrcmpA(szToken, s_apszKeywords[KW_BUTTON])) {
            ParseButton(item->m_buttons.NewNode(2, 0, 0), item);
        } else if (!lstrcmpA(szToken, s_apszKeywords[KW_TEXT])) {
            ParseText(item->m_texts.NewNode(2, 0, 0), item);
        } else {
            ErrUnexpected();
        }
        token = GetToken(szToken, sizeof(szToken));
    }
}

// "screen <name> { ... }": title, background and items; declared as a screen symbol.
// 1.00 INSTALL: 0040a5c0
// Blizzard's bug, kept: Init runs on the new screen without checking the allocation.
void VScript::ParseScreen() {
    char szName[SCRIPT_MAXTOKEN];
    char szToken[SCRIPT_MAXTOKEN];
    ExpectToken(TOKEN_WORD, szName, sizeof(szName));
    _strlwr(szName);
    Expect('{');















































    TScreen *screen = NEW TScreen;
    screen->Init();
    int token = GetToken(szToken, sizeof(szToken));
    while (token != '}') {
        if (token != TOKEN_WORD)
            ErrUnexpected();
        _strlwr(szToken);
        if (!lstrcmpA(szToken, s_apszKeywords[KW_ITEM])) {
            TItem *item = screen->m_items.NewNode(2, 0, 0);
            ParseItem(item);
        } else if (!lstrcmpA(szToken, s_apszKeywords[KW_TITLE])) {
            SafeFree(screen->m_pszTitle);
            ParseAssign(&screen->m_pszTitle);
        } else if (!lstrcmpA(szToken, s_apszKeywords[KW_BACKGROUND])) {
            SafeFree(screen->m_pszBackground);
            ParseAssign(&screen->m_pszBackground);
        } else {
            ErrUnexpected();
        }
        token = GetToken(szToken, sizeof(szToken));
    }
    DefineSymbol(szName, SYM_SCREEN, screen);
}

// "button { ... }" inside default: the block applied to a copy of the default, which then
// replaces it. 1.00 INSTALL: 0040a800
void VScript::DefaultButton(LPSTR name) {
    VALIDATEBEGIN;
    VALIDATE(name);
    VALIDATEENDVOID;
    _strlwr(name);
    TButton *button = NewButton();
    ParseButton(button, NULL);
    DefineSymbol(name, SYM_BUTTON, button);
}

// "text { ... }" inside default. 1.00 INSTALL: 0040a850
void VScript::DefaultText(LPSTR name) {
    VALIDATEBEGIN;
    VALIDATE(name);
    VALIDATEENDVOID;
    _strlwr(name);
    TText *text = NewText();
    ParseText(text, NULL);
    DefineSymbol(name, SYM_TEXT, text);
}

// "item { ... }" inside default. 1.00 INSTALL: 0040a8a0
void VScript::DefaultItem(LPSTR name) {
    VALIDATEBEGIN;
    VALIDATE(name);
    VALIDATEENDVOID;
    _strlwr(name);
    TItem *item = NewItem();
    ParseItem(item);
    DefineSymbol(name, SYM_ITEM, item);
}

// "fonts { big = <file>; med = <file>; small = <file>; }": each replaces that font. A file
// missing from the archives is an error. 1.00 INSTALL: 0040a8f0
void VScript::ParseFonts() {
    char szToken[SCRIPT_MAXTOKEN];
    LPSTR pszFile;
    Expect('{');
    int token = GetToken(szToken, sizeof(szToken));
    while (token != '}') {
        if (token != TOKEN_WORD)
            ErrUnexpected();
        _strlwr(szToken);
        if (!lstrcmpA(szToken, s_apszKeywords[KW_BIG])) {
            ParseAssign(&pszFile);
            if (!FileExistsInArchive(pszFile))
                ErrOpenFile(pszFile);
            if (g_pFontBig)
                FontFree(g_pFontBig);
            g_pFontBig = FontLoad(pszFile, LoadMpqFile);
            SafeFree(pszFile);
        } else if (!lstrcmpA(szToken, s_apszKeywords[KW_MED])) {
            ParseAssign(&pszFile);
            if (!FileExistsInArchive(pszFile))
                ErrOpenFile(pszFile);
            if (g_pFontMed)
                FontFree(g_pFontMed);
            g_pFontMed = FontLoad(pszFile, LoadMpqFile);
            SafeFree(pszFile);
        } else if (!lstrcmpA(szToken, s_apszKeywords[KW_SMALL])) {
            ParseAssign(&pszFile);
            if (!FileExistsInArchive(pszFile))
                ErrOpenFile(pszFile);
            if (g_pFontSmall)
                FontFree(g_pFontSmall);
            g_pFontSmall = FontLoad(pszFile, LoadMpqFile);
            SafeFree(pszFile);
        } else {
            ErrUnexpected();
        }
        token = GetToken(szToken, sizeof(szToken));
    }
}

// "default { button {...} text {...} item {...} }". 1.00 INSTALL: 0040aad0
void VScript::ParseDefault() {
    char szToken[SCRIPT_MAXTOKEN];
    Expect('{');
    int token = GetToken(szToken, sizeof(szToken));
    while (token != '}') {
        if (token != TOKEN_WORD)
            ErrUnexpected();
        _strlwr(szToken);
        if (!lstrcmpA(szToken, s_apszKeywords[KW_BUTTON]))
            DefaultButton(g_szDefaultButton);
        else if (!lstrcmpA(szToken, s_apszKeywords[KW_TEXT]))
            DefaultText(g_szDefaultText);
        else if (!lstrcmpA(szToken, s_apszKeywords[KW_ITEM]))
            DefaultItem(g_szDefaultItem);
        else
            ErrUnexpected();
        token = GetToken(szToken, sizeof(szToken));
    }
}

// "event = <action> ...;" at the top level: the action runs at once. 1.00 INSTALL: 0040abb0
BOOL VScript::ParseEventStatement() {
    DWORD dwAction;
    LPSTR pszArg;
    ParseEvent(&dwAction, &pszArg);
    BOOL result = DoAction(dwAction, pszArg);
    SafeFree(pszArg);
    CloseSetupArchiveIfAllowed();
    return result;
}

// "preload <file>;": opens the file as a visual script and closes it again, without running
// it. 1.00 INSTALL: 0040ac10
void VScript::ParsePreload() {
    LPSTR pszFile = GetString();
    {
        VScript script(pszFile);
    }
    SafeFree(pszFile);
    Expect(';');
}

// The top-level statements: screen, default, event, fonts, preload. Only event can stop the
// script (its action's result). 1.00 INSTALL: 0040ac60
BOOL VScript::ParseToken(int token, LPSTR text) {
    if (token != TOKEN_WORD)
        ErrUnexpected();
    VALIDATEBEGIN;
    VALIDATE(text);
    VALIDATEEND;
    _strlwr(text);
    if (!lstrcmpA(text, s_apszKeywords[KW_SCREEN])) {
        ParseScreen();
        return TRUE;
    }
    if (!lstrcmpA(text, s_apszKeywords[KW_DEFAULT])) {
        ParseDefault();
        return TRUE;
    }
    if (!lstrcmpA(text, s_apszKeywords[KW_EVENT]))
        return ParseEventStatement();
    if (!lstrcmpA(text, s_apszKeywords[KW_FONTS])) {
        ParseFonts();
        return TRUE;
    }
    if (!lstrcmpA(text, s_apszKeywords[KW_PRELOAD])) {
        ParsePreload();
        return TRUE;
    }
    ErrUnexpected();
    return TRUE;
}
