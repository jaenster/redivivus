// DiabInst MiscSupp.cpp: string lists and the registry helpers. The uninstaller's copy has no
// __FILE__ of its own; the unit is placed by the installer, where the same code sits between
// MiscSupp.cpp's own asserts (INSTALL.EXE 0x403ae0-0x40445d, before Procs.cpp). The uninstaller
// links only these twelve functions of it.
#include "DiabInst.h"

// A string list is strings back to back, ended by an empty string. 1.00 DIIUnin: 00401dc0
void TerminateStrList(LPSTR list) {
    list[lstrlenA(list) + 1] = '\0';
}

// 1.00 DIIUnin: 00401de0
LPSTR NextStr(LPCSTR str) {
    return (LPSTR)(str + lstrlenA(str) + 1);
}

// 1.00 DIIUnin: 00401e00
BOOL RegKeyExists(HKEY root, LPCSTR subkey) {
    HKEY key = RegOpen(root, subkey, TRUE);
    if (key && RegClose(key))
        return TRUE;
    return FALSE;
}

// 1.00 DIIUnin: 00401e30
HKEY RegOpen(HKEY root, LPCSTR subkey, BOOL readonly) {
    HKEY key;
    if (RegOpenKeyExA(root, subkey, 0, readonly ? KEY_READ : KEY_READ | KEY_WRITE, &key) != ERROR_SUCCESS)
        return NULL;
    return key;
}

// 1.00 DIIUnin: 00401e70
BOOL RegClose(HKEY key) {
    return RegCloseKey(key) == ERROR_SUCCESS;
}

// TRUE only for a REG_SZ value. 1.00 DIIUnin: 00401e90
BOOL RegReadString(HKEY key, LPCSTR name, LPSTR buffer, DWORD buffersize) {
    DWORD type;
    if (RegQueryValueExA(key, name, NULL, &type, (LPBYTE)buffer, &buffersize) != ERROR_SUCCESS || type != REG_SZ)
        return FALSE;
    return TRUE;
}

// Deletes the key when it has no subkeys and no values. 1.00 DIIUnin: 00401ed0
BOOL RegDeleteKeyIfEmpty(HKEY root, LPCSTR subkey) {
    DWORD subkeys;
    DWORD values;
    if (!RegKeyExists(root, subkey) || !RegGetKeyCounts(root, subkey, &subkeys, &values) || subkeys > 0 || values > 0)
        return FALSE;
    return RegDeleteKeyA(root, subkey) == ERROR_SUCCESS;
}

// 1.00 DIIUnin: 00401f30
BOOL RegDeleteVal(HKEY key, LPCSTR name) {
    return RegDeleteValueA(key, name) == ERROR_SUCCESS;
}

// 1.00 DIIUnin: 00401f50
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

// Deletes the values and subkeys of a key, and then the key. 1.00 DIIUnin: 00402000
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

// 1.00 DIIUnin: 004020f0
BOOL RegQueryCounts(HKEY key, DWORD *subkeys, DWORD *values) {
    return RegQueryInfoKeyA(key, NULL, NULL, NULL, subkeys, NULL, NULL, values, NULL, NULL, NULL, NULL) == ERROR_SUCCESS;
}

// 1.00 DIIUnin: 00402120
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
