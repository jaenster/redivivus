// windows.h for the native behaviour test (ours): just enough of the Win32 API for DiabInst's
// Source/Crypt.cpp, Source/UserDlg.cpp and Mopaq2000/Encrypt.cpp (with their headers DiabInst.h,
// predefs.h, UserDlg.h, Crypt.h, compat/storm.h, Mopaq2000/mpqimports.h, mpqapi.h) to compile on a
// little-endian 64-bit host. The test only calls their pure functions.
//
// - Integer types have their Win32 widths (DWORD/UINT 32-bit); handles and the pointer-sized
//   message parameters are pointer-sized. LONG is pointer-sized: its only uses in these units are
//   UserDlg.cpp's (LONG) casts of window procedures for SetWindowLongA (dialog code, never run),
//   which a 32-bit LONG cannot hold on a 64-bit host; the key check, the cipher and the hash use no
//   LONG. Nothing here is on disk, so the 64-bit layout of a handle
//   does not matter. (Mopaq2000/MPQAPI.cpp is not built against this header: its hash entry has an
//   `unsigned long` field, 64 bits on an LP64 host, so it runs as i686 under wine instead.)
// - The calling-convention keywords are empty: one convention on the host.
// - The window, dialog and message functions are declared only. build.sh gives every one of them
//   that the link needs an abort() stub, so reaching one fails the test.
// - lstrlenA, lstrcpynA, lstrcpyA, lstrcatA (the string calls the key check makes) are defined in
//   win_units.cpp with their documented semantics.
#pragma once

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#define __stdcall
#define __fastcall
#define __cdecl
#define WINAPI
#define CALLBACK
#define APIENTRY

typedef int BOOL;
typedef uint8_t BYTE;
typedef uint16_t WORD;
typedef uint32_t DWORD;
typedef uint32_t UINT;
typedef intptr_t LONG;
typedef int32_t INT;
typedef char CHAR;
typedef intptr_t INT_PTR;
typedef uintptr_t UINT_PTR;
typedef intptr_t LONG_PTR;
typedef uintptr_t WPARAM;
typedef intptr_t LPARAM;
typedef intptr_t LRESULT;
typedef void *HANDLE;
typedef void *LPVOID;
typedef const void *LPCVOID;
typedef char *LPSTR;
typedef const char *LPCSTR;
typedef BYTE *LPBYTE;
typedef DWORD *LPDWORD;
typedef LONG *PLONG;
typedef WORD *LPWORD;

typedef struct HWND__ *HWND;
typedef struct HINSTANCE__ *HINSTANCE;
typedef HINSTANCE HMODULE;
typedef struct HKEY__ *HKEY;
typedef struct HPALETTE__ *HPALETTE;
typedef struct HDC__ *HDC;
typedef struct HFONT__ *HFONT;
typedef struct HBITMAP__ *HBITMAP;
typedef struct HBRUSH__ *HBRUSH;
typedef struct HMENU__ *HMENU;
typedef struct HICON__ *HICON;
typedef HICON HCURSOR;
typedef void *HGDIOBJ;

typedef LRESULT (*WNDPROC)(HWND, UINT, WPARAM, LPARAM);
typedef INT_PTR (*DLGPROC)(HWND, UINT, WPARAM, LPARAM);

#ifndef TRUE
#define TRUE 1
#endif
#ifndef FALSE
#define FALSE 0
#endif
#ifndef NULL
#define NULL 0
#endif

#define MAX_PATH 260

typedef struct tagRECT { LONG left, top, right, bottom; } RECT, *LPRECT;
typedef const RECT *LPCRECT;
typedef struct tagPOINT { LONG x, y; } POINT, *LPPOINT;
typedef struct tagSIZE { LONG cx, cy; } SIZE, *LPSIZE;
typedef struct tagPALETTEENTRY { BYTE peRed, peGreen, peBlue, peFlags; } PALETTEENTRY, *LPPALETTEENTRY;
typedef struct _OVERLAPPED {
    UINT_PTR Internal;
    UINT_PTR InternalHigh;
    DWORD Offset;
    DWORD OffsetHigh;
    HANDLE hEvent;
} OVERLAPPED, *LPOVERLAPPED;
typedef struct _SECURITY_ATTRIBUTES {
    DWORD nLength;
    LPVOID lpSecurityDescriptor;
    BOOL bInheritHandle;
} SECURITY_ATTRIBUTES, *LPSECURITY_ATTRIBUTES;

#define LOWORD(l) ((WORD)(((uintptr_t)(l)) & 0xffff))
#define HIWORD(l) ((WORD)((((uintptr_t)(l)) >> 16) & 0xffff))
#define MAKEINTRESOURCEA(i) ((LPSTR)((uintptr_t)((WORD)(i))))

#define ERROR_INVALID_PARAMETER 87
#define ERROR_CALL_NOT_IMPLEMENTED 120

#define WM_DESTROY 0x0002
#define WM_SETFOCUS 0x0007
#define WM_KILLFOCUS 0x0008
#define WM_SETTEXT 0x000C
#define WM_GETTEXT 0x000D
#define WM_GETTEXTLENGTH 0x000E
#define WM_CLOSE 0x0010
#define WM_KEYDOWN 0x0100
#define WM_CHAR 0x0102
#define WM_INITDIALOG 0x0110
#define WM_COMMAND 0x0111
#define WM_TIMER 0x0113
#define WM_PASTE 0x0302
#define WM_USER 0x0400
#define EM_GETSEL 0x00B0
#define EM_SETSEL 0x00B1
#define EM_LIMITTEXT 0x00C5
#define EM_SETLIMITTEXT EM_LIMITTEXT
#define GWL_WNDPROC (-4)
#define IDOK 1
#define IDCANCEL 2
#define IDYES 6
#define IDNO 7
#define MB_OK 0x0
#define MB_OKCANCEL 0x1
#define MB_YESNO 0x4
#define MB_ICONHAND 0x10
#define MB_ICONERROR 0x10
#define MB_ICONQUESTION 0x20
#define MB_ICONEXCLAMATION 0x30
#define MB_ICONINFORMATION 0x40
#define VK_BACK 0x08
#define VK_TAB 0x09
#define VK_LEFT 0x25
#define VK_RIGHT 0x27
#define VK_DELETE 0x2E

// Declared only (abort() stubs at link time).
LRESULT CallWindowProcA(WNDPROC proc, HWND window, UINT message, WPARAM wparam, LPARAM lparam);
INT_PTR DialogBoxParamA(HINSTANCE instance, LPCSTR templatename, HWND parent, DLGPROC proc, LPARAM param);
BOOL EndDialog(HWND dialog, INT_PTR result);
HWND GetDlgItem(HWND dialog, int id);
UINT GetDlgItemTextA(HWND dialog, int id, LPSTR buffer, int buffersize);
BOOL SetDlgItemTextA(HWND dialog, int id, LPCSTR text);
BOOL MessageBeep(UINT type);
int MessageBoxA(HWND parent, LPCSTR text, LPCSTR caption, UINT type);
BOOL PostMessageA(HWND window, UINT message, WPARAM wparam, LPARAM lparam);
LRESULT SendMessageA(HWND window, UINT message, WPARAM wparam, LPARAM lparam);
HWND SetFocus(HWND window);
LONG SetWindowLongA(HWND window, int index, LONG value);
LONG GetWindowLongA(HWND window, int index);
int GetDlgCtrlID(HWND window);

// Defined in win_units.cpp.
int lstrlenA(LPCSTR string);
LPSTR lstrcpynA(LPSTR dest, LPCSTR source, int maxchars);
LPSTR lstrcpyA(LPSTR dest, LPCSTR source);
LPSTR lstrcatA(LPSTR dest, LPCSTR source);
