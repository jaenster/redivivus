// Ours, not original: the Storm calls the uninstaller and the installer make, under their Storm
// names and with their 1.00 signatures.
//
// DIIUnin.exe and INSTALL.EXE link a static Storm (DIIUnin 0x405890-0x407840; INSTALL 0x41e1a0-
// 0x431b50). It is library code and is not reconstructed here; Storm.cpp forwards these calls to
// the tree's own 1.14d Storm (Source/Storm) through tools/MoPaq2024/compat/storm114.
//
// Some of the installer's calls have nothing to forward to: the tree has no SDraw, SVid or SRgn
// and no SErrDestroy or SMsgDestroy. Storm.cpp supplies them as follows.
// - SErrDestroy, SMsgDestroy, SRgnDestroy: shutdown-only teardown; ours do nothing and return TRUE.
// - Stubs that fail cleanly, so the installer takes its no-movie path: SDrawAutoInitialize,
//   SDrawManualInitialize, SDrawLockSurface and SVidInitialize fail with ERROR_CALL_NOT_IMPLEMENTED;
//   SDrawClearSurface, SDrawRealizePalette, SDrawUnlockSurface, SVidPlayBegin and
//   SVidPlayContinue return FALSE; SDrawGetFrameWindow returns NULL; SDrawDestroy and SVidPlayEnd
//   return TRUE.
#pragma once
#include <windows.h>
#include <ddraw.h>
#include <dsound.h>

#define STORMAPI __stdcall

typedef HANDLE HSARCHIVE;
typedef HANDLE HSFILE;
typedef HANDLE HSVIDEO;

// SMemAlloc's flag that zero-fills the block (the uninstaller's list nodes pass it).
#define SMEM_FLAG_ZEROMEMORY 0x00000008

// What Storm's message dispatch passes each handler (SMsgRegisterMessage).
struct SMSGINFO {
/*0x00*/ HWND window;
/*0x04*/ UINT message;
/*0x08*/ WPARAM wparam;
/*0x0c*/ LPARAM lparam;
/*0x10*/ DWORD notifycode;              // WM_COMMAND: HIWORD(wparam), else 0
/*0x14*/ void *extra;
/*0x18*/ BOOL useresult;                // handled: the window procedure returns `result`
/*0x1c*/ LRESULT result;
};
typedef void (STORMAPI *SMSGHANDLER)(SMSGINFO *info);

typedef BOOL (STORMAPI *SFILEERRORPROC)(LPCSTR filename, DWORD errorcode, DWORD retrycount);

// SErr
BOOL STORMAPI SErrDestroy();
BOOL STORMAPI SErrGetErrorStr(DWORD errorcode, LPSTR buffer, DWORD bufferchars);
DWORD STORMAPI SErrGetLastError();
void STORMAPI SErrSetLastError(DWORD errorcode);

// SMem
void *STORMAPI SMemAlloc(unsigned bytes, const char *filename, int linenumber, unsigned flags);
BOOL STORMAPI SMemFree(void *ptr, const char *filename, int linenumber, unsigned flags);
void STORMAPI SMemInitialize();
void *STORMAPI SMemReAlloc(void *ptr, unsigned bytes, const char *filename, int linenumber, unsigned flags);
void STORMAPI SMemCopy(void *dest, const void *source, unsigned bytes);

// SFile
BOOL STORMAPI SFileCloseArchive(HSARCHIVE archive);
BOOL STORMAPI SFileCloseFile(HSFILE file);
BOOL STORMAPI SFileDestroy();
BOOL STORMAPI SFileGetArchiveInfo(HSARCHIVE archive, int *priority, DWORD *flags);
BOOL STORMAPI SFileGetArchiveName(HSARCHIVE archive, LPSTR buffer, DWORD bufferchars);
DWORD STORMAPI SFileGetFileSize(HSFILE file, LPDWORD filesizehigh);
BOOL STORMAPI SFileOpenArchive(LPCSTR archivename, int priority, DWORD flags, HSARCHIVE *handle);
BOOL STORMAPI SFileOpenFile(LPCSTR filename, HSFILE *handle);
BOOL STORMAPI SFileReadFile(HSFILE file, LPVOID buffer, DWORD bytestoread, LPDWORD bytesread, LPOVERLAPPED overlapped);
DWORD STORMAPI SFileSetFilePointer(HSFILE file, LONG distancetomove, PLONG distancetomovehigh, DWORD movemethod);
BOOL STORMAPI SFileSetIoErrorMode(DWORD mode, SFILEERRORPROC callback);

// SStr
LPSTR STORMAPI SStrChrR(LPCSTR string, char ch);
int STORMAPI SStrCmpI(LPCSTR string1, LPCSTR string2, DWORD maxchars);
DWORD STORMAPI SStrCopy(LPSTR dest, LPCSTR source, DWORD destsize);
DWORD STORMAPI SStrLen(LPCSTR string);
DWORD STORMAPI SStrPack(LPSTR dest, LPCSTR append, DWORD destsize);
DWORD __cdecl SStrPrintf(LPSTR dest, DWORD destsize, LPCSTR format, ...);

// SBmp
BOOL STORMAPI SBmpDecodeImage(DWORD imagetype, LPBYTE imagedata, DWORD imagebytes, LPPALETTEENTRY palette,
                              LPBYTE buffer, DWORD buffersize, int *width, int *height, int *bitdepth);

// SDraw (stubs, see above)
BOOL STORMAPI SDrawAutoInitialize(HINSTANCE instance, LPCSTR classname, LPCSTR title, WNDPROC wndproc,
                                  int servicelevel, int width, int height, int bitdepth);
BOOL STORMAPI SDrawClearSurface(int surfacenumber);
BOOL STORMAPI SDrawDestroy();
HWND STORMAPI SDrawGetFrameWindow(HWND *framewindow);
BOOL STORMAPI SDrawLockSurface(int surfacenumber, LPCRECT rect, LPBYTE *ptr, int *pitch, DWORD flags);
BOOL STORMAPI SDrawManualInitialize(HWND framewindow, LPDIRECTDRAW directdraw, LPDIRECTDRAWSURFACE frontbuffer,
                                    LPDIRECTDRAWSURFACE backbuffer, LPDIRECTDRAWSURFACE systembuffer,
                                    LPDIRECTDRAWSURFACE temporarybuffer, LPDIRECTDRAWPALETTE palette,
                                    HPALETTE gdipalette);
BOOL STORMAPI SDrawRealizePalette();
BOOL STORMAPI SDrawUnlockSurface(int surfacenumber, LPBYTE ptr, DWORD numrects, LPCRECT rectarray);

// SVid (stubs, see above)
BOOL STORMAPI SVidInitialize(LPDIRECTSOUND directsound);
BOOL STORMAPI SVidPlayBegin(LPCSTR filename, LPVOID destbuffer, LPCRECT destrect, LPSIZE destsize, LPVOID paletteuse,
                            DWORD flags, HSVIDEO *handle);
BOOL STORMAPI SVidPlayContinue();
BOOL STORMAPI SVidPlayEnd(HSVIDEO video);

// SMsg, SEvt, SRgn
BOOL STORMAPI SMsgDestroy();
BOOL STORMAPI SMsgDispatchMessage(HWND window, UINT message, WPARAM wparam, LPARAM lparam, BOOL *useresult,
                                  LRESULT *result);
BOOL STORMAPI SMsgPushRegisterState(HWND window);
BOOL STORMAPI SMsgRegisterMessage(HWND window, UINT message, SMSGHANDLER handler);
BOOL STORMAPI SMsgUnregisterMessage(HWND window, UINT message, SMSGHANDLER handler);
BOOL STORMAPI SEvtDestroy();
BOOL STORMAPI SRgnDestroy();

// Storm's argument checks as the release build expands them: every check is evaluated, and if any
// fails the function sets ERROR_INVALID_PARAMETER and returns 0. The flag starts as all ones and each
// check ands in an all-ones or zero mask: the installer's one unoptimised function (GetDriveFreeKBEx,
// 1.00 INSTALL: 004168a0) stores 0xFFFFFFFF and ands in neg/sbb masks.
#define VALIDATEBEGIN { int storm_valid = -1;
#define VALIDATE(x)   storm_valid &= (x) ? -1 : 0;
#define VALIDATEEND   if (!storm_valid) { SErrSetLastError(ERROR_INVALID_PARAMETER); return 0; } }
