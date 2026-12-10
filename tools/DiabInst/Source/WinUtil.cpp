// DiabInst WinUtil.cpp: shortcuts, the log date, the string table cache, the message box, window
// centring, reboot, and the folders the installer asks Windows for. 1.00 does not name the unit; the
// name is the StarCraft beta installer's WinUtil.cpp. INSTALL.EXE 0x405030-0x405f8f, between SafeSF.cpp
// and IScript.cpp; its strings start with "Program Files" right after SafeSF.cpp's file name. The
// uninstaller links LoadStr, MsgBoxIds and CenterWindow (byte-identical), an older MsgBoxText on
// MessageBox, and the DelOpt readers, which the installer does not link.
#include <stdio.h>
#include <string.h>
#include <objbase.h>
#include <shlobj.h>
#include "DiabInst.h"



#define STRCACHE_COUNT  0x1000
#define STRCACHE_SIZE   0x1000

static const char *const s_pszProgramFiles = "Program Files";      // 1.00 INSTALL: 0043f3d4

static char s_szModuleDirOverride[MAX_PATH];                       // 1.00 INSTALL: 0044b6c4
static BOOLEAN s_bStrCacheLoaded;                                    // 1.00 INSTALL: 014518cc
static UINT s_aStrCacheIds[STRCACHE_COUNT];                        // 1.00 INSTALL: 0044b7c8
static char s_aStrCache[STRCACHE_COUNT][STRCACHE_SIZE];            // 1.00 INSTALL: 0044f7c8
static UINT s_uQueryCancelAutoPlay;                                // 1.00 INSTALL: 014518d0
static char s_szMsgBoxTitle[0x1000];                               // 1.00 INSTALL: 0144f8cc
static char s_szMsgBoxText[0x1000];                                // 1.00 INSTALL: 014508cc
static char s_szSetupDir[MAX_PATH];                                // 1.00 INSTALL: 0144f7c8

// Shortcut `linkname` to `target` with `arguments`, its icon from `target` and its working
// directory the directory of `target`. A running progress display counts the shortcut with the
// free space of the link's drive. COM is initialised and never uninitialised.
// 1.00 INSTALL: 00405030
BOOL CreateShortcut(LPCSTR linkname, LPCSTR target, LPCSTR arguments) {
    IPersistFile *file = NULL;
    IShellLinkA *link = NULL;
    char workdir[MAX_PATH];
    WCHAR widename[MAX_PATH];
    BOOL result = FALSE;

    if (IsProgressShown())
        ProgressBeginFile(NULL, GetDriveClusterSize(linkname[0]));
    if (FAILED(CoInitialize(NULL)))
        return FALSE;
    if (SUCCEEDED(CoCreateInstance(CLSID_ShellLink, NULL, CLSCTX_INPROC_SERVER, IID_IShellLinkA, (void **)&link))
        && SUCCEEDED(link->SetPath(target))
        && SUCCEEDED(link->SetArguments(arguments))
        && SUCCEEDED(link->SetIconLocation(target, 0))) {
        lstrcpyA(workdir, target);
        char *slash = strrchr(workdir, '\\');
        if (slash) {
            *slash = '\0';
            if (FAILED(link->SetWorkingDirectory(workdir)))
                goto done;
            *slash = '\\';
        }
        if (SUCCEEDED(link->QueryInterface(IID_IPersistFile, (void **)&file))) {
            MultiByteToWideChar(CP_ACP, 0, linkname, -1, widename, MAX_PATH);
            if (SUCCEEDED(file->Save(widename, TRUE))) {
                result = TRUE;
                if (IsProgressShown())
                    ProgressAdvance(GetDriveClusterSize(linkname[0]));
            }
        }
    }
done:
    DWORD error = GetLastError();
    if (file)
        file->Release();
    if (link)
        link->Release();
    SetLastError(error);
    return result;
}

// An Internet shortcut (.url file) `filename` for `url`, from the format of string 1005.
// 1.00 INSTALL: 004051d0
BOOL CreateUrlShortcut(LPCSTR filename, LPCSTR url) {
    char text[0x1000];
    char format[0x1000];

    VALIDATEBEGIN;
    VALIDATE(filename);
    VALIDATE(url);
    VALIDATEEND;
    LoadStr(IDS_URL_SHORTCUT, format, sizeof(format));
    wsprintfA(text, format, url);
    return WriteMemoryToFile(filename, text, lstrlenA(text), 8);
}

// Whether `str` starts with "http", without case. 1.00 INSTALL: 00405260
BOOL IsUrl(LPCSTR str) {
    return SStrCmpI(str, "http://", 4) == 0;
}

// String 1210, "Log created <date> at <time>.", for the current local time.
// Bug kept: a text of exactly `buffersize` characters is copied with its NUL one byte past the
// end. 1.00 INSTALL: 00405280
BOOL GetLogCreatedText(LPSTR buffer, DWORD buffersize) {
    SYSTEMTIME now;
    char time[0x1000];
    char date[0x1000];
    char text[0x1000];
    char format[0x1000];

    VALIDATEBEGIN;
    VALIDATE(buffer);
    VALIDATEEND;
    GetLocalTime(&now);
    wsprintfA(date, "%02d-%02d-%02d", now.wMonth, now.wDay, now.wYear);
    wsprintfA(time, "%2d:%02d%s", (now.wHour + 11) % 12 + 1, now.wMinute,
              now.wHour >= 12 && now.wHour < 24 ? "pm" : "am");
    LoadStr(IDS_LOG_CREATED, format, sizeof(format));
    wsprintfA(text, format, date, time);
    if ((DWORD)lstrlenA(text) > buffersize)
        return FALSE;
    lstrcpyA(buffer, text);
    return TRUE;
}

// String `id` of the string table. The first call copies every string with an id under 0x1000 into
// the cache; a request for more than 4 KB, or an id not in the cache, goes to LoadString, and a
// string that is not there is fatal. The last error is kept.
// 1.00 INSTALL: 004053b0, 1.00 DIIUnin: 00402180
LPSTR LoadStr(UINT id, LPSTR buffer, UINT buffersize) {
    if (!s_bStrCacheLoaded) {
        s_bStrCacheLoaded = TRUE;
        char text[STRCACHE_SIZE];
        UINT *cacheid = s_aStrCacheIds;
        char *cachetext = s_aStrCache[0];
        for (UINT i = 0; i < STRCACHE_COUNT; i++) {
            if (LoadStringA(GetModuleHandleA(NULL), i, text, sizeof(text))) {
                strncpy(cachetext, text, STRCACHE_SIZE);
                *cacheid = i;
                cachetext += STRCACHE_SIZE;
                cacheid++;
            }
        }
    }

    DWORD error = GetLastError();
    BOOLEAN found = FALSE;
    if (buffersize <= STRCACHE_SIZE) {
        for (int i = 0; !found && i < STRCACHE_COUNT; i++) {
            if (s_aStrCacheIds[i] == id) {
                strncpy(buffer, s_aStrCache[i], buffersize);
                found = TRUE;
            }
        }
    }
    if (!found && !LoadStringA(GetModuleHandleA(NULL), id, buffer, buffersize))
        FatalError("Unable to load resource");
    SetLastError(error);
    return buffer;
}

// Dialog 1324: the title and text MsgBoxText stored. It answers the shell's QueryCancelAutoPlay
// with TRUE, so inserting a disc does not autorun it, and sets the same result on the setup
// window. 1.00 INSTALL: 004054d0
static INT_PTR CALLBACK MsgBoxDlgProc(HWND dialog, UINT message, WPARAM wparam, LPARAM) {
    switch (message) {
    case WM_INITDIALOG:
        SetWindowTextA(dialog, s_szMsgBoxTitle);
        SetWindowTextA(GetDlgItem(dialog, IDC_MSGBOX_TEXT), s_szMsgBoxText);
        ShowWindow(dialog, SW_SHOWNORMAL);
        return FALSE;
    case WM_COMMAND:
        EndDialog(dialog, LOWORD(wparam));
        return FALSE;
    }
    if (!s_uQueryCancelAutoPlay)
        s_uQueryCancelAutoPlay = RegisterWindowMessageA("QueryCancelAutoPlay");
    if (message == s_uQueryCancelAutoPlay) {
        SetWindowLongA(dialog, DWL_MSGRESULT, TRUE);
        SetWindowLongA(g_hWndSetup, DWL_MSGRESULT, TRUE);
        return TRUE;
    }
    return FALSE;
}

// A message box with title string `titleid`, over `parent` or else the setup window: dialog
// 1324, not MessageBox as in the uninstaller. 1.00 INSTALL: 00405580
int MsgBoxText(UINT titleid, LPCSTR text, HWND parent) {
    char title[MAX_PATH];
    LoadStr(titleid, title, sizeof(title));
    strcpy(s_szMsgBoxTitle, title);
    strcpy(s_szMsgBoxText, text);
    return (int)DialogBoxParamA(g_hInstance, MAKEINTRESOURCEA(IDD_MSGBOX), parent ? parent : g_hWndSetup, MsgBoxDlgProc, 0);
}

// 1.00 INSTALL: 00405620, 1.00 DIIUnin: 004022f0
int MsgBoxIds(UINT titleid, UINT textid, HWND parent) {
    char text[MAX_PATH];
    LoadStr(textid, text, sizeof(text));
    return MsgBoxText(titleid, text, parent);
}

// The platform id and the major and minor version of Windows; each pointer may be NULL.
// 1.00 INSTALL: 00405660
BOOL GetWinVersion(DWORD *platform, DWORD *major, DWORD *minor) {
    OSVERSIONINFOA version;
    memset(&version, 0, sizeof(version));
    version.dwOSVersionInfoSize = sizeof(version);
    if (!GetVersionExA(&version))
        return FALSE;
    if (platform)
        *platform = version.dwPlatformId;
    if (major)
        *major = version.dwMajorVersion;
    if (minor)
        *minor = version.dwMinorVersion;
    return TRUE;
}

// Centres `window` over `parent`, or over the screen, and keeps it on the screen.
// 1.00 INSTALL: 004056e0, 1.00 DIIUnin: 00402330
void CenterWindow(HWND window, HWND parent) {
    RECT rect;
    RECT parentrect;
    int parentwidth;
    int parentheight;

    HDC dc = GetDC(window);
    int screenwidth = GetDeviceCaps(dc, HORZRES);
    int screenheight = GetDeviceCaps(dc, VERTRES);
    ReleaseDC(window, dc);

    GetWindowRect(window, &rect);
    int width = rect.right - rect.left;
    int height = rect.bottom - rect.top;
    if (parent) {
        GetWindowRect(parent, &parentrect);
        parentwidth = parentrect.right - parentrect.left;
        parentheight = parentrect.bottom - parentrect.top;
    } else {
        parentrect.left = 0;
        parentrect.top = 0;
        parentwidth = screenwidth;
        parentheight = screenheight;
    }

    int x = parentrect.left + (parentwidth - width) / 2;
    if (x < 0)
        x = 0;
    else if (x + width > screenwidth)
        x = screenwidth - width;
    int y = parentrect.top + (parentheight - height) / 2;
    if (y < 0)
        y = 0;
    else if (y + height > screenheight)
        y = screenheight - height;
    SetWindowPos(window, NULL, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER);
}

// Value Path<index> of HKLM\SOFTWARE\Blizzard Entertainment\Diablo II\DelOpt<option>: a directory
// the installer offers to clean. Only the uninstaller links it. 1.00 DIIUnin: 00402420
LPSTR GetDelOptPath(int option, int index, LPSTR buffer, DWORD buffersize) {
    char format[MAX_PATH];
    char keyname[MAX_PATH];
    char valuename[MAX_PATH];

    LoadStr(IDS_DELOPT_KEY, format, sizeof(format));
    wsprintfA(keyname, format, option);
    HKEY key = RegOpen(HKEY_LOCAL_MACHINE, keyname, TRUE);
    if (!key)
        return NULL;
    wsprintfA(valuename, "Path%d", index);
    if (!RegReadString(key, valuename, buffer, buffersize)) {
        RegClose(key);
        return NULL;
    }
    RegClose(key);
    return buffer;
}

// Value File<index> of the same key: the extension of the files to delete in that directory. The
// key name goes through the C runtime's sprintf here, not wsprintf. Only the uninstaller links
// it. 1.00 DIIUnin: 004024f0
LPSTR GetDelOptFile(int option, int index, LPSTR buffer, DWORD buffersize) {
    char format[MAX_PATH];
    char keyname[MAX_PATH];
    char valuename[MAX_PATH];

    LoadStr(IDS_DELOPT_KEY, format, sizeof(format));
    sprintf(keyname, format, option);
    HKEY key = RegOpen(HKEY_LOCAL_MACHINE, keyname, TRUE);
    if (!key)
        return NULL;
    wsprintfA(valuename, "File%d", index);
    if (!RegReadString(key, valuename, buffer, buffersize)) {
        RegClose(key);
        return NULL;
    }
    RegClose(key);
    return buffer;
}

// Restarts Windows, on NT after enabling the shutdown privilege. The setup window gets WM_CLOSE
// first. 1.00 INSTALL: 004057d0
BOOL RebootWindows() {
    DWORD platform;
    if (!GetWinVersion(&platform, NULL, NULL))
        return FALSE;
    if (platform == VER_PLATFORM_WIN32_NT && !EnablePrivilege("SeShutdownPrivilege", TRUE))
        return FALSE;
    PostMessageA(g_hWndSetup, WM_CLOSE, 0, 0);
    return ExitWindowsEx(EWX_REBOOT, 0) != 0;
}

// Enables or disables privilege `name` for this process. 1.00 INSTALL: 00405830
BOOL EnablePrivilege(LPCSTR name, BOOL enable) {
    HANDLE token;
    LUID luid;
    TOKEN_PRIVILEGES privileges;

    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES, &token))
        return FALSE;
    if (!LookupPrivilegeValueA(NULL, name, &luid)) {
        CloseHandleKeepError(token);
        return FALSE;
    }
    privileges.PrivilegeCount = 1;
    privileges.Privileges[0].Luid = luid;
    privileges.Privileges[0].Attributes = enable ? SE_PRIVILEGE_ENABLED : 0;
    if (!AdjustTokenPrivileges(token, FALSE, &privileges, sizeof(privileges), NULL, NULL)) {
        CloseHandleKeepError(token);
        return FALSE;
    }
    return CloseHandle(token);
}

// 1.00 INSTALL: 004058e0
void CloseHandleKeepError(HANDLE handle) {
    DWORD error = GetLastError();
    CloseHandle(handle);
    SetLastError(error);
}

// The user's Programs folder (Shell Folders value of string 1105). Without one, NULL, or with
// `fatal` error 901. 1.00 INSTALL: 00405900
LPSTR GetProgramsDir(LPSTR buffer, DWORD buffersize, BOOL fatal) {
    char keyname[MAX_PATH];
    char valuename[0x1000];

    LoadStr(IDS_SHELL_FOLDERS_KEY, keyname, sizeof(keyname));
    HKEY key = RegOpen(HKEY_CURRENT_USER, keyname, TRUE);
    if (key) {
        LoadStr(IDS_PROGRAMS_VALUE, valuename, sizeof(valuename));
        if (RegReadString(key, valuename, buffer, buffersize)) {
            RegClose(key);
            return buffer;
        }
        RegClose(key);
    }
    if (fatal)
        FatalErrorId(IDS_NO_PROGRAMS_DIR);
    return NULL;
}

// The user's Desktop folder (string 1107). Without one, NULL, or with `fatal` error 909.
// 1.00 INSTALL: 004059c0
LPSTR GetDesktopDir(LPSTR buffer, DWORD buffersize, BOOL fatal) {
    char keyname[MAX_PATH];
    char valuename[0x1000];

    strcpy(keyname, "Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\Shell Folders");
    HKEY key = RegOpen(HKEY_CURRENT_USER, keyname, TRUE);
    if (key) {
        LoadStr(IDS_DESKTOP_VALUE, valuename, sizeof(valuename));
        if (RegReadString(key, valuename, buffer, buffersize)) {
            RegClose(key);
            return buffer;
        }
        RegClose(key);
    }
    if (fatal)
        FatalErrorId(IDS_NO_DESKTOP_DIR);
    return NULL;
}

// The user's Personal folder (string 1108). Without one, NULL, or with `fatal` an error.
// Bug kept: the error is 909, the desktop folder's. 1.00 INSTALL: 00405a90
LPSTR GetPersonalDir(LPSTR buffer, DWORD buffersize, BOOL fatal) {
    char keyname[MAX_PATH];
    char valuename[0x1000];

    strcpy(keyname, "Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\Shell Folders");
    HKEY key = RegOpen(HKEY_CURRENT_USER, keyname, TRUE);
    if (key) {
        LoadStr(IDS_PERSONAL_VALUE, valuename, sizeof(valuename));
        if (RegReadString(key, valuename, buffer, buffersize)) {
            RegClose(key);
            return buffer;
        }
        RegClose(key);
    }
    if (fatal)
        FatalErrorId(IDS_NO_DESKTOP_DIR);
    return NULL;
}

// The Program Files folder: the ProgramFilesPath value, else "Program Files" beside the Windows
// directory, else on the Windows drive, else the first drive from C: to Y: that has one, else
// C:\Program Files.
// Bug kept: the key is never closed, and the value is expanded in place.
// Bug kept: the registry value is copied without regard to `buffersize`.
// 1.00 INSTALL: 00405b60
LPSTR GetProgramFilesDir(LPSTR buffer, DWORD buffersize, BOOL fatal) {
    DWORD type;
    HKEY key;
    DWORD size = MAX_PATH;
    char path[MAX_PATH] = "";

    if (RegOpenKeyExA(HKEY_LOCAL_MACHINE, "SOFTWARE\\Microsoft\\Windows\\CurrentVersion", 0, KEY_READ, &key) == ERROR_SUCCESS) {
        type = REG_EXPAND_SZ;
        RegQueryValueExA(key, "ProgramFilesPath", NULL, &type, (LPBYTE)path, &size);
        ExpandEnvironmentStringsA(path, path, MAX_PATH);
        if (strlen(path)) {
            strcpy(buffer, path);
            return buffer;
        }
    }
    if (GetWindowsDir(buffer, buffersize, fatal)) {
        char *slash = strrchr(buffer, '\\');
        if (slash)
            *slash = '\0';
        AppendPath(buffer, s_pszProgramFiles, MAX_PATH);
        if (IsDirectory(buffer))
            return buffer;
        slash = strchr(buffer, '\\');
        if (slash)
            *slash = '\0';
        AppendPath(buffer, s_pszProgramFiles, MAX_PATH);
        if (IsDirectory(buffer))
            return buffer;
    }
    lstrcpyA(buffer, "C:");
    AppendPath(buffer, s_pszProgramFiles, MAX_PATH);
    for (char drive = 'C'; drive < 'Z'; drive++) {
        buffer[0] = drive;
        if (IsDirectory(buffer))
            return buffer;
    }
    buffer[0] = 'C';
    return buffer;
}

// The Uninstall key name (string 1104). Without it, NULL, or with `fatal` error 903.
// 1.00 INSTALL: 00405d00
LPSTR GetUninstallKey(LPSTR buffer, UINT buffersize, BOOL fatal) {
    if (!LoadStr(IDS_UNINSTALL_KEY, buffer, buffersize)) {
        if (fatal)
            FatalErrorId(IDS_NO_UNINSTALL_KEY);
        return NULL;
    }
    return buffer;
}

// Records the directory of `path` as the setup directory: the part before its last backslash,
// or up to and with its last colon. 1.00 INSTALL: 00405d40
void SetSetupDir(LPCSTR path) {
    strcpy(s_szSetupDir, path);
    int i = lstrlenA(s_szSetupDir);
    while (i--) {
        if (s_szSetupDir[i] == '\\') {
            s_szSetupDir[i] = '\0';
            return;
        }
        if (s_szSetupDir[i] == ':') {
            s_szSetupDir[i + 1] = '\0';
            return;
        }
    }
}

// The setup directory SetSetupDir recorded. Without one, NULL, or with `fatal` error 904.
// 1.00 INSTALL: 00405db0
LPSTR GetSetupDir(LPSTR buffer, DWORD, BOOL fatal) {
    if (!s_szSetupDir[0]) {
        if (fatal)
            FatalErrorId(IDS_NO_SETUP_DIR);
        return NULL;
    }
    return strcpy(buffer, s_szSetupDir);
}

// The directory of the installer's executable, cut like SetSetupDir. Nothing writes the override
// it would return first. Without it, NULL, or with `fatal` error 904. 1.00 INSTALL: 00405e00
LPSTR GetModuleDir(LPSTR buffer, DWORD buffersize, BOOL fatal) {
    if (s_szModuleDirOverride[0])
        return strcpy(buffer, s_szModuleDirOverride);
    if (!GetModuleFileNameA(g_hInstance, buffer, buffersize)) {
        if (fatal)
            FatalErrorId(IDS_NO_SETUP_DIR);
        return NULL;
    }
    buffer[buffersize - 1] = '\0';
    int i = lstrlenA(buffer);
    while (i--) {
        if (buffer[i] == '\\') {
            buffer[i] = '\0';
            return buffer;
        }
        if (buffer[i] == ':') {
            buffer[i + 1] = '\0';
            return buffer;
        }
    }
    return buffer;
}

// The root of the current directory ("C:\"). Without one, NULL, or with `fatal` error 905.
// 1.00 INSTALL: 00405eb0
LPSTR GetCurDirRoot(LPSTR buffer, DWORD buffersize, BOOL fatal) {
    if (!GetCurrentDirectoryA(buffersize, buffer)) {
        if (fatal)
            FatalErrorId(IDS_NO_CURRENT_DIR);
        return NULL;
    }
    buffer[3] = '\0';
    return buffer;
}

// The Windows directory. Without it, NULL, or with `fatal` error 902.
// Bug kept: the trailing-backslash check reads the NUL, so it never strips one.
// 1.00 INSTALL: 00405ef0
LPSTR GetWindowsDir(LPSTR buffer, UINT buffersize, BOOL fatal) {
    UINT length = GetWindowsDirectoryA(buffer, buffersize);
    if (length && length <= buffersize) {
        if (buffer[length] == '\\')
            buffer[length] = '\0';
        return buffer;
    }
    if (fatal)
        FatalErrorId(IDS_NO_WINDOWS_DIR);
    return NULL;
}

// The Windows system directory. Without it, NULL, or with `fatal` error 907.
// Bug kept: as in GetWindowsDir, the trailing backslash is never stripped.
// 1.00 INSTALL: 00405f40
LPSTR GetSystemDir(LPSTR buffer, UINT buffersize, BOOL fatal) {
    UINT length = GetSystemDirectoryA(buffer, buffersize);
    if (length && length <= buffersize) {
        if (buffer[length] == '\\')
            buffer[length] = '\0';
        return buffer;
    }
    if (fatal)
        FatalErrorId(IDS_NO_SYSTEM_DIR);
    return NULL;
}
