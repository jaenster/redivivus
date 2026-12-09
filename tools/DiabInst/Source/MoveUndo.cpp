// DiabInst MoveUndo.cpp: the move record (type 4). The installer's copy has the unit's __FILE__
// (INSTALL.EXE 0x412bc8-0x412c26).
#include "Undo.h"

// 1.00 DIIUnin: 00402b20
CMoveUndo::CMoveUndo() {
    m_pszFrom = NULL;
    m_pszTo = NULL;
}

// 1.00 DIIUnin: 00402b70 (the scalar deleting destructor is 00402b40)
CMoveUndo::~CMoveUndo() {
    SafeFree(m_pszFrom);
    SafeFree(m_pszTo);
}

// Moves the file or directory back. 1.00 DIIUnin: 00402bd0
BOOL CMoveUndo::Undo() {
    if (m_pszTo && (FileExists(m_pszTo, "", 0) || IsDirectory(m_pszTo)))
        MoveFileA(m_pszTo, m_pszFrom);
    return TRUE;
}

BOOL CMoveUndo::DoApply() {
    return FALSE;
}

// A move that never happened writes nothing. 1.00 DIIUnin: 00402c20
BOOL CMoveUndo::Write(HANDLE file) {
    if (!m_pszTo)
        return TRUE;
    if (!WriteDword(file, UNDO_MOVE) || !WriteBlock(file, m_pszFrom, lstrlenA(m_pszFrom) + 1)
        || !WriteBlock(file, m_pszTo, lstrlenA(m_pszTo) + 1))
        return FALSE;
    return TRUE;
}

// 1.00 DIIUnin: 00402ca0
BOOL CMoveUndo::Read(HANDLE file) {
    if (!ReadBlock(file, (void **)&m_pszFrom, NULL) || !ReadBlock(file, (void **)&m_pszTo, NULL))
        return FALSE;
    return TRUE;
}
