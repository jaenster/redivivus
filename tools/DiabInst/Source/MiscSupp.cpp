// DiabInst MiscSupp.cpp: string helpers, hex data, whole-file loads, the drive check and the
// registry helpers. INSTALL.EXE 0x403890-0x40445d, between FileUtil.cpp and Procs.cpp; its own
// __FILE__ users sit on lines 37-395. The uninstaller links the string list and registry part.
#include <string.h>
#include "DiabInst.h"



// The drive prompts WaitForDrive still allows. 1.00 INSTALL: 004441dc
static int s_nDriveRetries = 3;





















// A copy of `str` from SMemAlloc. 1.00 INSTALL: 00403890
LPSTR StrDup(LPCSTR str) {
    VALIDATEBEGIN;
    VALIDATE(str);
    VALIDATEEND;
    return lstrcpyA((LPSTR)SMemAlloc(lstrlenA(str) + 1, __FILE__, __LINE__, 0), str);
}

// StrDup, or NULL for NULL. 1.00 INSTALL: 004038d0
LPSTR StrDupOrNull(LPCSTR str) {
    if (str)
        return StrDup(str);
    return NULL;
}

// The value of a hex digit, or -1. 1.00 INSTALL: 004038f0
char HexDigit(char ch) {
    switch (ch) {
    case '0': case '1': case '2': case '3': case '4':
    case '5': case '6': case '7': case '8': case '9':
        return ch - '0';
    case 'A': case 'B': case 'C': case 'D': case 'E': case 'F':
        return ch - 'A' + 10;
    case 'a': case 'b': case 'c': case 'd': case 'e': case 'f':
        return ch - 'a' + 10;
    }
    return -1;
}























// The bytes a string of hex digit pairs stands for, in a block from SMemAlloc; spaces and tabs may
// separate the pairs. NULL for any other character or a space inside a pair.
// Bug kept: the bytes are collected in a 4 KB stack buffer without a bound.
// 1.00 INSTALL: 00403960
LPBYTE HexToBin(LPCSTR hex, DWORD *bytes) {
    BYTE data[0x1000];

    VALIDATEBEGIN;
    VALIDATE(hex);
    VALIDATE(bytes);
    VALIDATEEND;
    memset(data, 0, sizeof(data));
    *bytes = 0;
    BOOL lownibble = FALSE;
    LPBYTE out = data;
    for (; *hex; hex++) {
        char digit = HexDigit(*hex);
        if (digit != -1) {
            if (lownibble) {
                *out |= digit;
                (*bytes)++;
                out++;
            } else {
                *out = (BYTE)(digit << 4);
            }
            lownibble = !lownibble;
        } else if ((*hex != ' ' && *hex != '\t') || lownibble) {
            return NULL;
        }
    }
    LPBYTE result = (LPBYTE)SMemAlloc(*bytes, __FILE__, __LINE__, 0);
    memcpy(result, data, *bytes);
    return result;
}







// `first`, then `separator` (when there is one), then `last`, in a string from SMemAlloc.
// 1.00 INSTALL: 00403a50
LPSTR StrDupJoin(LPCSTR first, LPCSTR last, LPCSTR separator) {
    VALIDATEBEGIN;
    VALIDATE(first);
    VALIDATE(last);
    VALIDATEEND;
    int separatorlength = separator ? lstrlenA(separator) : 0;
    LPSTR str = (LPSTR)SMemAlloc(lstrlenA(first) + separatorlength + lstrlenA(last) + 1, __FILE__, __LINE__, 0);
    lstrcpyA(str, first);
    if (separator)
        lstrcatA(str, separator);
    return lstrcatA(str, last);
}

// A string list is strings back to back, ended by an empty string. The installer does not link
// it. 1.00 DIIUnin: 00401dc0
void TerminateStrList(LPSTR list) {
    list[lstrlenA(list) + 1] = '\0';
}

// 1.00 INSTALL: 00403ae0, 1.00 DIIUnin: 00401de0
LPSTR NextStr(LPCSTR str) {
    return (LPSTR)(str + lstrlenA(str) + 1);
}
















// A copy of a string list from SMemAlloc. The scan starts at the second string, so a list whose
// first string is empty is read past its end. 1.00 INSTALL: 00403b00
LPSTR StrListDup(LPCSTR list) {
    if (!list)
        return NULL;
    LPCSTR end = NextStr(list);
    while (*end)
        end = NextStr(end);
    DWORD bytes = (DWORD)(end - list) + 1;
    LPSTR copy = (LPSTR)SMemAlloc(bytes, __FILE__, __LINE__, 0);
    memcpy(copy, list, bytes);
    return copy;
}

// The bytes of a string list without its final empty string. 1.00 INSTALL: 00403b60
DWORD StrListSize(LPCSTR list) {
    DWORD bytes = 0;
    do {
        bytes += lstrlenA(list) + 1;
        list = NextStr(list);
    } while (*list);
    return bytes;
}

// Whether the drive with root `root` is ready. The release build only checks the argument.
// 1.00 INSTALL: 00403b90
BOOL CheckDrive(LPCSTR root) {
    VALIDATEBEGIN;
    VALIDATE(root);
    VALIDATEEND;
    return TRUE;
}

// CheckDrive for the drive of `path`, or of the current directory for a relative path.
// 1.00 INSTALL: 00403bb0
BOOL CheckPathDrive(LPCSTR path) {
    VALIDATEBEGIN;
    VALIDATE(path);
    VALIDATEEND;
    char root[MAX_PATH] = "C:\\";
    char curdir[MAX_PATH];
    if (path[1] == ':') {
        root[0] = path[0];
    } else {
        GetCurDirRoot(curdir, MAX_PATH, TRUE);
        root[0] = curdir[0];
    }
    return CheckDrive(root);
}

// Prompts for the disc while the drive of `path` is not ready, at most s_nDriveRetries times in
// the whole run. FALSE when the user cancels. 1.00 INSTALL: 00403c40
BOOL WaitForDrive(LPCSTR path) {
    while (s_nDriveRetries > 0 && !CheckPathDrive(path)) {
        s_nDriveRetries--;
        if (!PromptRetry(path))
            return FALSE;
    }
    return TRUE;
}


































































































// The whole of file `filename` in a block from SMemAlloc, NUL-terminated, its size in `*size`.
// An open failure prompts for the disc; any other failure shows error 409 and returns NULL.
// Bug kept: a failed CloseHandle closes the handle a second time.
// 1.00 INSTALL: 00403c90
LPSTR LoadFile(LPCSTR filename, DWORD *size) {
    DWORD read;
    char text[0x1000];
    LPSTR buffer;
    HANDLE file;
    DWORD filesize;
    DWORD error;

    VALIDATEBEGIN;
    VALIDATE(filename);
    VALIDATEEND;
    buffer = NULL;
    if (!WaitForDrive(filename))
        return NULL;
    while ((file = CreateFileA(filename, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING,
                               FILE_ATTRIBUTE_ARCHIVE | FILE_FLAG_SEQUENTIAL_SCAN, NULL)) == INVALID_HANDLE_VALUE) {
        if (!PromptRetry(filename))
            goto failed;
    }
    filesize = GetFileSize(file, NULL);
    if (filesize == INVALID_FILE_SIZE && GetLastError() != NO_ERROR)
        goto failed;
    buffer = (LPSTR)SMemAlloc(filesize + 2, __FILE__, __LINE__, 0);
    if (!ReadFile(file, buffer, filesize, &read, NULL) || read != filesize)
        goto failed;
    buffer[filesize] = '\0';
    if (!CloseHandle(file))
        goto failed;
    if (size)
        *size = filesize;
    return buffer;

failed:
    error = GetLastError();
    SafeFree(buffer);
    if (file != INVALID_HANDLE_VALUE)
        CloseHandle(file);







    FormatErrorMessage(__FILE__, __LINE__, error, text, IDS_READ_FAILED, filename);
    ReportError(IDD_SETUP_ERROR, text);
    SetLastError(error);
    return NULL;
}









// LoadFile for a file in the setup archive, through the SafeSF wrappers. 1.00 INSTALL: 00403df0
LPSTR LoadMpqFile(LPCSTR filename, DWORD *size) {
    HANDLE file;

    VALIDATEBEGIN;
    VALIDATE(filename);
    VALIDATEEND;
    if (!SafeSFileOpenFile(filename, &file, TRUE))
        return NULL;
    DWORD filesize = SafeSFileGetFileSize(file, NULL, TRUE);
    LPSTR buffer = (LPSTR)SMemAlloc(filesize + 2, __FILE__, __LINE__, 0);
    if (!SafeSFileReadFile(file, buffer, filesize, TRUE)) {
        DWORD error = GetLastError();
        SafeFree(buffer);
        SafeSFileCloseFile(file);
        SetLastError(error);
        return NULL;
    }
    buffer[filesize] = '\0';
    SafeSFileCloseFile(file);
    if (size)
        *size = filesize;
    return buffer;
}

// Whether (x, y) lies in `rect`, edges included. 1.00 INSTALL: 00403ec0
BOOL PtInRectIncl(int x, int y, RECT rect) {
    if (x >= rect.left && x <= rect.right && y >= rect.top && y <= rect.bottom)
        return TRUE;
    return FALSE;
}

// The root key a script names, or NULL. 1.00 INSTALL: 00403ef0
HKEY RegRootFromName(LPCSTR name) {
    if (!lstrcmpA(name, "HKEY_CLASSES_ROOT"))
        return HKEY_CLASSES_ROOT;
    if (!lstrcmpA(name, "HKEY_CURRENT_CONFIG"))
        return HKEY_CURRENT_CONFIG;
    if (!lstrcmpA(name, "HKEY_CURRENT_USER"))
        return HKEY_CURRENT_USER;
    if (!lstrcmpA(name, "HKEY_LOCAL_MACHINE"))
        return HKEY_LOCAL_MACHINE;
    return lstrcmpA(name, "HKEY_USERS") ? NULL : HKEY_USERS;
}

// The name of a root key, or NULL. 1.00 INSTALL: 00403f70
LPCSTR RegRootName(HKEY root) {
    if (root == HKEY_CLASSES_ROOT)
        return "HKEY_CLASSES_ROOT";
    if (root == HKEY_CURRENT_CONFIG)
        return "HKEY_CURRENT_CONFIG";
    if (root == HKEY_CURRENT_USER)
        return "HKEY_CURRENT_USER";
    if (root == HKEY_LOCAL_MACHINE)
        return "HKEY_LOCAL_MACHINE";
    return root == HKEY_USERS ? "HKEY_USERS" : NULL;
}

// 1.00 INSTALL: 00403fc0, 1.00 DIIUnin: 00401e00
BOOL RegKeyExists(HKEY root, LPCSTR subkey) {
    HKEY key = RegOpen(root, subkey, TRUE);
    if (key && RegClose(key))
        return TRUE;
    return FALSE;
}

// 1.00 INSTALL: 00403ff0
BOOL RegValueExists(HKEY root, LPCSTR subkey, LPCSTR name) {
    HKEY key = RegOpen(root, subkey, TRUE);
    if (!key)
        return FALSE;
    if (RegQueryValueExA(key, name, NULL, NULL, NULL, NULL) != ERROR_SUCCESS) {
        DWORD error = GetLastError();
        RegClose(key);
        SetLastError(error);
        return FALSE;
    }
    return RegClose(key);
}

// 1.00 INSTALL: 00404050, 1.00 DIIUnin: 00401e30
HKEY RegOpen(HKEY root, LPCSTR subkey, BOOL readonly) {
    HKEY key;
    if (RegOpenKeyExA(root, subkey, 0, readonly ? KEY_READ : KEY_READ | KEY_WRITE, &key) != ERROR_SUCCESS)
        return NULL;
    return key;
}

// Opens or creates a key for reading and writing. 1.00 INSTALL: 00404090
HKEY RegCreate(HKEY root, LPCSTR subkey) {
    HKEY key;
    DWORD disposition;
    if (RegCreateKeyExA(root, subkey, 0, NULL, REG_OPTION_NON_VOLATILE, KEY_READ | KEY_WRITE, NULL, &key, &disposition) != ERROR_SUCCESS)
        return NULL;
    return key;
}

// 1.00 INSTALL: 004040d0, 1.00 DIIUnin: 00401e70
BOOL RegClose(HKEY key) {
    return RegCloseKey(key) == ERROR_SUCCESS;
}

// The size of a REG_DWORD or REG_SZ value comes from its type and data; `size` counts only for
// the other types. 1.00 INSTALL: 004040f0
BOOL RegWriteValue(HKEY key, LPCSTR name, DWORD type, const BYTE *data, DWORD size) {
    if (type == REG_DWORD)
        size = sizeof(DWORD);
    else if (type == REG_SZ)
        size = (DWORD)strlen((const char *)data) + 1;
    return RegSetValueExA(key, name, 0, type, data, size) == ERROR_SUCCESS;
}

// 1.00 INSTALL: 00404140
BOOL RegReadValue(HKEY key, LPCSTR name, LPDWORD type, LPBYTE data, LPDWORD size) {
    return RegQueryValueExA(key, name, NULL, type, data, size) == ERROR_SUCCESS;
}

// TRUE only for a REG_SZ value. 1.00 INSTALL: 00404170, 1.00 DIIUnin: 00401e90
BOOL RegReadString(HKEY key, LPCSTR name, LPSTR buffer, DWORD buffersize) {
    DWORD type;
    if (RegQueryValueExA(key, name, NULL, &type, (LPBYTE)buffer, &buffersize) != ERROR_SUCCESS || type != REG_SZ)
        return FALSE;
    return TRUE;
}

// Deletes the key when it has no subkeys and no values. 1.00 INSTALL: 004041b0, 1.00 DIIUnin: 00401ed0
BOOL RegDeleteKeyIfEmpty(HKEY root, LPCSTR subkey) {
    DWORD subkeys;
    DWORD values;
    if (!RegKeyExists(root, subkey) || !RegGetKeyCounts(root, subkey, &subkeys, &values) || subkeys > 0 || values > 0)
        return FALSE;
    return RegDeleteKeyA(root, subkey) == ERROR_SUCCESS;
}

// 1.00 INSTALL: 00404210, 1.00 DIIUnin: 00401f30
BOOL RegDeleteVal(HKEY key, LPCSTR name) {
    return RegDeleteValueA(key, name) == ERROR_SUCCESS;
}

// 1.00 INSTALL: 00404230, 1.00 DIIUnin: 00401f50
BOOL RegDeleteAllValues(HKEY root, LPCSTR subkey) {
    char name[0x1000];
    DWORD namesize;

    HKEY key = RegOpen(root, subkey, FALSE);
    if (!key)
        return FALSE;
    for (;;) {
        namesize = sizeof(name);
        LONG result = RegEnumValueA(key, 0, name, &namesize, NULL, NULL, NULL, NULL);
        if (result == ERROR_NO_MORE_ITEMS) {
            RegClose(key);
            return TRUE;
        }
        if (result != ERROR_SUCCESS) {
            DWORD error = GetLastError();
            RegClose(key);
            SetLastError(error);
            return FALSE;
        }
        RegDeleteValueA(key, name);
    }
}

// Deletes the values and subkeys of a key, and then the key.
// 1.00 INSTALL: 004042e0, 1.00 DIIUnin: 00402000
BOOL RegDeleteKeyTree(HKEY root, LPCSTR subkey) {
    char path[0x1000];
    char name[0x1000];

    HKEY key = RegOpen(root, subkey, FALSE);
    if (!key)
        return FALSE;
    if (!RegDeleteAllValues(root, subkey)) {
        DWORD error = GetLastError();
        RegClose(key);
        SetLastError(error);
        return FALSE;
    }
    for (;;) {
        LONG result = RegEnumKeyA(key, 0, name, sizeof(name));
        if (result == ERROR_NO_MORE_ITEMS)
            break;
        if (result != ERROR_SUCCESS) {
            DWORD error = GetLastError();
            RegClose(key);
            SetLastError(error);
            return FALSE;
        }
        lstrcpyA(path, subkey);
        AppendPath(path, name, MAX_PATH);
        if (!RegDeleteKeyTree(root, path)) {
            DWORD error = GetLastError();
            RegClose(key);
            SetLastError(error);
            return FALSE;
        }
    }
    if (!RegClose(key))
        return FALSE;
    if (!RegDeleteKeyIfEmpty(root, subkey))
        return FALSE;
    return TRUE;
}

// 1.00 INSTALL: 004043d0, 1.00 DIIUnin: 004020f0
BOOL RegQueryCounts(HKEY key, DWORD *subkeys, DWORD *values) {
    return RegQueryInfoKeyA(key, NULL, NULL, NULL, subkeys, NULL, NULL, values, NULL, NULL, NULL, NULL) == ERROR_SUCCESS;
}

// 1.00 INSTALL: 00404400, 1.00 DIIUnin: 00402120
BOOL RegGetKeyCounts(HKEY root, LPCSTR subkey, DWORD *subkeys, DWORD *values) {
    HKEY key = RegOpen(root, subkey, TRUE);
    if (!key)
        return FALSE;
    if (!RegQueryCounts(key, subkeys, values)) {
        DWORD error = GetLastError();
        RegClose(key);
        SetLastError(error);
        return FALSE;
    }
    return RegClose(key);
}
