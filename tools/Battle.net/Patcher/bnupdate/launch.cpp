// launch.cpp (ours): the game's launcher - waiting until the game has exited before patching
// (dialog 0x78, "Waiting for the game to close...") and starting it again after a successful patch.
// 2003 BNUpdate 0x4056a0-0x4059d0, between history.cpp and main.cpp; its control table (.rdata
// 0x426420) follows its inf constant. Nothing in the binary names the unit.
//
// The game counts as running while its launcher cannot be opened for writing because of a sharing
// violation. The dialog polls every half second. "Try again" shows "Waiting for the game to
// close..." blinking and hides the explanation and the buttons for eight seconds; when the launcher
// becomes free the dialog closes by itself.
#include "bnupdate/bnupdate.h"

// s_inf (common.h): 2003 BNUpdate: 0x4059b0 (initialiser), 0x430dd8

static const char *s_launcher;                                  // 2003 BNUpdate: 0x430ddc
static BOOL s_waiting;                                          // 2003 BNUpdate: 0x430de0
static DWORD s_waitDeadline;                                    // 2003 BNUpdate: 0x430de4

// The explanation texts and "Try again": hidden while waiting.
static const int s_explanationIds[] = {0x409, 0x40a, 0x40b, 0x40c, IDC_WAIT_RETRY}; // 2003 BNUpdate: 0x426420

static BOOL CALLBACK GameExitDlgProc(HWND dlg, UINT msg, WPARAM wparam, LPARAM lparam);
static void GameExitInit(HWND dlg);
static void GameExitShowControls(HWND dlg, BOOL waiting, BOOL hideexit);
static void GameExitTimer(HWND dlg);
static void GameExitCommand(HWND dlg, int id);

// TRUE when the game is not running or has exited; FALSE when the player left with "Exit" (or the
// dialog could not be shown), which also suppresses the result dialog.
// 2003 BNUpdate: 0x4056a0
BOOL WaitGameExit(const char *launcher) {
    if (IsFileFree(launcher))
        return TRUE;
    s_launcher = launcher;
    INT_PTR result = DialogBoxParamA(GetModuleHandleA(NULL), MAKEINTRESOURCEA(IDD_GAMERUNNING), GetMainWnd(),
                                     GameExitDlgProc, 0);
    s_launcher = NULL;
    if (!result) {
        SetPatchFailed();
        LogPrintf("ERROR: game did not exit -- cannot proceed with patch\n\n");
    }
    return result != 0;
}

// TRUE when `filename` can be opened for writing or the open fails for any reason other than a
// sharing violation - that is, when it is not in use. FALSE only for
// ERROR_SHARING_VIOLATION. Both callers (WaitGameExit, and file.cpp's wait for open files) read it
// that way.
// 2003 BNUpdate: 0x405710
BOOL IsFileFree(const char *filename) {
    HANDLE file = CreateFileA(filename, GENERIC_READ | GENERIC_WRITE, 0, NULL, OPEN_EXISTING, 0, NULL);
    if (file != INVALID_HANDLE_VALUE) {
        CloseHandle(file);
        return TRUE;
    }
    return GetLastError() != ERROR_SHARING_VIOLATION;
}

// 2003 BNUpdate: 0x405750
static BOOL CALLBACK GameExitDlgProc(HWND dlg, UINT msg, WPARAM wparam, LPARAM) {
    switch (msg) {
    case WM_INITDIALOG:
        GameExitInit(dlg);
        return TRUE;
    case WM_COMMAND:
        GameExitCommand(dlg, LOWORD(wparam));
        return TRUE;
    case WM_TIMER:
        GameExitTimer(dlg);
        return TRUE;
    }
    return FALSE;
}

// Starts the half-second poll (no timer: the dialog ends at once, as if the game had exited) and
// starts in the waiting state with "Exit" hidden.
// 2003 BNUpdate: 0x4057b0
static void GameExitInit(HWND dlg) {
    if (!SetTimer(dlg, 1, 500, NULL))
        EndDialog(dlg, 1);
    GameExitShowControls(dlg, TRUE, TRUE);
}

// Waiting: the explanation and "Try again" are hidden and disabled, "Waiting for the game to
// close..." shown; otherwise the other way round. "Exit" follows `hideexit`. Either way the next
// eight seconds count from now.
// 2003 BNUpdate: 0x4057f0
static void GameExitShowControls(HWND dlg, BOOL waiting, BOOL hideexit) {
    int show = waiting ? SW_HIDE : SW_SHOW;
    for (unsigned i = 0; i < sizeof(s_explanationIds) / sizeof(s_explanationIds[0]); ++i) {
        HWND control = GetDlgItem(dlg, s_explanationIds[i]);
        if (waiting)
            EnableWindow(control, FALSE);
        ShowWindow(control, show);
        if (!waiting)
            EnableWindow(control, TRUE);
    }

    HWND text = GetDlgItem(dlg, IDC_WAIT_TEXT);
    if (!waiting)
        EnableWindow(text, FALSE);
    ShowWindow(text, waiting ? SW_SHOW : SW_HIDE);
    if (waiting)
        EnableWindow(text, TRUE);

    HWND exitbutton = GetDlgItem(dlg, IDCANCEL);
    if (hideexit)
        EnableWindow(exitbutton, FALSE);
    ShowWindow(exitbutton, hideexit ? SW_HIDE : SW_SHOW);
    if (!hideexit)
        EnableWindow(exitbutton, TRUE);

    s_waiting = waiting;
    s_waitDeadline = GetTickCount() + 8000;
}

// The launcher free: the dialog ends with TRUE. While waiting: after eight seconds the explanation
// and both buttons come back, before that the waiting text blinks.
// 2003 BNUpdate: 0x4058e0
static void GameExitTimer(HWND dlg) {
    if (IsFileFree(s_launcher))
        EndDialog(dlg, 1);
    if (!s_waiting)
        return;
    if (TimeElapsed(s_waitDeadline)) {
        GameExitShowControls(dlg, FALSE, FALSE);
        return;
    }
    HWND text = GetDlgItem(dlg, IDC_WAIT_TEXT);
    ShowWindow(text, IsWindowVisible(text) ? SW_HIDE : SW_SHOW);
}

// 2003 BNUpdate: 0x405960
static void GameExitCommand(HWND dlg, int id) {
    if (id == IDCANCEL)
        EndDialog(dlg, 0);
    else if (id == IDC_WAIT_RETRY)
        GameExitShowControls(dlg, TRUE, FALSE);
}

// Starts the game (the launcher, normally Diablo II.exe) after a successful patch. Nothing checks
// whether it started.
// 2003 BNUpdate: 0x405990
void RunLauncher(const char *launcher) {
    ShellExecuteA(NULL, NULL, launcher, "", "", SW_SHOWNORMAL);
}

// Open questions
// - none
