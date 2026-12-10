// DiabInst regundo.cpp (D:\D2\Tools\DiabInst\Source\regundo.cpp): the registry key record (type
// 0x10) and the registry value record (type 0x20). Applying them creates the key or writes the
// value; both count their space on the Windows drive.
#include <string.h>
#include "Undo.h"


// The scalar deleting destructor is 00412d40. 1.00 INSTALL: 00412d20 1.00 DIIUnin: 00402ce0
CRegKeyUndo::CRegKeyUndo() {
    m_hRoot = NULL;
    m_pszKey = NULL;
    m_dwFlags = 0;
}

// 1.00 INSTALL: 00412d70 1.00 DIIUnin: 00402d30
CRegKeyUndo::~CRegKeyUndo() {
    SafeFree(m_pszKey);
}

// 1.00 INSTALL: 00412db0
void CRegKeyUndo::Set(HKEY root, LPCSTR subkey, DWORD flags) {
    SafeFree(m_pszKey);
    m_hRoot = root;
    m_pszKey = StrDupOrNull(subkey);
    m_dwFlags = flags;
}

// The result of the delete is kept and not used. 1.00 INSTALL: 00412e00 1.00 DIIUnin: 00402d70
BOOL CRegKeyUndo::Undo() {
    BOOL result;
    if (!(m_dwFlags & REGKEYUNDO_KEEP)) {
        if (m_dwFlags & REGKEYUNDO_TREE)
            result = RegDeleteKeyTree(m_hRoot, m_pszKey);
        else
            result = RegDeleteKeyIfEmpty(m_hRoot, m_pszKey);
        (void)result;
    }
    return TRUE;
}




























































// Creates the key. On failure SaveLogFile runs after the error dialog, whose result is returned.
// 1.00 INSTALL: 00412e50
BOOL CRegKeyUndo::DoApply() {
    char buffer[0x1000];

    if (IsInstallAborted())
        return FALSE;
    if (m_dwFlags & REGKEYUNDO_NOCREATE)
        return TRUE;
    HKEY key = RegCreate(m_hRoot, m_pszKey);
    if (key && RegClose(key))
        return TRUE;
    FormatErrorMessage(__FILE__, __LINE__, GetLastError(), buffer, IDS_CANT_CREATE_KEY, RegRootName(m_hRoot), m_pszKey);
    BOOL result = ReportError(IDD_INSTALL_ERROR, buffer);
    SaveLogFile();
    return result;
}

// 1.00 INSTALL: 00412f10 1.00 DIIUnin: 00402dc0
BOOL CRegKeyUndo::Write(HANDLE file) {
    if (!WriteDword(file, UNDO_REGKEY) || !WriteDword(file, (DWORD)(UINT_PTR)m_hRoot)
        || !WriteBlock(file, m_pszKey, lstrlenA(m_pszKey) + 1) || !WriteDword(file, m_dwFlags))
        return FALSE;
    return TRUE;
}

// 1.00 INSTALL: 00412f80 1.00 DIIUnin: 00402e30
BOOL CRegKeyUndo::Read(HANDLE file) {
    if (!ReadDword(file, (DWORD *)&m_hRoot) || !ReadBlock(file, (void **)&m_pszKey, NULL)
        || !ReadDword(file, &m_dwFlags))
        return FALSE;
    return TRUE;
}

// Bug kept: with no Windows directory the drive letter comes from an uninitialized buffer.
// Two clusters of the Windows drive. 1.00 INSTALL: 00412fd0
DWORD CRegKeyUndo::GetSpace() {
    char windir[MAX_PATH];
    GetWindowsDir(windir, MAX_PATH, TRUE);
    return GetDriveClusterSize(windir[0]) * 2;
}

// Folded with CRegValueUndo::AddSpace. 1.00 INSTALL: 004134a0
BOOL CRegKeyUndo::AddSpace(BOOL) {
    char windir[MAX_PATH];
    GetWindowsDir(windir, MAX_PATH, TRUE);
    windir[1] = 0;
    AddDriveNeed(windir, GetSpace());
    return TRUE;
}

// The scalar deleting destructor is 00413020. 1.00 INSTALL: 00413000 1.00 DIIUnin: 00402e80
CRegValueUndo::CRegValueUndo() {
    m_hRoot = NULL;
    m_pszKey = NULL;
    m_pszValue = NULL;
    m_dwType = 0;
    m_dwDataSize = 0;
    m_pData = NULL;
}

// 1.00 INSTALL: 00413050 1.00 DIIUnin: 00402ed0
CRegValueUndo::~CRegValueUndo() {
    SafeFree(m_pszValue);
    SafeFree(m_pszKey);
    SafeFree(m_pData);
}































































// The size comes from the type: 4 for a DWORD, the string with its NUL, the list with its final
// NUL, `size` for binary data, and 0 (no data) for any other type. 1.00 INSTALL: 004130d0
void CRegValueUndo::SetData(DWORD type, const void *data, DWORD size) {
    SafeFree(m_pData);
    m_dwType = type;
    if (type == REG_DWORD)
        m_dwDataSize = 4;
    else if (type == REG_SZ)
        m_dwDataSize = lstrlenA((LPCSTR)data) + 1;
    else if (type == REG_MULTI_SZ)
        m_dwDataSize = StrListSize((LPCSTR)data) + 1;
    else if (type == REG_BINARY)
        m_dwDataSize = size;
    else
        m_dwDataSize = 0;
    if (m_dwDataSize) {
        m_pData = (LPBYTE)SMemAlloc(m_dwDataSize, __FILE__, __LINE__, 0);
        memcpy(m_pData, data, m_dwDataSize);
    }
    else
        m_pData = NULL;
}

// 1.00 INSTALL: 00413180
void CRegValueUndo::Set(HKEY root, LPCSTR subkey, LPCSTR value, DWORD type, const void *data, DWORD size) {
    SafeFree(m_pszValue);
    SafeFree(m_pszKey);
    SafeFree(m_pData);
    m_hRoot = root;
    m_pszKey = StrDupOrNull(subkey);
    m_pszValue = StrDupOrNull(value);
    SetData(type, data, size);
}

// Bug kept: the key is closed only when the delete succeeded.
// Deletes the value; the saved type and data are not restored. 1.00 INSTALL: 00413230 1.00 DIIUnin: 00402f50
BOOL CRegValueUndo::Undo() {
    HKEY key = RegOpen(m_hRoot, m_pszKey, FALSE);
    if (key && RegDeleteVal(key, m_pszValue))
        RegClose(key);
    return TRUE;
}







































// Bug kept: when the write fails the key is not closed.
// Opens the key, read-write, and writes the value. 1.00 INSTALL: 00413270
BOOL CRegValueUndo::DoApply() {
    char buffer[0x1000];

    if (IsInstallAborted())
        return FALSE;
    HKEY key = RegOpen(m_hRoot, m_pszKey, FALSE);
    if (key && RegWriteValue(key, m_pszValue, m_dwType, m_pData, m_dwDataSize) && RegClose(key))
        return TRUE;
    FormatErrorMessage(__FILE__, __LINE__, GetLastError(), buffer, IDS_CANT_CREATE_VALUE, RegRootName(m_hRoot), m_pszKey, m_pszValue);
    return ReportError(IDD_INSTALL_ERROR, buffer);
}

// 1.00 INSTALL: 00413340 1.00 DIIUnin: 00402f90
BOOL CRegValueUndo::Write(HANDLE file) {
    if (!WriteDword(file, UNDO_REGVALUE) || !WriteDword(file, (DWORD)(UINT_PTR)m_hRoot)
        || !WriteBlock(file, m_pszKey, lstrlenA(m_pszKey) + 1)
        || !WriteBlock(file, m_pszValue, lstrlenA(m_pszValue) + 1) || !WriteDword(file, m_dwType)
        || !WriteBlock(file, m_pData, m_dwDataSize))
        return FALSE;
    return TRUE;
}

// 1.00 INSTALL: 004133e0 1.00 DIIUnin: 00403030
BOOL CRegValueUndo::Read(HANDLE file) {
    if (!ReadDword(file, (DWORD *)&m_hRoot) || !ReadBlock(file, (void **)&m_pszKey, NULL)
        || !ReadBlock(file, (void **)&m_pszValue, NULL) || !ReadDword(file, &m_dwType)
        || !ReadBlock(file, (void **)&m_pData, &m_dwDataSize))
        return FALSE;
    return TRUE;
}

// The data plus two clusters of the Windows drive (same bug as CRegKeyUndo::GetSpace).
// 1.00 INSTALL: 00413460
DWORD CRegValueUndo::GetSpace() {
    char windir[MAX_PATH];
    GetWindowsDir(windir, MAX_PATH, TRUE);
    return m_dwDataSize + GetDriveClusterSize(windir[0]) * 2;
}

// Counts the space on the Windows drive (the directory cut to its drive letter). Also
// CRegKeyUndo's (folded). 1.00 INSTALL: 004134a0
BOOL CRegValueUndo::AddSpace(BOOL) {
    char windir[MAX_PATH];
    GetWindowsDir(windir, MAX_PATH, TRUE);
    windir[1] = 0;
    AddDriveNeed(windir, GetSpace());
    return TRUE;
}
