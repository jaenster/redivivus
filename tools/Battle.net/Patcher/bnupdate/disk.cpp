// BNUpdate disk.cpp (attested: C:\Src\Battle.net\Patcher\bnupdate\disk.cpp, lines 187 and 196): the
// free space of the target drive and the dialog when it is short or unknown, and the creation of a
// file's directories. 2003 BNUpdate 0x401e40-0x402440. Blank lines stand for code not linked.
//
// The disk-space dialog (0x402180-0x402440) is kept here: it uses this unit's helpers, and its one
// constant, the "K" at .data 0x42a944, follows this unit's strings. Compiler-generated: `dynamic
// initializer for inf' 0x402160 (body 0x402170), from common/common.h's s_inf.
#include <stdlib.h>
#include <string.h>
#include "bnupdate/bnupdate.h"

// What the disk-space dialog shows (CheckDiskSpace's stack, passed as the dialog's parameter).
struct DISKSPACEPARAMS {
    const char *drive;          // the root directory, or the path when it has none
    DWORD required;             // bytes
    DWORD available;            // bytes, the low dword of the free space
};

typedef BOOL(WINAPI *GETDISKFREESPACEEXPROC)(LPCSTR, PULARGE_INTEGER, PULARGE_INTEGER, PULARGE_INTEGER);

#ifndef VALIDATEENDVOID
#define VALIDATEENDVOID if (!storm_valid) { SErrSetLastError(ERROR_INVALID_PARAMETER); return; } }
#endif

static BOOL GetDiskSpaceEx(const char *root, __int64 *freebytes);
static BOOL GetDiskSpacePlain(const char *root, __int64 *freebytes);
static BOOL CALLBACK DiskSpaceDlgProc(HWND dlg, UINT msg, WPARAM wparam, LPARAM lparam);
static void InitDiskSpaceDlg(HWND dlg, const DISKSPACEPARAMS *params);
static unsigned FormatKilobytes(int value, char *buffer, unsigned buffersize);

// The free space of the drive path is on: GetDiskFreeSpaceExA when kernel32 has it, else
// GetDiskFreeSpaceA. A given freebytes is zeroed by the argument check, so it reads 0 also when the
// check fails.
// 2003 BNUpdate: 0x401e40
static BOOL GetDiskSpace(const char *path, __int64 *freebytes) {
    VALIDATEBEGIN;
    VALIDATE(path);
    VALIDATEANDBLANK(freebytes);
    VALIDATEEND;

    BOOL result = FALSE;
    char *root = NULL;
    __int64 space;
    if (GetRootPath(path, &root) && (GetDiskSpaceEx(root, &space) || GetDiskSpacePlain(root, &space))) {
        *freebytes = space;
        result = TRUE;
    }
    if (root)
        FreeRootPath(root);
    return result;
}

// The space available to the caller, through GetDiskFreeSpaceExA looked up at run time (Windows 95
// before OSR2 lacks it). Bug kept: the name looked up is "GetDiskSpaceExA", which kernel32 does not
// export, so this always fails and GetDiskSpacePlain answers, capped at 2 GB on large drives by
// Windows 95/98. 2003 BNUpdate: 0x401ef0
static BOOL GetDiskSpaceEx(const char *root, __int64 *freebytes) {
    BOOL result = FALSE;
    *freebytes = 0;
    HMODULE kernel = LoadLibraryA("kernel32.dll");
    if (kernel) {
        GETDISKFREESPACEEXPROC getdiskfreespaceex = (GETDISKFREESPACEEXPROC)(void *)GetProcAddress(kernel, "GetDiskSpaceExA");
        ULARGE_INTEGER available, total, free;
        if (getdiskfreespaceex && getdiskfreespaceex(root, &available, &total, &free)) {
            *freebytes = (__int64)available.QuadPart;
            result = TRUE;
        }
        FreeLibrary(kernel);
    }
    return result;
}

// Free clusters times sectors per cluster times bytes per sector. 2003 BNUpdate: 0x401f60
static BOOL GetDiskSpacePlain(const char *root, __int64 *freebytes) {
    DWORD sectorspercluster, bytespersector, freeclusters, totalclusters;
    *freebytes = 0;
    if (!GetDiskFreeSpaceA(root, &sectorspercluster, &bytespersector, &freeclusters, &totalclusters))
        return FALSE;
    *freebytes = freeclusters;
    *freebytes *= sectorspercluster;
    *freebytes *= bytespersector;
    return TRUE;
}


























































































// The root directory of path's drive ("C:\"), allocated; an empty string when path has no drive.
// FreeRootPath frees it. A given root is set to NULL by the argument check, so it reads NULL also
// when the check fails.
// 2003 BNUpdate: 0x401ff0
BOOL GetRootPath(const char *path, char **root) {
    VALIDATEBEGIN;
    VALIDATE(path);
    VALIDATEANDBLANK(root);
    VALIDATEEND;

    char drive[4];
    _splitpath(path, drive, NULL, NULL, NULL);
    SStrPack(drive, "\\", sizeof(drive));
    *root = SStrDup(drive, __FILE__, __LINE__);
    return TRUE;
}

// 2003 BNUpdate: 0x402060
void FreeRootPath(char *root) {
    VALIDATEBEGIN;
    VALIDATE(root);
    VALIDATEENDVOID;
    SMemFree(root, __FILE__, __LINE__, 0);
}

// Creates every directory along path, up to and including its last component: each prefix that ends
// at a '\' (or the whole path) is created, and one that already exists (or cannot be created for
// lack of access) must be a directory. 2003 BNUpdate: 0x402090
BOOL CreateDirectories(const char *path) {
    VALIDATEBEGIN;
    VALIDATE(path);
    VALIDATEEND;

    const char *next = path;
    if (*next) {
        do {
            while (*next && *next != '\\')
                ++next;
            char directory[MAX_PATH + 1];
            unsigned length = (unsigned)(next - path) + 2;
            if (length >= sizeof(directory))
                length = sizeof(directory);
            if (SStrCopy(directory, path, length) >= MAX_PATH)
                return FALSE;
            if (!CreateDirectoryA(directory, NULL)) {
                DWORD error = GetLastError();
                if (error != ERROR_ALREADY_EXISTS && error != ERROR_ACCESS_DENIED)
                    return FALSE;
                DWORD attributes = GetFileAttributesA(directory);
                if (attributes == 0xffffffff || !(attributes & FILE_ATTRIBUTE_DIRECTORY))
                    return FALSE;
            }
        } while (*next && *++next);
    }
    return TRUE;
}

// TRUE when path's drive has `required` bytes free. Otherwise, unless quiet, the user may continue
// anyway: dialog 0x79 when the space is short, 0x70 when it cannot be read. One question, no retry.
// 2003 BNUpdate: 0x402180
BOOL CheckDiskSpace(const char *path, DWORD required) {
    BOOL result;
    WORD templateid = IDD_DISKSPACE_UNKNOWN; // "unable to determine the amount of free space"
    char *root = NULL;
    __int64 space = 0;
    DISKSPACEPARAMS params;
    if (GetRootPath(path, &root) && GetDiskSpace(root, &space)) {
        if (space >= required) {
            result = TRUE;
            goto done;
        }
        templateid = IDD_DISKSPACE;      // "requires more free disk space"
    }
    if (IsQuiet()) {
        result = FALSE;
    }
    else {
        params.drive = root ? root : path;
        params.required = required;
        params.available = (DWORD)space;
        result = DialogBoxParamA(GetModuleHandleA(NULL), MAKEINTRESOURCEA(templateid), GetMainWnd(), DiskSpaceDlgProc,
                                 (LPARAM)&params) ? TRUE : FALSE;
    }
done:
    if (root)
        FreeRootPath(root);
    return result;
}

// Continue ends the dialog with 1, Exit with 0. 2003 BNUpdate: 0x402270
static BOOL CALLBACK DiskSpaceDlgProc(HWND dlg, UINT msg, WPARAM wparam, LPARAM lparam) {
    switch (msg) {
    case WM_INITDIALOG:
        InitDiskSpaceDlg(dlg, (const DISKSPACEPARAMS *)lparam);
        return TRUE;
    case WM_COMMAND:
        if (LOWORD(wparam) == IDOK) {
            EndDialog(dlg, 1);
            return TRUE;
        }
        if (LOWORD(wparam) == IDCANCEL) {
            EndDialog(dlg, 0);
            return TRUE;
        }
        return TRUE;
    }
    return FALSE;
}

// Required and available space in kilobytes, and the drive. 2003 BNUpdate: 0x4022e0
static void InitDiskSpaceDlg(HWND dlg, const DISKSPACEPARAMS *params) {
    char text[32];
    FormatKilobytes((int)(params->required >> 10), text, sizeof(text));
    SStrPack(text, "K", 0x7fffffff);
    SetDlgItemTextA(dlg, IDC_DISK_REQUIRED, text);
    FormatKilobytes((int)(params->available >> 10), text, sizeof(text));
    SStrPack(text, "K", 0x7fffffff);
    SetDlgItemTextA(dlg, IDC_DISK_FREE, text);
    SetDlgItemTextA(dlg, IDC_DISK_DRIVE, params->drive);
}

// The number in decimal with a ',' between groups of three digits, built backwards from the end of
// buffer and moved to its start; the length, or 0 (and an empty buffer) when it does not fit.
// Bug kept: the ',' is stored before the room check, so a number that fills the buffer exactly up to a
// group writes one byte in front of buffer; the dialog's 32-byte buffers never get there.
// 2003 BNUpdate: 0x402380
static unsigned FormatKilobytes(int value, char *buffer, unsigned buffersize) {
    int sign = 1;
    unsigned digits = 1;
    unsigned length = 1;
    char *next = buffer + buffersize - 1;
    if (buffersize < 2) {
        *buffer = 0;
        return 0;
    }
    *next-- = 0;
    --buffersize;
    if (value < 0) {
        sign = -1;
        value = -value;
    }
    while (length <= buffersize) {
        *next-- = (char)('0' + value % 10);
        value /= 10;
        if (!value)
            break;
        if (!(digits % 3)) {
            *next-- = ',';
            ++length;
        }
        if (length >= buffersize) {
            *buffer = 0;
            return 0;
        }
        ++length;
        ++digits;
    }
    if (sign < 0) {
        if (length >= buffersize) {
            *buffer = 0;
            return 0;
        }
        *next-- = '-';
        ++length;
    }
    memmove(buffer, next + 1, length + 1);
    return length;
}

// Open questions
// - The dialog shows the low dword of the free space only, so above 4 GB the number wraps.
// - GetRootPath's buffer: _splitpath writes at most 3 bytes, SStrPack is given 4; the binary keeps
//   it in the 4-byte slot of its first parameter.
