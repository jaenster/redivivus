// DiabInst InstSys.cpp (D:\D2\Tools\DiabInst\Source\InstSys.cpp): system files and disk space -
// file version checks, replacing an in-use system DLL at the next restart (MoveFileEx on NT,
// wininit.ini on Windows 95/98), and the free space each drive needs. The attested lines are 43,
// 48, 60, 66 (GetFileProductVersion) and 211, 215, 234, 238 (InstallSystemFile); the blank
// stretches keep them there. CheckFileVersion, placed first on its code address, is the only
// function before line 43 that fits.
#include <string.h>
#include <ctype.h>
#include "DiabInst.h"



#define IDD_ACCESS_DENIED       1315    // "The following file could not be installed ...": Continue / Cancel
#define IDS_INSTALL_FAILED      411     // "Setup was unable to install the following file:\n    %s"

#define DRIVE_COUNT             26
static int s_aDriveNeed[DRIVE_COUNT];                               // 1.00 INSTALL: 01456fd0

// TRUE when the product version of `filename` reads exactly `version`. 1.00 INSTALL: 00415ef0
BOOL CheckFileVersion(LPCSTR filename, LPCSTR version) {
    DWORD versionms;
    DWORD versionls;
    char text[0x1000];
    VALIDATEBEGIN;
    VALIDATE(filename);
    VALIDATE(version);
    VALIDATEEND;
    versionms = 0;
    versionls = 0;
    if (!GetFileProductVersion(filename, &versionms, &versionls))
        return FALSE;
    wsprintfA(text, "%d.%d.%d.%d", HIWORD(versionms), LOWORD(versionms), HIWORD(versionls), LOWORD(versionls));
    return !lstrcmpA(text, version);
}

// The product version (VS_FIXEDFILEINFO dwProductVersionMS/LS) of `filename`.
// 1.00 INSTALL: 00415fb0
BOOL GetFileProductVersion(LPCSTR filename, DWORD *versionms, DWORD *versionls) {
    DWORD handle;
    DWORD size = GetFileVersionInfoSizeA(filename, &handle);
    if (!size)
        return FALSE;
    void *data = SMemAlloc(size, __FILE__, __LINE__, 0);
    if (!data)
        return FALSE;

    if (!GetFileVersionInfoA(filename, handle, size, data)) {
        SMemFree(data, __FILE__, __LINE__, 0);
        return FALSE;
    }






    VS_FIXEDFILEINFO *info;
    UINT length;
    if (!VerQueryValueA(data, "\\", (void **)&info, &length)) {
        SMemFree(data, __FILE__, __LINE__, 0);
        return FALSE;
    }
    if (versionms) *versionms = info->dwProductVersionMS;
    if (versionls) *versionls = info->dwProductVersionLS;

    SMemFree(data, __FILE__, __LINE__, 0);
    return TRUE;
}

// 1 when `newfile` has the higher product version, 0 when not, -1 when either has none.
// 1.00 INSTALL: 00416080
int CompareFileVersions(LPCSTR newfile, LPCSTR oldfile) {
    DWORD oldms;
    DWORD oldls;
    DWORD newms;
    DWORD newls;
    if (!GetFileProductVersion(oldfile, &oldms, &oldls))
        return -1;
    if (!GetFileProductVersion(newfile, &newms, &newls))
        return -1;
    if (newms > oldms)
        return 1;
    if (newms == oldms && newls > oldls)
        return 1;
    return 0;
}

// Deletes `filename` at the next restart: MoveFileEx on NT, a NUL= line in wininit.ini's [Rename]
// section on Windows 95/98. 1.00 INSTALL: 00416100
BOOL DeleteFileOnReboot(LPCSTR filename) {
    DWORD platform;
    char wininit[MAX_PATH];
    char shortname[MAX_PATH];

    platform = 0;
    if (GetWinVersion(&platform, NULL, NULL)) {
        if (platform == VER_PLATFORM_WIN32_NT)
            return MoveFileExA(filename, NULL, MOVEFILE_DELAY_UNTIL_REBOOT);
        if (platform == VER_PLATFORM_WIN32_WINDOWS && GetWindowsDirectoryA(wininit, MAX_PATH) > 0) {
            AppendPath(wininit, "wininit.ini", MAX_PATH);
            GetShortPathNameA(filename, shortname, MAX_PATH);
            return WritePrivateProfileStringA("Rename", "NUL", shortname, wininit);
        }
    }
    return FALSE;
}









































// Installs system file `source` into the system directory under the name `tempfile` has: `source`
// is first copied to `tempfile` (out of the open MPQs when `frommpq`), and only a higher product
// version than the installed file's goes on. That copy is moved to a free "<name>NNN.new" beside
// the system file and the swap is scheduled for the next restart. A copy failure asks whether to
// continue (TRUE) or stop (FALSE, cancelling the installation). 1.00 INSTALL: 004161d0
BOOL InstallSystemFile(LPCSTR source, LPCSTR tempfile, BOOL frommpq) {
    DWORD platform;
    char newfile[MAX_PATH];
    char systemfile[MAX_PATH];
    char base[MAX_PATH];
    char wininit[MAX_PATH];
    char systemdir[MAX_PATH];
    char text[0x1000];
    VALIDATEBEGIN;
    VALIDATE(source);
    VALIDATE(tempfile);
    VALIDATEEND;

    LPCSTR name = strrchr(tempfile, '\\');
    name = name ? name + 1 : tempfile;
    platform = 0;
    GetSystemDir(systemdir, MAX_PATH, TRUE);
    lstrcpyA(systemfile, systemdir);
    AppendPath(systemfile, name, MAX_PATH);
    if (!GetWinVersion(&platform, NULL, NULL))
        return FALSE;

    BOOL copied;
    if (frommpq)
        copied = ExtractArchiveFile(source, tempfile, 0x200);
    else
        copied = CopySourceFile(source, tempfile, "", 0x200);
    if (!copied) {
        DeleteFileKeepError(tempfile);
        return FALSE;
    }

    // Bug kept: -1 (no version on one side, e.g. no installed file) counts as newer.
    if (!CompareFileVersions(tempfile, systemfile)) {
        DeleteFileKeepError(tempfile);
        return TRUE;
    }

    // "<dir>\<first five characters of the name, up to the first dot>NNN.new"
    lstrcpyA(base, systemfile);
    LPSTR basename = strrchr(base, '\\');
    basename = basename ? basename + 1 : base;
    LPSTR dot = strchr(basename, '.');
    if (dot)
        *dot = '\0';
    if (lstrlenA(basename) > 5)
        basename[5] = '\0';
    int number = 0;
    do {
        wsprintfA(newfile, "%s%3.3d.new", base, number);
        if (!FileExists(newfile, "", 0))
            break;
        number++;
    } while (number < 1000);


    if (!CopySourceFile(tempfile, newfile, "", 0x200)) {
        DeleteFileKeepError(tempfile);
        if (ErrorDialog(IDD_ACCESS_DENIED, name, FALSE, GetLastError(), __FILE__, __LINE__))
            return TRUE;


        FormatErrorMessage(__FILE__, __LINE__, GetLastError(), text, IDS_INSTALL_FAILED, name);
        LogMessage(text, 0);
        RequestInstallAbort();
        return FALSE;
    }
    DeleteFileKeepError(tempfile);
    if (IsInstallAborted()) {
        DeleteFileKeepError(newfile);
        return TRUE;
    }

    if (platform == VER_PLATFORM_WIN32_NT) {
        if (!MoveFileExA(systemfile, NULL, MOVEFILE_DELAY_UNTIL_REBOOT)) {
            DeleteFileKeepError(newfile);





            if (ErrorDialog(IDD_ACCESS_DENIED, name, FALSE, GetLastError(), __FILE__, __LINE__))
                return TRUE;


            FormatErrorMessage(__FILE__, __LINE__, GetLastError(), text, IDS_INSTALL_FAILED, name);
            LogMessage(text, 0);
            RequestInstallAbort();
            return FALSE;
        }
        if (MoveFileExA(newfile, systemfile, MOVEFILE_DELAY_UNTIL_REBOOT))
            return TRUE;
        DeleteFileKeepError(newfile);
        return FALSE;
    }

    if (platform == VER_PLATFORM_WIN32_WINDOWS) {
        if (GetWindowsDirectoryA(wininit, MAX_PATH) <= 0) {
            DeleteFileKeepError(newfile);
            return FALSE;
        }
        AppendPath(wininit, "wininit.ini", MAX_PATH);
        // Bug kept: unlike DeleteFileOnReboot, the long names go into wininit.ini, which
        // Windows 95/98 processes in real mode with short names only.
        if (!WritePrivateProfileStringA("Rename", "NUL", systemfile, wininit)) {
            DeleteFileKeepError(newfile);
            return FALSE;
        }
        if (!WritePrivateProfileStringA("Rename", systemfile, newfile, wininit)) {
            DeleteFileKeepError(newfile);
            return FALSE;
        }
        return TRUE;
    }

    DeleteFileKeepError(newfile);
    return TRUE;
}

// 1.00 INSTALL: 004165d0
void DeleteFileKeepError(LPCSTR filename) {
    DWORD error = GetLastError();
    DeleteFileA(filename);
    SetLastError(error);
}

// 1.00 INSTALL: 004165f0
void ClearDriveNeeds(void) {
    memset(s_aDriveNeed, 0, sizeof(s_aDriveNeed));
}

// Adds `bytes` to the need of the drive `path` starts with. 1.00 INSTALL: 00416610
void AddDriveNeed(LPCSTR path, int bytes) {
    if (!path) {
        SErrSetLastError(ERROR_INVALID_PARAMETER);
        return;
    }
    int drive = tolower(*path) - 'a';
    if (drive >= 0 && drive < DRIVE_COUNT)
        s_aDriveNeed[drive] += bytes;
}

// FALSE (stop) when a drive with a need is short of space: without `showdialog` at once, with it
// after the space dialog when the user cancels there. A drive whose free space cannot be read gets
// its own dialog. 1.00 INSTALL: 00416660
BOOL CheckDriveSpace(BOOL showdialog) {
    int *need = s_aDriveNeed;
    for (char drive = 'A'; need < &s_aDriveNeed[DRIVE_COUNT]; need++, drive++) {
        if (*need <= 0)
            continue;
        DWORD needkb = *need / 1024 + 1;
        if (needkb && needkb < g_dwMinDriveKB)
            needkb = g_dwMinDriveKB;
        DWORD freekb = 0;
        if (!GetDriveFreeKB(drive, &freekb)) {
            if (DiskUnknownDialog(drive, needkb))
                return FALSE;
            continue;
        }
        if (freekb == 0xFFFFFFFF || freekb >= needkb)
            continue;
        if (!showdialog)
            return FALSE;
        if (g_bIgnoreDriveSpace)
            continue;
        if (DiskSpaceDialog(drive, needkb, freekb))
            return FALSE;
    }
    return TRUE;
}

// Sectors per cluster times bytes per sector of `drive`; 0 when it cannot be read.
// 1.00 INSTALL: 00416720
DWORD GetDriveClusterSize(char drive) {
    char root[] = "C:\\";
    DWORD sectorspercluster;
    DWORD bytespersector;
    DWORD freeclusters;
    DWORD clusters;
    root[0] = drive;
    if (!GetDiskFreeSpaceA(root, &sectorspercluster, &bytespersector, &freeclusters, &clusters))
        return 0;
    return sectorspercluster * bytespersector;
}

// The free KB on `drive`: GetDiskFreeSpaceExA where kernel32 has it, else GetDiskFreeSpaceA, whose
// figure Windows 95 caps near 2 GB - there 2 GB or more reads as 0xFFFFFFFF (unknown). More than
// 0xFFFFFFFE KB reads as 0xFFFFFFFE. 1.00 INSTALL: 00416770
BOOL GetDriveFreeKB(char drive, DWORD *freekb) {
    char root[] = "C:\\";
    DWORD sectorspercluster;
    DWORD bytespersector;
    DWORD freeclusters;
    DWORD clusters;
    VALIDATEBEGIN;
    VALIDATE(freekb);
    VALIDATEEND;

    if (GetDriveFreeKBEx(drive, freekb))
        return TRUE;
    root[0] = drive;
    if (!GetDiskFreeSpaceA(root, &sectorspercluster, &bytespersector, &freeclusters, &clusters))
        return FALSE;
    double kb = (double)sectorspercluster * (double)bytespersector * (double)freeclusters / 1024.0;
    if (kb >= 2097151.0) {
        DWORD platform = 0;
        GetWinVersion(&platform, NULL, NULL);
        if (platform == VER_PLATFORM_WIN32_WINDOWS) {
            *freekb = 0xFFFFFFFF;
            return TRUE;
        }
    }
    if (kb > 4294967294.0) {
        *freekb = 0xFFFFFFFE;
        return TRUE;
    }
    *freekb = (DWORD)kb;
    return TRUE;
}

// GetDiskFreeSpaceExA through GetProcAddress (Windows 95 before OSR2 lacks it), in KB; more than
// 0xFFFFFFFE KB reads as 0xFFFFFFFE. The original compiles this function without optimisation
// (frame pointer, constant tests, int3 padding), which is what lets its calling convention bug pass.
// 1.00 INSTALL: 004168a0
#ifdef _MSC_VER
#pragma optimize("", off)
// Bug kept: no WINAPI, so the caller pops the four arguments GetDiskFreeSpaceExA has already
// popped; the frame pointer restores esp on the way out.
typedef BOOL (*GETDISKFREESPACEEXA)(LPCSTR, PULARGE_INTEGER, PULARGE_INTEGER, PULARGE_INTEGER);
#else
// The rebuild cannot survive that double pop under gcc; it calls with the right convention.
typedef BOOL (WINAPI *GETDISKFREESPACEEXA)(LPCSTR, PULARGE_INTEGER, PULARGE_INTEGER, PULARGE_INTEGER);
#endif
BOOL GetDriveFreeKBEx(char drive, DWORD *freekb) {
    VALIDATEBEGIN;
    VALIDATE(freekb);
    VALIDATEEND;

    HMODULE kernel32 = LoadLibraryA("kernel32.dll");
    if (!kernel32)
        return FALSE;
    while (TRUE) {
        GETDISKFREESPACEEXA getdiskfreespaceex = (GETDISKFREESPACEEXA)(void *)GetProcAddress(kernel32, "GetDiskFreeSpaceExA");
        if (!getdiskfreespaceex)
            break;
        char root[] = "C:\\";
        root[0] = drive;
        ULARGE_INTEGER freetocaller;
        ULARGE_INTEGER total;
        ULARGE_INTEGER totalfree;
        if (!getdiskfreespaceex(root, &freetocaller, &total, &totalfree))
            break;
        freetocaller.QuadPart >>= 10;
        if (freetocaller.HighPart > 0 || freetocaller.LowPart > 0xFFFFFFFE)
            *freekb = 0xFFFFFFFE;
        else
            *freekb = freetocaller.LowPart;
        FreeLibrary(kernel32);
        return TRUE;
    }
    FreeLibrary(kernel32);
    return FALSE;
}
#ifdef _MSC_VER
#pragma optimize("", on)
#endif
