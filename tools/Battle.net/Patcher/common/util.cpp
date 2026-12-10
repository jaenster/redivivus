// util.cpp (attested: C:\Src\Battle.net\Patcher\common\util.cpp, lines 102 and 134): error texts,
// a file's version resource, the program's own name, resource strings and the single-instance
// check. 2003 BNUpdate 0x424790-0x424a90; 2003 Prepatch 0x402dd0-0x402fe0. The linker kept a
// different subset in each program (/OPT:REF): ErrorString, TrimLineEnd, LastErrorString and
// CheckOtherInstance are in both, GetVersionInfo and LoadResourceString only in BNUpdate, GetExeName
// and GetExeDir only in the Prepatch. The order of GetVersionInfo against GetExeName/GetExeDir is not
// known (each program has only one side); GetVersionInfo is put first.
#include "common/common.h"

// s_inf (common.h): 2003 BNUpdate: 0x424a70 (initialiser), 0x43c8d0; 2003 Prepatch: 0x402fc0, 0x423568

static char s_errorText[0x100];                                 // 2003 BNUpdate: 0x43c8d8; 2003 Prepatch: 0x423570

// The text of an error code, without its line end, or "error 0x%08x". The text is static: it holds
// until the next call.
// 2003 BNUpdate: 0x424790; 2003 Prepatch: 0x402dd0
const char *ErrorString(DWORD error) {
    s_errorText[0] = 0;
    if (SErrGetErrorStr(error, s_errorText, sizeof(s_errorText)) && s_errorText[0]) {
        TrimLineEnd(s_errorText);
        return s_errorText;
    }
    SStrPrintf(s_errorText, sizeof(s_errorText), "error 0x%08x", error);
    return s_errorText;
}

// Cuts the CRs and LFs at the end of `text`.
// 2003 BNUpdate: 0x4247f0; 2003 Prepatch: 0x402e30
void TrimLineEnd(char *text) {
    unsigned length = SStrLen(text);
    char *last = text + length - 1;
    while (length) {
        char ch = *last;
        --length;
        if (ch != '\r' && ch != '\n')
            break;
        *last-- = 0;
    }
}

// 2003 BNUpdate: 0x424820; 2003 Prepatch: 0x402e60
const char *LastErrorString() {
    return ErrorString(GetLastError());
}







































// The fixed part of `filename`'s version resource. `info` is zeroed first, so a failure leaves it
// zero. Each failure is logged with the system's error text.
// 2003 BNUpdate: 0x424830
BOOL GetVersionInfo(const char *filename, VS_FIXEDFILEINFO *info) {
    if (info)
        memset(info, 0, sizeof(*info));
    VALIDATEBEGIN;
    VALIDATE(filename);
    VALIDATE(info);
    VALIDATEEND;

    BOOL result = FALSE;
    DWORD handle;
    DWORD size = GetFileVersionInfoSizeA(filename, &handle);
    if (!size) {
        LogPrintf("ERROR: unable to get version size for file '%s'\n%s\n\n", filename, LastErrorString());
        return result;
    }
    void *data = SMemAlloc(size, __FILE__, __LINE__, 0);
    if (!GetFileVersionInfoA(filename, 0, size, data)) {
        LogPrintf("ERROR: unable to get version info for file '%s'\n%s\n\n", filename, LastErrorString());
    }
    else {
        VS_FIXEDFILEINFO *fixed;
        UINT length;
        if (VerQueryValueA(data, "\\", (void **)&fixed, &length) && length >= sizeof(VS_FIXEDFILEINFO)) {
            memcpy(info, fixed, sizeof(VS_FIXEDFILEINFO));
            result = TRUE;
        }
        else
            LogPrintf("ERROR: unable to query version info for file '%s'\n%s\n\n", filename, LastErrorString());
    }

















    if (data)
        SMemFree(data, __FILE__, __LINE__, 0);
    return result;
}

// The full path of the running program.
// 2003 Prepatch: 0x402e70
BOOL GetExeName(char *buffer, DWORD buffersize) {
    if (GetModuleFileNameA(NULL, buffer, buffersize))
        return TRUE;
    LogPrintf("ERROR: Unable to get executable name\n%s\n\n", LastErrorString());
    return FALSE;
}

// The directory of the running program, without a trailing backslash.
// 2003 Prepatch: 0x402eb0
BOOL GetExeDir(char *buffer, DWORD buffersize) {
    if (!GetExeName(buffer, buffersize))
        return FALSE;
    StripFileName(buffer);
    return TRUE;
}

// String `id` of the program's own resources.
// 2003 BNUpdate: 0x424940
BOOL LoadResourceString(UINT id, char *buffer, int buffersize) {
    if (buffer)
        *buffer = 0;
    VALIDATEBEGIN;
    VALIDATE(buffer);
    VALIDATE(buffersize);
    VALIDATEEND;

    return LoadStringA(GetModuleHandleA(NULL), id, buffer, buffersize) != 0;
}

// Creates the named event that marks a running instance. When it already existed, another instance
// is running: for up to two seconds this looks for that instance's window and brings it (or its last
// active popup) to the front. Either way TRUE means "another instance is running", FALSE "we are
// the first". The event handle goes to `event` when it is given; nothing closes it.
// 2003 BNUpdate: 0x424990; 2003 Prepatch: 0x402ee0
BOOL CheckOtherInstance(const char *wndclass, const char *eventname, HANDLE *event) {
    if (event)
        *event = NULL;
    VALIDATEBEGIN;
    VALIDATE(wndclass);
    VALIDATE(eventname);
    VALIDATEEND;

    HANDLE handle = CreateEventA(NULL, FALSE, FALSE, eventname);
    if (event)
        *event = handle;
    if (GetLastError() != ERROR_ALREADY_EXISTS)
        return FALSE;
    for (int tries = 0; tries < 8; ++tries) {
        Sleep(250);
        HWND wnd = FindWindowA(wndclass, NULL);
        if (wnd) {
            HWND popup = GetLastActivePopup(wnd);
            if (popup)
                wnd = popup;
            HWND focus = GetTopWindow(wnd);
            if (!focus)
                focus = wnd;
            SetForegroundWindow(wnd);
            SetFocus(focus);
            ShowWindow(wnd, SW_SHOWNORMAL);
            return TRUE;
        }
    }
    return TRUE;
}

// Open questions
// - none
