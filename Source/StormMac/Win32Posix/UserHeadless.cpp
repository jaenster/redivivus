// Win32Posix: the user entry points a headless process reaches, in place of the SDL3 units
// (UserWindow, UserMessages, UserKeys, UserDisplay, ...). Compiled with D2_WIN32POSIX_HEADLESS
// for the dedicated server and its library (cmake/linux-server.cmake, cmake/mac-server.cmake),
// whose engine modules link these calls without ever opening a window: no display, no input,
// no audio, so no SDL at build or run time. Empty in every other build.
//
// There are no windows here: IsWindow is FALSE for every handle, the queue is always empty and
// no key is ever down. A message box writes its text to stderr and takes its default button,
// as the SDL layer does on the dummy video driver.
#if !defined(_WIN32) && D2_BACKEND_POSIX && D2_WIN32POSIX_HEADLESS

#include <stdio.h>

BOOL PeekMessageA(LPMSG lpMsg, HWND hWnd, UINT wMsgFilterMin, UINT wMsgFilterMax, UINT wRemoveMsg) {
    (void)lpMsg;
    (void)hWnd;
    (void)wMsgFilterMin;
    (void)wMsgFilterMax;
    (void)wRemoveMsg;
    return FALSE;
}

// Nothing is ever posted, and a WM_QUIT is not either: a caller waiting for a message gets a
// WM_NULL after a short wait, so a loop that runs its idle work between messages
// (SMsgDoMessageLoop) keeps running, as it would on Windows with a quiet queue.
BOOL GetMessageA(LPMSG lpMsg, HWND hWnd, UINT wMsgFilterMin, UINT wMsgFilterMax) {
    (void)hWnd;
    (void)wMsgFilterMin;
    (void)wMsgFilterMax;
    if (!lpMsg) {
        return -1;
    }
    Sleep(10);
    *lpMsg = MSG{};
    return TRUE;
}

BOOL TranslateMessage(const MSG* lpMsg) {
    (void)lpMsg;
    return FALSE;
}

LRESULT DispatchMessageA(const MSG* lpMsg) {
    (void)lpMsg;
    return 0;
}

LRESULT DefWindowProcA(HWND hWnd, UINT Msg, WPARAM wParam, LPARAM lParam) {
    (void)hWnd;
    (void)Msg;
    (void)wParam;
    (void)lParam;
    return 0;
}

BOOL IsWindow(HWND hWnd) {
    (void)hWnd;
    return FALSE;
}

BOOL IsWindowVisible(HWND hWnd) {
    (void)hWnd;
    return FALSE;
}

SHORT GetKeyState(int nVirtKey) {
    (void)nVirtKey;
    return 0;
}

SHORT GetAsyncKeyState(int vKey) {
    (void)vKey;
    return 0;
}

// uType's low nibble picks the buttons and the next-but-one the default (UserDisplay.cpp has
// the table); the default button's id is returned.
extern "C" int MessageBoxA(HWND hWnd, LPCSTR lpText, LPCSTR lpCaption, UINT uType) {
    static const int s_aButtonSets[6][3] = {
        {1, 0, 0}, {1, 2, 0}, {3, 4, 5}, {6, 7, 2}, {6, 7, 0}, {4, 2, 0},
    };
    static const char* const s_aszNames[8] = {"", "OK", "Cancel", "Abort", "Retry", "Ignore", "Yes", "No"};
    (void)hWnd;
    UINT nSet = uType & 0xF;
    if (nSet > 5) {
        nSet = 0;
    }
    int nButtons = 0;
    while (nButtons < 3 && s_aButtonSets[nSet][nButtons]) {
        nButtons++;
    }
    int nDefault = (int)((uType >> 8) & 0xF);
    if (nDefault >= nButtons) {
        nDefault = 0;
    }
    int nDefaultId = s_aButtonSets[nSet][nDefault];
    fprintf(stderr, "MessageBox [%s]: %s -> %s\n", lpCaption ? lpCaption : "Error", lpText ? lpText : "",
            s_aszNames[nDefaultId]);
    return nDefaultId;
}

#endif  // !defined(_WIN32) && D2_BACKEND_POSIX && D2_WIN32POSIX_HEADLESS
