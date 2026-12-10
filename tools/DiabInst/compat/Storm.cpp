// Ours, not original: the Storm calls of the uninstaller and the installer, forwarded to the tree's
// 1.14d Storm through tools/MoPaq2024/compat/storm114 (the one place that includes Source/Storm headers).
// storm.h lists the calls the tree cannot serve and what this file does for each instead.
#include <stdarg.h>
#include <stdio.h>
#include "storm.h"
#include "tools/MoPaq2024/compat/storm114/Storm114.h"

// --- SErr ----------------------------------------------------------------------------------------

BOOL STORMAPI SErrDestroy() {
    return TRUE;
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

BOOL STORMAPI SMemFree(void *ptr, const char *filename, int linenumber, unsigned flags) {
    return storm114::MemFree(ptr, filename, linenumber, flags);
}

void STORMAPI SMemInitialize() {
    storm114::MemInitialize();
}

void *STORMAPI SMemReAlloc(void *ptr, unsigned bytes, const char *filename, int linenumber, unsigned flags) {
    return storm114::MemReAlloc(ptr, bytes, filename, linenumber, flags);
}

void STORMAPI SMemCopy(void *dest, const void *source, unsigned bytes) {
    storm114::MemCopy(dest, source, bytes);
}

// --- SFile ---------------------------------------------------------------------------------------

BOOL STORMAPI SFileCloseArchive(HSARCHIVE archive) {
    return storm114::FileCloseArchive(archive);
}

BOOL STORMAPI SFileCloseFile(HSFILE file) {
    return storm114::FileCloseFile(file);
}

BOOL STORMAPI SFileDestroy() {
    return storm114::FileDestroy();
}

BOOL STORMAPI SFileGetArchiveInfo(HSARCHIVE archive, int *priority, DWORD *flags) {
    return storm114::FileGetArchiveInfo(archive, priority, (uint32_t *)flags);
}

BOOL STORMAPI SFileGetArchiveName(HSARCHIVE archive, LPSTR buffer, DWORD bufferchars) {
    return storm114::FileGetArchiveName(archive, buffer, bufferchars);
}

DWORD STORMAPI SFileGetFileSize(HSFILE file, LPDWORD filesizehigh) {
    return storm114::FileGetFileSize(file, (uint32_t *)filesizehigh);
}

BOOL STORMAPI SFileOpenArchive(LPCSTR archivename, int priority, DWORD flags, HSARCHIVE *handle) {
    return storm114::FileOpenArchive(archivename, (uint32_t)priority, flags, handle);
}

BOOL STORMAPI SFileOpenFile(LPCSTR filename, HSFILE *handle) {
    return storm114::FileOpenFile(filename, handle);
}

BOOL STORMAPI SFileReadFile(HSFILE file, LPVOID buffer, DWORD bytestoread, LPDWORD bytesread, LPOVERLAPPED overlapped) {
    return storm114::FileReadFile(file, buffer, bytestoread, (uint32_t *)bytesread, overlapped);
}

DWORD STORMAPI SFileSetFilePointer(HSFILE file, LONG distancetomove, PLONG distancetomovehigh, DWORD movemethod) {
    return storm114::FileSetFilePointer(file, distancetomove, (int32_t *)distancetomovehigh, movemethod);
}

BOOL STORMAPI SFileSetIoErrorMode(DWORD mode, SFILEERRORPROC callback) {
    return storm114::FileSetIoErrorMode(mode, (storm114::FileErrorCallback)callback);
}

// --- SStr ----------------------------------------------------------------------------------------

LPSTR STORMAPI SStrChrR(LPCSTR string, char ch) {
    return storm114::StrChrR(string, ch);
}

int STORMAPI SStrCmpI(LPCSTR string1, LPCSTR string2, DWORD maxchars) {
    return storm114::StrCmpI(string1, string2, maxchars);
}

DWORD STORMAPI SStrCopy(LPSTR dest, LPCSTR source, DWORD destsize) {
    return storm114::StrCopy(dest, source, (int32_t)destsize);
}

DWORD STORMAPI SStrLen(LPCSTR string) {
    return storm114::StrLen(string);
}

DWORD STORMAPI SStrPack(LPSTR dest, LPCSTR append, DWORD destsize) {
    return storm114::StrPack(dest, append, destsize);
}

// The 1.00 SStrPrintf: vsprintf for the "no limit" size 0x7fffffff, else a bounded print that is
// always terminated. Ours from the 1.00 code; the 1.14d SStrVPrintf is not the same function.
DWORD __cdecl SStrPrintf(LPSTR dest, DWORD destsize, LPCSTR format, ...) {
    if (!dest || !format) {
        SErrSetLastError(ERROR_INVALID_PARAMETER);
        return 0;
    }
    va_list args;
    va_start(args, format);
    int result = 0;
    if (destsize == 0x7fffffff) {
        result = vsprintf(dest, format, args);
    } else if (destsize) {
        result = _vsnprintf(dest, destsize, format, args);
        dest[destsize - 1] = 0;
    }
    va_end(args);
    return (DWORD)result;
}

// --- SBmp ----------------------------------------------------------------------------------------

BOOL STORMAPI SBmpDecodeImage(DWORD imagetype, LPBYTE imagedata, DWORD imagebytes, LPPALETTEENTRY palette,
                              LPBYTE buffer, DWORD buffersize, int *width, int *height, int *bitdepth) {
    return storm114::BmpDecodeImage(imagetype, imagedata, imagebytes, palette, buffer, buffersize, width, height,
                                    bitdepth);
}

// --- SDraw and SVid: stubs (storm.h) -------------------------------------------------------------

BOOL STORMAPI SDrawAutoInitialize(HINSTANCE, LPCSTR, LPCSTR, WNDPROC, int, int, int, int) {
    SErrSetLastError(ERROR_CALL_NOT_IMPLEMENTED);
    return FALSE;
}

BOOL STORMAPI SDrawClearSurface(int) {
    return FALSE;
}

BOOL STORMAPI SDrawDestroy() {
    return TRUE;
}

HWND STORMAPI SDrawGetFrameWindow(HWND *framewindow) {
    if (framewindow)
        *framewindow = NULL;
    return NULL;
}

BOOL STORMAPI SDrawLockSurface(int, LPCRECT, LPBYTE *ptr, int *pitch, DWORD) {
    if (ptr)
        *ptr = NULL;
    if (pitch)
        *pitch = 0;
    SErrSetLastError(ERROR_CALL_NOT_IMPLEMENTED);
    return FALSE;
}

BOOL STORMAPI SDrawManualInitialize(HWND, LPDIRECTDRAW, LPDIRECTDRAWSURFACE, LPDIRECTDRAWSURFACE,
                                    LPDIRECTDRAWSURFACE, LPDIRECTDRAWSURFACE, LPDIRECTDRAWPALETTE, HPALETTE) {
    SErrSetLastError(ERROR_CALL_NOT_IMPLEMENTED);
    return FALSE;
}

BOOL STORMAPI SDrawRealizePalette() {
    return FALSE;
}

BOOL STORMAPI SDrawUnlockSurface(int, LPBYTE, DWORD, LPCRECT) {
    return FALSE;
}

BOOL STORMAPI SVidInitialize(LPDIRECTSOUND) {
    SErrSetLastError(ERROR_CALL_NOT_IMPLEMENTED);
    return FALSE;
}

BOOL STORMAPI SVidPlayBegin(LPCSTR, LPVOID, LPCRECT, LPSIZE, LPVOID, DWORD, HSVIDEO *handle) {
    if (handle)
        *handle = NULL;
    return FALSE;
}

BOOL STORMAPI SVidPlayContinue() {
    return FALSE;
}

BOOL STORMAPI SVidPlayEnd(HSVIDEO) {
    return TRUE;
}

// --- SMsg, SEvt, SRgn ----------------------------------------------------------------------------

static_assert(sizeof(SMSGINFO) == 0x20, "SMSGINFO is the 0x20-byte record Storm's dispatch builds");

BOOL STORMAPI SMsgDestroy() {
    return TRUE;
}

BOOL STORMAPI SMsgDispatchMessage(HWND window, UINT message, WPARAM wparam, LPARAM lparam, BOOL *useresult,
                                  LRESULT *result) {
    return storm114::MsgDispatchMessage(window, message, wparam, lparam, (int *)useresult, (intptr_t *)result);
}

BOOL STORMAPI SMsgPushRegisterState(HWND window) {
    return storm114::MsgPushRegisterState(window);
}

BOOL STORMAPI SMsgRegisterMessage(HWND window, UINT message, SMSGHANDLER handler) {
    storm114::MsgRegisterMessage(window, message, (storm114::MsgHandler)handler);
    return TRUE;
}

BOOL STORMAPI SMsgUnregisterMessage(HWND window, UINT message, SMSGHANDLER handler) {
    storm114::MsgUnregisterMessage(window, message, (storm114::MsgHandler)handler);
    return TRUE;
}

BOOL STORMAPI SEvtDestroy() {
    return storm114::EvtDestroy();
}

BOOL STORMAPI SRgnDestroy() {
    return TRUE;
}
