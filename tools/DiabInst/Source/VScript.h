// DiabInst VScript.h (ours): the visual script (VScript.cpp) and the screen objects it builds
// (VItems.cpp, name inferred). Offsets are the 1.00
// INSTALL.EXE layouts. Attested names: VScript (the unit), TItem, TButton, TText, TCondition,
// TEvent (RTTI .?AUT*@@ of the list nodes), TButton::draw ("TButton :: draw(): BitBlt").
#pragma once
#include "Script.h"
#include "MediaEx.h"
#include "stpl.h"

// The registry operand of the regkey, regvalue and equal conditions. Freed by FreeRegData
// (0x408c30), which frees m_pszSubKey, m_pszValue, m_pData and the block.
struct REGDATA {                        // 0x18 bytes
/*0x00*/ HKEY m_hRoot;
/*0x04*/ LPSTR m_pszSubKey;
/*0x08*/ LPSTR m_pszValue;
/*0x0c*/ DWORD m_dwType;                // REG_SZ, REG_BINARY or REG_DWORD (equal only)
/*0x10*/ DWORD m_dwSize;
/*0x14*/ void *m_pData;

    REGDATA() : m_hRoot(0), m_pszSubKey(0), m_pszValue(0), m_dwType(0), m_dwSize(0), m_pData(0) {}
};
void FreeRegData(REGDATA *data);                            // 00408c30



// ---------------------------------------------------------------------------------------------
// The screen objects (VItems.cpp).
// ---------------------------------------------------------------------------------------------
struct TItem;

// The actions of an event (TEvent::m_dwAction, DoAction's first argument), as VScript's
// ParseEvent assigns them. The argument is noted after each.
enum {
    ACTION_NOP        = 0x00,           // -
    ACTION_SCREEN     = 0x01,           // screen name
    ACTION_BACK       = 0x02,           // -
    ACTION_QUIT       = 0x03,           // -
    ACTION_UNFINISHED = 0x04,           // -
    ACTION_LICENSE    = 0x05,           // file
    ACTION_ASKREG     = 0x06,           // word (URL)
    ACTION_REQUIRECD  = 0x07,           // -
    ACTION_DOREADME   = 0x08,           // file
    ACTION_ISCRIPT    = 0x10,           // install script file
    ACTION_VSCRIPT    = 0x11,           // visual script file
    ACTION_INSTALL    = 0x12,           // install script file
    ACTION_ASSIGN     = 0x14,           // word list
    ACTION_INC        = 0x15,           // word list
    ACTION_EXEC       = 0x20,           // word list
    ACTION_EXECWAIT   = 0x21,           // word list
    ACTION_EXECMODAL  = 0x22,           // word list
    ACTION_BROWSE     = 0x28,           // word
    ACTION_DIRECTX    = 0x29,           // -
    ACTION_PLAYSOUND  = 0x30,           // file
    ACTION_PLAYSOUND_NOINTERRUPT = 0x31, // file
    ACTION_PLAYFLIC   = 0x32,           // word list
    ACTION_PLAYBINK   = 0x33,           // word list
};

// The draw states of TButton::draw and TText::Draw.
enum {
    STATE_NORMAL  = 1,
    STATE_TOUCHED = 2,
    STATE_PRESSED = 3,                  // any value other than 1 and 2
};

// TText::m_nFont.
enum {
    FONT_BIG   = 1,
    FONT_MED   = 2,
    FONT_SMALL = 3,
};

// TText::m_nAlign.
enum {
    ALIGN_LEFT   = 1,
    ALIGN_CENTER = 2,
    ALIGN_RIGHT  = 4,
};

// TCondition::m_dwType.
enum {
    COND_FILE       = 0x001,            // exists file <path>
    COND_DIR        = 0x002,            // exists dir <path>
    COND_AFILE      = 0x003,            // exists afile <path>: in the archives
    COND_REGKEY     = 0x005,            // exists regkey <root> <subkey>
    COND_REGVALUE   = 0x006,            // exists regvalue <root> <subkey> <value>
    COND_BINKPERF   = 0x007,            // exists binkperf: parsed, rejected when evaluated
    COND_DIRECTDRAW = 0x008,            // exists directdraw: parsed, rejected when evaluated
    COND_EQUAL      = 0x010,            // equal regvalue <root> <subkey> <value> <type> <data>
    COND_ISCRIPT    = 0x020,            // iscript <file>: the install script's result
    COND_TRUE       = 0x100,            // true, and equalstr/equalval that matched
    COND_FALSE      = 0x200,            // false, and equalstr/equalval that did not
};

struct TButton {                        // 0x64 bytes
/*0x00*/ TSLink<TButton> m_link;
/*0x08*/ TItem *m_pItem;                // the owning item
/*0x0c*/ LPSTR m_pszNormal;             // image file names, freed once loaded
/*0x10*/ LPSTR m_pszTouched;
/*0x14*/ LPSTR m_pszPressed;
/*0x18*/ DIBSURFACE m_bmNormal;
/*0x2c*/ DIBSURFACE m_bmTouched;
/*0x40*/ DIBSURFACE m_bmPressed;
/*0x54*/ int m_nX;
/*0x58*/ int m_nY;
/*0x5c*/ int m_nWidth;                  // of the normal image
/*0x60*/ int m_nHeight;

    void Init();                                            // 0040b0d0
    void Free();                                            // 0040b0f0
    void Load();                                            // 0040b180
    void draw(DIBSURFACE *dest, int state, RECT *rect);      // 0040b2f0
    BOOL HitTest(int x, int y);                             // 0040b380
};

struct TText {                          // 0x38 bytes
/*0x00*/ TSLink<TText> m_link;
/*0x08*/ TItem *m_pItem;
/*0x0c*/ LPSTR m_pszText;
/*0x10*/ int m_nFont;                   // FONT_*
/*0x14*/ int m_nAlign;                  // ALIGN_*
/*0x18*/ int m_nX;
/*0x1c*/ int m_nY;
/*0x20*/ FONT *m_pFont;
/*0x24*/ RECT m_rect;                   // set by Load
/*0x34*/ BYTE m_bNormal;                // colour sets
/*0x35*/ BYTE m_bTouched;
/*0x36*/ BYTE m_bPressed;

    void Init();                                            // 0040b540
    void Free();                                            // 0040b570
    void Load();                                            // 0040b5a0
    void Draw(DIBSURFACE *dest, int state, RECT *rect);      // 0040b640
    BOOL HitTest(int x, int y);                             // 0040b6d0
};

struct TCondition {                     // 0x14 bytes
/*0x00*/ TSLink<TCondition> m_link;
/*0x08*/ DWORD m_dwType;                // COND_*
/*0x0c*/ BOOL m_bNot;
/*0x10*/ void *m_pData;                 // a path (LPSTR) or a REGDATA

    void Init();                                            // 0040b880
    void Free();                                            // 0040b890
    BOOL Evaluate();                                        // 0040b920
};

struct TEvent {                         // 0x10 bytes
/*0x00*/ TSLink<TEvent> m_link;
/*0x08*/ DWORD m_dwAction;              // DoAction's action code
/*0x0c*/ LPSTR m_pszArg;

    void Free();                                            // 0040bb60
    BOOL Run();                                             // 0040bb90
};

struct TItem {                          // 0x64 bytes
/*0x00*/ TSLink<TItem> m_link;
/*0x08*/ LPSTR m_pszTouchSound;
/*0x0c*/ LPSTR m_pszPressSound;
/*0x10*/ void *m_pTouchSound;           // the loaded .wav
/*0x14*/ void *m_pPressSound;
/*0x18*/ BOOL m_bLoaded;
/*0x1c*/ BOOL m_bEnabled;               // every condition held
/*0x20*/ int m_nState;                 // STATE_*, the look ScreenStack last drew
/*0x24*/ LPSTR m_pszHotkeys;            // lower-case characters
/*0x28*/ TSList<TButton> m_buttons;
/*0x34*/ TSList<TText> m_texts;
/*0x40*/ TSList<TCondition> m_conditions;
/*0x4c*/ TSList<TEvent> m_touchEvents;
/*0x58*/ TSList<TEvent> m_pressEvents;

    void Init();                                            // 0040bbb0
    void Free();                                            // 0040bbd0
    void Load();                                            // 0040bd90
    void EvalConditions();                                  // 0040be50
    BOOL IsEnabled();                                       // 0040be90
    BOOL HasHotkey(char key);                               // 0040bea0
    void Touch();                                           // 0040bed0
    void Press();                                           // 0040bf10
    BOOL HitTest(int x, int y);                             // 0040bf50
};

struct TScreen {                        // 0x14 bytes
/*0x00*/ LPSTR m_pszTitle;
/*0x04*/ LPSTR m_pszBackground;
/*0x08*/ TSList<TItem> m_items;

    void Init();                                            // 0040c1b0
    void Free();                                            // 0040c1c0
};

TButton *NewButton();                                       // 0040b3b0
void DeleteButton(TButton *button);                         // 0040b480
void CopyButton(TButton *dest, TButton *source);            // 0040b4b0
TButton *CreateButton();                                    // 0040b520
TText *NewText();                                           // 0040b700
void DeleteText(TText *text);                               // 0040b7d0
void CopyText(TText *dest, TText *source);                  // 0040b800
TText *CreateText();                                        // 0040b860
TItem *NewItem();                                           // 0040bfc0
void DeleteItem(TItem *item);                               // 0040c100
void CopyItem(TItem *dest, TItem *source);                  // 0040c130
TItem *CreateItem();                                        // 0040c190
void DeleteScreen(TScreen *screen);                         // 0040c250

// ---------------------------------------------------------------------------------------------
// VScript.cpp: the visual script. vtable 0043f5ec = { 00408cd0 deleting dtor, 0040dc00, 0040ac60 }.
// The constructor, destructor and two helpers sit before 0x408da0.
// ---------------------------------------------------------------------------------------------
class VScript : public CScript {        // 0x114 bytes
public:
    VScript(LPCSTR filename);                               // 00408cb0
    ~VScript();                                             // 00408d00
    BOOL ParseToken(int token, LPSTR text);                 // 0040ac60

    void ErrEvent();                                           // error "unrecognized event."
    void ParseAssign(LPSTR *value);                         // "= <word> ;"

    void ParsePoint(int *x, int *y);                        // 00408da0
    void ParseEvent(DWORD *action, LPSTR *arg);             // 00408de0
    void ParseButton(TButton *button, TItem *item);         // 004093f0
    void ParseFont(int *font);                              // 00409550
    void ParseAlign(int *align);                            // 00409600
    void ParseColor(BYTE *color);                           // 004096b0
    void ParseText(TText *text, TItem *item);               // 004098c0
    void ParseExists(TCondition *condition);                // 00409a80
    void ParseEqual(TCondition *condition);                 // 00409ce0
    void ParseEqualStr(TCondition *condition);              // 00409eb0
    void ParseEqualVal(TCondition *condition);              // 00409f90
    void ParseIScript(TCondition *condition);               // 00409ff0
    void ParseConst(TCondition *condition, BOOL value);     // 0040a020
    void ParseCondition(TCondition *condition);             // 0040a050
    LPSTR ParseHotkey();                                    // 0040a210
    void ParseItem(TItem *item);                            // 0040a340
    void ParseScreen();                                     // 0040a5c0
    void DefaultButton(LPSTR name);                         // 0040a800
    void DefaultText(LPSTR name);                           // 0040a850
    void DefaultItem(LPSTR name);                           // 0040a8a0
    void ParseFonts();                                      // 0040a8f0
    void ParseDefault();                                    // 0040aad0
    BOOL ParseEventStatement();                             // 0040abb0
    void ParsePreload();                                    // 0040ac10
};
