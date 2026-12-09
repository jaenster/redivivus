// DiabInst UninMain.cpp (D:\D2\Tools\DiabInst\Source\UninMain.cpp): the uninstaller's WinMain,
// its dialog and the optional deletions. WinMain's error report passes line 259. The helpers come
// first: the binary has them after WinMain, the order UndoFile.cpp shows for its static function,
// and with them above it WinMain's report needs only a few blank lines to reach 259.
#include <stdio.h>
#include <string.h>
#include "Undo.h"
#include "gem.h"

HWND g_hWndSetup;                                                   // 1.00 DIIUnin: 01418188
static DWORD s_aDelOptSize[DELOPT_COUNT];                           // 1.00 DIIUnin: 014181ac
static BOOL s_aDelOpt[DELOPT_COUNT];                                // 1.00 DIIUnin: 014181cc
HINSTANCE g_hInstance;                                              // 1.00 DIIUnin: 014181ec

static int CheckboxId(int option);
static int LabelId(int option);

// The bytes the option would free: for each Path<n> that is a directory, the files with extension
// File<n> under it. 1.00 DIIUnin: 00403a20
static DWORD GetDelOptSize(int option) {
    char path[MAX_PATH];
    char extension[MAX_PATH];
    DWORD total = 0;
    for (int index = 0; index < DELOPT_MAXPATHS; index++) {
        if (!GetDelOptPath(option, index, path, MAX_PATH))
            break;
        if (IsDirectory(path)) {
            if (!GetDelOptFile(option, index, extension, MAX_PATH))
                break;
            DWORD size = 0;
            GetDirSize(path, &size, extension);
            total += size;
        }
    }
    return total;
}

// Deletes the option's files, then whatever directories are left empty. 1.00 DIIUnin: 00403ac0
static BOOL DeleteDelOpt(int option) {
    char path[MAX_PATH];
    char extension[MAX_PATH];
    for (int index = 0; index < DELOPT_MAXPATHS; index++) {
        if (!GetDelOptPath(option, index, path, MAX_PATH))
            break;
        if (IsDirectory(path)) {
            if (!GetDelOptFile(option, index, extension, MAX_PATH))
                break;
            DeleteFilesByExt(path, extension);
            if (!DeleteDirTree(path, NULL))
                return FALSE;
        }
    }
    return TRUE;
}

// The uninstall dialog: a check box and a size per option; an option with nothing to free is
// disabled. 1.00 DIIUnin: 00403b60
static INT_PTR CALLBACK UninstallDlgProc(HWND dialog, UINT message, WPARAM wparam, LPARAM) {
    char text[0x1000];

    switch (message) {
    case WM_INITDIALOG:
        CenterWindow(dialog, g_hWndSetup);
        for (int option = 0; option < DELOPT_COUNT; option++) {
            if (s_aDelOpt[option])
                CheckDlgButton(dialog, CheckboxId(option), BST_CHECKED);
            wsprintfA(text, "%lu Kb", (s_aDelOptSize[option] + 1023) >> 10);
            SetDlgItemTextA(dialog, LabelId(option), text);
            if (!s_aDelOptSize[option]) {
                EnableWindow(GetDlgItem(dialog, CheckboxId(option)), FALSE);
                EnableWindow(GetDlgItem(dialog, LabelId(option)), FALSE);
            }
        }
        return TRUE;

    case WM_COMMAND:
        switch (wparam) {
        case IDOK:
            EndDialog(dialog, TRUE);
            return TRUE;
        case IDCANCEL:
            EndDialog(dialog, FALSE);
            return TRUE;
        case IDC_DELOPT_CHECK0 + 0:
            s_aDelOpt[0] = !s_aDelOpt[0];
            return TRUE;
        case IDC_DELOPT_CHECK0 + 1:
            s_aDelOpt[1] = !s_aDelOpt[1];
            return TRUE;
        case IDC_DELOPT_CHECK0 + 2:
            s_aDelOpt[2] = !s_aDelOpt[2];
            return TRUE;
        case IDC_DELOPT_CHECK0 + 3:
            s_aDelOpt[3] = !s_aDelOpt[3];
            return TRUE;
        case IDC_DELOPT_CHECK0 + 4:
            s_aDelOpt[4] = !s_aDelOpt[4];
            return TRUE;
        case IDC_DELOPT_CHECK0 + 5:
            s_aDelOpt[5] = !s_aDelOpt[5];
            return TRUE;
        case IDC_DELOPT_CHECK0 + 6:
            s_aDelOpt[6] = !s_aDelOpt[6];
            return TRUE;
        case IDC_DELOPT_CHECK0 + 7:
            s_aDelOpt[7] = !s_aDelOpt[7];
            return TRUE;
        }
        break;
    }
    return FALSE;
}

// 1.00 DIIUnin: 00403df0
static int CheckboxId(int option) {
    switch (option) {
    case 0: return IDC_DELOPT_CHECK0 + 0;
    case 1: return IDC_DELOPT_CHECK0 + 1;
    case 2: return IDC_DELOPT_CHECK0 + 2;
    case 3: return IDC_DELOPT_CHECK0 + 3;
    case 4: return IDC_DELOPT_CHECK0 + 4;
    case 5: return IDC_DELOPT_CHECK0 + 5;
    case 6: return IDC_DELOPT_CHECK0 + 6;
    case 7: return IDC_DELOPT_CHECK0 + 7;
    }
    return 0;
}

// 1.00 DIIUnin: 00403e60
static int LabelId(int option) {
    switch (option) {
    case 0: return IDC_DELOPT_SIZE0 + 0;
    case 1: return IDC_DELOPT_SIZE0 + 1;
    case 2: return IDC_DELOPT_SIZE0 + 2;
    case 3: return IDC_DELOPT_SIZE0 + 3;
    case 4: return IDC_DELOPT_SIZE0 + 4;
    case 5: return IDC_DELOPT_SIZE0 + 5;
    case 6: return IDC_DELOPT_SIZE0 + 6;
    case 7: return IDC_DELOPT_SIZE0 + 7;
    }
    return 0;
}

// The options' defaults come from string 501, one '1' or '0' per option. Blizzard's bug, kept: the
// test is `option <= length`, so the terminating zero is read too. 1.00 DIIUnin: 00403ed0
static void InitDelOpts() {
    char defaults[0x1000];
    LoadStr(IDS_DELOPT_DEFAULTS, defaults, sizeof(defaults));
    UINT length = lstrlenA(defaults);
    for (UINT option = 0; option < DELOPT_COUNT; option++) {
        if (option <= length)
            s_aDelOpt[option] = (defaults[option] == '1');
    }
    memset(s_aDelOptSize, 0, sizeof(s_aDelOptSize));
}

static BOOL ProcessUndoFile(LPCSTR filename);

// Undoes each file of the list and deletes it; the first failure stops. 1.00 DIIUnin: 00403f40
static BOOL ProcessUndoList(LPCSTR list) {
    VALIDATEBEGIN;
    VALIDATE(list);
    VALIDATEEND;

    while (*list) {
        if (!ProcessUndoFile(list) || !DeleteFileA(list))
            return FALSE;
        list = NextStr(list);
    }
    return TRUE;
}

// Loads an undo file and undoes all of it. A record whose Undo fails does not stop the rest, and
// the loop only ends on an empty list, so a loaded file always succeeds. 1.00 DIIUnin: 00403fa0
static BOOL ProcessUndoFile(LPCSTR filename) {
    if (!FileExists(filename, "", 0))
        return FALSE;
    CUndo undo;
    if (!LoadUndoFile(filename, &undo))
        return FALSE;
    int result;
    while ((result = undo.UndoNext()) != UNDONEXT_EMPTY)
        ;
    return result != UNDONEXT_FAILED;
}

// Deletes the running executable: writes <exe>.bat, which waits until the executable can be
// deleted and then deletes it, <exe>.pif and itself, and runs it hidden. Blizzard's bug, kept: when
// fclose or ShellExecute fails the file is closed a second time. 1.00 DIIUnin: 00404020
static BOOL SelfDelete() {
    char batch[MAX_PATH];
    char exe[MAX_PATH];
    char directory[MAX_PATH];
    char pif[MAX_PATH];

    if (!GetModuleFileNameA(g_hInstance, exe, MAX_PATH - 1))
        return FALSE;
    exe[MAX_PATH - 1] = '\0';

    lstrcpyA(directory, exe);
    LPSTR slash = strrchr(directory, '\\');
    if (slash)
        *slash = '\0';
    else
        lstrcpyA(directory, ".");

    lstrcpyA(batch, exe);
    LPSTR dot = strrchr(batch, '.');
    if (dot)
        *dot = '\0';
    lstrcpyA(pif, batch);
    lstrcatA(pif, ".pif");
    lstrcatA(batch, ".bat");

    FILE *file = fopen(batch, "wt");
    if (!file)
        return FALSE;
    if (fprintf(file, "@echo off\n:begin\nif exist %s del %s\nif exist %s goto begin\ndel %s\ndel %s\n",
                exe, exe, exe, pif, batch) >= 0
        && fclose(file) != EOF
        && (UINT_PTR)ShellExecuteA(NULL, NULL, batch, "", directory, SW_HIDE) > 32)
        return TRUE;
    fclose(file);
    DeleteFileA(batch);
    return FALSE;
}








// The command line is the undo file, optionally after -q or /q (quiet: no dialog and no message
// box). Nothing happens while the game runs. 1.00 DIIUnin: 00403760
int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE, LPSTR cmdline, int) {
    char undolist[0x1000];
    char format[0x1000];
    char text[0x1000];
    BOOL quiet = FALSE;

    GemInitialize(0);
    g_hInstance = hInstance;
    g_hWndSetup = FindWindowA("DiabloIISetup", NULL);
    HCURSOR oldcursor = SetCursor(LoadCursorA(NULL, IDC_WAIT));

    HWND game = FindWindowA("Diablo II", NULL);
    if (game) {
        SetForegroundWindow(game);
        SetActiveWindow(game);
        SetFocus(game);
        BringWindowToTop(game);
        ShowWindow(game, SW_SHOWNORMAL);
    } else if (HANDLE running = OpenEventA(EVENT_MODIFY_STATE, TRUE, "DIABLO_II_OK")) {
        CloseHandle(running);
    } else if (!cmdline || !*cmdline) {
        LoadStr(IDS_INSUFFICIENT_PARAMS, text, sizeof(text));
        ErrorDialog(IDD_ERROR, text, FALSE, GetLastError(), __FILE__, __LINE__);
    } else {
        if ((cmdline[0] == '-' || cmdline[0] == '/') && (cmdline[1] == 'q' || cmdline[1] == 'Q')
            && (cmdline[2] == ' ' || cmdline[2] == '\t')) {
            quiet = TRUE;
            cmdline += 3;
        }
        if (!FileExists(cmdline, "", 0)) {
            if (!quiet) {
                LoadStr(IDS_NO_UNDO_FILE, format, sizeof(format));
                wsprintfA(text, format, cmdline);
                MsgBoxText(IDS_TITLE_ERROR, text, NULL);
            }
        } else {
            lstrcpyA(undolist, cmdline);
            TerminateStrList(undolist);
            InitDelOpts();
            for (int option = 0; option < DELOPT_COUNT; option++)
                s_aDelOptSize[option] = GetDelOptSize(option);
            if (quiet || DialogBoxParamA(hInstance, MAKEINTRESOURCEA(IDD_UNINSTALL), g_hWndSetup, UninstallDlgProc, 0) == IDOK) {
                for (int option = 0; option < DELOPT_COUNT; option++) {
                    if (s_aDelOpt[option])
                        DeleteDelOpt(option);
                }
                if (!quiet)
                    SetCursor(oldcursor);
                if (ProcessUndoList(undolist) && SelfDelete()) {
                    if (!quiet)
                        MsgBoxIds(IDS_TITLE_SUCCESS, IDS_UNINSTALL_OK, NULL);
                } else if (!quiet) {
                    MsgBoxIds(IDS_TITLE_ERROR, IDS_UNINSTALL_FAILED, NULL);
                }
                // The installer, when it is still open, refreshes. This path returns without
                // restoring the cursor in quiet mode and without shutting gem down.
                g_hWndSetup = FindWindowA("DiabloIISetup", NULL);
                if (g_hWndSetup && !quiet)
                    PostMessageA(g_hWndSetup, RegisterWindowMessageA("BLIZZARD_INSTALLER_REFRESH"), 0, 0);
                return 0;
            }
        }
    }
    SetCursor(oldcursor);
    GemShutdown();
    return 0;
}
