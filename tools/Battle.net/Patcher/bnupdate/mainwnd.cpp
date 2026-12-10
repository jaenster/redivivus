// mainwnd.cpp (ours): the main window - a black popup the size of the screen behind the patcher's
// dialogs, created unless -q is given. 2003 BNUpdate 0x405ba0-0x405dd0, between main.cpp and
// patch.cpp; its strings ("Battle.net Update Program", "CreateWindow(MainWnd) failed",
// "RegisterClassEx(MainWnd) failed") follow main.cpp's. Nothing in the binary names the unit.
//
// Its class is the shared "BNUpdateWndClass" (shared.cpp): CheckOtherInstance finds a running
// BNUpdate by it, and so does the Prepatch.
#include "bnupdate/bnupdate.h"

// s_inf (common.h): 2003 BNUpdate: 0x405db0 (initialiser), 0x430df4

static HWND s_mainWnd;                                          // 2003 BNUpdate: 0x430df8

static void GetMainWndTitle(char *buffer, unsigned buffersize);
static LRESULT CALLBACK MainWndProc(HWND wnd, UINT msg, WPARAM wparam, LPARAM lparam);

// 2003 BNUpdate: 0x405ba0
HWND GetMainWnd() {
    return s_mainWnd;
}

// 2003 BNUpdate: 0x405bb0
const char *GetMainWndClassName() {
    return GetUpdateWndClassName();
}

// String 4 of the resources, else "Battle.net Update Program".
// 2003 BNUpdate: 0x405bc0
static void GetMainWndTitle(char *buffer, unsigned buffersize) {
    if (!LoadResourceString(IDS_MAINWND_TITLE, buffer, buffersize))
        SStrCopy(buffer, "Battle.net Update Program", 0x7fffffff);
}

// A class that already exists is not an error. A failure to register or create is reported through
// Storm's error box (exit code 1) and the run goes on without the window.
// 2003 BNUpdate: 0x405bf0
void CreateMainWnd() {
    HINSTANCE instance = GetModuleHandleA(NULL);
    WNDCLASSEXA wc;
    memset(&wc, 0, sizeof(wc));
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = MainWndProc;
    wc.hInstance = instance;
    wc.hIcon = LoadIconA(instance, MAKEINTRESOURCEA(IDI_BNUPDATE));
    wc.hCursor = LoadCursorA(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);
    wc.lpszClassName = GetMainWndClassName();
    wc.hIconSm = (HICON)LoadImageA(instance, MAKEINTRESOURCEA(IDI_BNUPDATE), IMAGE_ICON, 16, 16, 0);
    if (!RegisterClassExA(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        SErrSetLastError(GetLastError());
        SErrDisplayError(SErrGetLastError(), "RegisterClassEx(MainWnd) failed", -1, NULL, FALSE, 1);
    }

    char title[0x100];
    GetMainWndTitle(title, sizeof(title));
    s_mainWnd = CreateWindowExA(0, GetMainWndClassName(), title, WS_POPUP | WS_VISIBLE, 0, 0,
                                GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN), NULL, NULL, instance,
                                NULL);
    if (!s_mainWnd) {
        SErrSetLastError(GetLastError());
        SErrDisplayError(SErrGetLastError(), "CreateWindow(MainWnd) failed", -1, NULL, FALSE, 1);
    }
}

// Follows a change of the display size. The window is not destroyed by the program but by its
// DestroyMainWnd; WM_DESTROY ends the (unused) message loop and forgets the handle.
// 2003 BNUpdate: 0x405d30
static LRESULT CALLBACK MainWndProc(HWND wnd, UINT msg, WPARAM wparam, LPARAM lparam) {
    switch (msg) {
    case WM_DESTROY:
        PostQuitMessage(0);
        s_mainWnd = NULL;
        return 0;
    case WM_DISPLAYCHANGE:
        SetWindowPos(wnd, NULL, 0, 0, LOWORD(lparam), HIWORD(lparam), SWP_NOZORDER);
        return 0;
    }
    return DefWindowProcA(wnd, msg, wparam, lparam);
}

// Empty in this build: the dialogs run their own message loops.
// 2003 BNUpdate: 0x405d90
void PumpMessages() {
}

// 2003 BNUpdate: 0x405da0
void DestroyMainWnd() {
    DestroyWindow(GetMainWnd());
}

// Open questions
// - none
