// DiabInst LinkUndo.cpp (D:\D2\Tools\DiabInst\Source\LinkUndo.cpp): the shortcut record (type 3).
// Applying it writes a shell link (.lnk), a .pif for a batch file on Windows 9x, or an Internet
// shortcut for an http:// target.
#include <string.h>
#include "Undo.h"


// The scalar deleting destructor is 004125a0. 1.00 INSTALL: 00412580 1.00 DIIUnin: 004029b0
CLinkUndo::CLinkUndo() {
    m_pszPath = NULL;
    m_pszTarget = NULL;
    m_pszArgs = NULL;
}

// 1.00 INSTALL: 004125d0 1.00 DIIUnin: 00402a00
CLinkUndo::~CLinkUndo() {
    SafeFree(m_pszPath);
    SafeFree(m_pszTarget);
    SafeFree(m_pszArgs);
}





















































// Bug kept: when GetVersionEx fails the error is shown and the platform tested anyway, uninitialized.
// The shortcut file is `link` plus ".lnk", or ".pif" for a .bat target on Windows 9x or Win32s;
// for an http:// target it is `link` as given. 1.00 INSTALL: 00412650
void CLinkUndo::Set(LPCSTR link, LPCSTR target, LPCSTR args) {
    DWORD platform;
    char path[0x1000];

    SafeFree(m_pszPath);
    SafeFree(m_pszTarget);
    SafeFree(m_pszArgs);
    m_pszTarget = StrDupOrNull(target);
    m_pszArgs = StrDupOrNull(args);
    if (IsUrl(target)) {
        m_pszPath = StrDupOrNull(link);
        return;
    }

    LPCSTR extension = ".lnk";
    LPCSTR dot = strrchr(target, '.');
    if (dot && !lstrcmpiA(dot + 1, "bat")) {
        if (!GetWinVersion(&platform, NULL, NULL))
            ErrorDialog(IDD_INSTALL_ERROR, NULL, TRUE, GetLastError(), __FILE__, __LINE__);
        if (platform == VER_PLATFORM_WIN32_WINDOWS || platform == VER_PLATFORM_WIN32s)
            extension = ".pif";
    }
    strcpy(path, link);
    strcat(path, extension);
    m_pszPath = StrDup(path);
}

// 1.00 INSTALL: 004127e0 1.00 DIIUnin: 00402a80
BOOL CLinkUndo::Undo() {
    if (FileExists(m_pszPath, "", 0))
        DeleteFileA(m_pszPath);
    return TRUE;
}



























































// 1.00 INSTALL: 00412810
BOOL CLinkUndo::DoApply() {
    char buffer[0x1000];

    if (IsInstallAborted())
        return FALSE;
    if (IsUrl(m_pszTarget)) {
        if (CreateUrlShortcut(m_pszPath, m_pszTarget))
            return TRUE;
    }
    else if (CreateShortcut(m_pszPath, m_pszTarget, m_pszArgs))
        return TRUE;
    FormatErrorMessage(__FILE__, __LINE__, GetLastError(), buffer, IDS_CANT_CREATE_LINK, m_pszPath);
    return ReportError(IDD_INSTALL_ERROR, buffer);
}

// 1.00 INSTALL: 004128d0 1.00 DIIUnin: 00402ab0
BOOL CLinkUndo::Write(HANDLE file) {
    if (!WriteDword(file, UNDO_LINK) || !WriteBlock(file, m_pszPath, lstrlenA(m_pszPath) + 1))
        return FALSE;
    return TRUE;
}

// 1.00 INSTALL: 00412920 1.00 DIIUnin: 00402b00
BOOL CLinkUndo::Read(HANDLE file) {
    m_pszPath = NULL;
    return ReadBlock(file, (void **)&m_pszPath, NULL);
}

// Two clusters plus the length of the path. 1.00 INSTALL: 00412940
DWORD CLinkUndo::GetSpace() {
    return GetDriveClusterSize(m_pszPath[0]) * 2 + lstrlenA(m_pszPath);
}

// Also CDirUndo's (folded). 1.00 INSTALL: 00412970
BOOL CLinkUndo::AddSpace(BOOL) {
    AddDriveNeed(m_pszPath, GetSpace());
    return TRUE;
}
