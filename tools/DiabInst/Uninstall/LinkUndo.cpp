// DiabInst LinkUndo.cpp: the shortcut record (type 3). The installer's copy has the unit's __FILE__
// (INSTALL.EXE 0x412739-0x4128a0).
#include "Undo.h"

// 1.00 DIIUnin: 004029b0
CLinkUndo::CLinkUndo() {
    m_pszPath = NULL;
    m_psz08 = NULL;
    m_psz0C = NULL;
}

// 1.00 DIIUnin: 00402a00 (the scalar deleting destructor is 004029d0)
CLinkUndo::~CLinkUndo() {
    SafeFree(m_pszPath);
    SafeFree(m_psz08);
    SafeFree(m_psz0C);
}

// 1.00 DIIUnin: 00402a80
BOOL CLinkUndo::Undo() {
    if (FileExists(m_pszPath, "", 0))
        DeleteFileA(m_pszPath);
    return TRUE;
}

BOOL CLinkUndo::DoApply() {
    return FALSE;
}

// 1.00 DIIUnin: 00402ab0
BOOL CLinkUndo::Write(HANDLE file) {
    if (!WriteDword(file, UNDO_LINK) || !WriteBlock(file, m_pszPath, lstrlenA(m_pszPath) + 1))
        return FALSE;
    return TRUE;
}

// 1.00 DIIUnin: 00402b00
BOOL CLinkUndo::Read(HANDLE file) {
    m_pszPath = NULL;
    return ReadBlock(file, (void **)&m_pszPath, NULL);
}
