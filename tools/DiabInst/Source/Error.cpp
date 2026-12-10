// DiabInst Error.cpp: error text, the fatal error box, the error and disk space dialogs, the
// install log's message helpers, the log file and opening a document.
// The file name is ours: nothing in the binary names this unit. It is the first unit of the link
// (1.00 INSTALL 0x401000-0x401c30; the uninstaller's older copy is 1.00 DIIUnin 0x401000-0x4012d7).
// Its .data opens with the show-errors flag (initialised to 1, also the first .data of the
// uninstaller) and runs without a break up to FileUtil.cpp's first string, in the order of the
// functions below; nothing in the code or the data marks a second unit.
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "DiabInst.h"
#include "Script.h"


// The text for an error code: Storm's message first, then the system's. 1.00 INSTALL: 00401000
// 1.00 DIIUnin: 00401000
// Bug kept: the "unknown error" text is written and then overwritten by the second wsprintf,
// which formats the message buffer that neither lookup filled.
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

// The text for the calling thread's last error. 1.00 INSTALL: 004010b0
LPSTR FormatLastErrorText(LPSTR buffer, int buffersize) {
    return FormatErrorText(GetLastError(), buffer, buffersize);
}

// Shows the formatted text (when there is a format) and exits with 1. 1.00 INSTALL: 004010d0
// 1.00 DIIUnin: 004010b0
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

// FatalError with a string resource. 1.00 INSTALL: 00401120
// Bug kept: the string is passed as FatalError's format, so a '%' in it reads missing arguments.
void FatalErrorId(UINT stringid) {
    char text[0x1000];
    LoadStr(stringid, text, sizeof(text));
    FatalError(text);
}

// The error dialog with the caller's text and, when asked, the error code's text and the source
// file and line. 1.00 INSTALL: 00401160  1.00 DIIUnin: 00401100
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

// Runs dialog `dialogid` with `text`; a dialog that cannot be created is fatal.
// 1.00 INSTALL: 00401240  1.00 DIIUnin: 004011e0
int ErrDlg(UINT dialogid, LPCSTR text) {
    INT_PTR result = DialogBoxParamA(g_hInstance, MAKEINTRESOURCEA(dialogid), g_hWndSetup, ErrDlgProc, (LPARAM)text);
    if (result == -1)
        FatalError("ErrDlg: %d", dialogid);
    return (int)result;
}

// The installer's text control is 2005 (the uninstaller's 2002). 1.00 INSTALL: 00401290
// 1.00 DIIUnin: 00401230
static INT_PTR CALLBACK ErrDlgProc(HWND dialog, UINT message, WPARAM wparam, LPARAM lparam) {
    switch (message) {
    case WM_INITDIALOG:
        CenterWindow(dialog, g_hWndSetup);
        if (lparam)
            SetDlgItemTextA(dialog, IDC_INST_ERROR_TEXT, (LPCSTR)lparam);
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

// A size in kilobytes as "<n> kilobytes", or "<n> megabytes" from 4096 KB on, singular for 1.
// NULL when it does not fit. 1.00 INSTALL: 00401320
LPSTR FormatSize(DWORD kilobytes, LPSTR buffer, UINT buffersize) {
    char text[0x1000] = "";
    char units[0x1000] = "";
    LoadStr(IDS_KILOBYTES, units, sizeof(units));
    if (kilobytes >= 0x1000) {
        LoadStr(IDS_MEGABYTES, units, sizeof(units));
        kilobytes >>= 10;
    }
    wsprintfA(text, "%d %s", kilobytes, units);
    if (kilobytes == 1)
        text[lstrlenA(text) - 1] = '\0';
    if ((UINT)lstrlenA(text) >= buffersize)
        return NULL;
    lstrcpyA(buffer, text);
    return buffer;
}

static INT_PTR CALLBACK DiskDlgProc(HWND dialog, UINT message, WPARAM wparam, LPARAM lparam);

// Not enough space on `drive`: logs the warning and asks. TRUE for "Cancel" (IDOK), FALSE for
// "Continue Anyway". Sizes are in kilobytes. 1.00 INSTALL: 00401420
INT_PTR DiskSpaceDialog(char drive, DWORD needed, DWORD available) {
    char availabletext[0x1000];
    char format[0x1000];
    char neededtext[0x1000];
    char text[0x1000];
    char moretext[0x1000];

    DWORD more = needed - available > 1 ? needed - available : 1;
    FormatSize(needed, neededtext, sizeof(neededtext));
    FormatSize(available, availabletext, sizeof(availabletext));
    FormatSize(more, moretext, sizeof(moretext));

    LoadStr(IDS_DISK_LOW_WARNING, format, sizeof(format));
    wsprintfA(text, format, drive, neededtext, drive, availabletext);
    LogMessage(text, TRUE);

    LoadStr(IDS_DISK_NEEDED, format, sizeof(format));
    wsprintfA(text, format, neededtext, drive, availabletext, moretext, drive);
    return DialogBoxParamA(g_hInstance, MAKEINTRESOURCEA(IDD_INST_DISKSPACE), g_hWndSetup, DiskDlgProc, (LPARAM)text);
}

// The two disk space dialogs. 1.00 INSTALL: 00401550
static INT_PTR CALLBACK DiskDlgProc(HWND dialog, UINT message, WPARAM wparam, LPARAM lparam) {
    switch (message) {
    case WM_INITDIALOG:
        CenterWindow(dialog, g_hWndSetup);
        SetDlgItemTextA(dialog, IDC_DISKFREE_MSG, (LPCSTR)lparam);
        return TRUE;

    case WM_COMMAND:
        switch (LOWORD(wparam)) {
        case IDOK:
            EndDialog(dialog, TRUE);
            return TRUE;
        case IDCANCEL:
        case IDIGNORE:
            EndDialog(dialog, FALSE);
            return TRUE;
        }
        return TRUE;
    }
    return FALSE;
}

// The free space on `drive` is unknown: logs it and asks, as DiskSpaceDialog. 1.00 INSTALL: 004015d0
INT_PTR DiskUnknownDialog(char drive, DWORD needed) {
    char neededtext[0x1000];
    char text[0x1000];
    char format[0x1000];

    FormatSize(needed, neededtext, sizeof(neededtext));
    LoadStr(IDS_DISK_UNKNOWN, format, sizeof(format));
    wsprintfA(text, format, drive, neededtext);
    LogMessage(text, FALSE);
    return DialogBoxParamA(g_hInstance, MAKEINTRESOURCEA(IDD_INST_DISKUNKNOWN), g_hWndSetup, DiskDlgProc, (LPARAM)text);
}

// Whether ReportError shows its dialog or only logs.
static BOOL s_bShowErrors = TRUE;

// 1.00 INSTALL: 00401670
void SetShowErrors(BOOL show) {
    s_bShowErrors = show;
}

// 1.00 INSTALL: 00401680
BOOL GetShowErrors() {
    return s_bShowErrors;
}

// Formats string `formatid` with the arguments into `buffer`; with an error code, its text and
// the source file and line follow. The last error is kept. 1.00 INSTALL: 00401690
void FormatErrorMessage(LPCSTR filename, int linenumber, DWORD error, LPSTR buffer, UINT formatid, ...) {
    char format[0x1000];
    VALIDATEBEGIN;
    VALIDATE(filename);
    VALIDATE(buffer);
    VALIDATEENDVOID;
    DWORD lasterror = GetLastError();
    LoadStr(formatid, format, sizeof(format));
    va_list args;
    va_start(args, formatid);
    wvsprintfA(buffer, format, args);
    va_end(args);
    if (error)
        AppendErrorLocation(buffer, error, filename, linenumber);
    SetLastError(lasterror);
}

// Appends the error code's text and the full source path and line. 1.00 INSTALL: 00401730
void AppendErrorLocation(LPSTR text, DWORD error, LPCSTR filename, int linenumber) {
    char errortext[0x1000];
    char where[0x1000];
    VALIDATEBEGIN;
    VALIDATE(text);
    VALIDATE(filename);
    VALIDATEENDVOID;
    FormatErrorText(error, errortext, sizeof(errortext));
    wsprintfA(where, "\n%s\n(%s:%d)", errortext, filename, linenumber);
    lstrcatA(text, where);
}

// Writes `text` to the log, keeping the last error. 1.00 INSTALL: 004017c0
BOOL LogMessage(LPCSTR text, BOOL keepsaved) {
    DWORD error = GetLastError();
    LogWrite(text, keepsaved);
    SetLastError(error);
    return TRUE;
}

// Logs `text` and, when errors are shown, appends "Installation aborted." and shows it in dialog
// `dialogid`. TRUE only when it was only logged. 1.00 INSTALL: 004017f0
BOOL ReportError(UINT dialogid, LPSTR text) {
    char aborted[0x1000];
    if (!GetShowErrors())
        return LogMessage(text, FALSE);
    DWORD error = GetLastError();
    LogWrite(text, FALSE);
    LoadStr(IDS_INSTALL_ABORTED, aborted, sizeof(aborted));
    lstrcatA(text, aborted);
    ErrDlg(dialogid, text);
    SetLastError(error);
    return FALSE;
}

// Appends `text` and a blank line to the log. With `keepsaved`, a log that had no unsaved text
// is still marked saved afterwards. 1.00 INSTALL: 00401880
void LogWrite(LPCSTR text, BOOL keepsaved) {
    DWORD error = GetLastError();
    if (keepsaved && !LogIsEmpty())
        keepsaved = FALSE;
    LogAppend(text);
    LogAppend("\n\n");
    if (keepsaved)
        LogSetEmpty();
    SetLastError(error);
}

// Writes Install.log to the first place that takes it: the script's "instlogpath", %TEMP%, the
// root of C: and the Windows directory. 1.00 INSTALL: 004018d0
BOOL SaveLogFile() {
    char path[0x1000] = "";
    char filename[0x1000] = "";
    LoadStr(IDS_LOG_FILENAME, filename, sizeof(filename));
    char symbolname[0x1000] = "";
    LoadStr(IDS_LOG_PATH_SYMBOL, symbolname, sizeof(symbolname));

    SYMBOL *symbol = FindSymbol(symbolname);
    if (symbol && !symbol->m_dwState && symbol->m_pValue) {
        lstrcpyA(path, (LPCSTR)symbol->m_pValue);
        AppendPath(path, filename, sizeof(path));
        if (LogWriteFile(path))
            return TRUE;
    }
    if (GetEnvironmentVariableA("TEMP", path, sizeof(path))) {
        AppendPath(path, filename, sizeof(path));
        if (LogWriteFile(path))
            return TRUE;
    }
    lstrcpyA(path, "C:\\");
    AppendPath(path, filename, sizeof(path));
    if (LogWriteFile(path))
        return TRUE;
    if (GetWindowsDir(path, sizeof(path), FALSE)) {
        AppendPath(path, filename, sizeof(path));
        if (LogWriteFile(path))
            return TRUE;
    }
    return FALSE;
}

// The global operator delete frees through Storm. 1.00 INSTALL: 00401ab0  1.00 DIIUnin: 004012c0
// Operator new is ours; the installer's "new" tag string follows "delete" in this unit's data.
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

// The file the browser lookup asks FindExecutable about.
extern const LPCSTR g_pszBrowserProbeFile = "bin-temp.htm";

// Opens a web address, or a file found on the install source, with its program. When the shell
// will not open it, the program registered for .htm opens it instead. 1.00 INSTALL: 00401ad0
// Bug kept: the first attempt passes SW_HIDE as the show command.
BOOL OpenDocument(LPCSTR document) {
    char probe[MAX_PATH];
    char program[MAX_PATH];
    char target[0x1000];
    VALIDATEBEGIN;
    VALIDATE(document);
    VALIDATEEND;

    HWND parent = g_hWndSetup;
    strncpy(target, document, sizeof(target));
    if (!strstr(document, "http://")) {
        if (!WaitForDrive(document))
            return FALSE;
        if (!FindSourceFile(document, target))
            return FALSE;
    }
    if ((UINT_PTR)ShellExecuteA(parent, "open", target, NULL, NULL, SW_HIDE) > 32)
        return TRUE;

    GetWindowsDir(probe, MAX_PATH, TRUE);
    AppendPath(probe, g_pszBrowserProbeFile, MAX_PATH);
    fclose(fopen(probe, "wb"));
    if ((UINT_PTR)FindExecutableA(probe, NULL, program) > 32 &&
        (UINT_PTR)ShellExecuteA(parent, "open", program, document, NULL, SW_SHOWNORMAL) > 32) {
        DeleteFileA(probe);
        return TRUE;
    }
    DeleteFileA(probe);
    return FALSE;
}
