// DiabInst Script.cpp (D:\D2\Tools\DiabInst\Source\Script.cpp): the script reader that IScript.cpp
// and VScript.cpp derive from. It keeps a stack of open files (the script and its @includes),
// reads characters through it, cuts them into tokens, expands $(symbol) and ${root key value}
// in place, and evaluates the conditions of if blocks. Only line 92 is attested (the open error).
#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include "Script.h"


// The words the reader knows. The binary keeps them as pointer constants in .rdata (0x43f5f8-
// 0x43f640, in this order) and loads each through its pointer.
static const char *const s_szWordChars = "\"\\.:_-$";   // besides letters and digits
static const char *const s_szQuotedEnd = "\0\r\n";      // Blizzard's bug, kept: only NUL matches
static const char *const s_szNot = "not";
static const char *const s_szIf = "if";
static const char *const s_szDefined = "defined";
static const char *const s_szEqual = "equal";
static const char *const s_szEquali = "equali";
static const char *const s_szFalse = "false";
static const char *const s_szTrue = "true";
static const char *const s_szFileDiff = "filediff";
static const char *const s_szFileVer = "filever";
static const char *const s_szEqualVals = "equalvals";
static const char *const s_szExists = "exists";
static const char *const s_szFile = "file";
static const char *const s_szAFile = "afile";
static const char *const s_szDir = "dir";
static const char *const s_szDxMin = "dxmin";
static const char *const s_szDxMax = "dxmax";
static const char *const s_szPrompt = "prompt";

// 1.00 INSTALL: 0040cff0
SCRIPTFILE::~SCRIPTFILE() {
    SafeFree(m_pszName);
    SafeFree(m_pBuffer);
}




























// Opens `filename`: a file on disk (or in the setup archive), else the file a symbol of that name
// (lowercased) holds. The reader works on its own copy of the contents.
// Blizzard's bug, kept: the lowercased copy of the name is never freed.
// 1.00 INSTALL: 0040d040
BOOL SCRIPTFILE::Open(LPCSTR filename) {
    char message[0x1000];

    VALIDATEBEGIN;
    VALIDATE(filename);
    VALIDATEEND;

    SafeFree(m_pszName);
    if (m_pBuffer)
        SafeFree(m_pBuffer);
    m_pszName = StrDup(filename);
    m_nLine = 1;
    m_pBuffer = (LPSTR)RCLoad(m_pszName, NULL);
    if (!m_pBuffer) {
        LPSTR name = StrDup(filename);
        _strlwr(name);
        SYMBOL *symbol = FindSymbol(name);
        if (symbol && symbol->m_pValue)
            m_pBuffer = (LPSTR)RCLoad((LPCSTR)symbol->m_pValue, NULL);
        if (!m_pBuffer) {
            SafeFree(m_pszName);
            m_pszName = NULL;
            FormatErrorMessage(__FILE__, __LINE__, GetLastError(), message, 409, filename);
            ReportError(0x51d, message);
            return FALSE;
        }
    }
    m_pBuffer = StrDup(m_pBuffer);
    m_pCur = m_pBuffer;
    return TRUE;
}

// 1.00 INSTALL: 0040d1a0
CScript::CScript(LPCSTR filename) {
    m_pFile = NULL;
    m_dwFiles = 0;
    m_bSkip = FALSE;

    VALIDATEBEGIN;
    VALIDATE(filename);
    VALIDATEENDVOID;

    PushFile(filename);
}

// The deleting destructor is 0040d240. 1.00 INSTALL: 0040d270
CScript::~CScript() {
    CloseAll();
}

// Skips a { } block, nested blocks included, without expanding or including anything.
// 1.00 INSTALL: 0040d2d0
void CScript::SkipBlock() {
    Expect('{');
    UINT depth = 1;
    m_bSkip = TRUE;
    do {
        switch (GetToken(NULL, 0)) {
        case '{':
            depth++;
            break;
        case '}':
            depth--;
            break;
        case TOKEN_EOF:
            ErrUnexpected();
            break;
        }
    } while (depth > 0);
    m_bSkip = FALSE;
}

// exists file <path> | exists afile <path> | exists dir <path>. 1.00 INSTALL: 0040d320
BOOL CScript::CondExists() {
    char word[SCRIPT_MAXTOKEN];

    ExpectToken(TOKEN_WORD, word, sizeof(word));
    _strlwr(word);
    if (!lstrcmpA(word, s_szFile)) {
        ExpectToken(TOKEN_WORD, word, sizeof(word));
        return FileExists(word, "", 0);
    }
    if (!lstrcmpA(word, s_szAFile)) {
        ExpectToken(TOKEN_WORD, word, sizeof(word));
        return FileExistsInArchive(word);
    }
    if (!lstrcmpA(word, s_szDir)) {
        ExpectToken(TOKEN_WORD, word, sizeof(word));
        return IsDirectory(word);
    }
    ErrUnexpected();
    return FALSE;
}

// TRUE for "afile", FALSE for "file"; anything else is an error. 1.00 INSTALL: 0040d430
BOOL CScript::FileKind(LPCSTR kind) {
    if (!lstrcmpA(kind, s_szAFile))
        return TRUE;
    if (lstrcmpA(kind, s_szFile))
        ErrUnexpected();
    return FALSE;
}

// filediff <kind> <path> <kind> <path>: TRUE when the two files are the same.
// 1.00 INSTALL: 0040d480
BOOL CScript::CondFileDiff() {
    char word[SCRIPT_MAXTOKEN];
    char path2[SCRIPT_MAXTOKEN];
    char path1[SCRIPT_MAXTOKEN];

    ExpectToken(TOKEN_WORD, word, sizeof(word));
    _strlwr(word);
    BOOL archive1 = FileKind(word);
    ExpectToken(TOKEN_WORD, path1, sizeof(path1));
    ExpectToken(TOKEN_WORD, word, sizeof(word));
    _strlwr(word);
    BOOL archive2 = FileKind(word);
    ExpectToken(TOKEN_WORD, path2, sizeof(path2));
    return !FilesDiffer(path1, archive1, path2, archive2);
}

// filever <path> <a.b.c.d>. 1.00 INSTALL: 0040d550
BOOL CScript::CondFileVer() {
    char version[SCRIPT_MAXTOKEN];
    char path[SCRIPT_MAXTOKEN];

    ExpectToken(TOKEN_WORD, path, sizeof(path));
    ExpectToken(TOKEN_WORD, version, sizeof(version));
    return CheckFileVersion(path, version);
}

// prompt <word>: not supported; always an error. 1.00 INSTALL: 0040d5b0
BOOL CScript::CondPrompt() {
    char word[SCRIPT_MAXTOKEN];

    ExpectToken(TOKEN_WORD, word, sizeof(word));
    _strlwr(word);
    ErrUnexpected();
    return FALSE;
}

// ( [not]... <test> ): each "not" inverts the result. The test word is lowercased; its arguments
// are not. 1.00 INSTALL: 0040d5f0
BOOL CScript::Condition() {
    char word[SCRIPT_MAXTOKEN];
    char second[SCRIPT_MAXTOKEN];
    char first[SCRIPT_MAXTOKEN];
    DWORD value2;
    DWORD value1;
    BOOL result;
    BOOL invert = FALSE;

    Expect('(');
    ExpectToken(TOKEN_WORD, word, sizeof(word));
    _strlwr(word);
    while (!lstrcmpA(word, s_szNot)) {
        invert = !invert;
        ExpectToken(TOKEN_WORD, word, sizeof(word));
        _strlwr(word);
    }
    if (!lstrcmpA(word, s_szDefined)) {
        ExpectToken(TOKEN_WORD, word, sizeof(word));
        Expect(')');
        return (FindSymbol(word) != NULL) != invert;
    }
    if (!lstrcmpA(word, s_szEqual)) {
        ExpectToken(TOKEN_WORD, first, sizeof(first));
        ExpectToken(TOKEN_WORD, second, sizeof(second));
        Expect(')');
        return (lstrcmpA(first, second) == 0) != invert;
    }
    if (!lstrcmpA(word, s_szEquali)) {
        ExpectToken(TOKEN_WORD, second, sizeof(second));
        ExpectToken(TOKEN_WORD, first, sizeof(first));
        Expect(')');
        return (lstrcmpiA(second, first) == 0) != invert;
    }
    if (!lstrcmpA(word, s_szEqualVals)) {
        value1 = value2 = 0;
        GetNumber(TOKEN_NUMBER, (LONG *)&value1);
        GetNumber(TOKEN_NUMBER, (LONG *)&value2);
        Expect(')');
        if (invert)
            return !(value1 == value2);
        return value1 == value2;
    }
    if (!lstrcmpA(word, s_szExists))
        result = CondExists();
    else if (!lstrcmpA(word, s_szDxMin)) {
        GetNumber(TOKEN_NUMBER, (LONG *)&value2);
        Expect(')');
        return (GetDirectXVersion() >= value2) != invert;
    }
    else if (!lstrcmpA(word, s_szDxMax)) {
        GetNumber(TOKEN_NUMBER, (LONG *)&value2);
        Expect(')');
        return (value2 >= GetDirectXVersion()) != invert;
    }
    else if (!lstrcmpA(word, s_szFalse)) {
        Expect(')');
        return invert;
    }
    else if (!lstrcmpA(word, s_szTrue)) {
        Expect(')');
        return !invert;
    }
    else if (!lstrcmpA(word, s_szPrompt))
        result = CondPrompt();
    else if (!lstrcmpA(word, s_szFileDiff))
        result = CondFileDiff();
    else if (!lstrcmpA(word, s_szFileVer))
        result = CondFileVer();
    else {
        ErrUnexpected();
        return FALSE;
    }
    Expect(')');
    return invert != result;
}

// if ( <condition> ) { ... }: a false condition skips the block; a true one runs its statements
// through ParseToken, nested ifs included. There is no else. 1.00 INSTALL: 0040d9c0
BOOL CScript::ParseIf() {
    char text[SCRIPT_MAXTOKEN];

    if (!m_pFile)
        return FALSE;
    if (!Condition()) {
        SkipBlock();
        return TRUE;
    }
    Expect('{');
    for (int token = GetToken(text, sizeof(text)); token != '}'; token = GetToken(text, sizeof(text))) {
        if (token == TOKEN_WORD && !lstrcmpiA(text, s_szIf)) {
            if (!ParseIf())
                return FALSE;
        }
        else if (!ParseToken(token, text))
            return FALSE;
    }
    return TRUE;
}

// Runs the whole script: every token goes to ParseToken, if blocks to ParseIf. FALSE when a
// statement fails or an @include does not open. 1.00 INSTALL: 0040da90
BOOL CScript::Run() {
    char text[SCRIPT_MAXTOKEN];

    if (!m_pFile)
        return FALSE;
    for (int token = GetToken(text, sizeof(text)); token != TOKEN_EOF; token = GetToken(text, sizeof(text))) {
        if (token == TOKEN_NOINCLUDE)
            return FALSE;
        if (token == TOKEN_WORD && !lstrcmpiA(text, s_szIf)) {
            if (!ParseIf())
                return FALSE;
        }
        else if (!ParseToken(token, text))
            return FALSE;
    }
    return TRUE;
}

// Opens a file on top of the stack. 1.00 INSTALL: 0040db40
BOOL CScript::PushFile(LPCSTR filename) {
    VALIDATEBEGIN;
    VALIDATE(filename);
    VALIDATE(m_dwFiles < SCRIPT_MAXFILES);
    VALIDATEEND;

    if (!m_aFiles[m_dwFiles].Open(filename))
        return FALSE;
    m_pFile = &m_aFiles[m_dwFiles++];
    return TRUE;
}

// Drops the top file. Its name and contents stay allocated until the slot is opened again or
// the reader is destroyed. 1.00 INSTALL: 0040dbb0
void CScript::PopFile() {
    VALIDATEBEGIN;
    VALIDATE(m_dwFiles > 0);
    VALIDATEENDVOID;

    if (--m_dwFiles > 0)
        m_pFile = &m_aFiles[m_dwFiles - 1];
    else
        m_pFile = NULL;
}

// 1.00 INSTALL: 0040dbf0
BOOL CScript::IsEmpty() {
    return !(m_dwFiles > 0);
}

// 1.00 INSTALL: 0040dc00
void CScript::CloseAll() {
    while (!IsEmpty())
        PopFile();
}

// Reports a script error with the current file and line, after closing the files.
// 1.00 INSTALL: 0040dc20
void CScript::Error(LPCSTR message) {
    char filename[SCRIPT_MAXTOKEN];

    if (!m_pFile) {
        CloseAll();
        FatalError("Error in script file (location unknown): %s", message);
        return;
    }
    lstrcpyA(filename, m_pFile->m_pszName);
    int line = m_pFile->m_nLine;
    CloseAll();
    FatalError("Error in script file %s, line %d: %s", filename, line, message);
}

// 1.00 INSTALL: 0040dca0
void CScript::ErrUnexpected() {
    Error("unexpected token.");
}

// 1.00 INSTALL: 0040dcb0
void CScript::ErrTooLong() {
    Error("token too long.");
}

// 1.00 INSTALL: 0040dcc0
void CScript::ErrUnrecognized() {
    Error("unrecognized token.");
}

// 1.00 INSTALL: 0040dcd0
void CScript::ErrTooLarge() {
    Error("integer too large.");
}

// 1.00 INSTALL: 0040dce0
void CScript::ErrUndefined(LPCSTR name) {
    char message[0x1000];

    wsprintfA(message, "undefined symbol (%s).", name ? name : "Name unknown");
    Error(message);
}

// 1.00 INSTALL: 0040dd30
void CScript::ErrCannotRef() {
    Error("cannot reference the specified type.");
}

// 1.00 INSTALL: 0040dd40
void CScript::ErrSymbolType() {
    Error("unrecognized symbol type.");
}

// 1.00 INSTALL: 0040dd50
void CScript::ErrRegType() {
    Error("unrecognized registry type.");
}

// Called from VScript.cpp. Ghidra has no function start here (it lies inside 0040dd50's range).
// 1.00 INSTALL: 0040dd60
void CScript::ErrOpenFile(LPCSTR filename) {
    char message[0x1000];

    wsprintfA(message, "unable to open file (%s).", filename ? filename : "path unknown");
    Error(message);
}

// Consumes the next character and counts lines. 1.00 INSTALL: 0040ddb0
char CScript::Advance() {
    m_chLast = Peek();
    if (m_pFile)
        m_pFile->m_pCur++;
    if (m_chLast == '\n')
        m_pFile->m_nLine++;
    return m_chLast;
}

// The next character: carriage returns are dropped, the end of an included file resumes its
// includer, and the end of the script is 0x1a. 1.00 INSTALL: 0040ddf0
char CScript::Peek() {
    while (!IsEmpty()) {
        char c = *m_pFile->m_pCur;
        if (c == '\0')
            PopFile();
        else if (c == '\n')
            return '\n';
        else if (c != '\r')
            return *m_pFile->m_pCur;
        else
            m_pFile->m_pCur++;
    }
    return 0x1a;
}

// Skips to after the end of the line (a // comment). 1.00 INSTALL: 0040de40
void CScript::SkipLine() {
    VALIDATEBEGIN;
    VALIDATE(m_pFile && m_pFile->m_pCur);
    VALIDATEENDVOID;

    char c;
    do
        c = Advance();
    while (c != 0x1a && c != '\n');
}

// 1.00 INSTALL: 0040de80
void CScript::SkipSpace() {
    while (isspace(Peek()))
        Advance();
}

// Puts `text` (and `separator`) in front of the unread rest of the current file, which is then
// read next. 1.00 INSTALL: 0040dec0
void CScript::Insert(LPCSTR text, LPCSTR separator) {
    m_pFile->m_pCur = StrDupJoin(text, m_pFile->m_pCur, separator);
    SafeFree(m_pFile->m_pBuffer);
    m_pFile->m_pBuffer = m_pFile->m_pCur;
}

// @<file>: reads the file name and opens it on top of the stack. 1.00 INSTALL: 0040df30
BOOL CScript::Include() {
    char filename[SCRIPT_MAXTOKEN];

    ExpectToken(TOKEN_WORD, filename, sizeof(filename));
    return PushFile(filename);
}

// After a $: $(name) inserts the symbol's value, ${root subkey value} the registry value.
// 1.00 INSTALL: 0040df70
void CScript::Expand() {
    char name[SCRIPT_MAXTOKEN];
    char subkey[SCRIPT_MAXTOKEN];
    char root[SCRIPT_MAXTOKEN];
    char value[SCRIPT_MAXTOKEN];
    char text[SCRIPT_MAXTOKEN];

    int token = GetToken(text, sizeof(text));
    if (token == '(') {
        ExpectToken(TOKEN_WORD, name, sizeof(name));
        Expect(')');
        _strlwr(name);
        ExpandSymbol(name);
        return;
    }
    if (token != '{') {
        ErrUnexpected();
        return;
    }
    ExpectToken(TOKEN_WORD, root, sizeof(root));
    ExpectToken(TOKEN_WORD, subkey, sizeof(subkey));
    ExpectToken(TOKEN_WORD, value, sizeof(value));
    Expect('}');
    ExpandRegistry(root, subkey, value);
}

// Reads a word: letters, digits and s_szWordChars, plus anything between double quotes (the
// quotes are dropped). A $ outside quotes expands in place. `buffer` may be 0 to skip the word.
// Blizzard's bug, kept: s_szQuotedEnd begins with its NUL, so a quoted word runs on past the end
// of the line, and an unclosed quote runs to "token too long.".
// 1.00 INSTALL: 0040e070
void CScript::ReadWord(LPSTR buffer, UINT buffersize) {
    BOOL quoted = FALSE;
    for (;;) {
        if (!isalnum(Peek()) && !strchr(s_szWordChars, Peek())) {
            if (!quoted)
                break;
            if (strchr(s_szQuotedEnd, Peek()))
                break;
        }
        char c = Peek();
        if (c == '"') {
            Advance();
            quoted = !quoted;
        }
        else if (c == '$' && !quoted) {
            Advance();
            if (!m_bSkip)
                Expand();
        }
        else {
            if (--buffersize == 0)
                ErrTooLong();
            if (buffer)
                *buffer++ = Peek();
            Advance();
        }
    }
    if (buffer)
        *buffer = '\0';
}

// The next token: TOKEN_WORD with the word in `buffer`, one of ( ) , ; = { } (also copied to
// `buffer`), TOKEN_EOF, or TOKEN_NOINCLUDE. White space and // comments are skipped, $ expands
// and @ includes. A zero `buffersize` discards the text. 1.00 INSTALL: 0040e160
int CScript::GetToken(LPSTR buffer, UINT buffersize) {
    LPSTR out = buffersize ? buffer : NULL;

    SkipSpace();
    while (Peek() && Peek() != 0x1a) {
        switch (Peek()) {
        case '@':
            Advance();
            if (!m_bSkip && !Include())
                return TOKEN_NOINCLUDE;
            break;

        case '$':
            Advance();
            if (!m_bSkip)
                Expand();
            break;

        case '/':
            Advance();
            if (Peek() != '/') {
                ErrUnrecognized();
                return 0;
            }
            SkipLine();
            break;

        case '(':
        case ')':
        case ',':
        case ';':
        case '=':
        case '{':
        case '}':
            if (out) {
                if (buffersize < 2)
                    ErrTooLong();
                out[0] = Peek();
                out[1] = '\0';
            }
            return Advance();

        default:
            if (!isalnum(Peek()) && !strchr(s_szWordChars, Peek())) {
                Advance();
                ErrUnrecognized();
                return 0;
            }
            ReadWord(out, buffersize);
            return TOKEN_WORD;
        }
        SkipSpace();
    }
    return TOKEN_EOF;
}

// 1.00 INSTALL: 0040e340
void CScript::Expect(int token) {
    char text[SCRIPT_MAXTOKEN];

    ExpectToken(token, text, sizeof(text));
}

// A number: hexadecimal when its second character is x or X (0x...) and it is longer than two
// characters, else decimal. The expected token code is not used: the number is a TOKEN_WORD.
// 1.00 INSTALL: 0040e370
void CScript::GetNumber(int, LONG *value) {
    char text[SCRIPT_MAXTOKEN];

    if (GetToken(text, sizeof(text)) != TOKEN_WORD)
        ErrUnexpected();
    if (lstrlenA(text) > 2 && (text[1] == 'x' || text[1] == 'X'))
        sscanf(text, "%lx", value);
    else
        sscanf(text, "%ld", value);
}

// 1.00 INSTALL: 0040e400
void CScript::ExpectToken(int token, LPSTR buffer, UINT buffersize) {
    if (token != GetToken(buffer, buffersize))
        ErrUnexpected();
}

// $(name): a string symbol is inserted in double quotes, an integer in decimal.
// Blizzard's bugs, kept: a string over 0x101 characters overruns the buffer; an undefined name is
// used after its error when the error returns.
// 1.00 INSTALL: 0040e430
void CScript::ExpandSymbol(LPCSTR name) {
    char text[SCRIPT_MAXTOKEN];

    VALIDATEBEGIN;
    VALIDATE(name);
    VALIDATEENDVOID;

    SYMBOL *symbol = FindSymbol(name);
    if (!symbol || !symbol->m_pValue)
        ErrUndefined(name);
    switch (symbol->m_dwType) {
    case SYM_STRING:
        lstrcatA(lstrcatA(lstrcpyA(text, "\""), (LPCSTR)symbol->m_pValue), "\"");
        Insert(text, NULL);
        break;

    case SYM_INT:
        wsprintfA(text, "%d", *(LONG *)symbol->m_pValue);
        Insert(text, NULL);
        break;

    case SYM_BUTTON:
    case SYM_TEXT:
    case SYM_ITEM:
    case SYM_SCREEN:
        ErrCannotRef();
        break;

    default:
        ErrSymbolType();
        break;
    }
}

// ${root subkey value}: a REG_SZ is inserted in double quotes, a REG_DWORD in decimal; anything
// that does not open or read inserts Invalid. REG_BINARY cannot be referenced; other types are an
// error. Blizzard's bug, kept: a string of up to 0x1000 bytes is quoted into 0x104.
// 1.00 INSTALL: 0040e570
void CScript::ExpandRegistry(LPCSTR root, LPCSTR subkey, LPCSTR value) {
    DWORD type;
    DWORD datasize;
    char text[SCRIPT_MAXTOKEN];
    BYTE data[0x1000];

    VALIDATEBEGIN;
    VALIDATE(root);
    VALIDATE(subkey);
    VALIDATE(value);
    VALIDATEENDVOID;

    HKEY rootkey = RegRootFromName(root);
    if (!rootkey) {
        Insert("Invalid", NULL);
        return;
    }
    HKEY key = RegOpen(rootkey, subkey, TRUE);
    if (!key) {
        Insert("Invalid", NULL);
        return;
    }
    datasize = sizeof(data);
    if (!RegReadValue(key, value, &type, data, &datasize)) {
        Insert("Invalid", NULL);
        RegClose(key);
        return;
    }
    if (!RegClose(key)) {
        Insert("Invalid", NULL);
        return;
    }
    switch (type) {
    case REG_SZ:
        lstrcatA(lstrcatA(lstrcpyA(text, "\""), (LPCSTR)data), "\"");
        break;

    case REG_BINARY:
        ErrCannotRef();
        return;

    case REG_DWORD:
        wsprintfA(text, "%d", *(DWORD *)data);
        break;

    default:
        ErrRegType();
        return;
    }
    Insert(text, NULL);
}

// The next word, SMemAlloc'd. 1.00 INSTALL: 0040e720
LPSTR CScript::GetString() {
    char text[SCRIPT_MAXTOKEN];

    ExpectToken(TOKEN_WORD, text, sizeof(text));
    return StrDup(text);
}

// Blizzard's bug, kept: the range check compares against 0xffffffff and never fires.
// 1.00 INSTALL: 0040e750
LONG CScript::GetInt() {
    LONG value = 0;
    GetNumber(TOKEN_NUMBER, &value);
    if ((DWORD)value > 0xffffffff)
        ErrTooLarge();
    return value;
}

// Words up to the next ; as a string list (SMemAlloc'd). Every token in between is taken,
// punctuation included. Blizzard's bug, kept: the 0x1000-byte budget does not count each word's
// NUL. 1.00 INSTALL: 0040e790
LPSTR CScript::GetStrList() {
    char text[SCRIPT_MAXTOKEN];
    char list[0x1000];
    LPSTR next = list;
    int left = sizeof(list);

    ExpectToken(TOKEN_WORD, text, sizeof(text));
    do {
        left -= lstrlenA(text);
        if (left <= 0)
            ErrTooLong();
        lstrcpyA(next, text);
        next = NextStr(next);
    } while (GetToken(text, sizeof(text)) != ';');
    *next = '\0';
    return StrListDup(list);
}
