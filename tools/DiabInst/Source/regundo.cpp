// DiabInst regundo.cpp: the registry key record (type 0x10) and the registry value record (type
// 0x20). The installer's copy has the unit's __FILE__ (INSTALL.EXE 0x412ed5-0x41330d).
#include "Undo.h"

// 1.00 DIIUnin: 00402ce0
CRegKeyUndo::CRegKeyUndo() {
    m_hRoot = NULL;
    m_pszKey = NULL;
    m_dwFlags = 0;
}

// 1.00 DIIUnin: 00402d30 (the scalar deleting destructor is 00402d00)
CRegKeyUndo::~CRegKeyUndo() {
    SafeFree(m_pszKey);
}

// The result of the delete is kept and not used. 1.00 DIIUnin: 00402d70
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

BOOL CRegKeyUndo::DoApply() {
    return FALSE;
}

// 1.00 DIIUnin: 00402dc0
BOOL CRegKeyUndo::Write(HANDLE file) {
    if (!WriteDword(file, UNDO_REGKEY) || !WriteDword(file, (DWORD)(UINT_PTR)m_hRoot)
        || !WriteBlock(file, m_pszKey, lstrlenA(m_pszKey) + 1) || !WriteDword(file, m_dwFlags))
        return FALSE;
    return TRUE;
}

// 1.00 DIIUnin: 00402e30
BOOL CRegKeyUndo::Read(HANDLE file) {
    if (!ReadDword(file, (DWORD *)&m_hRoot) || !ReadBlock(file, (void **)&m_pszKey, NULL)
        || !ReadDword(file, &m_dwFlags))
        return FALSE;
    return TRUE;
}

// 1.00 DIIUnin: 00402e80
CRegValueUndo::CRegValueUndo() {
    m_hRoot = NULL;
    m_pszKey = NULL;
    m_pszValue = NULL;
    m_dwType = 0;
    m_dwDataSize = 0;
    m_pData = NULL;
}

// 1.00 DIIUnin: 00402ed0 (the scalar deleting destructor is 00402ea0)
CRegValueUndo::~CRegValueUndo() {
    SafeFree(m_pszValue);
    SafeFree(m_pszKey);
    SafeFree(m_pData);
}

// Deletes the value. Blizzard's bug, kept: the key is closed only when the delete succeeded.
// The saved type and data are not restored. 1.00 DIIUnin: 00402f50
BOOL CRegValueUndo::Undo() {
    HKEY key = RegOpen(m_hRoot, m_pszKey, FALSE);
    if (key && RegDeleteVal(key, m_pszValue))
        RegClose(key);
    return TRUE;
}

BOOL CRegValueUndo::DoApply() {
    return FALSE;
}

// 1.00 DIIUnin: 00402f90
BOOL CRegValueUndo::Write(HANDLE file) {
    if (!WriteDword(file, UNDO_REGVALUE) || !WriteDword(file, (DWORD)(UINT_PTR)m_hRoot)
        || !WriteBlock(file, m_pszKey, lstrlenA(m_pszKey) + 1)
        || !WriteBlock(file, m_pszValue, lstrlenA(m_pszValue) + 1) || !WriteDword(file, m_dwType)
        || !WriteBlock(file, m_pData, m_dwDataSize))
        return FALSE;
    return TRUE;
}

// 1.00 DIIUnin: 00403030
BOOL CRegValueUndo::Read(HANDLE file) {
    if (!ReadDword(file, (DWORD *)&m_hRoot) || !ReadBlock(file, (void **)&m_pszKey, NULL)
        || !ReadBlock(file, (void **)&m_pszValue, NULL) || !ReadDword(file, &m_dwType)
        || !ReadBlock(file, (void **)&m_pData, &m_dwDataSize))
        return FALSE;
    return TRUE;
}
