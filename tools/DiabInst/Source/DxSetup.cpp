// DiabInst DxSetup.cpp (name inferred; nothing in the binary names this unit): the DirectX checks
// and the DirectX 7 setup run from the CD (INSTALL.EXE 0x4159b0-0x415ee8). The unit sits between
// MpqUtil.cpp and InstSys.cpp; its strings ("Service Pack 3", "DirectXSetupA", "dsetup.dll") lie
// between those two units' __FILE__ strings, and its one static (0x01456fcc) between their data.
// It cannot be the head of InstSys.cpp: InstSys.cpp's first attested line is 43, too early for
// these twelve functions, and the 1.07 installer rewrote this code without moving that line.
// It may instead be the tail of MpqUtil.cpp, after line 60; nothing in the binary decides that.
#include "DiabInst.h"



// Dialog templates.
#define IDD_DX_INSTALL          1300    // "Install DirectX 7?": Yes / No, But Continue / Cancel
#define IDD_DX_CONFIRM          1301    // "Are you sure you want to install DirectX 7?"
#define IDD_DX_RESTART          1302    // "Restart Windows?"

// Strings.
#define IDS_DX_TITLE            500     // "DirectX Installation"
#define IDS_DX_COMPLETE         501
#define IDS_DX_FAILED           502
#define IDS_DX_NT_NOT_PREINST   503     // DSETUPERR_NOTPREINSTALLEDONNT
#define IDS_DX_ALREADY          504     // "... already has DirectX 7 or newer."
#define IDS_DX_NT_UNSUPPORTED   505
#define IDS_DX_NT4              506     // "It is not possible to install DirectX on Windows NT version 4.0 ..."
#define IDS_DX_DLL_MISSING      507
#define IDS_DX_DIRECTORY        1102    // "DirectX5": the setup folder on the CD

#define DX_VERSION_REQUIRED     7

// dsetup.h, which the original includes.
#define DSETUP_DDRAWDRV         0x00000008
#define DSETUP_DSOUNDDRV        0x00000010
#define DSETUP_DXCORE           0x00010000
#define DSETUPERR_SUCCESS_RESTART   1
#define DSETUPERR_NOTPREINSTALLEDONNT (-13)
typedef int (WINAPI *DIRECTXSETUPA)(HWND hwnd, LPSTR rootpath, DWORD flags);

static int s_nDirectXChoice;                                        // 1.00 INSTALL: 01456fcc

static INT_PTR CALLBACK DirectXYesNoDlgProc(HWND dialog, UINT message, WPARAM wparam, LPARAM lparam);
static INT_PTR CALLBACK DirectXChoiceDlgProc(HWND dialog, UINT message, WPARAM wparam, LPARAM lparam);

// The installed DirectX version, from the minor product versions of ddraw.dll and dsound.dll and,
// on NT, the version the system carries; 0 when either DLL has no version. 1.00 INSTALL: 004159b0
DWORD GetDirectXVersion(void) {
    DWORD ddrawversion;
    DWORD dsoundversion;

    if (!GetSystemFileVersion("ddraw.dll", &ddrawversion, NULL))
        return 0;
    if (!GetSystemFileVersion("dsound.dll", &dsoundversion, NULL))
        return 0;
    DWORD version = DirectXVersionFromMinor(LOWORD(ddrawversion));
    DWORD dsound = DirectXVersionFromMinor(LOWORD(dsoundversion));
    DWORD ntversion = GetNTDirectXVersion();
    // DirectX 6 ships a DirectX 5 dsound.dll: that pair counts as 6.
    if (!(version == 6 && dsound == 5) && version >= dsound)
        version = dsound;
    if (ntversion <= version)
        ntversion = version;
    return ntversion;
}

// The DirectX version built into Windows NT: 0 on Windows 95/98 and before NT 4, 3 on NT 4 with
// Service Pack 3, 2 on NT 4 otherwise, 7 from NT 5 on. 1.00 INSTALL: 00415a40
DWORD GetNTDirectXVersion(void) {
    OSVERSIONINFOA info;
    memset(&info, 0, sizeof(info));
    info.dwOSVersionInfoSize = sizeof(info);
    if (!GetVersionExA(&info))
        return 0;
    if (info.dwPlatformId != VER_PLATFORM_WIN32_NT)
        return 0;
    if (info.dwMajorVersion < 4)
        return 0;
    if (info.dwMajorVersion == 4)
        return lstrcmpA(info.szCSDVersion, "Service Pack 3") ? 2 : 3;
    return 7;
}

// The product version of `name` in the system directory. 1.00 INSTALL: 00415ad0
BOOL GetSystemFileVersion(LPCSTR name, DWORD *versionms, DWORD *versionls) {
    char directory[MAX_PATH];
    char path[MAX_PATH];
    if (!GetSystemDirectoryA(directory, MAX_PATH))
        return FALSE;
    wsprintfA(path, "%s\\%s", directory, name);
    return GetFileProductVersion(path, versionms, versionls);
}

// The DirectX version a ddraw.dll/dsound.dll minor version number (4.0x) stands for.
// 1.00 INSTALL: 00415b40
DWORD DirectXVersionFromMinor(DWORD minor) {
    switch (minor) {
    case 0:
    case 1:
        return 0;
    case 2:
        return 1;
    case 3:
        return 2;
    case 4:
        return 3;
    case 5:
    case 10:
        return 5;
    case 6:
        return 6;
    default:
        return 7;
    }
}

// TRUE on Windows 95/98. On NT it says why DirectX cannot be installed there and returns FALSE.
// 1.00 INSTALL: 00415bb0
BOOL CheckDirectXOnNT(void) {
    DWORD platform = 0;
    DWORD majorversion = 0;
    DWORD minorversion = 0;
    GetWinVersion(&platform, &majorversion, &minorversion);
    if (platform != VER_PLATFORM_WIN32_NT)
        return TRUE;
    // Bug kept: NT 5 and later get the "Windows NT version 4.0" text too.
    if (majorversion >= 4) {
        MsgBoxIds(IDS_DX_TITLE, IDS_DX_NT4, NULL);
        return FALSE;
    }
    MsgBoxIds(IDS_DX_TITLE, IDS_DX_NT_UNSUPPORTED, NULL);
    return FALSE;
}

// Runs the DirectX setup unless DirectX 7 is there, and says how it went. TRUE when DirectX 7 is
// installed (or was already). 1.00 INSTALL: 00415c30
BOOL InstallDirectX(void) {
    int result;

    if (GetDirectXVersion() >= DX_VERSION_REQUIRED) {
        MsgBoxIds(IDS_DX_TITLE, IDS_DX_ALREADY, NULL);
        return TRUE;
    }
    if (!RunDirectXSetup(&result)) {
        MsgBoxIds(IDS_DX_TITLE, IDS_DX_DLL_MISSING, NULL);
        return FALSE;
    }
    if (result < 0) {
        if (result == DSETUPERR_NOTPREINSTALLEDONNT) {
            MsgBoxIds(IDS_DX_TITLE, IDS_DX_NT_NOT_PREINST, NULL);
            return FALSE;
        }
        MsgBoxIds(IDS_DX_TITLE, IDS_DX_FAILED, NULL);
        return FALSE;
    }
    MsgBoxIds(IDS_DX_TITLE, IDS_DX_COMPLETE, NULL);
    return TRUE;
}

// Calls DirectXSetupA from dsetup.dll in the CD's DirectX folder (a relative path) and stores its
// result (0 when it could not be called). FALSE when the DLL or the export is missing. A result
// that asks for a restart offers one. 1.00 INSTALL: 00415cd0
BOOL RunDirectXSetup(int *result) {
    char dllpath[MAX_PATH];
    char directory[MAX_PATH];
    int setupresult = 0;
    BOOL found = FALSE;

    LoadStr(IDS_DX_DIRECTORY, directory, MAX_PATH);
    lstrcpyA(dllpath, directory);
    AppendPath(dllpath, "dsetup.dll", MAX_PATH);
    HMODULE module = LoadLibraryA(dllpath);
    if (module) {
        DIRECTXSETUPA directxsetup = (DIRECTXSETUPA)(void *)GetProcAddress(module, "DirectXSetupA");
        if (directxsetup) {
            setupresult = directxsetup(g_hWndSetup, directory, DSETUP_DDRAWDRV | DSETUP_DSOUNDDRV | DSETUP_DXCORE);
            found = TRUE;
        }
        FreeLibrary(module);
    }
    if (result)
        *result = setupresult;
    if (setupresult == DSETUPERR_SUCCESS_RESTART)
        AskRestartForDirectX();
    return found;
}

// 1.00 INSTALL: 00415d90
void AskRestartForDirectX(void) {
    if (DialogBoxParamA(g_hInstance, MAKEINTRESOURCEA(IDD_DX_RESTART), g_hWndSetup, DirectXYesNoDlgProc, 0) == IDYES)
        RebootWindows();
}

// Ends the dialog with the button pressed: Cancel, Yes or No. 1.00 INSTALL: 00415dc0
static INT_PTR CALLBACK DirectXYesNoDlgProc(HWND dialog, UINT message, WPARAM wparam, LPARAM) {
    switch (message) {
    case WM_INITDIALOG:
        CenterWindow(dialog, g_hWndSetup);
        return TRUE;

    case WM_COMMAND: {
        int id = LOWORD(wparam);
        if (id == IDCANCEL || (id > IDIGNORE && id <= IDNO)) {
            EndDialog(dialog, id);
            return TRUE;
        }
        break;
    }
    }
    return FALSE;
}

// 1.00 INSTALL: 00415e20
BOOL ConfirmInstallDirectX(void) {
    return DialogBoxParamA(g_hInstance, MAKEINTRESOURCEA(IDD_DX_CONFIRM), g_hWndSetup, DirectXYesNoDlgProc, 0) == IDYES;
}

// IDYES, IDNO (continue without) or IDCANCEL (stop the installation). 1.00 INSTALL: 00415e50
int AskInstallDirectX(void) {
    DialogBoxParamA(g_hInstance, MAKEINTRESOURCEA(IDD_DX_INSTALL), g_hWndSetup, DirectXChoiceDlgProc, 0);
    return s_nDirectXChoice;
}

// Keeps the button pressed in s_nDirectXChoice; Cancel until one is. 1.00 INSTALL: 00415e80
static INT_PTR CALLBACK DirectXChoiceDlgProc(HWND dialog, UINT message, WPARAM wparam, LPARAM) {
    switch (message) {
    case WM_INITDIALOG:
        CenterWindow(dialog, g_hWndSetup);
        s_nDirectXChoice = IDCANCEL;
        return TRUE;

    case WM_COMMAND: {
        int id = LOWORD(wparam);
        if (id == IDCANCEL || (id > IDIGNORE && id <= IDNO)) {
            s_nDirectXChoice = id;
            EndDialog(dialog, TRUE);
            return TRUE;
        }
        break;
    }
    }
    return FALSE;
}
