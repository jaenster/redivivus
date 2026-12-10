// Ours, not original: the Storm calls of BNUpdate.exe and the Prepatch stub, forwarded to the tree's
// 1.14d Storm through tools/MoPaq2024/compat/storm114 and compat/storm114/Patcher114 (the only units that
// include Source/Storm headers). Where the 1.14d function does what the 2003 one does, the call is
// forwarded; the rest is written here from the 2003 code. README.md has the table.
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "storm.h"
#include "storm114/Patcher114.h"
#include "tools/MoPaq2024/compat/storm114/Storm114.h"

// --- Storm ---------------------------------------------------------------------------------------

// 2003 (Prepatch 0x404a30): initialises SStr's tables and reads SErr's options. The critical sections
// and lists it relies on are set up by the static initialisers in storm114.
void STORMAPI StormInitialize() {
    storm114patcher::StrInitialize();
}

// 2003 (Prepatch 0x404a40): every linked module's destroy. SFile and SEvt hold the state that matters
// (the archive list, the read thread); the rest of 1.14d's modules keep nothing the patcher created.
BOOL STORMAPI StormDestroy() {
    storm114::FileDestroy();
    storm114::EvtDestroy();
    return TRUE;
}

// --- SErr ----------------------------------------------------------------------------------------

// 1.14d has no SErrDestroy; the 2003 one frees the handler and message-source lists at exit.
BOOL STORMAPI SErrDestroy() {
    return TRUE;
}

BOOL STORMAPI SErrDisplayError(DWORD errorcode, LPCSTR filename, int linenumber, LPCSTR description,
                               BOOL recoverable, UINT exitcode) {
    return storm114patcher::ErrDisplayError(errorcode, filename, linenumber, description, recoverable, exitcode);
}

BOOL STORMAPI SErrGetErrorStr(DWORD errorcode, LPSTR buffer, DWORD bufferchars) {
    return storm114::ErrGetErrorStr(errorcode, buffer, bufferchars);
}

DWORD STORMAPI SErrGetLastError() {
    return storm114::ErrGetLastError();
}

void STORMAPI SErrSetLastError(DWORD errorcode) {
    storm114::ErrSetLastError(errorcode);
}

// --- SMem ----------------------------------------------------------------------------------------

void *STORMAPI SMemAlloc(unsigned bytes, const char *filename, int linenumber, unsigned flags) {
    return storm114::MemAlloc(bytes, filename, linenumber, flags);
}

BOOL STORMAPI SMemDestroy() {
    return storm114patcher::MemDestroy();
}

BOOL STORMAPI SMemFree(void *ptr, const char *filename, int linenumber, unsigned flags) {
    return storm114::MemFree(ptr, filename, linenumber, flags);
}

void *STORMAPI SMemReAlloc(void *ptr, unsigned bytes, const char *filename, int linenumber, unsigned flags) {
    return storm114::MemReAlloc(ptr, bytes, filename, linenumber, flags);
}

// --- SStr ----------------------------------------------------------------------------------------

LPSTR __fastcall SStrChr(LPCSTR string, char ch) {
    return storm114patcher::StrChr(string, ch);
}

LPSTR __fastcall SStrChrR(LPCSTR string, char ch) {
    return storm114::StrChrR(string, ch);
}

int STORMAPI SStrCmp(LPCSTR string1, LPCSTR string2, DWORD maxchars) {
    return storm114patcher::StrCmp(string1, string2, maxchars);
}

int STORMAPI SStrCmpI(LPCSTR string1, LPCSTR string2, DWORD maxchars) {
    return storm114::StrCmpI(string1, string2, maxchars);
}

DWORD STORMAPI SStrCopy(LPSTR dest, LPCSTR source, DWORD destsize) {
    return storm114::StrCopy(dest, source, (int32_t)destsize);
}

// 2003 (BNUpdate 0x40a410): the copy is allocated under the caller's file and line. The 1.14d SStrDup
// takes the string only and tags the block with SSTR.CPP.
LPSTR STORMAPI SStrDup(LPCSTR string, const char *filename, int linenumber) {
    if (!string) {
        SErrSetLastError(ERROR_INVALID_PARAMETER);
        return NULL;
    }
    DWORD bytes = SStrLen(string) + 1;
    LPSTR copy = (LPSTR)SMemAlloc(bytes, filename, linenumber, 0);
    memcpy(copy, string, bytes);
    return copy;
}

DWORD STORMAPI SStrHashHT(LPCSTR string) {
    return storm114patcher::StrHashHT(string);
}

DWORD STORMAPI SStrLen(LPCSTR string) {
    return storm114::StrLen(string);
}

DWORD STORMAPI SStrPack(LPSTR dest, LPCSTR append, DWORD destsize) {
    return storm114::StrPack(dest, append, destsize);
}

// 2003 (BNUpdate 0x40a6b0, 0x40a6f0) and 1.14d run the same logic: size 0 writes nothing,
// 0x7fffffff is unbounded (vsprintf), otherwise _vsnprintf/vsnprintf and a result that does not fit
// is cut to destsize - 1 characters and terminated. Storm's own formatter is linked in 2003 but its
// switch is never set, so the C runtime formats in both.
DWORD __cdecl SStrPrintf(LPSTR dest, DWORD destsize, LPCSTR format, ...) {
    va_list args;
    va_start(args, format);
    DWORD result = storm114::StrVPrintf(dest, destsize, format, (char *)args);
    va_end(args);
    return result;
}

// 2003 (BNUpdate 0x40ac50, 0x40acb0): the first position where `search` compares equal over its
// whole length. An empty `string` gives NULL. 1.14d has no SStrStr.
LPCSTR __fastcall SStrStr(LPCSTR string, LPCSTR search) {
    if (!string || !search) {
        SErrSetLastError(ERROR_INVALID_PARAMETER);
        return NULL;
    }
    DWORD length = SStrLen(search);
    for (; *string; ++string) {
        if (!SStrCmp(string, search, length))
            return string;
    }
    return NULL;
}

LPCSTR __fastcall SStrStrI(LPCSTR string, LPCSTR search) {
    if (!string || !search) {
        SErrSetLastError(ERROR_INVALID_PARAMETER);
        return NULL;
    }
    DWORD length = SStrLen(search);
    for (; *string; ++string) {
        if (!SStrCmpI(string, search, length))
            return string;
    }
    return NULL;
}

void STORMAPI SStrTokenize(LPCSTR *string, LPSTR buffer, DWORD bufferchars, LPCSTR whitespace, BOOL *quoted) {
    storm114::StrTokenize((char **)string, buffer, bufferchars, whitespace, (uint32_t *)quoted);
}

// --- SFile ---------------------------------------------------------------------------------------

static_assert(sizeof(DWORD) == sizeof(uint32_t), "DWORD");

BOOL STORMAPI SFileAuthenticateArchive(HSARCHIVE archive, DWORD *authresult) {
    return storm114::FileAuthenticateArchive(archive, (uint32_t *)authresult);
}

BOOL STORMAPI SFileCloseArchive(HSARCHIVE archive) {
    return storm114::FileCloseArchive(archive);
}

BOOL STORMAPI SFileCloseFile(HSFILE file) {
    return storm114::FileCloseFile(file);
}

BOOL STORMAPI SFileDestroy() {
    return storm114::FileDestroy();
}

// The buffer comes from SMemAlloc and goes back with SMemFree, as in 2003.
BOOL STORMAPI SFileLoadFileEx(HSARCHIVE archive, LPCSTR filename, LPVOID *buffer, DWORD *bytes, DWORD extrabytes,
                              DWORD searchscope, LPOVERLAPPED overlapped) {
    return storm114::FileLoadFileEx(archive, filename, buffer, (uint32_t *)bytes, extrabytes, searchscope,
                                    overlapped) != 0;
}

BOOL STORMAPI SFileOpenArchive(LPCSTR archivename, int priority, DWORD flags, HSARCHIVE *handle) {
    return storm114::FileOpenArchive(archivename, (uint32_t)priority, flags, handle);
}

BOOL STORMAPI SFileOpenFileAsArchive(HSARCHIVE archive, LPCSTR filename, int priority, DWORD flags,
                                     HSARCHIVE *handle) {
    return storm114::FileOpenFileAsArchive(archive, filename, (uint32_t)priority, flags, handle);
}

BOOL STORMAPI SFileOpenFileEx(HSARCHIVE archive, LPCSTR filename, DWORD searchscope, HSFILE *handle) {
    return storm114::FileOpenFileEx(archive, filename, searchscope, handle);
}

BOOL STORMAPI SFileSetIoErrorMode(DWORD mode, SFILEERRORPROC callback) {
    return storm114::FileSetIoErrorMode(mode, (storm114::FileErrorCallback)callback);
}

void STORMAPI SFileSetLocale(LCID lcid) {
    storm114::FileSetLocale((uint16_t)lcid);
}

// --- SReg ----------------------------------------------------------------------------------------

// 2003 (Prepatch 0x40afd0): deletes the key under the user hive unless flag 4 and under the machine
// hive unless flag 1. Success in either hive is success; otherwise the user hive's error, else the
// machine hive's, becomes the last error. 1.14d has no key delete (only SRegDeleteValue).
static LONG DeleteRegistryKey(HKEY root, LPCSTR path) {
    HKEY key = root;
    LONG error = RegOpenKeyExA(root, NULL, 0, KEY_READ, &key);
    if (!error) {
        error = RegDeleteKeyA(key, path);
        RegCloseKey(key);
    }
    return error;
}

BOOL STORMAPI SRegDeleteKey(LPCSTR keyname, DWORD flags) {
    if (!keyname || !*keyname) {
        SErrSetLastError(ERROR_INVALID_PARAMETER);
        return FALSE;
    }
    char path[MAX_PATH];
    path[0] = 0;
    if (!(flags & SREG_FLAG_ABSOLUTE))
        SRegGetBaseKey(flags, path, sizeof(path));
    SStrPack(path, keyname, sizeof(path));
    BOOL deleted = FALSE;
    LONG usererror = 0;
    if (!(flags & SREG_FLAG_MACHINEWIDE)) {
        usererror = DeleteRegistryKey(HKEY_CURRENT_USER, path);
        if (!usererror)
            deleted = TRUE;
    }
    LONG machineerror = 0;
    if (!(flags & SREG_FLAG_USERSPECIFIC)) {
        machineerror = DeleteRegistryKey(HKEY_LOCAL_MACHINE, path);
        if (!machineerror)
            return TRUE;
    }
    if (deleted)
        return TRUE;
    SetLastError(usererror ? usererror : machineerror);
    return FALSE;
}

BOOL STORMAPI SRegGetBaseKey(DWORD flags, LPSTR buffer, DWORD buffersize) {
    return storm114patcher::RegGetBaseKey(flags, buffer, buffersize);
}

BOOL STORMAPI SRegLoadData(LPCSTR keyname, LPCSTR valuename, DWORD flags, LPVOID buffer, DWORD buffersize,
                           DWORD *bytesread) {
    return storm114patcher::RegLoadData(keyname, valuename, flags, buffer, buffersize, (uint32_t *)bytesread);
}

BOOL STORMAPI SRegLoadString(LPCSTR keyname, LPCSTR valuename, DWORD flags, LPSTR buffer, DWORD bufferchars) {
    return storm114patcher::RegLoadString(keyname, valuename, flags, buffer, bufferchars);
}

BOOL STORMAPI SRegLoadValue(LPCSTR keyname, LPCSTR valuename, DWORD flags, DWORD *value) {
    return storm114patcher::RegLoadValue(keyname, valuename, flags, (uint32_t *)value);
}

BOOL STORMAPI SRegSaveData(LPCSTR keyname, LPCSTR valuename, DWORD flags, LPCVOID data, DWORD bytes) {
    return storm114patcher::RegSaveData(keyname, valuename, flags, data, bytes);
}

BOOL STORMAPI SRegSaveString(LPCSTR keyname, LPCSTR valuename, DWORD flags, LPCSTR string) {
    return storm114patcher::RegSaveString(keyname, valuename, flags, string);
}

BOOL STORMAPI SRegSaveValue(LPCSTR keyname, LPCSTR valuename, DWORD flags, DWORD value) {
    return storm114patcher::RegSaveValue(keyname, valuename, flags, value);
}

// --- SComp ---------------------------------------------------------------------------------------

BOOL STORMAPI SCompCompress(LPVOID dest, LPDWORD destsize, LPCVOID source, DWORD sourcesize, DWORD compressiontypes,
                            DWORD hint, DWORD optimization) {
    return storm114::CompCompress(dest, (uint32_t *)destsize, source, sourcesize, compressiontypes, hint,
                                  optimization);
}

BOOL STORMAPI SCompDecompress(LPVOID dest, LPDWORD destsize, LPCVOID source, DWORD sourcesize) {
    return storm114::CompDecompress(dest, (uint32_t *)destsize, source, sourcesize);
}
