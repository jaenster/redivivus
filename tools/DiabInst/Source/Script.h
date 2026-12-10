// DiabInst Script.h (ours): the script engine's foundation - the typed script symbols (STable.cpp),
// the symbol table under them (SymTab.cpp), the script reader and tokenizer (Script.cpp), and the
// bitmap text renderer that follows them in the link (Font.cpp, name inferred).
// Offsets are the 1.00 INSTALL.EXE layouts; every member carries its offset.
#pragma once
#include "DiabInst.h"

// ---------------------------------------------------------------------------------------------
// SymTab.cpp: a hashed symbol table. 256 buckets indexed by the byte sum of the name; every
// entry is also on one list of all entries, newest first. Callers that need more per-entry data
// SymTabAddHashed allocates sizeof(SYMENTRY) = 0x28, so the two value fields STable.cpp uses are
// part of the entry itself; SymTab.cpp never reads or writes them.
// ---------------------------------------------------------------------------------------------
struct SYMENTRY {                       // 0x28 bytes (+ the name when the table copies names)
/*0x00*/ LPSTR m_pszName;               // points just past the entry when the table copies names
/*0x04*/ DWORD m_dwState;               // SymTabAdd's caller value; STable: 0 defined, 2 reported undefined
/*0x08*/ int m_nLevel;                  // the table's m_nLevel when added
/*0x0c*/ int m_nHash;                   // bucket index
/*0x10*/ SYMENTRY *m_pNext;             // list of all entries (newest first)
/*0x14*/ SYMENTRY *m_pPrev;
/*0x18*/ SYMENTRY *m_pHashNext;         // bucket chain (newest first)
/*0x1c*/ SYMENTRY *m_pHashPrev;
/*0x20*/ DWORD m_dwType;                // STable.cpp: SYM_*; not initialised by SymTab.cpp
/*0x24*/ void *m_pValue;                // STable.cpp: the value; not initialised by SymTab.cpp
};

typedef void (*SYMCALLBACK)(SYMENTRY *entry);

struct SYMTAB {                         // 0x418 bytes
/*0x000*/ SYMENTRY *m_apHash[256];
/*0x400*/ SYMENTRY *m_pHead;            // newest entry
/*0x404*/ BOOL m_bScoped;               // lookups stop at entries below m_nLevel (never set in 1.00)
/*0x408*/ BOOL m_bCopyNames;            // TRUE: names are copied into the entry
/*0x40c*/ int m_nLevel;
/*0x410*/ SYMCALLBACK m_pfnAdd;         // called after an entry is added
/*0x414*/ SYMCALLBACK m_pfnDelete;      // called before an entry is freed
};

SYMTAB *SymTabCreate(SYMCALLBACK onadd, SYMCALLBACK ondelete);                 // 0040ccc0
void SymTabDestroy(SYMTAB *table);                                              // 0040cd10
void SymTabCopyNames(SYMTAB *table);                                            // 0040cd70
void SymTabKeepNames(SYMTAB *table);                                            // 0040cda0
SYMENTRY *SymTabFind(SYMTAB *table, LPCSTR name);                               // 0040cdd0
int SymTabHash(LPCSTR name);                                                  // 0040cdf0
SYMENTRY *SymTabFindHashed(SYMTAB *table, LPCSTR name, int hash);               // 0040ce30
SYMENTRY *SymTabAdd(SYMTAB *table, LPCSTR name, DWORD state);                   // 0040ced0
SYMENTRY *SymTabAddHashed(SYMTAB *table, LPCSTR name, DWORD state, int hash);   // 0040cf00

// ---------------------------------------------------------------------------------------------
// STable.cpp: the script's symbols. One global SYMTAB (g_pSymbols, 0x14518dc) whose entries are
// SYMBOLs. The functions are in address order, 0x40c3c0-0x40cbb0.
// ---------------------------------------------------------------------------------------------
enum {
    SYM_STRING = 0x00,                  // m_pValue: LPSTR, SMemAlloc'd, owned
    SYM_INT    = 0x01,                  // m_pValue: LONG *, a 4-byte SMemAlloc block (STable.cpp:326)
    SYM_BUTTON = 0x20,                  // VScript TButton; freed by DeleteButton (0x40b480)
    SYM_TEXT   = 0x21,                  // VScript TText; freed by DeleteText (0x40b7d0)
    SYM_ITEM   = 0x22,                  // VScript TItem; freed by DeleteItem (0x40c100)
    SYM_SCREEN = 0x23,                  // VScript TScreen; freed by DeleteScreen (0x40c250)
};

typedef SYMENTRY SYMBOL;                // a symbol is a table entry; m_dwState 0 = defined

// The predefined symbol names (the strings InitSymbols defines).
extern char *g_szProgMenu;              // 00444aa0 "progmenu"
extern char *g_szProgramFiles;          // 00444aa4 "programfiles"
extern char *g_szWinDir;                // 00444aa8 "windir"
extern char *g_szSysDir;                // 00444aac "sysdir"
extern char *g_szKeyUninstall;          // 00444ab0 "keyuninstall"
extern char *g_szAppDir;                // 00444ab4 "appdir"
extern char *g_szWinVer;                // 00444ab8 "winver"
extern char *g_szDesktop;               // 00444abc "desktop"
extern char *g_szUserSave;              // 00444ac0 "usersave"
extern char *g_szDXVer;                 // 00444ac4 "dxver"
extern char *g_szAllowDX;               // 00444ac8 "allowdx"
extern char *g_szDefaultItem;           // 00444acc "_default_item"
extern char *g_szDefaultButton;         // 00444ad0 "_default_button"
extern char *g_szDefaultText;           // 00444ad4 "_default_text"
extern SYMTAB *g_pSymbols;              // 014518dc, created by InitSymbols

void FreeSymbolValue(SYMBOL *symbol);                                           // 0040c3c0
void InitSymbols();                                                             // 0040c480
void ShutdownSymbols();                                                         // 0040c7e0
SYMBOL *FindSymbol(LPCSTR name);                                                // 0040c7f0
SYMBOL *DeclareSymbol(LPSTR name, DWORD type, void *value);                     // 0040c820
void *GetSymbolValue(SYMBOL *symbol);                                           // 0040c8a0
void SetSymbolValue(SYMBOL *symbol, void *value);                               // 0040c8f0
void DefineSymbol(LPCSTR name, DWORD type, void *value);                        // 0040c9c0
void AssignSymbol(LPCSTR namevalue);                                            // 0040ca40
void IncSymbol(LPCSTR name);                                                    // 0040cbb0

// ---------------------------------------------------------------------------------------------
// Script.cpp: the script reader. A stack of up to 16 open files (the script and its @includes);
// characters are read through the stack, so an included file's end resumes its includer.
// CScript is abstract: vtable 0043f644 = { scalar deleting dtor 0040d240, CloseAll 0040dc00,
// _purecall (ParseToken) }. IScript.cpp and VScript.cpp derive from it.
// ---------------------------------------------------------------------------------------------

// Token codes returned by CScript::GetToken. Single characters ( ) , ; = { } are their own code.
enum {
    TOKEN_EOF      = 0x100,             // end of all input
    TOKEN_WORD     = 0x101,             // a word or quoted string; the text is in the buffer
    TOKEN_NUMBER   = 0x102,             // only as an expected code: GetNumber reads a TOKEN_WORD
    TOKEN_NOINCLUDE = 300,              // an @include whose file did not open
};

#define SCRIPT_MAXFILES 16
#define SCRIPT_MAXTOKEN 0x104

struct SCRIPTFILE {                     // 0x10 bytes
/*0x00*/ LPSTR m_pszName;               // the file name as given
/*0x04*/ int m_nLine;                   // 1-based
/*0x08*/ LPSTR m_pBuffer;               // the whole file, NUL-terminated
/*0x0c*/ LPSTR m_pCur;                  // the next character

    SCRIPTFILE() : m_pszName(0), m_nLine(0), m_pBuffer(0), m_pCur(0) {}       // 0040cfe0
    ~SCRIPTFILE();                                                             // 0040cff0
    BOOL Open(LPCSTR filename);                                                // 0040d040
};

class CScript {                         // 0x114 bytes
public:
/*0x000 vtable 0043f644*/
/*0x004*/ SCRIPTFILE m_aFiles[SCRIPT_MAXFILES];
/*0x104*/ SCRIPTFILE *m_pFile;          // the top of the stack, 0 when empty
/*0x108*/ DWORD m_dwFiles;              // files on the stack
/*0x10c*/ char m_chLast;                // the character Advance passed over
/*0x110*/ BOOL m_bSkip;                 // skipping a block: no $ expansion, no @include

    CScript(LPCSTR filename);                                                  // 0040d1a0
    virtual ~CScript();                                                        // 0040d270 (0040d240 deleting)
    virtual void CloseAll();                                                   // 0040dc00
    virtual BOOL ParseToken(int token, LPSTR text) = 0;                        // slot 2

    void SkipBlock();                                                          // 0040d2d0
    BOOL CondExists();                                                         // 0040d320
    BOOL FileKind(LPCSTR kind);                                                // 0040d430
    BOOL CondFileDiff();                                                       // 0040d480
    BOOL CondFileVer();                                                        // 0040d550
    BOOL CondPrompt();                                                         // 0040d5b0
    BOOL Condition();                                                          // 0040d5f0
    BOOL ParseIf();                                                            // 0040d9c0
    BOOL Run();                                                                // 0040da90
    BOOL PushFile(LPCSTR filename);                                            // 0040db40
    void PopFile();                                                            // 0040dbb0
    BOOL IsEmpty();                                                            // 0040dbf0
    void Error(LPCSTR message);                                                // 0040dc20
    void ErrUnexpected();                                                      // 0040dca0
    void ErrTooLong();                                                         // 0040dcb0
    void ErrUnrecognized();                                                    // 0040dcc0
    void ErrTooLarge();                                                        // 0040dcd0
    void ErrUndefined(LPCSTR name);                                            // 0040dce0
    void ErrCannotRef();                                                       // 0040dd30
    void ErrSymbolType();                                                      // 0040dd40
    void ErrRegType();                                                         // 0040dd50
    void ErrOpenFile(LPCSTR filename);                                         // 0040dd60 (inside 0040dd50's Ghidra range)
    char Advance();                                                            // 0040ddb0
    char Peek();                                                               // 0040ddf0
    void SkipLine();                                                           // 0040de40
    void SkipSpace();                                                          // 0040de80
    void Insert(LPCSTR text, LPCSTR separator);                                // 0040dec0
    BOOL Include();                                                            // 0040df30
    void Expand();                                                             // 0040df70
    void ReadWord(LPSTR buffer, UINT buffersize);                              // 0040e070
    int GetToken(LPSTR buffer, UINT buffersize);                               // 0040e160
    void Expect(int token);                                                    // 0040e340
    void GetNumber(int token, LONG *value);                                    // 0040e370
    void ExpectToken(int token, LPSTR buffer, UINT buffersize);                // 0040e400
    void ExpandSymbol(LPCSTR name);                                            // 0040e430
    void ExpandRegistry(LPCSTR root, LPCSTR subkey, LPCSTR value);             // 0040e570
    LPSTR GetString();                                                         // 0040e720
    LONG GetInt();                                                             // 0040e750
    LPSTR GetStrList();                                                        // 0040e790
};

// ---------------------------------------------------------------------------------------------
// Font.cpp (name inferred): the bitmap font text renderer, 8-bit pixels, run-length glyphs.
// Every routine works on the globals below; VScript.cpp sets g_pTextSurface, g_bTextFlags and
// g_bWordWrap and selects the font (0x40b640).
// ---------------------------------------------------------------------------------------------
struct FONTGLYPH {
/*0x00*/ BYTE m_bWidth;                 // pixels per row
/*0x01*/ BYTE m_bRows;
/*0x02*/ BYTE m_bLeft;                  // offset from the pen
/*0x03*/ BYTE m_bTop;
/*0x04*/ BYTE m_abData[1];              // RLE: per byte, (skip << 3) | colour index
};

struct FONT {                           // a font file as loaded
/*0x00*/ DWORD m_dwUnknown;             // not read
/*0x04*/ BYTE m_bFirst;                 // first character
/*0x05*/ BYTE m_bLast;                  // last character
/*0x06*/ BYTE m_bWidth;                 // a space is half of it, a tab stop twice it
/*0x07*/ BYTE m_bHeight;                // line height
/*0x08*/ FONTGLYPH *m_apGlyphs[1];      // m_bLast - m_bFirst + 1; file offsets until FontLoad
};

struct TEXTSURFACE {                    // the 8-bit surface text is drawn into
/*0x00*/ int m_nPitch;                  // also the width
/*0x04*/ int m_nHeight;
/*0x08*/ LPBYTE m_pBits;
};

struct TEXTRECT {
/*0x00*/ short left;
/*0x02*/ short top;
/*0x04*/ short right;
/*0x06*/ short bottom;
};

// g_bTextFlags
#define TEXT_CENTER  0x02
#define TEXT_RIGHT   0x04
#define TEXT_VCENTER 0x20               // with TEXT_BOTTOM: centre instead
#define TEXT_BOTTOM  0x40

// Control characters in text: 1 previous colour, 2-7 colour table 0-5, '\t' tab stop, '\n' new
// line, '\f' new page (ends the draw), 0x12 right-align the rest of the line, 0x13 centre it.
extern int g_nBlitSkip;                 // 014518e0
extern BYTE g_abTextColors[6][8];       // 014518e4 (filled by 0x410ea6: 10 + i)
extern int g_nTextX;                    // 01451914
extern int g_nTextY;                    // 01451918
extern BYTE g_bLineHeight;              // 0145191c
extern BYTE g_bTextFlags;               // 0145191d
extern int g_nGlyphRows;                // 01451920
extern LPBYTE g_pPrevColor;             // 01451924
extern BYTE g_bTabWidth;                // 01451928
extern TEXTRECT g_rcTextDirty;          // 01451930: what the last TextDraw touched (+2 margin)
extern LPBYTE g_pTextColor;             // 01451938
extern TEXTRECT g_rcTextClip;           // 01451940
extern BYTE g_bCharSpacing;             // 01451948
extern BYTE g_bLineGap;                 // 01451949
extern BYTE g_bSpaceWidth;              // 0145194a (set, never read)
extern int g_nGlyphWidth;               // 0145194c
extern FONT *g_pFontBig;                // 01451950: font32 (string 1204)
extern FONT *g_pFontMed;                // 01451954: font16 (string 1205)
extern FONT *g_pFontSmall;              // 01451958: font10 (string 1206)
extern TEXTSURFACE *g_pTextSurface;     // 0145195c
extern FONT *g_pFont;                   // 01451960
extern BYTE g_bMeasureOnly;             // 01451964
extern BYTE g_bWordWrap;                // 00444f0c (.data, 1)

void BlitGlyph(LPBYTE dst, const BYTE *src);                                    // 0040e830
void BlitRle(LPBYTE dst, const BYTE *src, int width, int rows, int skip);       // 0040e860
FONT *FontLoad(LPCSTR name, LPSTR (*load)(LPCSTR name, DWORD *size));           // 0040e8d0
void FontFree(FONT *font);                                                      // 0040e910
int CharWidth(char c);                                                          // 0040e930
int TextWidth(LPCSTR text);                                                     // 0040ea60
void TextResetClip();                                                           // 0040eaa0
void FontSelect(FONT *font);                                                    // 0040eac0
void TextSetColor(char code);                                                   // 0040eb20
LPBYTE TextDraw(int x, int y, LPBYTE text);                                     // 0040ebb0
LPBYTE TextDrawLines(LPBYTE text);                                              // 0040ed80
LPBYTE TextFitLine(LPBYTE text);                                                // 0040ef50
LPBYTE TextDrawRun(LPBYTE text, LPBYTE end);                                    // 0040f100
void TextAlignY(int *y);                                                        // 0040f2f0
LPBYTE TextPrintf(int x, int y, LPCSTR format, ...);                            // 0040f330

#if defined(_WIN32) && !defined(_WIN64)
static_assert(sizeof(SYMENTRY) == 0x28, "SYMENTRY layout");
static_assert(sizeof(SYMTAB) == 0x418, "SYMTAB layout");
static_assert(sizeof(SCRIPTFILE) == 0x10, "SCRIPTFILE layout");
static_assert(sizeof(CScript) == 0x114, "CScript layout");
static_assert(sizeof(TEXTRECT) == 8, "TEXTRECT layout");
#endif
