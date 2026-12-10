// patch.cpp (ours): the run - RunPatch, the log header, the disk-space check, the RESULT line and the
// result dialog. 2003 BNUpdate 0x405dd0-0x4062c0, between mainwnd.cpp and pr.cpp; its strings ("Log
// created at", the version line, bnupdate.log, prepatch.log, the RESULT lines) and the result flag
// (.data 0x42b0b0) follow mainwnd.cpp's. Nothing in the binary names the unit.
//
// The run (RunPatch): the log header; the patch information from the registry (ReadPatchInfo); with
// windows, the main window and the wait for the game to exit; patch.txt into the install directory;
// the disk-space check; then every patch set in turn (ProcessPatches, ReadPatchSetN) until one is
// missing. Whatever happened: the Patch key is deleted, the two log files are added to the uninstall
// list, and with windows the log is saved and the result dialog shown. A successful run starts the
// launcher.
#include "bnupdate/bnupdate.h"

// s_inf (common.h): 2003 BNUpdate: 0x4062a0 (initialiser), 0x430dfc

// Cleared when the player has already been told why the run stops (a version, disk-space or
// game-running dialog): the result dialog is then not shown. bnupdate.h calls the setter
// SetPatchFailed.
static BOOL s_showResult = TRUE;                                // 2003 BNUpdate: 0x42b0b0

static void LogHeader();
static void WriteHistory(const char *text);
static void AddLogFiles(char *buffer, unsigned buffersize);
static void ShowResult(const char *logfile, BOOL success, const char *history);
static BOOL CheckPatchSpace();
static BOOL GetArchiveSize(char *spec, DWORD *bytes);

// 2003 BNUpdate: 0x405dd0
void SetPatchFailed() {
    s_showResult = FALSE;
}

// 2003 BNUpdate: 0x405de0
void RunPatch() {
    char *history = NULL;
    BOOL success = FALSE;
    int set = 1;
    char logfile[MAX_PATH];

    LogHeader();
    if (ReadPatchInfo(&history)) {
        if (!IsQuiet()) {
            CreateMainWnd();
            if (!WaitGameExit(GetLauncher()))
                goto done;
            PumpMessages();
        }
        if (history)
            WriteHistory(history);
        if (CheckPatchSpace()) {
            do {
                if (!IsQuiet())
                    PumpMessages();
                if (!ProcessPatches())
                    goto done;
            } while (ReadPatchSetN(++set));
            success = TRUE;
        }
    }
done:
    DeletePatchKey();
    AddLogFiles(logfile, MAX_PATH);
    if (success)
        WriteUninstallList();
    if (!IsQuiet()) {
        PumpMessages();
        ShowResult(logfile, success, history);
    }
    FreeUninstallLists();
    if (history) {
        FreeHistory(history);
        history = NULL;
    }
    if (success) {
        RunLauncher(GetLauncher());
        Sleep(4000);
    }
    LogClear();
    if (!IsQuiet())
        DestroyMainWnd();
}

// The version line and the local time. Neither counts as a warning.
// 2003 BNUpdate: 0x405f10
static void LogHeader() {
    SYSTEMTIME time;
    BOOL nowarnings = LogHasNoWarnings();
    LogAppend("Blizzard BNUpdate v2.72 compiled on Oct 16 2003\n");
    GetLocalTime(&time);
    const char *ampm = (time.wHour >= 12 && time.wHour < 24) ? "pm" : "am";
    LogPrintf("Log created at %2d:%02d %s on %02d/%02d/%02d\n\n", (time.wHour + 11) % 12 + 1, time.wMinute, ampm,
              time.wMonth, time.wDay, time.wYear);
    if (nowarnings)
        LogSetNoWarnings();
}

// Writes the patch's history text (patch.txt of the last patch archive) into the install directory.
// 2003 BNUpdate: 0x405fa0
static void WriteHistory(const char *text) {
    char filename[MAX_PATH];
    SStrCopy(filename, GetInstallPath(), MAX_PATH);
    AppendPath(filename, "patch.txt", MAX_PATH);
    WritePatchedFile(filename, text, SStrLen(text), NULL, FALSE);
}

// Puts the install directory's prepatch.log and bnupdate.log on the uninstall list; `buffer` is left
// holding bnupdate.log's path. Without an install path both are taken from the current directory.
// 2003 BNUpdate: 0x406000
static void AddLogFiles(char *buffer, unsigned buffersize) {
    SStrCopy(buffer, GetInstallPath(), buffersize);
    if (!*buffer)
        SStrCopy(buffer, ".", buffersize);
    AppendPath(buffer, "prepatch.log", buffersize);
    AddCreatedFile(buffer);
    SStrCopy(buffer, GetInstallPath(), buffersize);
    if (!*buffer)
        SStrCopy(buffer, ".", buffersize);
    AppendPath(buffer, "bnupdate.log", buffersize);
    AddCreatedFile(buffer);
}

// The RESULT line, the log file, and - unless a dialog already explained the stop - the result
// dialog: 0x77 with the patch's history text after a success (the log when there is none), 0x76
// with the log after a failure.
// 2003 BNUpdate: 0x406080
static void ShowResult(const char *logfile, BOOL success, const char *history) {
    if (!success)
        LogAppend("RESULT: Patch failed\n\n");
    else if (LogHasNoWarnings())
        LogAppend("RESULT: Patch successful\n\n");
    else
        LogAppend("RESULT: Patch succeeded with warnings noted above\n\n");
    LogSave(logfile);
    if (!s_showResult)
        return;
    char *text = LogCopyText();
    ShowResultDialog(success ? IDD_RESULT : IDD_RESULT_FAILED, (success && history) ? history : text);
    LogFreeText(text);
}

// Room for the run on the install drive: 20 MB plus the size of every patch archive, and 5 MB more
// on the Windows drive when that is the same drive. The dialog of a short drive lets the player
// continue anyway (CheckDiskSpace).
// 2003 BNUpdate: 0x406100
static BOOL CheckPatchSpace() {
    DWORD required = 0x1400000;
    char *spec = GetPatchArchives();
    while (*spec) {
        DWORD bytes;
        if (!GetArchiveSize(spec, &bytes)) {
            DWORD error = GetLastError();
            ShowErrorDialog(IDD_ERROR_FILE, spec, error, NULL);
            LogPrintf("ERROR: unable to open patch archive '%s'\n%s\n\n", spec, ErrorString(error));
            return FALSE;
        }
        required += bytes;
        spec += SStrLen(spec) + 1;
    }
    if (!CheckDiskSpace(GetInstallPath(), required)) {
        SetPatchFailed();
        return FALSE;
    }

    BOOL result = TRUE;
    char *installroot;
    char *windowsroot;
    GetRootPath(GetInstallPath(), &installroot);
    GetRootPath(GetWindowsPath(), &windowsroot);
    if (installroot && windowsroot && !SStrCmp(installroot, windowsroot, 0x7fffffff) &&
        !CheckDiskSpace(windowsroot, 0x500000)) {
        SetPatchFailed();
        result = FALSE;
    }
    if (installroot)
        FreeRootPath(installroot);
    if (windowsroot)
        FreeRootPath(windowsroot);
    return result;
}

// The size of the archive file of a Patches entry ("file" or "file,inner"). The comma is cut for the
// open and put back.
// 2003 BNUpdate: 0x406220
static BOOL GetArchiveSize(char *spec, DWORD *bytes) {
    char *comma = SStrChr(spec, ',');
    if (comma)
        *comma = 0;
    HANDLE file;
    BOOL opened = OpenPatchFile(spec, &file);
    if (comma)
        *comma = ',';
    if (!opened)
        return FALSE;
    BOOL result = TRUE;
    DWORD size = GetFileSize(file, NULL);
    if (size == INVALID_FILE_SIZE && GetLastError() != NO_ERROR) {
        result = FALSE;
        CloseHandle(file);
        return result;
    }
    *bytes = size;
    CloseHandle(file);
    return result;
}

// Open questions
// - none
