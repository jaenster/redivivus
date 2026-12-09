// DiabInst Error.cpp: error text, the fatal error box and the error dialog.
// The file name is ours: nothing in the binary names this unit. It is the first unit of the link
// (1.00 DIIUnin 0x401000-0x4012d7), and the installer has a larger version of it at the same place
// (INSTALL.EXE 0x401000-0x401c30), with the error code, size formatting, disk dialogs and logging.
#include <stdarg.h>
#include <string.h>
#include "DiabInst.h"

// The text for an error code: Storm's message first, then the system's. 1.00 DIIUnin: 00401000
// Blizzard's bug, kept: the "unknown error" text is written and then overwritten by the second
// wsprintf, which formats the message buffer that neither lookup filled.
LPSTR FormatErrorText(DWORD error, LPSTR buffer, int) {
    char message[0x1000];
    if (!SErrGetErrorStr(error, message, sizeof(message))) {
        if (!FormatMessageA(FORMAT_MESSAGE_FROM_SYSTEM, NULL, error, MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT),
                            message, sizeof(message), NULL))
            wsprintfA(buffer, "Error 0x%08X:  Unknown or unrecognized error", error);
    }
    wsprintfA(buffer, "Error 0x%08X:  %s", error, message);

    // Strip the trailing line breaks. The scan starts one character before the last one.
    int length = (int)strlen(buffer);
    char *end = &buffer[length - 1];
    while (length-- > 0) {
        char c = *--end;
        if (c != '\r' && c != '\n')
            break;
        *end = '\0';
    }
    return buffer;
}

// Shows the formatted text (when there is a format) and exits with 1. 1.00 DIIUnin: 004010b0
void FatalError(LPCSTR format, ...) {
    char text[256];
    if (format) {
        va_list args;
        va_start(args, format);
        wvsprintfA(text, format, args);
        va_end(args);
        MessageBoxA(g_hWndSetup, text, "ERROR", MB_ICONHAND | MB_TASKMODAL);
    }
    ExitProcess(1);
}

// The error dialog with the caller's text and, when asked, the error code's text and the source
// file and line. 1.00 DIIUnin: 00401100
int ErrorDialog(UINT dialogid, LPCSTR message, BOOL showerror, DWORD error, LPCSTR filename, int linenumber) {
    char errortext[0x1000];
    char text[0x1000];
    char where[0x1000];

    LPCSTR basename = strrchr(filename, '\\');
    if (basename)
        filename = basename + 1;

    lstrcpyA(text, "");
    if (message)
        lstrcatA(lstrcatA(text, message), "\n");
    if (showerror) {
        FormatErrorText(error, errortext, sizeof(errortext));
        wsprintfA(where, "%s\n(%s:%d)", errortext, filename, linenumber);
        lstrcatA(text, where);
    }
    return ErrDlg(dialogid, text);
}

static INT_PTR CALLBACK ErrDlgProc(HWND dialog, UINT message, WPARAM wparam, LPARAM lparam);

// Runs dialog `dialogid` with `text`; a dialog that cannot be created is fatal. 1.00 DIIUnin: 004011e0
int ErrDlg(UINT dialogid, LPCSTR text) {
    INT_PTR result = DialogBoxParamA(g_hInstance, MAKEINTRESOURCEA(dialogid), g_hWndSetup, ErrDlgProc, (LPARAM)text);
    if (result == -1)
        FatalError("ErrDlg: %d", dialogid);
    return (int)result;
}

// 1.00 DIIUnin: 00401230
static INT_PTR CALLBACK ErrDlgProc(HWND dialog, UINT message, WPARAM wparam, LPARAM lparam) {
    switch (message) {
    case WM_INITDIALOG:
        CenterWindow(dialog, g_hWndSetup);
        if (lparam)
            SetDlgItemTextA(dialog, IDC_ERROR_TEXT, (LPCSTR)lparam);
        return TRUE;

    case WM_COMMAND:
        switch (LOWORD(wparam)) {
        case IDOK:
            EndDialog(dialog, TRUE);
            return TRUE;
        case IDCANCEL:
            EndDialog(dialog, FALSE);
            return TRUE;
        }
        return TRUE;
    }
    return FALSE;
}

// The global operator delete frees through Storm. The 1.00 binary has an out-of-line copy here
// (1.00 DIIUnin: 004012c0); the undo record destructors have it inlined. Operator new is ours: the
// uninstaller's own code never calls it, and it pairs the runtime's allocations with this delete.
void operator delete(void *ptr) noexcept {
    if (ptr)
        SMemFree(ptr, "delete", -1, 0);
}

void operator delete(void *ptr, size_t) noexcept {
    operator delete(ptr);
}

void *operator new(size_t bytes) {
    return SMemAlloc((unsigned)bytes, "new", -1, 0);
}
