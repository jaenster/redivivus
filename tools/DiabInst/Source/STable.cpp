// DiabInst STable.cpp (D:\D2\Tools\DiabInst\Source\STable.cpp): the script's symbols - the symbol
// table and its predefined symbols (0x40c3c0-0x40c8f0: FreeSymbolValue, InitSymbols, ShutdownSymbols,
// FindSymbol, DeclareSymbol, GetSymbolValue), then setting, defining, assigning and incrementing
// them (0x40c8f0-0x40ccc0). Allocations pass lines 326 and 410.
#include <stdio.h>
#include <string.h>
#include "VScript.h"



// The predefined symbol names, in their .data order (0x444aa0-0x444ad4).
char *g_szProgMenu = (char *)"progmenu";
char *g_szProgramFiles = (char *)"programfiles";
char *g_szWinDir = (char *)"windir";
char *g_szSysDir = (char *)"sysdir";
char *g_szKeyUninstall = (char *)"keyuninstall";
char *g_szAppDir = (char *)"appdir";
char *g_szWinVer = (char *)"winver";
char *g_szDesktop = (char *)"desktop";
char *g_szUserSave = (char *)"usersave";
char *g_szDXVer = (char *)"dxver";
char *g_szAllowDX = (char *)"allowdx";
char *g_szDefaultItem = (char *)"_default_item";
char *g_szDefaultButton = (char *)"_default_button";
char *g_szDefaultText = (char *)"_default_text";

SYMTAB *g_pSymbols;

// The table's delete callback: frees a symbol's value by its type. 1.00 INSTALL: 0040c3c0
void FreeSymbolValue(SYMBOL *symbol) {
    if (!symbol || !symbol->m_pValue)
        return;
    switch (symbol->m_dwType) {
    case SYM_STRING:
    case SYM_INT:
        SafeFree(symbol->m_pValue);
        break;
    case SYM_BUTTON:
        DeleteButton((TButton *)symbol->m_pValue);
        break;
    case SYM_TEXT:
        DeleteText((TText *)symbol->m_pValue);
        break;
    case SYM_ITEM:
        DeleteItem((TItem *)symbol->m_pValue);
        break;
    case SYM_SCREEN:
        DeleteScreen((TScreen *)symbol->m_pValue);
        break;
    default:
        FatalError("Unrecognized Symbol type.");
        break;
    }
}

// Creates the table and declares the predefined symbols: the folders, the Windows version, the
// DirectX version and whether DirectX may be installed, then the three defaults. Names declared
// before SymTabCopyNames point at the constant strings; later ones are copied.
// 1.00 INSTALL: 0040c480
// Blizzard's bugs, kept: GetVersionEx's failure is ignored (the version is then whatever was on
// the stack); the DirectX key is created, not opened, when it is missing; sscanf's count is not
// checked.
void InitSymbols() {
    char szPath[MAX_PATH];
    g_pSymbols = SymTabCreate(NULL, FreeSymbolValue);
    SymTabKeepNames(g_pSymbols);
    DeclareSymbol(g_szProgMenu, SYM_STRING, StrDup(GetProgramsDir(szPath, sizeof(szPath), TRUE)));
    DeclareSymbol(g_szProgramFiles, SYM_STRING, StrDup(GetProgramFilesDir(szPath, sizeof(szPath), TRUE)));
    DeclareSymbol(g_szWinDir, SYM_STRING, StrDup(GetWindowsDir(szPath, sizeof(szPath), TRUE)));
    DeclareSymbol(g_szSysDir, SYM_STRING, StrDup(GetSystemDir(szPath, sizeof(szPath), TRUE)));
    DeclareSymbol(g_szKeyUninstall, SYM_STRING, StrDup(GetUninstallKey(szPath, sizeof(szPath), TRUE)));
    DeclareSymbol(g_szAppDir, SYM_STRING, StrDup(GetSetupDir(szPath, sizeof(szPath), TRUE)));
    DeclareSymbol(g_szDesktop, SYM_STRING, StrDup(GetDesktopDir(szPath, sizeof(szPath), FALSE)));
    DeclareSymbol(g_szUserSave, SYM_STRING, StrDup(GetPersonalDir(szPath, sizeof(szPath), FALSE)));

    BYTE bAllowDX = 0;
    DWORD dwPlatform;
    DWORD dwMajor;
    DWORD dwMinor;
    LPCSTR pszWinVer;
    GetWinVersion(&dwPlatform, &dwMajor, &dwMinor);
    switch (dwPlatform) {
    case VER_PLATFORM_WIN32s:
        pszWinVer = "Win32s";
        break;
    case VER_PLATFORM_WIN32_WINDOWS:
        pszWinVer = dwMinor == 0 ? "Win95" : "Win98";
        bAllowDX = 1;
        break;
    case VER_PLATFORM_WIN32_NT:
        if (dwMajor == 3)
            pszWinVer = "WinNT3";
        else if (dwMajor == 4)
            pszWinVer = "WinNT4";
        else if (dwMajor == 5)
            pszWinVer = "WinNT5";
        else
            pszWinVer = "WinNT";
        break;
    default:
        pszWinVer = "Unknown";
        break;
    }
    DeclareSymbol(g_szWinVer, SYM_STRING, StrDup(pszWinVer));

    LPCSTR pszDXVer = "DX3";
    if (bAllowDX == 1) {
        HKEY hKey = NULL;
        DWORD dwDisposition;
        if (!RegCreateKeyExA(HKEY_LOCAL_MACHINE, "SOFTWARE\\Microsoft\\DirectX", 0, NULL, 0,
                             KEY_QUERY_VALUE, NULL, &hKey, &dwDisposition)) {
            DWORD dwType = 0;
            DWORD dwSize = 0x50;
            int nV1 = 0;
            int nV2 = 0;
            int nV3 = 0;
            int nV4 = 0;
            char szVersion[0x50];
            if (!RegQueryValueExA(hKey, "Version", NULL, &dwType, (LPBYTE)szVersion, &dwSize)) {
                sscanf(szVersion, "%d.%d.%d.%d", &nV1, &nV2, &nV3, &nV4);
                if (nV1 == 4) {
                    if (nV2 == 6) {
                        pszDXVer = "DX6";
                        if ((nV3 << 16) + nV4 >= 0x30206)
                            bAllowDX = 0;
                    } else if (nV2 == 7) {
                        pszDXVer = "DX7";
                        bAllowDX = 0;
                    } else if (nV2 > 7) {
                        pszDXVer = "DX8+";
                        bAllowDX = 0;
                    }
                }
            }
            if (hKey)
                RegCloseKey(hKey);
        }
    }
    DeclareSymbol(g_szDXVer, SYM_STRING, StrDup(pszDXVer));
    DeclareSymbol(g_szAllowDX, SYM_STRING, StrDup(bAllowDX == 1 ? "true" : "false"));

    SymTabCopyNames(g_pSymbols);
    DeclareSymbol(g_szDefaultButton, SYM_BUTTON, CreateButton());
    DeclareSymbol(g_szDefaultText, SYM_TEXT, CreateText());
    DeclareSymbol(g_szDefaultItem, SYM_ITEM, CreateItem());
}

// 1.00 INSTALL: 0040c7e0
void ShutdownSymbols() {
    SymTabDestroy(g_pSymbols);
}

// 1.00 INSTALL: 0040c7f0
SYMBOL *FindSymbol(LPCSTR name) {
    VALIDATEBEGIN;
    VALIDATE(name);
    VALIDATEEND;
    return SymTabFind(g_pSymbols, name);
}

// Adds a new symbol (the name is lowered in place); a second declaration is fatal.
// 1.00 INSTALL: 0040c820
SYMBOL *DeclareSymbol(LPSTR name, DWORD type, void *value) {
    VALIDATEBEGIN;
    VALIDATE(name);
    VALIDATEEND;
    _strlwr(name);
    if (FindSymbol(name))
        FatalError("Redeclaration of symbol %s.", name);
    SYMBOL *symbol = SymTabAdd(g_pSymbols, name, 0);
    symbol->m_dwType = type;
    symbol->m_pValue = NULL;
    if (value)
        SetSymbolValue(symbol, value);
    return symbol;
}

// The value of a defined symbol; an undefined one is fatal (the state write after it is never
// reached). 1.00 INSTALL: 0040c8a0
void *GetSymbolValue(SYMBOL *symbol) {
    VALIDATEBEGIN;
    VALIDATE(symbol);
    VALIDATEEND;
    if (symbol->m_dwState == 0)
        return symbol->m_pValue;
    FatalError("Undefined Symbol (%s).", symbol->m_pszName);
    symbol->m_dwState = 2;
    return NULL;
}









































































































// Gives a defined symbol a new value; the symbol takes ownership of `value`. An integer symbol
// keeps its own 4-byte cell: the value is copied into it and `value` is freed.
// 1.00 INSTALL: 0040c8f0
void SetSymbolValue(SYMBOL *symbol, void *value) {
    VALIDATEBEGIN;









    VALIDATE(symbol);
    VALIDATE(value);
    VALIDATE(!symbol->m_dwState);
    VALIDATEENDVOID;

    switch (symbol->m_dwType) {
    case SYM_STRING:
    case SYM_BUTTON:
    case SYM_TEXT:
    case SYM_ITEM:
    case SYM_SCREEN:
        FreeSymbolValue(symbol);
        symbol->m_pValue = value;
        break;

    case SYM_INT:
        if (!symbol->m_pValue)
            symbol->m_pValue = SMemAlloc(sizeof(LONG), __FILE__, __LINE__, 0);
        *(LONG *)symbol->m_pValue = *(LONG *)value;
        SafeFree(value);
        break;

    default:
        FatalError("Unrecognized symbol type");
        break;
    }
}

// Declares the symbol, or sets the one that exists, which must have the same type. Setting it
// marks it defined; SetSymbolValue has already refused a symbol that was not.
// Blizzard's bug, kept: the name is lowercased in place, the caller's string included.
// 1.00 INSTALL: 0040c9c0
void DefineSymbol(LPCSTR name, DWORD type, void *value) {
    VALIDATEBEGIN;
    VALIDATE(name);
    VALIDATE(value);
    VALIDATEENDVOID;

    SYMBOL *symbol = FindSymbol(_strlwr((LPSTR)name));
    if (!symbol) {
        DeclareSymbol((LPSTR)name, type, value);
        return;
    }
    if (symbol->m_dwType != type)
        FatalError("Redeclaration of symbol %s using differing type.", name);
    SetSymbolValue(symbol, value);
    symbol->m_dwState = 0;
}





























// Assigns a symbol from a string list: the name, then the value (a string, or a decimal integer).
// Blizzard's bugs, kept: the error text is passed to FatalError as its format; when FatalError
// returns the symbol is used anyway.
// 1.00 INSTALL: 0040ca40
void AssignSymbol(LPCSTR namevalue) {
    char message[0x1000];

    VALIDATEBEGIN;
    VALIDATE(namevalue);
    VALIDATEENDVOID;

    LPSTR name = StrDup(namevalue);
    _strlwr(name);
    SYMBOL *symbol = FindSymbol(name);
    if (!symbol || !symbol->m_pValue) {
        wsprintfA(message, "undefined symbol (%s).", name ? name : "Name unknown");
        FatalError(message);
    }
    switch (symbol->m_dwType) {
    case SYM_STRING:
        SetSymbolValue(symbol, StrDup(NextStr(namevalue)));
        break;

    case SYM_INT: {
        LONG *number = (LONG *)SMemAlloc(sizeof(LONG), __FILE__, __LINE__, 0);
        LPSTR text = StrDup(NextStr(namevalue));
        sscanf(text, "%ld", number);
        SetSymbolValue(symbol, number);
        SafeFree(text);
        break;
    }

    case SYM_BUTTON:
    case SYM_TEXT:
    case SYM_ITEM:
    case SYM_SCREEN:
        FatalError("cannot reference the specified type.");
        break;

    default:
        FatalError("unrecognized symbol type.");
        break;
    }
    SafeFree(name);
}

// Adds one to an integer symbol. The argument is the name (only its first string is read).
// Blizzard's bugs, kept: as in AssignSymbol.
// 1.00 INSTALL: 0040cbb0
void IncSymbol(LPCSTR name) {
    char message[0x1000];

    VALIDATEBEGIN;
    VALIDATE(name);
    VALIDATEENDVOID;

    LPSTR copy = StrDup(name);
    _strlwr(copy);
    SYMBOL *symbol = FindSymbol(copy);
    if (!symbol || !symbol->m_pValue) {
        wsprintfA(message, "undefined symbol (%s).", copy ? copy : "Name unknown");
        FatalError(message);
    }
    switch (symbol->m_dwType) {
    case SYM_INT:
        ++*(LONG *)GetSymbolValue(symbol);
        break;

    case SYM_STRING:
    case SYM_BUTTON:
    case SYM_TEXT:
    case SYM_ITEM:
    case SYM_SCREEN:
        FatalError("cannot inc the specified type.");
        break;

    default:
        FatalError("tried to inc unrecognized symbol type.");
        break;
    }
    SafeFree(copy);
}
