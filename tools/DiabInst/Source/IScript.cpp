// DiabInst IScript.cpp (D:\D2\Tools\DiabInst\Source\IScript.cpp): the install script
// interpreter. CScript (Script.cpp) reads the .ins files and hands every top-level word to
// ParseToken; the commands parse their arguments and turn each change they will make into an undo
// record on m_undo. Install (the copy dialog) then applies the records in order, and the undo file
// the uninstaller reads is written from the same list. This file holds 1.00 INSTALL
// 0x405f90-0x408c30. The blank stretches stand for code neither binary links, so that
// each SMemAlloc sits on the line INSTALL.EXE passes: 132, 439 and 1171-1354.
#include <stdio.h>
#include <string.h>
#include "IScript.h"

// The script's keywords. The command words and modifiers are compared after _strlwr, so the
// scripts may write them in any case.
static LPCSTR s_pszFileBlock = "fileblock";               // 1.00 INSTALL: 0043f3d8
static LPCSTR s_pszLink = "link";                         // 0043f3dc
static LPCSTR s_pszMoveFile = "movefile";                 // 0043f3e0
static LPCSTR s_pszDeleteFile = "deletefile";             // 0043f3e4
static LPCSTR s_pszControlFlag = "controlflag";           // 0043f3e8
static LPCSTR s_pszRegBlock = "regblock";                 // 0043f3ec
static LPCSTR s_pszMultiString = "multistring";           // 0043f3f0
static LPCSTR s_pszString = "string";                     // 0043f3f4
static LPCSTR s_pszDword = "dword";                       // 0043f3f8
static LPCSTR s_pszBinary = "binary";                     // 0043f3fc
static LPCSTR s_pszPrompt = "prompt";                     // 0043f400
static LPCSTR s_pszUninstallFile = "uninstallfile";       // 0043f404
static LPCSTR s_pszInstall = "install";                   // 0043f408
static LPCSTR s_pszExec = "exec";                         // 0043f40c
static LPCSTR s_pszFail = "fail";                         // 0043f410
static LPCSTR s_pszRegSet = "regset";                     // 0043f414
static LPCSTR s_pszBrowse = "browse";                     // 0043f418
static LPCSTR s_pszDirectory = "directory";               // 0043f41c
static LPCSTR s_pszCDKey = "cdkey";                       // 0043f420
static LPCSTR s_pszDirectX = "directx";                   // 0043f424
static LPCSTR s_pszOk = "ok";                             // 0043f428
static LPCSTR s_pszYesNo = "yesno";                       // 0043f42c
static LPCSTR s_pszOkCancel = "okcancel";                 // 0043f430
static LPCSTR s_pszRetryCancel = "retrycancel";           // 0043f434
static LPCSTR s_pszYesNoCancel = "yesnocancel";           // 0043f438
static LPCSTR s_pszAbortRetryIgnore = "abortretryignore"; // 0043f43c
static LPCSTR s_pszArchived = "archived";                 // 0043f440
static LPCSTR s_pszPersistent = "persistent";             // 0043f444
static LPCSTR s_pszCreated = "created";                   // 0043f448
static LPCSTR s_pszCreateMpq = "creatempq";               // 0043f44c
static LPCSTR s_pszEncryptKey = "encryptkey";             // 0043f450
static LPCSTR s_pszEncryptFile = "encryptfile";           // 0043f454
static LPCSTR s_pszSystem = "system";                     // 0043f458
static LPCSTR s_pszKillOnReboot = "killonreboot";         // 0043f45c
static LPCSTR s_pszMpqRaw = "mpqraw";                     // 0043f460
static LPCSTR s_pszKillSub = "killsub";                   // 0043f464
static LPCSTR s_pszVolume = "volume";                     // 0043f468
static LPCSTR s_pszNop = "nop";                           // 0043f46c
static LPCSTR s_pszCancelOff = "canceloff";               // 0043f470
static LPCSTR s_pszCritical = "critical";                 // 0043f474
static LPCSTR s_pszNonCritical = "noncritical";           // 0043f478
static LPCSTR s_pszYes = "yes";                           // 0043f47c
static LPCSTR s_pszNo = "no";                             // 0043f480
static LPCSTR s_pszResultOk = "ok";                       // 0043f484
static LPCSTR s_pszCancel = "cancel";                     // 0043f488
static LPCSTR s_pszAbort = "abort";                       // 0043f48c
static LPCSTR s_pszRetry = "retry";                       // 0043f490
static LPCSTR s_pszIgnore = "ignore";                     // 0043f494
static LPCSTR s_pszUnknown = "unknown";                   // 0043f498

// The drive space floor "Prompt Directory" reads (InstSys.cpp's CheckDriveSpace raises each drive's
// need to it), and the flag that lets a short drive pass, which nothing sets. Their .bss places them
// with this unit, after WinUtil.cpp's and before STable.cpp's.
DWORD g_dwMinDriveKB;                                     // 1.00 INSTALL: 014518d4
BOOL g_bIgnoreDriveSpace;                                 // 1.00 INSTALL: 014518d8

static INT_PTR CALLBACK DirWarningProc(HWND window, UINT message, WPARAM wparam, LPARAM lparam);

// 1.00 INSTALL: 00405f90. The scalar deleting destructor (00405ff0) is compiler-generated.
IScript::IScript(LPCSTR filename)
    : CScript(filename), m_pszUninstallFile(NULL), m_psz118(NULL) {
}

// 1.00 INSTALL: 00406020
IScript::~IScript() {
    FreeStrings();
}

// 1.00 INSTALL: 00406080
void IScript::FreeStrings() {
    SafeFree(m_pszUninstallFile);
    SafeFree(m_psz118);
}

// Ends the script: undoes every record, then closes the files. 1.00 INSTALL: 004060e0
void IScript::CloseAll() {
    UndoAll();
    FreeStrings();
    CScript::CloseAll();
}

// String name = value; defines a string symbol. The value is one token, read whole.
// 1.00 INSTALL: 00406100
void IScript::ParseString() {
    char name[SCRIPT_MAXTOKEN];
    char value[SCRIPT_MAXTOKEN];
    ExpectToken(TOKEN_WORD, name, sizeof(name));
    _strlwr(name);
    Expect('=');
    ExpectToken(TOKEN_WORD, value, sizeof(value));
    Expect(';');
    DefineSymbol(name, SYM_STRING, StrDup(value));
}





























// DWord name = number; defines an integer symbol. 1.00 INSTALL: 00406180
void IScript::ParseDword() {
    LONG *value = NEW LONG;
    char name[SCRIPT_MAXTOKEN];
    ExpectToken(TOKEN_WORD, name, sizeof(name));
    _strlwr(name);
    Expect('=');
    GetNumber(TOKEN_NUMBER, value);
    Expect(';');
    DefineSymbol(name, SYM_INT, value);
}

// One modifier of a file inside a FileBlock's parentheses. encryptkey, encryptfile and volume
// read their argument into *arg. 1.00 INSTALL: 00406200
void IScript::ParseFileModifier(LPCSTR word, DWORD *flags, LPSTR *arg) {
    VALIDATEBEGIN;
    VALIDATE(word);
    VALIDATE(flags);
    VALIDATE(arg);
    VALIDATEENDVOID;
    if (!lstrcmpA(word, s_pszPersistent))
        *flags |= FILE_PERSISTENT;
    else if (!lstrcmpA(word, s_pszArchived))
        *flags |= FILE_ARCHIVED;
    else if (!lstrcmpA(word, s_pszCreated))
        *flags |= FILE_CREATED;
    else if (!lstrcmpA(word, s_pszLink))
        *flags |= FILE_LINK;
    else if (!lstrcmpA(word, s_pszEncryptKey)) {
        *flags |= FILE_ENCRYPTKEY;
        *arg = GetString();
    } else if (!lstrcmpA(word, s_pszEncryptFile)) {
        *flags |= FILE_ENCRYPTFILE;
        *arg = GetString();
    } else if (!lstrcmpA(word, s_pszSystem))
        *flags |= FILE_SYSTEM;
    else if (!lstrcmpA(word, s_pszKillOnReboot))
        *flags |= FILE_KILLONREBOOT;
    else if (!lstrcmpA(word, s_pszMpqRaw))
        *flags |= FILE_MPQRAW;
    else if (!lstrcmpA(word, s_pszVolume)) {
        *flags |= FILE_VOLUME;
        *arg = GetString();
    } else
        ErrUnexpected();
}

// Fills in a file entry. 1.00 INSTALL: 00406380
void IScript::SetFName(TFName *fname, LPCSTR name, DWORD flags, LPSTR arg) {
    fname->Init();
    fname->m_pszName = StrDup(name);
    fname->m_dwFlags |= flags;
    fname->m_pszArg = arg;
}

// (name modifier...) inside a FileBlock: the file and its own modifiers on top of the block's.
// 1.00 INSTALL: 004063c0
void IScript::ParseFName(TFName *fname, DWORD flags, LPSTR arg) {
    char word[SCRIPT_MAXTOKEN];
    char name[SCRIPT_MAXTOKEN];
    ExpectToken(TOKEN_WORD, name, sizeof(name));
    int token;
    while ((token = GetToken(word, sizeof(word))) != ')') {
        if (token != TOKEN_WORD)
            ErrUnexpected();
        _strlwr(word);
        ParseFileModifier(word, &flags, &arg);
    }
    SetFName(fname, name, flags, arg);
}

// One modifier of a FileBlock, before its brace. 1.00 INSTALL: 00406480
void IScript::ParseBlockModifier(LPCSTR word, DWORD *flags) {
    VALIDATEBEGIN;
    VALIDATE(word);
    VALIDATE(flags);
    VALIDATEENDVOID;
    if (!lstrcmpA(word, s_pszPersistent))
        *flags |= FILE_PERSISTENT;
    else if (!lstrcmpA(word, s_pszArchived))
        *flags |= FILE_ARCHIVED;
    else if (!lstrcmpA(word, s_pszCreated))
        *flags |= FILE_CREATED;
    else if (!lstrcmpA(word, s_pszLink))
        *flags |= FILE_LINK;
    else if (!lstrcmpA(word, s_pszCreateMpq))
        *flags |= FILE_CREATEMPQ;
    else if (!lstrcmpA(word, s_pszSystem))
        *flags |= FILE_SYSTEM;
    else if (!lstrcmpA(word, s_pszKillOnReboot))
        *flags |= FILE_KILLONREBOOT;
    else if (!lstrcmpA(word, s_pszMpqRaw))
        *flags |= FILE_MPQRAW;
    else
        ErrUnexpected();
}

// FileBlock src = dest [modifiers] { name | (name modifiers) ... }. Each file is src\name, copied
// to dest\name, or into the archive dest under name when the block is creatempq. FALSE when an
// @include inside the block did not open.
// Bug kept: the block's own flags keep FILE_CREATEMPQ; only the copy its files get is cleared.
// 1.00 INSTALL: 004065a0
BOOL IScript::ParseFileBlock() {
    char word[SCRIPT_MAXTOKEN];
    TFBlock *block = new TFBlock;
    block->Init();
    block->m_pszSrc = GetString();
    Expect('=');
    block->m_pszDest = GetString();
    int token;
    while ((token = GetToken(word, sizeof(word))) != '{') {
        if (token != TOKEN_WORD)
            ErrUnexpected();
        _strlwr(word);
        ParseBlockModifier(word, &block->m_dwFlags);
    }
    DWORD flags = block->m_dwFlags;
    if (flags & FILE_CREATEMPQ)
        flags |= FILE_INMPQ;
    flags &= FILE_BLOCKMASK;
    while ((token = GetToken(word, sizeof(word))) != '}') {
        switch (token) {
        case '(':
            ParseFName(block->m_files.NewNode(2, 0, 0), flags, NULL);
            break;

        case TOKEN_WORD:
            SetFName(block->m_files.NewNode(2, 0, 0), word, flags, NULL);
            break;

        case TOKEN_NOINCLUDE:
            DeleteItem(block);
            return FALSE;

        default:
            ErrUnexpected();
            break;
        }
    }
    ProcessFileBlock(block);
    DeleteItem(block);
    return TRUE;
}

// Link path = target [args...]; a shortcut. Every token up to the semicolon is an argument,
// joined with spaces.
// Bug kept: the argument buffer is not bounded, and the end of the input is not a stop: a Link
// without its semicolon loops for ever. 1.00 INSTALL: 004067b0
void IScript::ParseLink() {
    char word[SCRIPT_MAXTOKEN];
    char args[0x1000];
    TLink *link = new TLink;
    link->Init();
    link->m_pszPath = GetString();
    Expect('=');
    link->m_pszTarget = GetString();
    args[0] = 0;
    while (GetToken(word, sizeof(word)) != ';') {
        if (args[0])
            strcat(args, " ");
        strcat(args, word);
    }
    link->m_pszArgs = StrDup(args);
    ProcessLink(link);
    DeleteItem(link);
}

// MoveFile from to; 1.00 INSTALL: 004068e0
void IScript::ParseMoveFile() {
    TMoveInfo *move = new TMoveInfo;
    move->Init();
    move->m_pszFrom = GetString();
    move->m_pszTo = GetString();
    Expect(';');
    ProcessMoveFile(move);
    DeleteItem(move);
}

// DeleteFile path; a move to nowhere. 1.00 INSTALL: 00406940
void IScript::ParseDeleteFile() {
    TMoveInfo *move = new TMoveInfo;
    move->Init();
    move->m_pszFrom = GetString();
    move->m_pszTo = NULL;
    Expect(';');
    ProcessMoveFile(move);
    DeleteItem(move);
}

// ControlFlag nop|canceloff|critical|noncritical; 1.00 INSTALL: 004069a0
void IScript::ParseControlFlag() {
    char word[SCRIPT_MAXTOKEN];
    ExpectToken(TOKEN_WORD, word, sizeof(word));
    _strlwr(word);
    if (!lstrcmpA(word, s_pszNop))
        AddControl(CTRL_NOP);
    else if (!lstrcmpA(word, s_pszCancelOff))
        AddControl(CTRL_CANCELOFF);
    else if (!lstrcmpA(word, s_pszCritical))
        AddControl(CTRL_CRITICAL);
    else if (!lstrcmpA(word, s_pszNonCritical))
        AddControl(CTRL_NONCRITICAL);
    else
        ErrUnexpected();
    Expect(';');
}

// MultiString name = string... ; inside a RegBlock. 1.00 INSTALL: 00406aa0
void IScript::ParseRegMultiString(TRValue *value) {
    value->Init();
    value->m_dwType = REG_MULTI_SZ;
    value->m_pszName = GetString();
    Expect('=');
    value->m_pData = GetStrList();
}

// String name = string; inside a RegBlock. 1.00 INSTALL: 00406ae0
void IScript::ParseRegString(TRValue *value) {
    value->Init();
    value->m_dwType = REG_SZ;
    value->m_pszName = GetString();
    Expect('=');
    value->m_pData = GetString();
    Expect(';');
}














































































// DWord name = number; inside a RegBlock. 1.00 INSTALL: 00406b30
void IScript::ParseRegDword(TRValue *value) {
    value->Init();
    value->m_dwType = REG_DWORD;
    value->m_pszName = GetString();
    Expect('=');
    value->m_pData = NEW LONG;
    GetNumber(TOKEN_NUMBER, (LONG *)value->m_pData);
    Expect(';');
}

// Binary name = hexdigits; inside a RegBlock. 1.00 INSTALL: 00406b90
void IScript::ParseRegBinary(TRValue *value) {
    char word[SCRIPT_MAXTOKEN];
    value->Init();
    value->m_dwType = REG_BINARY;
    value->m_pszName = GetString();
    Expect('=');
    ExpectToken(TOKEN_WORD, word, sizeof(word));
    value->m_pData = HexToBin(word, &value->m_dwSize);
    if (!value->m_pData)
        ErrUnexpected();
    Expect(';');
}

// One modifier of a RegBlock. 1.00 INSTALL: 00406c10
void IScript::ParseRegModifier(LPCSTR word, DWORD *flags) {
    VALIDATEBEGIN;
    VALIDATE(word);
    VALIDATE(flags);
    VALIDATEENDVOID;
    if (!lstrcmpA(word, s_pszPersistent))
        *flags |= REG_PERSISTENT;
    else if (!lstrcmpA(word, s_pszCreated))
        *flags |= REG_CREATED;
    else if (!lstrcmpA(word, s_pszKillSub))
        *flags |= REG_KILLSUB;
    else
        ErrUnexpected();
}

// RegBlock root key [modifiers] { String|DWord|Binary|MultiString name = value; ... }. The root
// is compared as written: HKEY_LOCAL_MACHINE, not hkey_local_machine. 1.00 INSTALL: 00406ca0
void IScript::ParseRegBlock() {
    char root[SCRIPT_MAXTOKEN];
    char word[SCRIPT_MAXTOKEN];
    TRBlock *block = new TRBlock;
    block->Init();
    ExpectToken(TOKEN_WORD, root, sizeof(root));
    block->m_hRoot = RegRootFromName(root);
    if (!block->m_hRoot)
        ErrUnrecognized();
    block->m_pszKey = GetString();
    int token;
    while ((token = GetToken(word, sizeof(word))) != '{') {
        if (token != TOKEN_WORD)
            ErrUnexpected();
        _strlwr(word);
        ParseRegModifier(word, &block->m_dwFlags);
    }
    while ((token = GetToken(word, sizeof(word))) != '}') {
        if (token != TOKEN_WORD)
            ErrUnexpected();
        _strlwr(word);
        if (!lstrcmpA(word, s_pszMultiString))
            ParseRegMultiString(block->m_values.NewNode(2, 0, 0));
        else if (!lstrcmpA(word, s_pszString))
            ParseRegString(block->m_values.NewNode(2, 0, 0));
        else if (!lstrcmpA(word, s_pszDword))
            ParseRegDword(block->m_values.NewNode(2, 0, 0));
        else if (!lstrcmpA(word, s_pszBinary))
            ParseRegBinary(block->m_values.NewNode(2, 0, 0));
        else
            ErrUnrecognized();
    }
    ProcessRegBlock(block);
    DeleteItem(block);
}

// The four "Directory warning." dialogs: IDOK is "Choose Again". 1.00 INSTALL: 00406f90
static INT_PTR CALLBACK DirWarningProc(HWND window, UINT message, WPARAM wparam, LPARAM) {
    switch (message) {
    case WM_INITDIALOG:
        CenterWindow(window, g_hWndSetup);
        break;

    case WM_COMMAND:
        EndDialog(window, LOWORD(wparam));
        break;
    }
    return FALSE;
}

// Prompt Directory symbol diskneed; asks for the install directory, starting from the symbol's
// string or the default, until one passes: not under the Windows directory, not under the old
// Diablo directory, empty, creatable and writeable (each warning but the last can be overridden).
// The result goes into the symbol. FALSE when the user cancels the browser.
// Bug kept: the free space is read and thrown away; diskneed only reaches the browser.
// 1.00 INSTALL: 00406fe0
BOOL IScript::PromptDirectory() {
    DWORD freespace;
    HKEY key;
    DWORD type;
    DWORD size;
    LPCSTR initial;
    char path[MAX_PATH];
    char lowpath[MAX_PATH];
    char diablodir[MAX_PATH];
    char pattern[MAX_PATH];
    char varname[SCRIPT_MAXTOKEN];
    char tempname[MAX_PATH];
    char windir[MAX_PATH];
    WIN32_FIND_DATAA find;
    char archivesvalue[MAX_PATH];
    char archiveskey[MAX_PATH];
    char defaultdir[MAX_PATH];

    ExpectToken(TOKEN_WORD, varname, sizeof(varname));
    _strlwr(varname);
    GetNumber(TOKEN_NUMBER, (LONG *)&g_dwMinDriveKB);
    Expect(';');
    SYMBOL *symbol = FindSymbol(varname);
    if (symbol && symbol->m_dwType == SYM_STRING)
        initial = (LPCSTR)GetSymbolValue(symbol);
    else
        initial = LoadStr(IDS_INST_DEFAULT_DIR, defaultdir, sizeof(defaultdir));
    for (;;) {
        int files = 0;
        if (!ChooseDirectory(path, sizeof(path), initial))
            return FALSE;
        strncpy(lowpath, path, sizeof(lowpath));
        _strlwr(lowpath);
        GetWindowsDirectoryA(windir, sizeof(windir));
        _strlwr(windir);
        if (strstr(lowpath, windir)
            && DialogBoxParamA(g_hInstance, MAKEINTRESOURCE(IDD_DIRWARN_WINDOWS), g_hWndSetup, DirWarningProc, 0) == IDOK)
            continue;

        TRegKey archives;
        BOOL found = FALSE;
        if (LoadStr(IDS_INST_ARCHIVES_KEY, archiveskey, sizeof(archiveskey))
            && LoadStr(IDS_INST_ARCHIVES_VALUE, archivesvalue, sizeof(archivesvalue))) {
            key = NULL;
            if (RegOpenKeyExA(HKEY_LOCAL_MACHINE, archiveskey, 0, KEY_READ, &key) == ERROR_SUCCESS) {
                archives.m_hKey = key;
                size = sizeof(diablodir);
                type = 0;
                if (RegQueryValueExA(key, archivesvalue, NULL, &type, (LPBYTE)diablodir, &size) == ERROR_SUCCESS)
                    found = TRUE;
                if (key)
                    archives.Close();
            }
        }
        if (found ? found == TRUE : LoadStr(IDS_INST_DIABLO_DIR, diablodir, sizeof(diablodir)) != NULL) {
            _strlwr(diablodir);
            if (lowpath[strlen(lowpath) - 1] != '\\')
                strcat(lowpath, "\\");
            if (diablodir[strlen(diablodir) - 1] != '\\')
                strcat(diablodir, "\\");
            if (strstr(lowpath, diablodir)
                && DialogBoxParamA(g_hInstance, MAKEINTRESOURCE(IDD_DIRWARN_DIABLO), g_hWndSetup, DirWarningProc, 0) == IDOK)
                continue;
        }

        strcpy(pattern, "");
        strcat(pattern, path);
        strcat(pattern, "\\*.*");
        HANDLE search = FindFirstFileA(pattern, &find);
        if (search != INVALID_HANDLE_VALUE) {
            do {
                if (!(find.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY))
                    files++;
            } while (FindNextFileA(search, &find));
            FindClose(search);
            if (files > 0
                && DialogBoxParamA(g_hInstance, MAKEINTRESOURCE(IDD_DIRWARN_NOTEMPTY), g_hWndSetup, DirWarningProc, 0) == IDOK)
                continue;
        }
        if (!CreateDirTree(path)) {
            DialogBoxParamA(g_hInstance, MAKEINTRESOURCE(IDD_DIRWARN_READONLY), g_hWndSetup, DirWarningProc, 0);
            continue;
        }
        if (!GetTempFileNameA(path, "ins", 0, tempname)) {
            DialogBoxParamA(g_hInstance, MAKEINTRESOURCE(IDD_DIRWARN_READONLY), g_hWndSetup, DirWarningProc, 0);
            continue;
        }
        HANDLE file = CreateFileA(tempname, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
        if (file == INVALID_HANDLE_VALUE) {
            DialogBoxParamA(g_hInstance, MAKEINTRESOURCE(IDD_DIRWARN_READONLY), g_hWndSetup, DirWarningProc, 0);
            continue;
        }
        CloseHandle(file);
        DeleteFileA(tempname);
        if (GetDriveFreeKB(path[0], &freespace))
            freespace >>= 10;
        else if (DiskUnknownDialog(path[0], 0))
            return FALSE;
        break;
    }
    DefineSymbol(varname, SYM_STRING, StrDup(path));
    return TRUE;
}

// Prompt CDKey namesymbol keysymbol [productsymbol valuesymbol]; shows the CD-key dialog (1303),
// which accepts only a valid key (see CDKeyDialog), and stores the name and the 16 characters
// of the key as typed. The optional pair receives the key's product code and value in decimal.
// FALSE when the user cancels or, with the pair, when the key does not decode.
// 1.00 INSTALL: 004075d0
BOOL IScript::PromptCDKey() {
    DWORD value;
    DWORD product;
    char key[20];
    char text[SCRIPT_MAXTOKEN];
    char keyvar[SCRIPT_MAXTOKEN];
    char productvar[SCRIPT_MAXTOKEN];
    char valuevar[SCRIPT_MAXTOKEN];
    char namevar[SCRIPT_MAXTOKEN];
    char name[0x1000];

    ExpectToken(TOKEN_WORD, namevar, sizeof(namevar));
    _strlwr(namevar);
    ExpectToken(TOKEN_WORD, keyvar, sizeof(keyvar));
    _strlwr(keyvar);
    if (!CDKeyDialog(name, key))
        return FALSE;
    DefineSymbol(keyvar, SYM_STRING, StrDup(key));
    DefineSymbol(namevar, SYM_STRING, StrDup(name));
    int token = GetToken(productvar, sizeof(productvar));
    if (token != ';') {
        if (token != TOKEN_WORD)
            ErrUnexpected();
        _strlwr(productvar);
        ExpectToken(TOKEN_WORD, valuevar, sizeof(valuevar));
        _strlwr(valuevar);
        Expect(';');
        if (!DecodeCDKey(key, 0, &product, &value))
            return FALSE;
        wsprintfA(text, "%d", product);
        DefineSymbol(productvar, SYM_STRING, StrDup(text));
        wsprintfA(text, "%d", value);
        DefineSymbol(valuevar, SYM_STRING, StrDup(text));
    }
    return TRUE;
}

// Prompt DirectX symbol; the DirectX question (dialog 1300): "yes" or "no" into the symbol.
// FALSE for any other answer. 1.00 INSTALL: 00407790
BOOL IScript::PromptDirectX() {
    char varname[SCRIPT_MAXTOKEN];
    ExpectToken(TOKEN_WORD, varname, sizeof(varname));
    _strlwr(varname);
    Expect(';');
    switch (AskInstallDirectX()) {
    case IDCANCEL:
        return FALSE;

    case IDYES:
        DefineSymbol(varname, SYM_STRING, StrDup(s_pszYes));
        return TRUE;

    case IDNO:
        DefineSymbol(varname, SYM_STRING, StrDup(s_pszNo));
        return TRUE;
    }
    return FALSE;
}

// Prompt Ok|OkCancel|YesNo|YesNoCancel|RetryCancel|AbortRetryIgnore text caption [symbol];
// A message box. With a symbol the answer goes into it as a word and the script goes on;
// without one, No, Cancel and Abort stop the script. 1.00 INSTALL: 00407830
BOOL IScript::PromptMessage(UINT type) {
    char varname[SCRIPT_MAXTOKEN] = "";
    char caption[SCRIPT_MAXTOKEN];
    char text[SCRIPT_MAXTOKEN];
    LPCSTR answer;
    ExpectToken(TOKEN_WORD, text, sizeof(text));
    ExpectToken(TOKEN_WORD, caption, sizeof(caption));
    int token = GetToken(varname, sizeof(varname));
    if (token == TOKEN_WORD)
        Expect(';');
    else if (token != ';')
        ErrUnexpected();
    int result = MessageBoxA(g_hWndSetup, text, caption, type);
    if (token == ';') {
        if (result == IDYES || result == IDOK || result == IDRETRY || result == IDIGNORE)
            return TRUE;
        return FALSE;
    }
    switch (result) {
    case IDOK:
        answer = s_pszResultOk;
        break;

    case IDCANCEL:
        answer = s_pszCancel;
        break;

    case IDABORT:
        answer = s_pszAbort;
        break;

    case IDRETRY:
        answer = s_pszRetry;
        break;

    case IDIGNORE:
        answer = s_pszIgnore;
        break;

    case IDYES:
        answer = s_pszYes;
        break;

    case IDNO:
        answer = s_pszNo;
        break;

    default:
        answer = s_pszUnknown;
        break;
    }
    DefineSymbol(varname, SYM_STRING, StrDup(answer));
    return TRUE;
}

// Prompt kind ...; 1.00 INSTALL: 00407990
BOOL IScript::ParsePrompt() {
    char word[SCRIPT_MAXTOKEN];
    ExpectToken(TOKEN_WORD, word, sizeof(word));
    _strlwr(word);
    if (!lstrcmpA(word, s_pszDirectory))
        return PromptDirectory();
    if (!lstrcmpA(word, s_pszCDKey))
        return PromptCDKey();
    if (!lstrcmpA(word, s_pszDirectX))
        return PromptDirectX();
    if (!lstrcmpA(word, s_pszOk))
        return PromptMessage(MB_OK);
    if (!lstrcmpA(word, s_pszOkCancel))
        return PromptMessage(MB_OKCANCEL);
    if (!lstrcmpA(word, s_pszYesNo))
        return PromptMessage(MB_YESNO);
    if (!lstrcmpA(word, s_pszYesNoCancel))
        return PromptMessage(MB_YESNOCANCEL);
    if (!lstrcmpA(word, s_pszRetryCancel))
        return PromptMessage(MB_RETRYCANCEL);
    if (!lstrcmpA(word, s_pszAbortRetryIgnore))
        return PromptMessage(MB_ABORTRETRYIGNORE);
    ErrUnexpected();
    return FALSE;
}

// UninstallFile path; where Install writes the undo file. FALSE when the file cannot be created.
// 1.00 INSTALL: 00407b10
BOOL IScript::ParseUninstallFile() {
    if (m_pszUninstallFile)
        SafeFree(m_pszUninstallFile);
    m_pszUninstallFile = GetString();
    if (!CanCreateFile(m_pszUninstallFile)) {
        MsgBoxIds(IDS_INST_ERROR, IDS_INST_SAVE_UNDO, NULL);
        return FALSE;
    }
    Expect(';');
    return TRUE;
}

// Install DirectX: checks DirectX and runs its setup when needed. 1.00 INSTALL: 00407b80
BOOL IScript::DoInstallDirectX() {
    Expect(';');
    if (CheckDirectXOnNT())
        InstallDirectX();
    return TRUE;
}

// Install DirectX; the only thing Install installs. 1.00 INSTALL: 00407ba0
BOOL IScript::ParseInstall() {
    char word[SCRIPT_MAXTOKEN];
    ExpectToken(TOKEN_WORD, word, sizeof(word));
    _strlwr(word);
    if (!lstrcmpA(word, s_pszDirectX))
        return DoInstallDirectX();
    ErrUnexpected();
    return FALSE;
}

// Exec dir program [args...]; runs the program at once, in dir, and waits until it is idle.
// 1.00 INSTALL: 00407c00
BOOL IScript::ParseExec() {
    LPSTR list = GetStrList();
    LPSTR exe = NextStr(list);
    BOOL result = Exec(list, exe, NextStr(exe), TRUE);
    SafeFree(list);
    return result;
}

// RegSet root key name value; writes a string value at once, with no undo record. Only
// HKEY_CURRENT_USER and HKEY_LOCAL_MACHINE are honoured; any other root is skipped silently.
// 1.00 INSTALL: 00407c50
BOOL IScript::ParseRegSet() {
    HKEY key;
    DWORD disposition;
    HKEY root;
    LPSTR list = GetStrList();
    LPSTR subkey = NextStr(list);
    LPSTR name = NextStr(subkey);
    LPSTR value = NextStr(name);
    if (!lstrcmpA("HKEY_CURRENT_USER", list))
        root = HKEY_CURRENT_USER;
    else if (!lstrcmpA("HKEY_LOCAL_MACHINE", list))
        root = HKEY_LOCAL_MACHINE;
    else
        goto done;
    key = NULL;
    if (RegCreateKeyExA(root, subkey, 0, NULL, 0, KEY_WRITE, NULL, &key, &disposition) == ERROR_SUCCESS) {
        RegSetValueExA(key, name, 0, REG_SZ, (const BYTE *)value, lstrlenA(value) + 1);
        if (key)
            RegCloseKey(key);
    }
done:
    SafeFree(list);
    return TRUE;
}

// Browse document...; opens a web page or document; a message names it when that fails.
// Bug kept: the argument list is not freed when the page did not open.
// 1.00 INSTALL: 00407d20
BOOL IScript::ParseBrowse() {
    char format[0x1000];
    char text[0x1000];
    LPSTR list = GetStrList();
    if (!OpenDocument(list)) {
        LoadStr(IDS_INST_NO_BROWSER, format, sizeof(format));
        sprintf(text, format, list);
        MsgBoxText(IDS_INST_ERROR, text, NULL);
        return TRUE;
    }
    SafeFree(list);
    return TRUE;
}

// Fail [message [caption]]; stops the script, after a message box when a message is given
// (the default caption is "Installation failed.").
// Bug kept: the message is used as a printf format. 1.00 INSTALL: 00407db0
BOOL IScript::ParseFail() {
    char text[SCRIPT_MAXTOKEN];
    char caption[0x1000];
    int token = GetToken(text, sizeof(text));
    if (token == TOKEN_WORD) {
        token = GetToken(caption, sizeof(caption));
        if (token == TOKEN_WORD)
            Expect(';');
        else if (token == ';')
            LoadStr(IDS_INST_FAILED, caption, sizeof(caption));
        else
            ErrUnexpected();
        MsgBoxPrintf(caption, NULL, text);
        return FALSE;
    }
    if (token != ';')
        ErrUnexpected();
    return FALSE;
}

// The command dispatcher, CScript's slot 2: every top-level word of the script. FALSE stops the
// script. 1.00 INSTALL: 00407e60
BOOL IScript::ParseToken(int token, LPSTR text) {
    VALIDATEBEGIN;
    VALIDATE(text);
    VALIDATEEND;
    _strlwr(text);
    if (token != TOKEN_WORD)
        ErrUnexpected();
    if (!lstrcmpA(text, s_pszFileBlock))
        return ParseFileBlock();
    if (!lstrcmpA(text, s_pszLink)) {
        ParseLink();
        return TRUE;
    }
    if (!lstrcmpA(text, s_pszDeleteFile)) {
        ParseDeleteFile();
        return TRUE;
    }
    if (!lstrcmpA(text, s_pszMoveFile)) {
        ParseMoveFile();
        return TRUE;
    }
    if (!lstrcmpA(text, s_pszControlFlag)) {
        ParseControlFlag();
        return TRUE;
    }
    if (!lstrcmpA(text, s_pszRegBlock)) {
        ParseRegBlock();
        return TRUE;
    }
    if (!lstrcmpA(text, s_pszString)) {
        ParseString();
        return TRUE;
    }
    if (!lstrcmpA(text, s_pszDword)) {
        ParseDword();
        return TRUE;
    }
    if (!lstrcmpA(text, s_pszPrompt))
        return ParsePrompt();
    if (!lstrcmpA(text, s_pszUninstallFile))
        return ParseUninstallFile();
    if (!lstrcmpA(text, s_pszInstall))
        return ParseInstall();
    if (!lstrcmpA(text, s_pszExec))
        return ParseExec();
    if (!lstrcmpA(text, s_pszFail))
        return ParseFail();
    if (!lstrcmpA(text, s_pszRegSet)) {
        ParseRegSet();
        return TRUE;
    }
    if (!lstrcmpA(text, s_pszBrowse))
        return ParseBrowse();
    ErrUnexpected();
    return TRUE;
}









































































































































































































// Records the directories of `path` that the install will create, parents first. Under the
// Windows directory an existing directory ends the walk; elsewhere every level up to the drive
// gets a record. 1.00 INSTALL: 00408070
void IScript::RecordDirs(LPSTR path) {
    char windir[MAX_PATH];
    if (!path)
        return;
    GetWindowsDirectoryA(windir, sizeof(windir));
    if (strstr(path, windir) && IsDirectory(path))
        return;
    LPSTR slash = strrchr(path, '\\');
    if (!slash)
        return;
    *slash = 0;
    RecordDirs(path);
    *slash = '\\';
    CDirUndo *record = NEW CDirUndo;
    record->Set(path);
    m_undo.AddRedo(record, 2);
}











// Records the registry keys of `key` that do not exist yet, parents first, or the key itself
// when it is marked created. Only the key itself keeps REG_KILLSUB. 1.00 INSTALL: 00408160
void IScript::RecordRegKeys(HKEY root, LPSTR key, DWORD flags) {
    if (!(flags & REG_CREATED)) {
        if (RegKeyExists(root, key))
            return;
        LPSTR slash = strrchr(key, '\\');
        if (!slash)
            return;
        *slash = 0;
        RecordRegKeys(root, key, flags & ~REG_KILLSUB);
        *slash = '\\';
    }
    CRegKeyUndo *record = NEW CRegKeyUndo;
    record->Set(root, key, flags);
    m_undo.AddRedo(record, 2);
}







// Turns a parsed FileBlock into records: the archive itself for a creatempq block (with the
// block's flags), then one record per file. 1.00 INSTALL: 00408240
void IScript::ProcessFileBlock(TFBlock *block) {
    char dest[MAX_PATH];
    char source[MAX_PATH];
    VALIDATEBEGIN;
    VALIDATE(block);
    VALIDATEENDVOID;
    if (block->m_dwFlags & FILE_CREATEMPQ) {
        LPSTR slash = strrchr(block->m_pszDest, '\\');
        if (slash)
            *slash = 0;
        RecordDirs(block->m_pszDest);
        if (slash)
            *slash = '\\';
        CFileUndo *archive = NEW CFileUndo;
        archive->Set(NULL, block->m_pszDest, NULL, block->m_dwFlags, NULL);
        m_undo.AddRedo(archive, 2);
    } else
        RecordDirs(block->m_pszDest);
    for (TFName *fname = block->m_files.Head(); fname; fname = fname->m_link.Next()) {
        LPCSTR archive;
        AppendPath(lstrcpyA(source, block->m_pszSrc), fname->m_pszName, MAX_PATH);
        if (fname->m_dwFlags & FILE_INMPQ) {
            lstrcpyA(dest, fname->m_pszName);
            archive = block->m_pszDest;
        } else {
            lstrcpyA(dest, block->m_pszDest);
            AppendPath(dest, fname->m_pszName, MAX_PATH);
            archive = NULL;
        }





















        CFileUndo *record = NEW CFileUndo;
        record->Set(source, dest, archive, fname->m_dwFlags, fname->m_pszArg);
        m_undo.AddRedo(record, 2);
    }
}
















// Turns a parsed RegBlock into records: its missing keys, then one record per value.
// 1.00 INSTALL: 00408430
void IScript::ProcessRegBlock(TRBlock *block) {
    VALIDATEBEGIN;
    VALIDATE(block);
    VALIDATEENDVOID;
    RecordRegKeys(block->m_hRoot, block->m_pszKey, block->m_dwFlags);
    for (TRValue *value = block->m_values.Head(); value; value = value->m_link.Next()) {
        CRegValueUndo *record = NEW CRegValueUndo;
        record->Set(block->m_hRoot, block->m_pszKey, value->m_pszName, value->m_dwType,
                    value->m_pData, value->m_dwSize);
        m_undo.AddRedo(record, 2);
    }
}











// Turns a parsed Link into its directories and a shortcut record. 1.00 INSTALL: 00408510
void IScript::ProcessLink(TLink *link) {
    VALIDATEBEGIN;
    VALIDATE(link);
    VALIDATEENDVOID;
    LPSTR slash = strrchr(link->m_pszPath, '\\');
    if (slash) {
        *slash = 0;
        RecordDirs(link->m_pszPath);
        *slash = '\\';
    }
    CLinkUndo *record = NEW CLinkUndo;
    record->Set(link->m_pszPath, link->m_pszTarget, link->m_pszArgs);
    m_undo.AddRedo(record, 2);
}








// Turns a parsed MoveFile or DeleteFile into the destination's directories and a move record.
// 1.00 INSTALL: 004085f0
void IScript::ProcessMoveFile(TMoveInfo *move) {
    VALIDATEBEGIN;
    VALIDATE(move);
    VALIDATEENDVOID;
    if (move->m_pszTo) {
        LPSTR slash = strrchr(move->m_pszTo, '\\');
        if (slash) {
            *slash = 0;
            RecordDirs(move->m_pszTo);
            *slash = '\\';
        }
    }
    CMoveUndo *record = NEW CMoveUndo;
    record->Set(move->m_pszFrom, move->m_pszTo);
    m_undo.AddRedo(record, 2);
}



// Records a ControlFlag. 1.00 INSTALL: 004086d0
void IScript::AddControl(DWORD code) {
    CCtrlUndo *record = NEW CCtrlUndo;
    record->SetCode(code);
    m_undo.AddRedo(record, 2);
}

// Applies the records (the copy dialog) and writes the undo file. Without an UninstallFile, or
// when the undo file cannot be written, everything already done is undone. 1.00 INSTALL: 00408750
BOOL IScript::Install() {
    if (!m_pszUninstallFile) {
        UndoAll();
        MsgBoxIds(IDS_INST_ERROR, IDS_INST_NO_UNDO, NULL);
        return FALSE;
    }
    if (!RunInstallDialog(&m_undo))
        return FALSE;
    if (!WriteUndoFile(&m_undo, m_pszUninstallFile)) {
        UndoAll();
        MsgBoxIds(IDS_INST_ERROR, IDS_INST_SAVE_UNDO, NULL);
        return FALSE;
    }
    return TRUE;
}

// Undoes every record, newest first; a record that fails to undo does not stop it. 1.00 INSTALL: 004087d0
BOOL IScript::UndoAll() {
    while (m_undo.UndoNext())
        ;
    return TRUE;
}

// The parsed commands' helpers. MSVC emitted them out of line after the unit's functions, and
// folded the identical bodies: 004088f0 is every Init that clears 8..0x10, 00408900 every Free
// of 8 and 0xc.

// The registry key holder's destructor (also its unwind action). 1.00 INSTALL: 00408810
TRegKey::~TRegKey() {
    Close();
}

// 1.00 INSTALL: 004088f0 (shared with TFBlock, TLink and TRBlock)
void TFName::Init() {
    m_pszName = NULL;
    m_pszArg = NULL;
    m_dwFlags = 0;
}

// 1.00 INSTALL: 004088f0 (folded)
void TFBlock::Init() {
    m_pszSrc = NULL;
    m_pszDest = NULL;
    m_dwFlags = 0;
}

// 1.00 INSTALL: 004088f0 (folded)
void TLink::Init() {
    m_pszPath = NULL;
    m_pszTarget = NULL;
    m_pszArgs = NULL;
}

// 1.00 INSTALL: 004088f0 (folded)
void TRBlock::Init() {
    m_hRoot = NULL;
    m_pszKey = NULL;
    m_dwFlags = 0;
}

// 1.00 INSTALL: 00408900 (shared with TMoveInfo)
void TFName::Free() {
    SafeFree(m_pszName);
    SafeFree(m_pszArg);
}

// The strings, then every file entry. 1.00 INSTALL: 00408950
void TFBlock::Free() {
    SafeFree(m_pszSrc);
    SafeFree(m_pszDest);
    for (TFName *fname = m_files.Head(); fname; fname = fname->m_link.Next())
        fname->Free();
    m_files.DeleteAll();
}

// 1.00 INSTALL: 00408a20
void TLink::Free() {
    SafeFree(m_pszPath);
    SafeFree(m_pszTarget);
    SafeFree(m_pszArgs);
}

// 1.00 INSTALL: 00408ad0
void TMoveInfo::Init() {
    m_pszFrom = NULL;
    m_pszTo = NULL;
}

// 1.00 INSTALL: 00408900 (folded)
void TMoveInfo::Free() {
    SafeFree(m_pszFrom);
    SafeFree(m_pszTo);
}

// 1.00 INSTALL: 00408b20
void TRValue::Init() {
    m_pszName = NULL;
    m_dwType = 0;
    m_dwSize = 0;
    m_pData = NULL;
}

// 1.00 INSTALL: 00408b30
void TRValue::Free() {
    SafeFree(m_pszName);
    SafeFree(m_pData);
}

// The key, then every value. The root is not a string. 1.00 INSTALL: 00408b80
void TRBlock::Free() {
    SafeFree(m_pszKey);
    for (TRValue *value = m_values.Head(); value; value = value->m_link.Next())
        value->Free();
    m_values.DeleteAll();
}
