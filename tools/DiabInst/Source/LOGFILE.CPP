// DiabInst LOGFILE.CPP (D:\D2\Tools\DiabInst\Source\LOGFILE.CPP): the install log. Text gathered
// in memory with CR LF line ends, shown in the log dialog after an install, written to a file on
// request.
#include <stdio.h>
#include <stdarg.h>
#include "DiabInst.h"


#include "stplarray.h"

#define IDC_LOG_TEXT    1001
#define IDC_LOG_MORE    1002
#define IDC_LOG_LESS    1003
#define IDC_LOG_DIVIDER 1004
#define IDI_SETUP       100

static TSGrowableArray<char> s_log;                                 // 1.00 INSTALL: 014604e8
static BOOL s_bLogEmpty = TRUE;                                     // 1.00 INSTALL: 0044573c
static const char s_chCR = '\r';                                    // 1.00 INSTALL: 0043f894
static int s_nCollapsedHeight;                                      // 1.00 INSTALL: 014604f8
static int s_nExpandedHeight;                                       // 1.00 INSTALL: 014604fc

// Empties the log. 1.00 INSTALL: 00419390
void LogClear() {
    s_log.Clear();
    s_bLogEmpty = TRUE;
}

// Whether nothing was logged since the last LogClear or LogSetEmpty. 1.00 INSTALL: 004193e0
BOOL LogIsEmpty() {
    return s_bLogEmpty;
}

// Keeps the text but counts the log as empty (the header line does not count). 1.00 INSTALL: 004193f0
void LogSetEmpty() {
    s_bLogEmpty = TRUE;
}

// Appends `text`; LF becomes CR LF, a CR of its own is dropped. 1.00 INSTALL: 00419400
void LogAppend(LPCSTR text) {
    int storm_valid = -1;
    storm_valid &= text ? -1 : 0;
    if (!storm_valid) {
        SErrSetLastError(ERROR_INVALID_PARAMETER);
        return;
    }
    s_bLogEmpty = FALSE;
    s_log.SetChunk(0x800);
    for (; *text; text++) {
        if (*text == '\r')
            continue;
        if (*text == '\n')
            s_log.Add(s_chCR);
        s_log.Add(*text);
    }
}

// Appends formatted text, at most 1023 characters. 1.00 INSTALL: 00419570
void LogPrintf(LPCSTR format, ...) {
    char buffer[0x400];
    va_list args;
    va_start(args, format);
    _vsnprintf(buffer, sizeof(buffer), format, args);
    buffer[sizeof(buffer) - 1] = 0;
    LogAppend(buffer);
}

















// A copy of the log's text for the caller, terminated, freed with LogFreeText.
// 1.00 INSTALL: 004195b0
LPSTR LogCopyText() {
    unsigned bytes = s_log.Count() + 1;
    LPSTR copy = (LPSTR)SMemAlloc(bytes, __FILE__, __LINE__, 0);
    SStrCopy(copy, s_log.Ptr(), bytes);
    return copy;
}


// 1.00 INSTALL: 004195e0
void LogFreeText(LPSTR text) {
    if (text)
        SMemFree(text, __FILE__, __LINE__, 0);
}

// Writes the log to `filename`; an empty log writes nothing and succeeds. A failed write deletes
// the file. 1.00 INSTALL: 00419600
BOOL LogWriteFile(LPCSTR filename) {
    VALIDATEBEGIN;
    VALIDATE(filename);
    VALIDATEEND;

    if (LogIsEmpty())
        return TRUE;
    BOOL result = FALSE;
    HANDLE file = CreateFileA(filename, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
    if (file != INVALID_HANDLE_VALUE) {
        DWORD bytes = s_log.Count();
        DWORD written;
        if (WriteFile(file, s_log.Ptr(), bytes, &written, NULL) && bytes == written)
            result = TRUE;
        CloseHandle(file);
        if (!result)
            DeleteFileA(filename);
    }
    return result;
}

// A message box with formatted text, owned by `parent` or the main window. 1.00 INSTALL: 00419730
void MsgBoxPrintf(LPCSTR title, HWND parent, LPCSTR format, ...) {
    char buffer[0x1000];
    va_list args;
    va_start(args, format);
    wvsprintfA(buffer, format, args);
    MessageBoxA(parent ? parent : g_hWndSetup, buffer, title, MB_OK);
}

static INT_PTR CALLBACK LogDlgProc(HWND dialog, UINT message, WPARAM wparam, LPARAM lparam);

// The log dialog `dialogid` showing `text`. When the dialog cannot be shown, that is logged.
// 1.00 INSTALL: 00419790
void ShowLogDialog(HWND parent, UINT dialogid, LPCSTR text) {
    if (DialogBoxParamA(GetModuleHandleA(NULL), MAKEINTRESOURCEA(dialogid & 0xffff), parent, LogDlgProc, (LPARAM)text) == -1) {
        char errortext[0x1000] = "";
        FormatLastErrorText(errortext, sizeof(errortext));
        LogPrintf("ERROR: unable to display dialog %d\n%s\n\n", dialogid, errortext);
    }
}

static void ShowLogDetails(HWND dialog, BOOL show);
static BOOL InitLogDlg(HWND dialog, LPCSTR text);

// 1.00 INSTALL: 00419820
static INT_PTR CALLBACK LogDlgProc(HWND dialog, UINT message, WPARAM wparam, LPARAM lparam) {
    switch (message) {
    case WM_NCCALCSIZE:
        break;
    case WM_INITDIALOG:
        return InitLogDlg(dialog, (LPCSTR)lparam);
    case WM_COMMAND:
        switch (LOWORD(wparam)) {
        case IDOK:
        case IDCANCEL:
            EndDialog(dialog, 0);
            return TRUE;
        case IDC_LOG_MORE:
            ShowLogDetails(dialog, TRUE);
            return TRUE;
        case IDC_LOG_LESS:
            ShowLogDetails(dialog, FALSE);
            return TRUE;
        }
        break;
    }
    return FALSE;
}

// Grows the dialog to show the log text, or shrinks it to the part above the divider, and swaps the
// More and Less buttons. 1.00 INSTALL: 004198c0
static void ShowLogDetails(HWND dialog, BOOL show) {
    RECT rect;
    HWND more = GetDlgItem(dialog, IDC_LOG_MORE);
    HWND less = GetDlgItem(dialog, IDC_LOG_LESS);
    if (!more || !less)
        return;
    GetWindowRect(dialog, &rect);
    if (show) {
        ShowWindow(more, SW_HIDE);
        ShowWindow(less, SW_SHOW);
        rect.bottom = s_nExpandedHeight + rect.top;
    } else {
        ShowWindow(more, SW_SHOW);
        ShowWindow(less, SW_HIDE);
        rect.bottom = s_nCollapsedHeight + rect.top;
    }
    MoveWindow(dialog, rect.left, rect.top, rect.right - rect.left, rect.bottom - rect.top, TRUE);
}

// Puts the text in, measures both heights, starts collapsed, sets the setup icon and focuses OK
// (or Cancel). 1.00 INSTALL: 00419960
static BOOL InitLogDlg(HWND dialog, LPCSTR text) {
    RECT dialogrect;
    RECT dividerrect;

    if (text) {
        HWND edit = GetDlgItem(dialog, IDC_LOG_TEXT);
        if (edit)
            SetWindowTextA(edit, text);
    }
    GetWindowRect(dialog, &dialogrect);
    s_nExpandedHeight = dialogrect.bottom - dialogrect.top;
    GetWindowRect(GetDlgItem(dialog, IDC_LOG_DIVIDER), &dividerrect);
    s_nCollapsedHeight = dividerrect.top - dialogrect.top;
    ShowLogDetails(dialog, FALSE);
    SetClassLongA(dialog, GCL_HICON, (LONG)LoadIconA(GetModuleHandleA(NULL), MAKEINTRESOURCEA(IDI_SETUP)));
    HWND button = GetDlgItem(dialog, IDOK);
    if (!button)
        button = GetDlgItem(dialog, IDCANCEL);
    if (button) {
        SetFocus(button);
        return FALSE;
    }
    return TRUE;
}
