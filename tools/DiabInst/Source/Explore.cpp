// DiabInst Explore.cpp (D:\D2\Tools\DiabInst\Source\Explore.cpp): the installer's WinMain, its main
// window and message loop, the install directory dialog with its shell tree view, the install
// progress dialog and its worker thread, and the search for the setup archive on the discs.
// The directory dialog's report passes line 687 and the folder check's passes line 566: the
// dialog's helpers therefore come first here, although the binary has ChooseDirectory and its
// dialog procedure (0x4169a0) in front of them.
#include <stdio.h>
#include <string.h>
#include <process.h>
#include "ScreenStack.h"
#include <commctrl.h>
#include "PalWork.h"
#include "Undo.h"
#include <shlobj.h>
#include "gem.h"

// Resource ids (INSTALL.EXE).
#define IDD_LOGWARNING      113
#define IDD_FOLDERISFILE    1308
#define IDD_ERRORMSG        1309
#define IDD_BADFOLDER       1310
#define IDD_CHOOSEDIR       1313
#define IDD_PROGRESS        1316
#define IDD_INSERTDISC      1323
#define IDC_DIR_EDIT        2000
#define IDC_DIR_TREE        2001
#define IDC_PROGRESS_TOTAL  2002
#define IDC_PROGRESS_FILE   2003
#define IDC_PROGRESS_TASK   2004
#define IDC_INSERTDISC_TEXT 2107
#define IDI_SETUP           100
#define IDS_SETUP_TITLE     100
#define IDS_NO_ARCHIVE      200
#define IDS_CORRUPT         202
#define IDS_INSTALL_OK      205
#define IDS_INSERT_DISC     708
#define IDS_INSERT_CD       709
#define IDS_ABORTED         802
#define IDS_ABORTED_TITLE   803
#define IDS_ERROR           900
#define IDS_LOAD_FAILED     908
#define IDS_ADDING_LINKS    1000
#define IDS_SUBDIR          1201
#define IDS_SETUP_VIS       1202
#define IDS_MAIN_SCREEN     1203
#define IDS_DISC_INSTALL    1211
#define IDS_DISC_PLAY       1214
#define IDS_DISC_CINEMATICS 1216

// The progress dialog's private messages.
#define WM_PROGRESS_DONE     (WM_USER + 1)
#define WM_PROGRESS_FAILED   (WM_USER + 2)
#define WM_PROGRESS_NOCANCEL (WM_USER + 3)

// The discs, as the volume tags name them ("Install_260").
#define DISC_INSTALL    1
#define DISC_PLAY       2
#define DISC_CINEMATICS 3

// Storm's error for an archive that is not a valid MPQ.
#define STORM_ERROR_NOT_ARCHIVE 0x8510006c

// What the directory tree keeps per item.
typedef struct {
    LPSHELLFOLDER lpsfParent;
    LPITEMIDLIST lpi;
    LPITEMIDLIST lpifq;
} TVITEMDATA, *LPTVITEMDATA;

char g_szCreatedDir[MAX_PATH];                                      // 1.00 INSTALL: 01457038
static LPSTR s_pszDir;                                              // 1.00 INSTALL: 0145713c
static int s_nDirSize;                                              // 1.00 INSTALL: 01457140
static char s_szInitialDir[MAX_PATH];                               // 1.00 INSTALL: 01457144
static uintptr_t s_hInstallThread;                                  // 1.00 INSTALL: 01457248
static BOOL s_bProgressShown;                                       // 1.00 INSTALL: 0145724c
static HWND s_hTotalBar;                                            // 1.00 INSTALL: 01457250
static HWND s_hFileBar;                                             // 1.00 INSTALL: 01457254
static HWND s_hProgressDlg;                                         // 1.00 INSTALL: 01457258
static CUndo *s_pInstallList;                                   // 1.00 INSTALL: 0145725c
static DWORD s_dwTotalBytes;                                        // 1.00 INSTALL: 01457260
static int s_nTotalStep;                                            // 1.00 INSTALL: 01457264
static int s_nFileStep;                                             // 1.00 INSTALL: 01457268
static int s_nTotalDone;                                            // 1.00 INSTALL: 0145726c
static int s_nFileDone;                                             // 1.00 INSTALL: 01457270
static BOOL s_bAbort;                                               // 1.00 INSTALL: 01457274
static BOOL s_bAbortAllowed;                                        // 1.00 INSTALL: 01457278
DWORD g_dwMissingRetries;                                                 // 1.00 INSTALL: 0145727c
static UINT s_uProgressAutoPlayMsg;                                 // 1.00 INSTALL: 01457280
int g_nScreenHeight;                                                // 1.00 INSTALL: 01457288
int g_nScreenWidth;                                                 // 1.00 INSTALL: 0145728c
DIBSURFACE g_BackBuffer;                                           // 1.00 INSTALL: 01457290
static char s_szStartupInsertText[0x1000];                          // 1.00 INSTALL: 014572a4
static int s_nInstallDiscIn;                                        // 1.00 INSTALL: 014582a4
static int s_nCinematicsDiscIn;                                     // 1.00 INSTALL: 014582a8
static char s_szInsertTitle[0x1000];                                // 1.00 INSTALL: 014582ac
static char s_szStartupInsertTitle[0x1000];                         // 1.00 INSTALL: 014592ac
static int s_nDisc;                                                 // 1.00 INSTALL: 0145a2ac
static BOOL s_bArchiveCloseAllowed;                                 // 1.00 INSTALL: 0145a2b0
static char s_szInsertText[0x1000];                                 // 1.00 INSTALL: 0145a2b4
static char s_szInsertFormat[0x1000];                               // 1.00 INSTALL: 0145b2b4
HANDLE g_hSetupArchive;                                             // 1.00 INSTALL: 0145c2b4
static char s_szInsertUnused[0x1000];                               // 1.00 INSTALL: 0145c2b8
static char s_szVolumeName[0x1000];                                 // 1.00 INSTALL: 0145d2b8
static char s_szStartupDiscName[0x1000];                            // 1.00 INSTALL: 0145f2b8
static int s_nPlayDiscIn;                                           // 1.00 INSTALL: 014602b8
static UINT s_uDiscAutoPlayMsg;                                     // 1.00 INSTALL: 014602bc
HWND g_hWndSetup;                                                   // 1.00 INSTALL: 014602c0
static HANDLE s_hInstanceEvent;                                     // 1.00 INSTALL: 014602c4
static HCURSOR s_hArrowCursor;                                      // 1.00 INSTALL: 014603cc
char g_szTitle[0x100];                                              // 1.00 INSTALL: 014603d0
static void (*s_pfnIdle)();                                         // 1.00 INSTALL: 014604d0
static HCURSOR s_hWaitCursor;                                       // 1.00 INSTALL: 014604d4
HINSTANCE g_hInstance;                                              // 1.00 INSTALL: 014604d8
static UINT s_uAutoPlayMsg;                                         // 1.00 INSTALL: 014604e4

static void FillTreeView(HWND tree, LPSHELLFOLDER folder, LPITEMIDLIST parentpidl, HTREEITEM parent);
static void GetNormalAndSelectedIcons(LPITEMIDLIST pidl, LPTV_ITEM item);
static int GetIcon(LPITEMIDLIST pidl, UINT flags);
static void ResetDirEdit(HWND edit);
static int CALLBACK TreeViewCompareProc(LPARAM param1, LPARAM param2, LPARAM);
static BOOL TestCreateDir(LPCSTR path, WORD *dialogid);
static int CountPathDepth(LPCSTR path);
static void CloseInstanceEvent();
static void Shutdown();
static void SetCwdToCdRoot();
static BOOL PromptForDisc(int disc);
static INT_PTR CALLBACK InsertDiscDlgProc(HWND dialog, UINT message, WPARAM wparam, LPARAM lparam);
static LPITEMIDLIST ConcatPidls(LPCITEMIDLIST pidl1, LPCITEMIDLIST pidl2);
static UINT GetSize(LPCITEMIDLIST pidl);
static LPITEMIDLIST Next(LPCITEMIDLIST pidl);
static LPITEMIDLIST CopyITEMID(LPMALLOC malloc, LPITEMIDLIST pidl);
static BOOL GetName(LPSHELLFOLDER folder, LPITEMIDLIST pidl, DWORD flags, LPSTR name, int namesize);

// The directory dialog's set-up: the edit gets the initial directory, the tree the shell
// namespace below the desktop. 1.00 INSTALL: 00416b20
static void InitChooseDirDlg(HWND dialog) {
    SHFILEINFOA info;
    char errortext[0x1000];

    CenterWindow(dialog, GetParent(dialog));
    ResetDirEdit(GetDlgItem(dialog, IDC_DIR_EDIT));
    HWND tree = GetDlgItem(dialog, IDC_DIR_TREE);
    if (!tree)
        return;
    HIMAGELIST images = (HIMAGELIST)SHGetFileInfoA("C:\\", 0, &info, sizeof(info), SHGFI_SYSICONINDEX | SHGFI_SMALLICON);
    if (images)
        SendMessageA(tree, TVM_SETIMAGELIST, TVSIL_NORMAL, (LPARAM)images);
    LPSHELLFOLDER desktop = NULL;
    HRESULT hr = SHGetDesktopFolder(&desktop);
    FormatLastErrorText(errortext, sizeof(errortext));
    if (FAILED(hr))
        FatalError("exp1:%s", errortext);
    SendMessageA(tree, TVM_DELETEITEM, 0, (LPARAM)TVI_ROOT);
    FillTreeView(tree, desktop, NULL, TVI_ROOT);
    if (desktop)
        desktop->Release();
}

// Adds the folders of `folder` below `parent`. At the top only My Computer is shown, expanded;
// below it the file system folders. 1.00 INSTALL: 00416c20
static void FillTreeView(HWND tree, LPSHELLFOLDER folder, LPITEMIDLIST parentpidl, HTREEITEM parent) {
    TV_ITEM tvi;
    TV_INSERTSTRUCT tvins;
    char name[MAX_PATH];
    HTREEITEM previous = NULL;
    LPENUMIDLIST enumlist = NULL;
    LPITEMIDLIST pidl = NULL;
    LPITEMIDLIST fullpidl = NULL;
    LPTVITEMDATA itemdata = NULL;
    LPMALLOC malloc = NULL;

    if (FAILED(SHGetMalloc(&malloc)))
        return;
    HWND window = GetParent(tree);
    SetCapture(window);
    SetCursor(LoadCursorA(NULL, IDC_WAIT));
    if (SUCCEEDED(folder->EnumObjects(window, SHCONTF_FOLDERS | SHCONTF_NONFOLDERS, &enumlist))) {
        while (enumlist->Next(1, &pidl, NULL) == S_OK) {
            LPCITEMIDLIST item = pidl;
            ULONG attributes = SFGAO_HASSUBFOLDER | SFGAO_FOLDER | SFGAO_FILESYSTEM | SFGAO_FILESYSANCESTOR;
            folder->GetAttributesOf(1, &item, &attributes);
            BOOL show = FALSE;
            if (parent == TVI_ROOT) {
                LPITEMIDLIST drives = NULL;
                if (SUCCEEDED(SHGetSpecialFolderLocation(window, CSIDL_DRIVES, &drives))) {
                    HRESULT hr = folder->CompareIDs(0, drives, pidl);
                    if (SUCCEEDED(hr) && !HRESULT_CODE(hr))
                        show = TRUE;
                    malloc->Free(drives);
                }
            } else if ((attributes & SFGAO_FOLDER) && (attributes & (SFGAO_FILESYSTEM | SFGAO_FILESYSANCESTOR)))
                show = TRUE;
            if (show) {
                tvi.mask = TVIF_TEXT | TVIF_IMAGE | TVIF_SELECTEDIMAGE | TVIF_PARAM;
                if (attributes & SFGAO_HASSUBFOLDER) {
                    tvi.cChildren = 1;
                    tvi.mask |= TVIF_CHILDREN;
                }
                itemdata = (LPTVITEMDATA)malloc->Alloc(sizeof(TVITEMDATA));
                if (!itemdata)
                    goto done;
                if (!GetName(folder, pidl, SHGDN_NORMAL, name, MAX_PATH))
                    goto done;
                tvi.pszText = name;
                tvi.cchTextMax = MAX_PATH;
                fullpidl = ConcatPidls(parentpidl, pidl);
                itemdata->lpi = CopyITEMID(malloc, pidl);
                GetNormalAndSelectedIcons(fullpidl, &tvi);
                itemdata->lpsfParent = folder;
                folder->AddRef();
                itemdata->lpifq = ConcatPidls(parentpidl, pidl);
                tvi.lParam = (LPARAM)itemdata;
                tvins.item = tvi;
                tvins.hInsertAfter = previous;
                tvins.hParent = parent;
                itemdata = NULL;
                previous = (HTREEITEM)SendMessageA(tree, TVM_INSERTITEM, 0, (LPARAM)&tvins);
                if (parent == TVI_ROOT)
                    SendMessageA(tree, TVM_EXPAND, TVE_EXPAND, (LPARAM)previous);
                malloc->Free(fullpidl);
                fullpidl = NULL;
            }
            malloc->Free(pidl);
            pidl = NULL;
        }
    }
done:
    ReleaseCapture();
    SetCursor(LoadCursorA(NULL, IDC_ARROW));
    if (enumlist)
        enumlist->Release();
    if (pidl && malloc)
        malloc->Free(pidl);
    if (itemdata && malloc)
        malloc->Free(itemdata);
    if (fullpidl && malloc)
        malloc->Free(fullpidl);
    if (malloc)
        malloc->Release();
}

// The item's icon and its open icon from the system image list. 1.00 INSTALL: 00416f40
static void GetNormalAndSelectedIcons(LPITEMIDLIST pidl, LPTV_ITEM item) {
    item->iImage = GetIcon(pidl, SHGFI_PIDL | SHGFI_SYSICONINDEX | SHGFI_SMALLICON);
    item->iSelectedImage = GetIcon(pidl, SHGFI_PIDL | SHGFI_SYSICONINDEX | SHGFI_SMALLICON | SHGFI_OPENICON);
}

// 1.00 INSTALL: 00416f70
static int GetIcon(LPITEMIDLIST pidl, UINT flags) {
    SHFILEINFOA info;
    SHGetFileInfoA((LPCSTR)pidl, 0, &info, sizeof(info), flags);
    return info.iIcon;
}

// Puts the initial directory back into the edit. 1.00 INSTALL: 00416fa0
static void ResetDirEdit(HWND edit) {
    SetWindowTextA(edit, s_szInitialDir);
}

// The tree's notifications: free an item's data, fill a folder when it is first opened, and put
// the selected folder (plus "partialpath" or "\Diablo II") into the edit. 1.00 INSTALL: 00416fc0
static LRESULT TreeViewNotify(HWND dialog, UINT, WPARAM, LPARAM lparam) {
    NM_TREEVIEW *notify = (NM_TREEVIEW *)lparam;
    char path[MAX_PATH];
    char subdir[MAX_PATH];

    if (notify->hdr.idFrom != IDC_DIR_TREE)
        return 0;
    switch (notify->hdr.code) {
    case TVN_DELETEITEMA: {
        LPMALLOC malloc;
        if (SUCCEEDED(SHGetMalloc(&malloc))) {
            LPTVITEMDATA itemdata = (LPTVITEMDATA)notify->itemOld.lParam;
            itemdata->lpsfParent->Release();
            malloc->Free(itemdata->lpi);
            malloc->Free(itemdata->lpifq);
            malloc->Free(itemdata);
            malloc->Release();
        }
        break;
    }
    case TVN_ITEMEXPANDINGA:
        if (!(notify->itemNew.state & TVIS_EXPANDEDONCE)) {
            LPTVITEMDATA itemdata = (LPTVITEMDATA)notify->itemNew.lParam;
            LPSHELLFOLDER subfolder = NULL;
            TV_SORTCB sort;
            HRESULT hr = itemdata->lpsfParent->BindToObject(itemdata->lpi, NULL, IID_IShellFolder, (void **)&subfolder);
            HWND tree = GetDlgItem(dialog, IDC_DIR_TREE);
            if (SUCCEEDED(hr))
                FillTreeView(tree, subfolder, itemdata->lpifq, notify->itemNew.hItem);
            sort.hParent = notify->itemNew.hItem;
            sort.lpfnCompare = TreeViewCompareProc;
            sort.lParam = 0;
            SendMessageA(tree, TVM_SORTCHILDRENCB, 0, (LPARAM)&sort);
            return 0;
        }
        break;
    case TVN_SELCHANGEDA: {
        LPTVITEMDATA itemdata = (LPTVITEMDATA)notify->itemNew.lParam;
        if (!GetName(itemdata->lpsfParent, itemdata->lpi, SHGDN_FORPARSING, path, MAX_PATH))
            break;
        if (!strncmp("::", path, 2))
            break;
        int length = (int)strlen(path);
        if (path[length - 1] == '\\')
            path[length - 1] = 0;
        SYMBOL *symbol = FindSymbol("partialpath");
        if (symbol && !symbol->m_dwType)
            strncat(path, (LPCSTR)GetSymbolValue(symbol), MAX_PATH - 1 - strlen(path));
        else {
            LoadStr(IDS_SUBDIR, subdir, MAX_PATH);
            strncat(path, subdir, MAX_PATH - 1 - strlen(path));
        }
        SetWindowTextA(GetDlgItem(dialog, IDC_DIR_EDIT), path);
        return 0;
    }
    }
    return 0;
}

// Sorts the children of an opened folder the way the shell does. 1.00 INSTALL: 00417210
static int CALLBACK TreeViewCompareProc(LPARAM param1, LPARAM param2, LPARAM) {
    LPTVITEMDATA item1 = (LPTVITEMDATA)param1;
    LPTVITEMDATA item2 = (LPTVITEMDATA)param2;
    HRESULT hr = item1->lpsfParent->CompareIDs(0, item1->lpi, item2->lpi);
    if (FAILED(hr))
        return 0;
    return (short)SCODE_CODE(hr);
}



















































































































































































































// Takes the edit's text as the install directory. Rejected: more than seven levels deep, on a CD-ROM
// or an unknown drive, or failing TestCreateDir; the error dialog then says why and the edit gets
// the initial directory back. Accepted, it ends in a backslash. 1.00 INSTALL: 00417240
static BOOL ValidateInstallDir(HWND edit) {
    char root[4];
    WORD dialogid = IDD_BADFOLDER;
    WORD reject = FALSE;

    GetWindowTextA(edit, s_pszDir, s_nDirSize - 1);
    int length = (int)strlen(s_pszDir);
    if (CountPathDepth(s_pszDir) > 7)
        reject = TRUE;
    // Bug kept: strncpy does not terminate root; the original's buffer is the reused argument slot
    // of `edit`, whose high byte happens to be zero.
    strncpy(root, s_pszDir, 3);
    UINT type = GetDriveTypeA(root);
    if (type == DRIVE_CDROM || type < DRIVE_NO_ROOT_DIR)
        reject = TRUE;
    if (TestCreateDir(s_pszDir, &dialogid) && !reject) {
        if (s_pszDir[length - 1] != '\\') {
            s_pszDir[length] = '\\';
            s_pszDir[length + 1] = 0;
        }
        return TRUE;
    }
    ErrorDialog(dialogid, s_pszDir, FALSE, GetLastError(), __FILE__, __LINE__);
    SetActiveWindow(GetParent(edit));
    SetFocus(edit);
    ResetDirEdit(edit);
    return FALSE;
}

// Whether `path` can be an install directory: not the CD root, at most 200 characters, and either
// a directory already or creatable. The missing levels are created and removed again. A level that
// exists as a file sets *dialogid to IDD_FOLDERISFILE. 1.00 INSTALL: 00417350
static BOOL TestCreateDir(LPCSTR path, WORD *dialogid) {
    char work[MAX_PATH];
    char cdroot[MAX_PATH];

    GetSetupDir(cdroot, MAX_PATH, TRUE);
    if (strlen(path) == strlen(cdroot) && !lstrcmpiA(path, cdroot))
        return FALSE;
    if (strlen(path) > 200)
        return FALSE;
    if (IsDirectory(path))
        return TRUE;
    strcpy(work, path);
    unsigned missing = 1;
    *dialogid = IDD_BADFOLDER;
    LPSTR slash = strrchr(work, '\\');
    for (;;) {
        if (!slash)
            return FALSE;
        *slash = 0;
        if (IsDirectory(work))
            break;
        missing++;
        slash = strrchr(work, '\\');
    }
    BOOL result = TRUE;
    unsigned created = 0;
    if (missing) {
        while (created < missing) {
            work[strlen(work)] = '\\';
            if (!CreateDirectoryA(work, NULL)) {
                if (GetLastError() != ERROR_ALREADY_EXISTS) {
                    result = FALSE;
                    break;
                }
                if (CanOpenFile(work)) {
                    *dialogid = IDD_FOLDERISFILE;
                    result = FALSE;
                    break;
                }
            }
            created++;
        }
        while (created && RemoveDirectoryA(work) && (slash = strrchr(work, '\\')) != NULL) {
            created--;
            *slash = 0;
        }
    }
    return result;
}

// The number of backslashes in `path`, less one when it does not end in one. 1.00 INSTALL: 00417520
static int CountPathDepth(LPCSTR path) {
    int count = 0;
    while (*path) {
        path = strchr(path, '\\');
        if (!path)
            return count;
        path++;
        count++;
    }
    return count - 1;
}

static INT_PTR CALLBACK ChooseDirDlgProc(HWND dialog, UINT message, WPARAM wparam, LPARAM lparam);





































// The install directory dialog: `initial` in the edit, the result in `path` (at most pathsize - 1
// characters, without trailing slashes). Returns the dialog's result, nonzero for OK.
// 1.00 INSTALL: 004169a0
INT_PTR ChooseDirectory(LPSTR path, int pathsize, LPCSTR initial) {
    lstrcpyA(s_szInitialDir, initial);
    s_nDirSize = pathsize;
    s_pszDir = path;
    g_szCreatedDir[0] = 0;
    INT_PTR result = DialogBoxParamA(g_hInstance, MAKEINTRESOURCEA(IDD_CHOOSEDIR), g_hWndSetup, ChooseDirDlgProc, 0);
    if (result == -1)
        ErrorDialog(IDD_ERRORMSG, NULL, TRUE, GetLastError(), __FILE__, __LINE__);
    if (g_szCreatedDir[0]) {
        lstrcatA(g_szCreatedDir, "\\");
        RemoveDirectoryA(g_szCreatedDir);
    }
    if (result) {
        // Bug kept: no lower bound; an empty or all-slash path is walked off its start.
        for (LPSTR last = path + strlen(path) - 1; *last == '\\' || *last == '/'; last--)
            *last = 0;
    }
    return result;
}

// 1.00 INSTALL: 00416a70
static INT_PTR CALLBACK ChooseDirDlgProc(HWND dialog, UINT message, WPARAM wparam, LPARAM lparam) {
    switch (message) {
    case WM_NOTIFY:
        return TreeViewNotify(dialog, WM_NOTIFY, wparam, lparam);
    case WM_INITDIALOG:
        InitChooseDirDlg(dialog);
        return TRUE;
    case WM_COMMAND:
        if (LOWORD(wparam) == IDOK) {
            if (ValidateInstallDir(GetDlgItem(dialog, IDC_DIR_EDIT))) {
                EndDialog(dialog, TRUE);
                return TRUE;
            }
        } else if (LOWORD(wparam) == IDCANCEL) {
            EndDialog(dialog, FALSE);
            return TRUE;
        }
        return TRUE;
    }
    return FALSE;
}

// The progress dialog's window while it is up, else NULL. 1.00 INSTALL: 00417550
HWND GetProgressDialog() {
    return s_hProgressDlg;
}

// 1.00 INSTALL: 00417560
BOOL IsInstallAborted() {
    return s_bAbort;
}

// Asks the install to stop, while one may be stopped. 1.00 INSTALL: 00417570
void RequestInstallAbort() {
    if (s_bAbortAllowed)
        s_bAbort = TRUE;
}

// 1.00 INSTALL: 00417590
void DisableProgressCancel() {
    PostMessageA(s_hProgressDlg, WM_PROGRESS_NOCANCEL, 0, 0);
}

static INT_PTR CALLBACK ProgressDlgProc(HWND dialog, UINT message, WPARAM wparam, LPARAM lparam);

// Runs the install's action list under the progress dialog, then reports: "Installation aborted.",
// "Installation Successful." or, when errors were logged, the log in the warning dialog. Nothing
// when the user cancelled. 1.00 INSTALL: 004175b0
INT_PTR RunInstallDialog(CUndo *actions) {
    char header[0x1000];
    char text[0x1000];
    INT_PTR result = 0;

    s_bAbort = FALSE;
    s_bAbortAllowed = TRUE;
    g_dwMissingRetries = 0;
    if (!GetLogCreatedText(header, sizeof(header)))
        header[0] = 0;
    LogClear();
    LogAppend(header);
    LogSetEmpty();
    if (actions->CheckSpace(1)) {
        s_pInstallList = actions;
        s_dwTotalBytes = actions->GetSpace();
        s_nTotalStep = (s_dwTotalBytes >> 6) + 1;
        s_nTotalDone = 0;
        result = DialogBoxParamA(g_hInstance, MAKEINTRESOURCEA(IDD_PROGRESS), g_hWndSetup, ProgressDlgProc, 0);
        s_pInstallList = NULL;
        s_hProgressDlg = NULL;
    }
    if (!IsInstallAborted()) {
        if (!result) {
            LoadStr(IDS_ABORTED, text, sizeof(text));
            LogWrite(text, 0);
        } else if (LogIsEmpty()) {
            LoadStr(IDS_INSTALL_OK, text, sizeof(text));
            LogWrite(text, 0);
        } else {
            LPSTR log = LogCopyText();
            ShowLogDialog(g_hWndSetup, IDD_LOGWARNING, log);
            LogFreeText(log);
        }
        SaveLogFile();
    }
    s_bAbortAllowed = FALSE;
    s_bAbort = FALSE;
    return result;
}

static void __cdecl InstallThread(void *);

// 1.00 INSTALL: 00417710
static INT_PTR CALLBACK ProgressDlgProc(HWND dialog, UINT message, WPARAM wparam, LPARAM) {
    switch (message) {
    case WM_PROGRESS_DONE:
        EndDialog(dialog, TRUE);
        s_bProgressShown = FALSE;
        return TRUE;
    case WM_INITDIALOG:
        CenterWindow(dialog, g_hWndSetup);
        s_hProgressDlg = dialog;
        s_hTotalBar = GetDlgItem(dialog, IDC_PROGRESS_TOTAL);
        s_hFileBar = GetDlgItem(dialog, IDC_PROGRESS_FILE);
        s_bAbort = FALSE;
        s_bProgressShown = TRUE;
        s_hInstallThread = _beginthread(InstallThread, 0, NULL);
        return s_hInstallThread != (uintptr_t)-1;
    case WM_COMMAND:
        if (LOWORD(wparam) == IDCANCEL) {
            RequestInstallAbort();
            return TRUE;
        }
        break;
    case WM_PROGRESS_FAILED:
        if (IsInstallAborted())
            MsgBoxIds(IDS_ABORTED, IDS_ABORTED_TITLE, NULL);
        EndDialog(dialog, FALSE);
        s_bProgressShown = FALSE;
        return TRUE;
    case WM_PROGRESS_NOCANCEL:
        EnableWindow(GetDlgItem(dialog, IDCANCEL), FALSE);
        return TRUE;
    }
    if (!s_uProgressAutoPlayMsg)
        s_uProgressAutoPlayMsg = RegisterWindowMessageA("QueryCancelAutoPlay");
    if (message == s_uProgressAutoPlayMsg) {
        SetWindowLongA(dialog, DWL_MSGRESULT, TRUE);
        // Bug kept: the main window has no window extra bytes, so this call fails.
        SetWindowLongA(g_hWndSetup, 0, TRUE);
        return TRUE;
    }
    return FALSE;
}

// The worker: runs the actions until they are done or the user cancels; after a failure or a
// cancel it undoes them all. 1.00 INSTALL: 00417890
static void __cdecl InstallThread(void *) {
    int result;

    GemInstallExceptionFilter();
    PostMessageA(s_hTotalBar, PBM_SETRANGE, 0, MAKELPARAM(0, 64));
    PostMessageA(s_hTotalBar, PBM_SETPOS, 0, 0);
    if (!IsInstallAborted()) {
        do
            result = s_pInstallList->RedoNext();
        while (result == 2 && !IsInstallAborted());
    }
    // Bug kept: cancelled before the first action, `result` is read uninitialised.
    if (!IsInstallAborted() && result != 1) {
        PostMessageA(s_hProgressDlg, WM_PROGRESS_DONE, 0, 0);
        return;
    }
    while (s_pInstallList->UndoNext())
        ;
    PostMessageA(s_hProgressDlg, WM_PROGRESS_FAILED, 0, 0);
}

// 1.00 INSTALL: 00417950
BOOL IsProgressShown() {
    return s_bProgressShown;
}

// Starts the file bar for `name` (NULL: "Adding shortcuts..."), cut at 50 characters.
// 1.00 INSTALL: 00417960
void ProgressBeginFile(LPCSTR name, DWORD bytes) {
    char display[0x1000];
    char text[0x1000];

    if (!s_bProgressShown)
        return;
    if (!name) {
        LoadStr(IDS_ADDING_LINKS, text, sizeof(text));
        name = text;
    }
    lstrcpynA(display, name, 0x33);
    lstrcpyA(display + 0x32, "...");
    SetDlgItemTextA(s_hProgressDlg, IDC_PROGRESS_TASK, display);
    PostMessageA(s_hFileBar, PBM_SETRANGE, 0, MAKELPARAM(0, 64));
    PostMessageA(s_hFileBar, PBM_SETPOS, 0, 0);
    s_nFileDone = 0;
    s_nFileStep = (bytes >> 6) + 1;
}

// Moves both bars on by `bytes`. 1.00 INSTALL: 00417a30
void ProgressAdvance(int bytes) {
    if (!s_bProgressShown)
        return;
    s_nTotalDone += bytes;
    if (s_nTotalDone >= s_nTotalStep) {
        PostMessageA(s_hTotalBar, PBM_DELTAPOS, s_nTotalDone / s_nTotalStep, 0);
        s_nTotalDone %= s_nTotalStep;
    }
    s_nFileDone += bytes;
    if (s_nFileDone >= s_nFileStep) {
        PostMessageA(s_hFileBar, PBM_DELTAPOS, s_nFileDone / s_nFileStep, 0);
        s_nFileDone %= s_nFileStep;
    }
}

// WM_PAINT: copies the back buffer. The message loop calls it directly too. 1.00 INSTALL: 00417ad0
static void STORMAPI OnPaint(SMSGINFO *params) {
    PAINTSTRUCT paint;
    if (!g_BackBuffer.m_hBitmap || !g_BackBuffer.m_hDC)
        return;
    BeginPaint(params->window, &paint);
    HPALETTE oldpalette = pal_select(paint.hdc);
    BitBlt(paint.hdc, paint.rcPaint.left, paint.rcPaint.top, paint.rcPaint.right - paint.rcPaint.left,
           paint.rcPaint.bottom - paint.rcPaint.top, g_BackBuffer.m_hDC, paint.rcPaint.left, paint.rcPaint.top, SRCCOPY);
    pal_unselect(paint.hdc, oldpalette);
    EndPaint(params->window, &paint);
}

LRESULT CALLBACK MainWndProc(HWND window, UINT message, WPARAM wparam, LPARAM lparam);
static void STORMAPI OnPaletteChanged(SMSGINFO *params);
static void STORMAPI OnQueryNewPalette(SMSGINFO *params);
static void STORMAPI OnGetMinMaxInfo(SMSGINFO *params);
static void STORMAPI OnDestroy(SMSGINFO *params);
static void STORMAPI OnTimer(SMSGINFO *params);
static void STORMAPI OnMouseMove(SMSGINFO *params);
static void STORMAPI OnLButtonDown(SMSGINFO *params);
static void STORMAPI OnLButtonUp(SMSGINFO *params);
static void STORMAPI OnKeyUp(SMSGINFO *params);
static void STORMAPI OnKeyDown(SMSGINFO *params);
static void STORMAPI OnRefresh(SMSGINFO *params);
static void STORMAPI OnEraseBkgnd(SMSGINFO *params);

// Registers the class, creates the window centred at the current screen's size, creates the back
// buffer and hooks the messages. 1.00 INSTALL: 00417b60
static BOOL CreateMainWindow(int show) {
    static const char s_szClassName[] = "DiabloIISetup";            // 1.00 INSTALL: 0043f868
    WNDCLASSEXA wndclass;
    RECT rect;

    memset(&wndclass, 0, sizeof(wndclass));
    wndclass.cbSize = sizeof(wndclass);
    wndclass.style = CS_HREDRAW | CS_VREDRAW;
    wndclass.lpfnWndProc = MainWndProc;
    wndclass.hInstance = g_hInstance;
    wndclass.hIcon = LoadIconA(g_hInstance, MAKEINTRESOURCEA(IDI_SETUP));
    wndclass.hCursor = LoadCursorA(NULL, IDC_ARROW);
    wndclass.lpszMenuName = NULL;
    wndclass.lpszClassName = s_szClassName;
    wndclass.hIconSm = (HICON)LoadImageA(g_hInstance, MAKEINTRESOURCEA(IDI_SETUP), IMAGE_ICON, 16, 16, 0);
    if (!RegisterClassExA(&wndclass))
        FatalError("RegisterClassEx");
    if (!GetBitmapInfo(g_ScreenStack.top()->m_pScreen->m_pszBackground, &g_nScreenWidth, &g_nScreenHeight, 0)) {
        MsgBoxIds(IDS_ERROR, IDS_LOAD_FAILED, NULL);
        return FALSE;
    }
    rect.left = GetSystemMetrics(SM_CXSCREEN) / 2 - g_nScreenWidth / 2;
    rect.top = GetSystemMetrics(SM_CYSCREEN) / 2 - g_nScreenHeight / 2;
    rect.right = g_nScreenWidth + rect.left;
    rect.bottom = g_nScreenHeight + rect.top;
    AdjustWindowRect(&rect, WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX, FALSE);
    g_hWndSetup = CreateWindowExA(0, s_szClassName, g_szTitle, WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX, rect.left, rect.top,
                                  rect.right - rect.left, rect.bottom - rect.top, NULL, NULL, g_hInstance, NULL);
    if (!g_hWndSetup)
        FatalError("CreateWindow");
    pal_create();
    if (!LoadBitmapDib(&g_BackBuffer, g_ScreenStack.top()->m_pScreen->m_pszBackground, 1)) {
        MsgBoxIds(IDS_ERROR, IDS_LOAD_FAILED, NULL);
        return FALSE;
    }
    SMsgRegisterMessage(g_hWndSetup, WM_GETMINMAXINFO, OnGetMinMaxInfo);
    SMsgRegisterMessage(g_hWndSetup, WM_DESTROY, OnDestroy);
    SMsgRegisterMessage(g_hWndSetup, WM_TIMER, OnTimer);
    SMsgRegisterMessage(g_hWndSetup, WM_ERASEBKGND, OnEraseBkgnd);
    SMsgRegisterMessage(g_hWndSetup, WM_PALETTECHANGED, OnPaletteChanged);
    SMsgRegisterMessage(g_hWndSetup, WM_QUERYNEWPALETTE, OnQueryNewPalette);
    SMsgRegisterMessage(g_hWndSetup, WM_PAINT, OnPaint);
    SMsgRegisterMessage(g_hWndSetup, WM_MOUSEMOVE, OnMouseMove);
    SMsgRegisterMessage(g_hWndSetup, WM_LBUTTONDOWN, OnLButtonDown);
    SMsgRegisterMessage(g_hWndSetup, WM_LBUTTONUP, OnLButtonUp);
    SMsgRegisterMessage(g_hWndSetup, WM_KEYUP, OnKeyUp);
    SMsgRegisterMessage(g_hWndSetup, WM_KEYDOWN, OnKeyDown);
    UINT refresh = RegisterWindowMessageA("BLIZZARD_INSTALLER_REFRESH");
    if (refresh)
        SMsgRegisterMessage(g_hWndSetup, refresh, OnRefresh);
    ShowWindow(g_hWndSetup, show);
    return TRUE;
}

// 1.00 INSTALL: 00417e70
static void STORMAPI OnPaletteChanged(SMSGINFO *params) {
    if ((HWND)params->wparam == params->window)
        return;
    pal_realize(params->window);
    InvalidateRect(params->window, NULL, FALSE);
}

// 1.00 INSTALL: 00417ea0
static void STORMAPI OnQueryNewPalette(SMSGINFO *params) {
    pal_realize(params->window);
    InvalidateRect(params->window, NULL, FALSE);
    params->useresult = TRUE;
    params->result = TRUE;
}

// The window cannot be resized: every size is the screen's. 1.00 INSTALL: 00417ed0
static void STORMAPI OnGetMinMaxInfo(SMSGINFO *params) {
    RECT rect;
    rect.left = 0;
    rect.top = 0;
    rect.right = g_nScreenWidth;
    rect.bottom = g_nScreenHeight;
    AdjustWindowRect(&rect, WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX, FALSE);
    int width = rect.right - rect.left;
    int height = rect.bottom - rect.top;
    MINMAXINFO *info = (MINMAXINFO *)params->lparam;
    info->ptMaxSize.x = width;
    info->ptMaxSize.y = height;
    info->ptMinTrackSize.x = width;
    info->ptMinTrackSize.y = height;
    info->ptMaxTrackSize.x = width;
    info->ptMaxTrackSize.y = height;
    params->useresult = TRUE;
    params->result = 0;
}

// 1.00 INSTALL: 00417f50
static void STORMAPI OnDestroy(SMSGINFO *params) {
    PostQuitMessage(0);
    FreeDib(&g_BackBuffer);
    PalDelete();
    g_hWndSetup = NULL;
    params->useresult = TRUE;
    params->result = 0;
}

// Timer 1 polls the launched program, timer 2 repaints. 1.00 INSTALL: 00417f90
static void STORMAPI OnTimer(SMSGINFO *params) {
    if (params->window != g_hWndSetup)
        return;
    switch (params->wparam) {
    case 1:
        PollExec();
        break;
    case 2:
        InvalidateRect(g_hWndSetup, NULL, FALSE);
        break;
    }
}

// The mouse and key handlers act only on the active main window while no launched program runs.
// 1.00 INSTALL: 00417fc0
static void STORMAPI OnMouseMove(SMSGINFO *params) {
    if (params->window == g_hWndSetup && !PollExec() && g_hWndSetup == GetActiveWindow())
        g_ScreenStack.track(LOWORD(params->lparam), HIWORD(params->lparam), params->wparam != 0);
}

// 1.00 INSTALL: 00418020
static void STORMAPI OnLButtonDown(SMSGINFO *params) {
    if (params->window == g_hWndSetup && !PollExec() && g_hWndSetup == GetActiveWindow())
        g_ScreenStack.mouseDown(LOWORD(params->lparam), HIWORD(params->lparam));
}

// 1.00 INSTALL: 00418070
static void STORMAPI OnLButtonUp(SMSGINFO *params) {
    if (params->window == g_hWndSetup && !PollExec() && g_hWndSetup == GetActiveWindow())
        g_ScreenStack.mouseUp(LOWORD(params->lparam), HIWORD(params->lparam));
}

// 1.00 INSTALL: 004180c0
static void STORMAPI OnKeyUp(SMSGINFO *params) {
    if (params->window == g_hWndSetup && !PollExec() && g_hWndSetup == GetActiveWindow())
        g_ScreenStack.keyUp((int)params->wparam);
}

// 1.00 INSTALL: 00418100
static void STORMAPI OnKeyDown(SMSGINFO *params) {
    if (params->window == g_hWndSetup && !PollExec() && g_hWndSetup == GetActiveWindow())
        g_ScreenStack.keyDown((int)params->wparam);
}

// BLIZZARD_INSTALLER_REFRESH: rebuilds and redraws the screen. 1.00 INSTALL: 00418140
static void STORMAPI OnRefresh(SMSGINFO *) {
    if (g_ScreenStack.build())
        g_ScreenStack.realize(NULL);
}

// 1.00 INSTALL: 00418160
static void STORMAPI OnEraseBkgnd(SMSGINFO *params) {
    params->useresult = TRUE;
    params->result = TRUE;
}

// 1.00 INSTALL: 00418180
LRESULT CALLBACK MainWndProc(HWND window, UINT message, WPARAM wparam, LPARAM lparam) {
    BOOL useresult = FALSE;
    LRESULT result = 0;
    if (SMsgDispatchMessage(window, message, wparam, lparam, &useresult, &result) && useresult)
        return result;
    return DefWindowProcA(window, message, wparam, lparam);
}

// Whether the disc a volume tag ("Install_260") names is the one in the drive. 1.00 INSTALL: 004181f0
DWORD IsVolumeInDrive(LPCSTR volume) {
    long number = 0;
    sscanf(volume, "%[^_]_%ld", s_szVolumeName, &number);
    if (strstr(s_szVolumeName, "Install"))
        return s_nInstallDiscIn;
    if (strstr(s_szVolumeName, "Play"))
        return s_nPlayDiscIn;
    return strstr(s_szVolumeName, "Cinematics") ? s_nCinematicsDiscIn : 0;
}

// 1.00 INSTALL: 00418270
void SetArchiveCloseAllowed(BOOL allowed) {
    s_bArchiveCloseAllowed = allowed;
}

// 1.00 INSTALL: 00418280 (not a Ghidra function: inside the 0x418270 row)
void CloseSetupArchiveIfAllowed() {
    if (g_hSetupArchive && s_bArchiveCloseAllowed) {
        SFileCloseArchive(g_hSetupArchive);
        g_hSetupArchive = NULL;
    }
}

// 1.00 INSTALL: 004182b0
void CloseSetupArchive() {
    if (g_hSetupArchive) {
        SFileCloseArchive(g_hSetupArchive);
        g_hSetupArchive = NULL;
    }
}

// Startup: the insert-disc texts for the Install disc, then the archive. 1.00 INSTALL: 004182d0
static void InitSetupArchive() {
    s_nDisc = 0;
    LoadStr(IDS_DISC_INSTALL, s_szStartupDiscName, MAX_PATH);
    LoadStr(IDS_INSERT_CD, s_szStartupInsertTitle, MAX_PATH);
    LoadStr(IDS_INSERT_DISC, s_szInsertFormat, MAX_PATH);
    sprintf(s_szStartupInsertText, s_szInsertFormat, s_szStartupDiscName);
    FindSetupArchive();
}

// Cuts one trailing backslash. 1.00 INSTALL: 00418340
static void StripTrailingSlash(LPSTR path, int) {
    DWORD length = SStrLen(path);
    if (length && path[length - 1] == '\\')
        path[length - 1] = 0;
}

// Opens `filename` as an MPQ when the file exists. A file that is not an archive is fatal.
// 1.00 INSTALL: 00418360
static BOOL OpenArchive(LPCSTR filename, HANDLE *archive) {
    *archive = NULL;
    if (GetFileAttributesA(filename) != INVALID_FILE_ATTRIBUTES) {
        if (SFileOpenArchive(filename, 0, 0, archive))
            return TRUE;
        if (SErrGetLastError() == STORM_ERROR_NOT_ARCHIVE)
            FatalErrorId(IDS_CORRUPT);
    }
    return FALSE;
}

// The Install disc: setup.mpq opens and d2data.mpq is there. 1.00 INSTALL: 004183c0
static BOOL TryInstallDisc(LPCSTR dir) {
    char archivename[MAX_PATH];
    char datafile[MAX_PATH];

    SStrPrintf(archivename, MAX_PATH, "%s\\%s", dir, "setup.mpq");
    if (!OpenArchive(archivename, &g_hSetupArchive))
        return FALSE;
    SStrPrintf(datafile, MAX_PATH, "%s\\%s", dir, "d2data.mpq");
    if (GetFileAttributesA(datafile) == INVALID_FILE_ATTRIBUTES)
        CloseSetupArchive();
    else
        s_nDisc = DISC_INSTALL;
    if (g_hSetupArchive)
        s_nInstallDiscIn = 1;
    return g_hSetupArchive != NULL;
}

// The Play disc: PlayD2.mpq opens and d2music.mpq is there. 1.00 INSTALL: 00418470
static BOOL TryPlayDisc(LPCSTR dir) {
    char archivename[MAX_PATH];
    char datafile[MAX_PATH];

    SStrPrintf(archivename, MAX_PATH, "%s\\%s", dir, "PlayD2.mpq");
    if (!OpenArchive(archivename, &g_hSetupArchive))
        return FALSE;
    SStrPrintf(datafile, MAX_PATH, "%s\\%s", dir, "d2music.mpq");
    if (GetFileAttributesA(datafile) == INVALID_FILE_ATTRIBUTES)
        CloseSetupArchive();
    else
        s_nDisc = DISC_PLAY;
    if (g_hSetupArchive)
        s_nPlayDiscIn = 1;
    return g_hSetupArchive != NULL;
}

// The Cinematics disc: PlayD2.mpq opens and d2video.mpq is there. 1.00 INSTALL: 00418520
static BOOL TryCinematicsDisc(LPCSTR dir) {
    char archivename[MAX_PATH];
    char datafile[MAX_PATH];

    SStrPrintf(archivename, MAX_PATH, "%s\\%s", dir, "PlayD2.mpq");
    if (!OpenArchive(archivename, &g_hSetupArchive))
        return FALSE;
    SStrPrintf(datafile, MAX_PATH, "%s\\%s", dir, "d2video.mpq");
    if (GetFileAttributesA(datafile) == INVALID_FILE_ATTRIBUTES)
        CloseSetupArchive();
    else
        s_nDisc = DISC_PLAY; // Bug kept: the Cinematics disc is recorded as the Play disc.
    if (g_hSetupArchive)
        s_nCinematicsDiscIn = 1;
    return g_hSetupArchive != NULL;
}

// Tries the discs in `dir`, only the recorded one once a disc has been found. 1.00 INSTALL: 004185d0
static BOOL TryDiscs(LPCSTR dir) {
    if (g_hSetupArchive)
        return FALSE;
    if (!s_nDisc || s_nDisc == DISC_INSTALL) {
        if (TryInstallDisc(dir))
            return TRUE;
        if (g_hSetupArchive)
            return FALSE;
    }
    if (!s_nDisc || s_nDisc == DISC_PLAY) {
        if (TryPlayDisc(dir))
            return TRUE;
        if (g_hSetupArchive)
            return FALSE;
    }
    if ((!s_nDisc || s_nDisc == DISC_CINEMATICS) && TryCinematicsDisc(dir))
        return TRUE;
    return FALSE;
}

// Opens the setup archive from the CD root (or the exe's directory), asking for the disc until it is
// found or the user cancels. 1.00 INSTALL: 00418660
void FindSetupArchive() {
    char dir[MAX_PATH];

    if (g_hSetupArchive)
        return;
    do {
        do {
            dir[0] = 0;
            if (GetSetupDir(dir, MAX_PATH, FALSE))
                SStrPack(dir, "\\Install.exe", 0x7fffffff);
            if (!dir[0]) {
                if (!GetModuleFileNameA(g_hInstance, dir, MAX_PATH))
                    FatalErrorId(IDS_NO_ARCHIVE);
                dir[MAX_PATH - 1] = 0;
                StripTrailingSlash(dir, MAX_PATH);
            }
            LPSTR slash = SStrChrR(dir, '\\');
            if (slash)
                *slash = 0;
            if (TryDiscs(dir))
                return;
        } while (g_hSetupArchive);
    } while (PromptForDisc(s_nDisc ? s_nDisc : DISC_INSTALL));
}

// Records the disc of a volume tag as the one in the drive. 1.00 INSTALL: 00418750
void SetCurrentVolume(LPCSTR volume) {
    char discname[MAX_PATH];
    long number = 0;

    LoadStr(IDS_DISC_INSTALL, discname, MAX_PATH);
    sscanf(volume, "%[^_]_%ld", s_szVolumeName, &number);
    sprintf(s_szInsertText, s_szInsertFormat, s_szVolumeName);
    s_nInstallDiscIn = 0;
    s_nPlayDiscIn = 0;
    s_nCinematicsDiscIn = 0;
    if (strstr(s_szVolumeName, "Install"))
        s_nInstallDiscIn = DISC_INSTALL;
    else if (strstr(s_szVolumeName, "Play"))
        s_nPlayDiscIn = DISC_PLAY;
    if (strstr(s_szVolumeName, "Cinematics"))
        s_nCinematicsDiscIn = DISC_CINEMATICS;
}

// Asks for the disc of a volume tag; FALSE when the user cancels. 1.00 INSTALL: 00418820
BOOL PromptForVolume(LPCSTR volume) {
    long number = 0;
    int disc = 0;

    sscanf(volume, "%[^_]_%ld", s_szVolumeName, &number);
    if (strstr(s_szVolumeName, "Install"))
        disc = DISC_INSTALL;
    else if (strstr(s_szVolumeName, "Play"))
        disc = DISC_PLAY;
    if (strstr(s_szVolumeName, "Cinematics"))
        disc = DISC_CINEMATICS;
    return PromptForDisc(disc);
}

// The Insert Disc dialog for `disc`; the setup archive is closed first. TRUE for OK.
// 1.00 INSTALL: 004188a0
static BOOL PromptForDisc(int disc) {
    strcpy(s_szInsertTitle, "");
    strcpy(s_szInsertText, "");
    strcpy(s_szInsertUnused, "");
    strcpy(s_szInsertFormat, "");
    LoadStr(IDS_INSERT_DISC, s_szInsertFormat, sizeof(s_szInsertFormat));
    LoadStr(IDS_INSERT_CD, s_szInsertTitle, sizeof(s_szInsertTitle));
    switch (disc) {
    case DISC_INSTALL:
        LoadStr(IDS_DISC_INSTALL, s_szVolumeName, sizeof(s_szVolumeName));
        break;
    case DISC_PLAY:
        LoadStr(IDS_DISC_PLAY, s_szVolumeName, sizeof(s_szVolumeName));
        break;
    case DISC_CINEMATICS:
        LoadStr(IDS_DISC_CINEMATICS, s_szVolumeName, sizeof(s_szVolumeName));
        break;
    }
    sprintf(s_szInsertText, s_szInsertFormat, s_szVolumeName);
    CloseSetupArchive();
    HWND parent = GetProgressDialog();
    if (!parent)
        parent = g_hWndSetup;
    return DialogBoxParamA(g_hInstance, MAKEINTRESOURCEA(IDD_INSERTDISC), parent, InsertDiscDlgProc, 0) == IDOK;
}

// 1.00 INSTALL: 00418a00
static INT_PTR CALLBACK InsertDiscDlgProc(HWND dialog, UINT message, WPARAM wparam, LPARAM) {
    switch (message) {
    case WM_INITDIALOG:
        SetWindowTextA(GetDlgItem(dialog, IDC_INSERTDISC_TEXT), s_szInsertText);
        return TRUE;
    case WM_COMMAND:
        EndDialog(dialog, LOWORD(wparam));
        break;
    default:
        if (!s_uDiscAutoPlayMsg)
            s_uDiscAutoPlayMsg = RegisterWindowMessageA("QueryCancelAutoPlay");
        if (message == s_uDiscAutoPlayMsg) {
            SetWindowLongA(dialog, DWL_MSGRESULT, TRUE);
            SetWindowLongA(g_hWndSetup, 0, TRUE); // Bug kept: as in ProgressDlgProc
            return TRUE;
        }
        break;
    }
    return FALSE;
}

// A zeroed block from the shell allocator. 1.00 INSTALL: 00418aa0
static LPITEMIDLIST Create(UINT size) {
    LPMALLOC malloc;
    if (FAILED(SHGetMalloc(&malloc)))
        return NULL;
    LPITEMIDLIST pidl = (LPITEMIDLIST)malloc->Alloc(size);
    if (pidl)
        memset(pidl, 0, size);
    if (malloc)
        malloc->Release();
    return pidl;
}

// pidl1 followed by pidl2 (pidl1 may be NULL). 1.00 INSTALL: 00418b00
static LPITEMIDLIST ConcatPidls(LPCITEMIDLIST pidl1, LPCITEMIDLIST pidl2) {
    UINT size1 = pidl1 ? GetSize(pidl1) - sizeof(pidl1->mkid.cb) : 0;
    UINT size2 = GetSize(pidl2);
    LPITEMIDLIST pidl = Create(size1 + size2);
    if (pidl) {
        if (pidl1)
            memcpy(pidl, pidl1, size1);
        memcpy((LPBYTE)pidl + size1, pidl2, size2);
    }
    return pidl;
}

// The size of an ID list with its terminator. 1.00 INSTALL: 00418b70
static UINT GetSize(LPCITEMIDLIST pidl) {
    UINT size = 0;
    if (pidl) {
        size = sizeof(pidl->mkid.cb);
        while (pidl->mkid.cb) {
            size += pidl->mkid.cb;
            pidl = Next(pidl);
        }
    }
    return size;
}

// 1.00 INSTALL: 00418bb0
static LPITEMIDLIST Next(LPCITEMIDLIST pidl) {
    return (LPITEMIDLIST)((LPBYTE)pidl + pidl->mkid.cb);
}

// A copy of the first item of `pidl`. Bug kept: the size it copies counts the item's own length
// field twice, and no terminator is written. 1.00 INSTALL: 00418bc0
static LPITEMIDLIST CopyITEMID(LPMALLOC malloc, LPITEMIDLIST pidl) {
    LPITEMIDLIST copy = (LPITEMIDLIST)malloc->Alloc(pidl->mkid.cb + sizeof(pidl->mkid.cb));
    memcpy(copy, pidl, pidl->mkid.cb + sizeof(pidl->mkid.cb));
    return copy;
}

// The display name of `pidl` in `folder`. 1.00 INSTALL: 00418c00
static BOOL GetName(LPSHELLFOLDER folder, LPITEMIDLIST pidl, DWORD flags, LPSTR name, int namesize) {
    STRRET str;
    if (folder->GetDisplayNameOf(pidl, flags, &str) != NOERROR)
        return FALSE;
    switch (str.uType) {
    case STRRET_WSTR:
        WideCharToMultiByte(CP_ACP, 0, str.pOleStr, -1, name, namesize, NULL, NULL);
        break;
    case STRRET_OFFSET:
        lstrcpyA(name, (LPCSTR)pidl + str.uOffset);
        break;
    case STRRET_CSTR:
        lstrcpyA(name, str.cStr);
        break;
    default:
        return FALSE;
    }
    return TRUE;
}

// 1.00 INSTALL: 00418cd0
static void Shutdown() {
    StopWave();
    ShutdownSymbols();
    CloseSetupArchive();
    g_ScreenStack.destroy();
    RCFreeAll();
    GemShutdown();
    SMsgDestroy();
    SRgnDestroy();
    SEvtDestroy();
    SFileDestroy();
    SErrDestroy();
}

static BOOL IsAlreadyRunning();
static void InitInstaller();
static int LoadSetupScript();
static int MessageLoop();
static BOOL ParseCommandLine();

// 1.00 INSTALL: 00418d10
int WINAPI WinMain(HINSTANCE instance, HINSTANCE, LPSTR, int show) {
    char screen[0x1000];

    g_hInstance = instance;
    try {
        HANDLE event = CreateEventA(NULL, FALSE, FALSE, "DIABLO_II_INSTALLER_OK");
        if (GetLastError() == ERROR_ALREADY_EXISTS)
            return 0;
        CloseHandle(event);
        event = CreateEventA(NULL, FALSE, FALSE, "DIABLO_II_OK");
        if (GetLastError() == ERROR_ALREADY_EXISTS)
            return 0;
        CloseHandle(event);
        event = CreateEventA(NULL, FALSE, FALSE, "D2_INSTALLER_SPAWNED");
        if (GetLastError() == ERROR_ALREADY_EXISTS)
            CloseHandle(event);
        if (IsAlreadyRunning())
            return 0;
        CreateEventA(NULL, FALSE, FALSE, "DIABLO_II_INSTALLER_OK");
        if (GetLastError() == ERROR_ALREADY_EXISTS)
            return 0;
    } catch (...) {
        _exit(-1);
    }
    if (!ParseCommandLine())
        return 1;
    InitInstaller();
    if (!LoadSetupScript()) {
        CloseInstanceEvent();
        Shutdown();
        return 1;
    }
    LoadStr(IDS_MAIN_SCREEN, screen, sizeof(screen));
    g_ScreenStack.push(screen);
    if (!CreateMainWindow(show)) {
        CloseInstanceEvent();
        SetCursor(s_hArrowCursor);
        Shutdown();
        return 1;
    }
    CloseInstanceEvent();
    g_ScreenStack.load();
    g_ScreenStack.build();
    g_ScreenStack.realize(NULL);
    SetCursor(s_hArrowCursor);
    s_uAutoPlayMsg = RegisterWindowMessageA("QueryCancelAutoPlay");
    CloseSetupArchive();
    SetArchiveCloseAllowed(TRUE);
    int result = MessageLoop();
    try {
        Shutdown();
    } catch (...) {
        _exit(-1);
    }
    exit(result);
}

// Another installer, the game, or the game's window already there. Keeps the instance event open.
// 1.00 INSTALL: 00418f50
static BOOL IsAlreadyRunning() {
    static const char s_szSetupClass[] = "DiabloIISetup";           // 1.00 INSTALL: 0043f878
    static const char s_szGameClass[] = "Diablo II";                // 1.00 INSTALL: 0043f888

    s_hInstanceEvent = CreateEventA(NULL, FALSE, FALSE, "DIABLO_II_INSTALLER_INSTANCE");
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        CloseHandle(s_hInstanceEvent);
        return TRUE;
    }
    if (OpenEventA(EVENT_MODIFY_STATE, TRUE, "DIABLO_II_OK"))
        return TRUE;
    HWND game = FindWindowA(s_szGameClass, NULL);
    if (game) {
        SetForegroundWindow(game);
        SetActiveWindow(game);
        SetFocus(game);
        BringWindowToTop(game);
        ShowWindow(game, SW_SHOWNORMAL);
        return TRUE;
    }
    return FindWindowA(s_szSetupClass, NULL) != NULL;
}

// The title, the cursors, Storm and gem, the working directory and the setup archive.
// 1.00 INSTALL: 00419000
static void InitInstaller() {
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOOPENFILEERRORBOX);
    SFileSetIoErrorMode(0, NULL);
    if (!LoadStringA(g_hInstance, IDS_SETUP_TITLE, g_szTitle, sizeof(g_szTitle)))
        strcpy(g_szTitle, "Setup");
    else
        g_szTitle[sizeof(g_szTitle) - 1] = 0;
    s_hArrowCursor = LoadCursorA(NULL, IDC_ARROW);
    s_hWaitCursor = LoadCursorA(NULL, IDC_APPSTARTING);
    SetCursor(s_hWaitCursor);
    SMemInitialize();
    GemInitialize(0);
    SetCwdToCdRoot();
    InitSetupArchive();
    ProcsShutdown();
    InitSymbols();
}

// 1.00 INSTALL: 004190b0
static void SetCwdToCdRoot() {
    char root[MAX_PATH];
    GetSetupDir(root, MAX_PATH, TRUE);
    SetCurrentDirectoryA(root);
}

// 1.00 INSTALL: 004190e0
static void CloseInstanceEvent() {
    if (s_hInstanceEvent) {
        CloseHandle(s_hInstanceEvent);
        s_hInstanceEvent = NULL;
    }
}

// Reads setupdat\setup.vis. 1.00 INSTALL: 00419100
static int LoadSetupScript() {
    char filename[MAX_PATH];
    LoadStr(IDS_SETUP_VIS, filename, MAX_PATH);
    VScript script(filename);
    return script.Run();
}

// Runs until WM_QUIT and returns its code. WM_PAINT goes straight to OnPaint. 1.00 INSTALL: 00419190
static int MessageLoop() {
    MSG msg;
    SMSGINFO params;
    for (;;) {
        while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT)
                return (int)msg.wParam;
            if (s_uAutoPlayMsg && msg.message == s_uAutoPlayMsg) {
                // Bug kept: the main window has no extra bytes, and the installer quits.
                SetWindowLongA(g_hWndSetup, 0, TRUE);
                return 1;
            }
            if (msg.message == WM_PAINT) {
                memcpy(&params, &msg, sizeof(msg));
                OnPaint(&params);
            } else {
                TranslateMessage(&msg);
                DispatchMessageA(&msg);
            }
        }
        if (s_pfnIdle)
            s_pfnIdle();
        else
            WaitMessage();
    }
}

// The only switch: a command line that starts with <cd>"path" sets the CD root. Without it the CD
// root is the exe's directory. 1.00 INSTALL: 00419260
static BOOL ParseCommandLine() {
    char path[MAX_PATH];

    LPSTR cmdline = GetCommandLineA();
    if (!cmdline)
        return FALSE;
    if (*cmdline && !strncmp(cmdline, "<cd>", 4)) {
        LPCSTR source = cmdline + 4;
        if (*source++ != '"')
            return FALSE;
        // Bug kept: the copy is not bounded by the buffer.
        LPSTR dest = path;
        while (*source && *source != '"')
            *dest++ = *source++;
        *dest = 0;
        SetSetupDir(path);
    }
    if (!GetSetupDir(path, MAX_PATH, FALSE)) {
        GetModuleDir(path, MAX_PATH, TRUE);
        SetSetupDir(path);
    }
    return TRUE;
}
