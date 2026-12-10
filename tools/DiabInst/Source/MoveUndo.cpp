// DiabInst MoveUndo.cpp (D:\D2\Tools\DiabInst\Source\MoveUndo.cpp): the move record (type 4).
// Applying it moves a file or directory; with no destination it deletes it instead, and such a
// record is not written to the undo file.
#include "Undo.h"


// The scalar deleting destructor is 004129c0. 1.00 INSTALL: 004129a0 1.00 DIIUnin: 00402b20
CMoveUndo::CMoveUndo() {
    m_pszFrom = NULL;
    m_pszTo = NULL;
}

// 1.00 INSTALL: 004129f0 1.00 DIIUnin: 00402b70
CMoveUndo::~CMoveUndo() {
    SafeFree(m_pszFrom);
    SafeFree(m_pszTo);
}

// 1.00 INSTALL: 00412a50
void CMoveUndo::Set(LPCSTR from, LPCSTR to) {
    SafeFree(m_pszFrom);
    SafeFree(m_pszTo);
    m_pszFrom = StrDupOrNull(from);
    m_pszTo = StrDupOrNull(to);
}

// Moves the file or directory back. 1.00 INSTALL: 00412ac0 1.00 DIIUnin: 00402bd0
BOOL CMoveUndo::Undo() {
    if (m_pszTo && (FileExists(m_pszTo, "", 0) || IsDirectory(m_pszTo)))
        MoveFileA(m_pszTo, m_pszFrom);
    return TRUE;
}





































































































// Without a destination: deletes the file, or the directory tree, if there is one. With one:
// MoveFile, which never overwrites. 1.00 INSTALL: 00412b10
BOOL CMoveUndo::DoApply() {
    BOOL removed;
    char buffer[0x1000];

    if (IsInstallAborted())
        return FALSE;
    if (!m_pszTo) {
        if (FileExists(m_pszFrom, "", 0)) {
            if (DeleteFileA(m_pszFrom))
                return TRUE;
        }
        else {
            if (!IsDirectory(m_pszFrom))
                return TRUE;
            removed = FALSE;
            if (DeleteDirTree(m_pszFrom, &removed) && removed)
                return TRUE;
        }
        FormatErrorMessage(__FILE__, __LINE__, GetLastError(), buffer, IDS_CANT_DELETE, m_pszFrom);
        return ReportError(IDD_INSTALL_ERROR, buffer);
    }





    if (MoveFileA(m_pszFrom, m_pszTo))
        return TRUE;
    FormatErrorMessage(__FILE__, __LINE__, GetLastError(), buffer, IDS_CANT_MOVE, m_pszFrom, m_pszTo);
    return ReportError(IDD_INSTALL_ERROR, buffer);
}

// A move that never happened writes nothing. 1.00 INSTALL: 00412c50 1.00 DIIUnin: 00402c20
BOOL CMoveUndo::Write(HANDLE file) {
    if (!m_pszTo)
        return TRUE;
    if (!WriteDword(file, UNDO_MOVE) || !WriteBlock(file, m_pszFrom, lstrlenA(m_pszFrom) + 1)
        || !WriteBlock(file, m_pszTo, lstrlenA(m_pszTo) + 1))
        return FALSE;
    return TRUE;
}

// 1.00 INSTALL: 00412cd0 1.00 DIIUnin: 00402ca0
BOOL CMoveUndo::Read(HANDLE file) {
    if (!ReadBlock(file, (void **)&m_pszFrom, NULL) || !ReadBlock(file, (void **)&m_pszTo, NULL))
        return FALSE;
    return TRUE;
}

// A move needs no disk space. Folded with CCtrlUndo::GetSpace. 1.00 INSTALL: 00411bd0
DWORD CMoveUndo::GetSpace() {
    return 0;
}

// Folded with CCtrlUndo::AddSpace. 1.00 INSTALL: 00411be0
BOOL CMoveUndo::AddSpace(BOOL) {
    return TRUE;
}
