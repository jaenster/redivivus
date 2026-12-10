// logfile.cpp (attested: C:\Src\Battle.net\Patcher\common\logfile.cpp, lines 87 and 96): the run's
// log. Text gathered in memory with CR LF line ends, shown in the result dialog and written to a file
// at the end. 2003 BNUpdate 0x424410-0x424790 (linked from the common library after Storm and the
// Mopaq-API); 2003 Prepatch 0x4029a0-0x402cf0 (straight after the own units). Identical code in both.
//
// The log counts as "without warnings" until something is appended after the last LogClear or
// LogSetNoWarnings. The header lines are written and then the flag is set again, so a run that
// logs nothing else saves no log file (LogSave deletes it instead).
#include <stdarg.h>
#include <stdio.h>
#include "common/common.h"

// s_inf (common.h): 2003 BNUpdate: 0x424770 (initialiser), 0x43c8cc; 2003 Prepatch: 0x402cd0, 0x423560

// The text. Its static initialiser is BNUpdate 0x424410 (Prepatch 0x4029a0): the constructor
// (0x424420 -> TSGrowableArray<char>::TSGrowableArray 0x424760; Prepatch 0x4029b0 -> 0x402170) and
// atexit of the destructor (0x424430 registers 0x424440 -> ~TSGrowableArray 0x424450; Prepatch
// 0x4029c0, 0x4029d0 -> 0x401340).
static TSGrowableArray<char> s_logText;                         // 2003 BNUpdate: 0x43c8bc; 2003 Prepatch: 0x423550
static BOOL s_logNoWarnings = TRUE;                             // 2003 BNUpdate: 0x42ede8; 2003 Prepatch: 0x420168

// Empties the log; it counts as without warnings again.
// 2003 BNUpdate: 0x424470; 2003 Prepatch: 0x4029e0
void LogClear() {
    s_logText.Clear();
    s_logNoWarnings = TRUE;
}

// 2003 BNUpdate: 0x4244c0; 2003 Prepatch: 0x402a30
BOOL LogHasNoWarnings() {
    return s_logNoWarnings;
}

// 2003 BNUpdate: 0x4244d0; 2003 Prepatch: 0x402a40
void LogSetNoWarnings() {
    s_logNoWarnings = TRUE;
}

// Appends `text`; LF becomes CR LF and a CR of its own is dropped. The array grows in chunks of
// 0x800 characters (the chunk is set on every call).
// 2003 BNUpdate: 0x4244e0; 2003 Prepatch: 0x402a50
void LogAppend(const char *text) {
    if (!text) {
        SErrSetLastError(ERROR_INVALID_PARAMETER);
        return;
    }
    s_logNoWarnings = FALSE;
    s_logText.m_chunk = 0x800;
    for (; *text; ++text) {
        if (*text == '\r')
            continue;
        if (*text == '\n')
            s_logText.Add('\r');
        s_logText.Add(*text);
    }
}

// Appends formatted text, at most 1023 characters.
// 2003 BNUpdate: 0x424640; 2003 Prepatch: 0x402bb0
void __cdecl LogPrintf(const char *format, ...) {
    char buffer[0x400];
    va_list args;
    va_start(args, format);
    _vsnprintf(buffer, sizeof(buffer), format, args);
    buffer[sizeof(buffer) - 1] = 0;
    va_end(args);
    LogAppend(buffer);
}














// A terminated copy of the log's text for the caller, freed with LogFreeText.
// 2003 BNUpdate: 0x424680; 2003 Prepatch: 0x402bf0
char *LogCopyText() {
    unsigned bytes = s_logText.m_count + 1;
    char *copy = (char *)SMemAlloc(bytes, __FILE__, __LINE__, 0);
    SStrCopy(copy, s_logText.m_data, bytes);
    return copy;
}


// 2003 BNUpdate: 0x4246b0; 2003 Prepatch: 0x402c20
void LogFreeText(char *text) {
    if (text)
        SMemFree(text, __FILE__, __LINE__, 0);
}

// Writes the log to `filename`. A log without warnings is not written: the file is deleted and the
// call succeeds. A failed or short write deletes the file.
// 2003 BNUpdate: 0x4246d0; 2003 Prepatch: 0x402c40
BOOL LogSave(const char *filename) {
    VALIDATEBEGIN;
    VALIDATE(filename);
    VALIDATEEND;

    if (LogHasNoWarnings()) {
        DeleteFileA(filename);
        return TRUE;
    }
    BOOL result = FALSE;
    HANDLE file = CreateFileA(filename, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
    if (file != INVALID_HANDLE_VALUE) {
        DWORD bytes = s_logText.m_count;
        DWORD written;
        if (WriteFile(file, s_logText.m_data, bytes, &written, NULL) && bytes == written)
            result = TRUE;
        CloseHandle(file);
        if (!result)
            DeleteFileA(filename);
    }
    return result;
}

// Open questions
// - LogCopyText on a log that never grew copies from a NULL data pointer: Storm's SStrCopy rejects
//   it and the 1-byte copy is returned unwritten. Kept as is; BNUpdate copies the log only after the
//   header lines.
