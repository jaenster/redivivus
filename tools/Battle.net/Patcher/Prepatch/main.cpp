// Prepatch main.cpp (ours): the stub's entry point, its log header and result, and the check for
// another Prepatch or a running BNUpdate. 2003 Prepatch 0x401060-0x401300.
//
// Not attested: the unit has no __FILE__ use. It is an object of its own by its static-init table
// entry (0x4012e0) and its own .rdata +inf constant (0x41c244), both before prepatch.cpp's, and its
// strings (the log header, the RESULT lines, the instance names) open the own units' .data before
// prepatch.cpp's file name. The name is ours; it could equally be a second file of the original.
//
// The run: the game's install path (patchreg.cpp), the stub's own path as the patch archive, the
// Patch registry key BNUpdate reads (patchreg.cpp), then prepatch.lst and the commands it collects
// (prepatch.cpp). The log goes to prepatch.log beside the stub; a failure shows dialog 0x71 with
// the log in it.
//
// The unit's `dynamic initializer for inf' (2003 Prepatch: 0x4012e0, body 0x4012f0) is the
// compiler's, from common/common.h's s_inf.
#include "Prepatch/prepatch.h"

static void LogHeader();
static void ShowResult(BOOL failed);
static void ShowLogDialog(WORD templateid);
static BOOL RunPrepatch();
static BOOL CheckInstances();

// Returns 1 when the run failed, else 0; 0 also when another instance is running.
// Name attested by the PE entry chain (0x4031f0 -> WinMainCRTStartup 0x41b680). 2003 Prepatch: 0x401060
int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int) {
    StormInitialize();
    SetErrorMode(SEM_FAILCRITICALERRORS);
    SFileSetIoErrorMode(0, NULL);
    BOOL failed = FALSE;
    if (!CheckInstances()) {
        LogHeader();
        failed = !RunPrepatch();
        ShowResult(failed);
    }
    StormDestroy();
    return failed;
}

// The first lines of prepatch.log. Writing them does not count as a warning: the no-warnings flag is
// put back when it was set. The version line carries the original build's __DATE__.
// 2003 Prepatch: 0x4010b0
static void LogHeader() {
    BOOL nowarnings = LogHasNoWarnings();
    LogAppend("Blizzard PrePatch v2.70 compiled on Sep  9 2003\n");
    LogPrintf("This program patches %s\n\n", GetProductName());
    SYSTEMTIME time;
    GetLocalTime(&time);
    LogPrintf("Log created at %2d:%02d %s on %02d/%02d/%02d\n\n", (time.wHour + 11) % 12 + 1, time.wMinute,
              (time.wHour < 12 || time.wHour >= 24) ? "am" : "pm", time.wMonth, time.wDay, time.wYear);
    if (nowarnings)
        LogSetNoWarnings();
}

// The RESULT line, the log saved as prepatch.log in the stub's directory (the current directory
// when that fails), the failure dialog, and the log emptied. 2003 Prepatch: 0x401150
static void ShowResult(BOOL failed) {
    char path[MAX_PATH];

    const char *result;
    if (failed)
        result = "RESULT: Prepatch failed\n\n";
    else if (LogHasNoWarnings())
        result = "RESULT: Prepatch successful\n\n";
    else
        result = "RESULT: Prepatch succeeded with warnings noted above\n\n";
    LogAppend(result);
    if (!GetExeDir(path, MAX_PATH))
        path[0] = 0;
    AppendPath(path, "prepatch.log", MAX_PATH);
    LogSave(path);
    if (failed)
        ShowLogDialog(IDD_PREPATCH_FAILED);
    LogClear();
}

// The result dialog over a copy of the log, with no owner window. 2003 Prepatch: 0x4011e0
static void ShowLogDialog(WORD templateid) {
    char *text = LogCopyText();
    ShowResultDialogEx(NULL, templateid, text);
    LogFreeText(text);
}

// The patch archive list is the stub's own path as a multi-string: the buffer is zeroed one byte
// past MAX_PATH, so the second terminator is there whatever GetExeName writes.
// 2003 Prepatch: 0x401200
static BOOL RunPrepatch() {
    char installpath[MAX_PATH];

    if (!GetGameInstallPath(installpath, MAX_PATH))
        return FALSE;
    char patches[MAX_PATH + 1] = { 0 };
    if (GetExeName(patches, MAX_PATH) && WritePatchRegistry(patches) && RunPrepatchScripts(patches, installpath))
        return TRUE;
    return FALSE;
}

// TRUE when another Prepatch runs (its fake window class and instance event) or a BNUpdate does
// (common/shared.cpp's names). The Prepatch's own event stays open for the life of the process and
// marks this instance; the BNUpdate event is closed again at once, so the BNUpdate this run starts
// does not find it. CheckOtherInstance always stores the event handle. 2003 Prepatch: 0x401290
static BOOL CheckInstances() {
    if (CheckOtherInstance("Prepatch Fake Window Class", "Prepatch Check For Other Instances", NULL))
        return TRUE;
    HANDLE event;
    BOOL running = CheckOtherInstance(GetUpdateWndClassName(), GetUpdateInstanceEventName(), &event);
    if (event)
        CloseHandle(event);
    return running;
}

// Open questions
// - none
