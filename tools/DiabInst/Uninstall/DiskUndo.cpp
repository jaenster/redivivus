// DiabInst DiskUndo.cpp: the file record (type 1) and the directory record (type 2). The
// installer's copy has the unit's __FILE__ (INSTALL.EXE 0x411eeb-0x4124a7).
#include "Undo.h"

// 1.00 DIIUnin: 004026b0
CFileUndo::CFileUndo() {
    m_psz04 = NULL;
    m_pszPath = NULL;
    m_psz0C = NULL;
    m_dwFlags = 0;
    m_psz14 = NULL;
}

// 1.00 DIIUnin: 00402730 (the scalar deleting destructor is 004026d0)
CFileUndo::~CFileUndo() {
    SafeFree(m_psz04);
    SafeFree(m_pszPath);
    SafeFree(m_psz0C);
    SafeFree(m_psz14);
}

// Deletes the file, unless a flag says the installer did not create it. 1.00 DIIUnin: 004027c0
BOOL CFileUndo::Undo() {
    if (!(m_dwFlags & FILEUNDO_KEEP_20) && !(m_dwFlags & FILEUNDO_KEEP_100) && FileExists(m_pszPath, "", 0))
        DeleteFileA(m_pszPath);
    return TRUE;
}

BOOL CFileUndo::DoApply() {
    return FALSE;
}

// Only the path goes to the file. 1.00 DIIUnin: 00402800
BOOL CFileUndo::Write(HANDLE file) {
    if (!WriteDword(file, UNDO_FILE) || !WriteBlock(file, m_pszPath, lstrlenA(m_pszPath) + 1))
        return FALSE;
    return TRUE;
}

// 1.00 DIIUnin: 00402850
BOOL CFileUndo::Read(HANDLE file) {
    m_psz04 = NULL;
    m_psz0C = NULL;
    m_dwFlags = 0;
    m_psz14 = NULL;
    return ReadBlock(file, (void **)&m_pszPath, NULL);
}

// 1.00 DIIUnin: 00402880
CDirUndo::CDirUndo() {
    m_pszPath = NULL;
}

// 1.00 DIIUnin: 004028c0 (the scalar deleting destructor is 00402890)
CDirUndo::~CDirUndo() {
    SafeFree(m_pszPath);
}

// 1.00 DIIUnin: 00402900
BOOL CDirUndo::Undo() {
    if (IsDirectory(m_pszPath))
        RemoveDirectoryA(m_pszPath);
    return TRUE;
}

BOOL CDirUndo::DoApply() {
    return FALSE;
}

// 1.00 DIIUnin: 00402930
BOOL CDirUndo::Write(HANDLE file) {
    if (!WriteDword(file, UNDO_DIR) || !WriteBlock(file, m_pszPath, lstrlenA(m_pszPath) + 1))
        return FALSE;
    return TRUE;
}

// 1.00 DIIUnin: 00402980
BOOL CDirUndo::Read(HANDLE file) {
    return ReadBlock(file, (void **)&m_pszPath, NULL);
}
