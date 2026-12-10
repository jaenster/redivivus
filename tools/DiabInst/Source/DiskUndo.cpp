// DiabInst DiskUndo.cpp (D:\D2\Tools\DiabInst\Source\DiskUndo.cpp): the file record (type 1) and
// the directory record (type 2). Applying a file record copies the file from the disc or the setup
// MPQs, or adds it to an MPQ archive, optionally encrypted; applying a directory record creates it.
#include <stdio.h>
#include <string.h>
#include "Undo.h"
#include "Crypt.h"


// The scalar deleting destructor is 00411c20; the base's is 00411c50. 1.00 INSTALL: 00411c00 1.00 DIIUnin: 004026b0
CFileUndo::CFileUndo() {
    m_pszSource = NULL;
    m_pszPath = NULL;
    m_pszArchive = NULL;
    m_dwFlags = 0;
    m_pszExtra = NULL;
}

// 1.00 INSTALL: 00411c80 1.00 DIIUnin: 00402730
CFileUndo::~CFileUndo() {
    SafeFree(m_pszSource);
    SafeFree(m_pszPath);
    SafeFree(m_pszArchive);
    SafeFree(m_pszExtra);
}

// 1.00 INSTALL: 00411d10
void CFileUndo::Set(LPCSTR source, LPCSTR path, LPCSTR archive, DWORD flags, LPCSTR extra) {
    SafeFree(m_pszSource);
    SafeFree(m_pszPath);
    SafeFree(m_pszArchive);
    SafeFree(m_pszExtra);
    m_pszSource = StrDupOrNull(source);
    m_pszPath = StrDupOrNull(path);
    m_pszArchive = StrDupOrNull(archive);
    m_dwFlags = flags;
    m_pszExtra = StrDupOrNull(extra);
}

// Deletes the file, unless it went into an archive or replaced a file in use.
// 1.00 INSTALL: 00411dd0 1.00 DIIUnin: 004027c0
BOOL CFileUndo::Undo() {
    if (!(m_dwFlags & FILEUNDO_INTOMPQ) && !(m_dwFlags & FILEUNDO_REPLACE) && FileExists(m_pszPath, "", 0))
        DeleteFileA(m_pszPath);
    return TRUE;
}









































































































// Bug kept: a source that does not load is not noticed; the encrypting path then copies from NULL
// and the archive gets a NULL buffer.
// Installs the file. Into an archive: the data is the source file (or the string m_pszExtra), one
// byte longer than the file to take its NUL, encrypted when a flag says so, and added with
// MpqUtil. Otherwise the file is copied, or replaced while in use. 1.00 INSTALL: 00411e10
BOOL CFileUndo::DoApply() {
    if (IsInstallAborted())
        return FALSE;
    if (m_dwFlags & FILEUNDO_SKIP)
        return TRUE;
    if (m_dwFlags & FILEUNDO_RESERVE)
        return TRUE;

    if (m_dwFlags & FILEUNDO_INTOMPQ) {
        DWORD size = 0;
        LPBYTE data;
        LPCSTR key;
        char generated[0x1000];

        if (m_dwFlags & FILEUNDO_DATA) {
            size = lstrlenA(m_pszExtra);
            data = (LPBYTE)StrDup(m_pszExtra);
            RandomString(generated, 20);
            key = generated;
        }
        else {
            if (m_dwFlags & FILEUNDO_FROMMPQ)
                data = (LPBYTE)LoadMpqFile(m_pszSource, &size);
            else
                data = (LPBYTE)LoadFile(m_pszSource, &size);
            key = m_pszExtra;
        }
        if (m_dwFlags & (FILEUNDO_DATA | FILEUNDO_ENCRYPT)) {
            DWORD encoded = EncodedSize(++size);
            if (encoded > size) {
                LPBYTE buffer = (LPBYTE)SMemAlloc(encoded, __FILE__, __LINE__, 0);
                memcpy(buffer, data, size);
                SafeFree(data);
                data = buffer;
            }
            EncodeData(data, size, encoded, key);
            size = encoded;
        }
        BOOL result = MpqAddData(m_pszArchive, m_pszPath, data, size, 0x1000,
                                  (m_dwFlags & FILEUNDO_MPQPLAIN) ? 0x00001 : 0x30201);
        SafeFree(data);
        return result;
    }




















    if (m_dwFlags & FILEUNDO_REPLACE) {
        if (InstallSystemFile(m_pszSource, m_pszPath, m_dwFlags & FILEUNDO_FROMMPQ))
            return TRUE;
        if (IsInstallAborted())
            return FALSE;
        char buffer[0x1000];
        FormatErrorMessage(__FILE__, __LINE__, GetLastError(), buffer, IDS_CANT_COPY, m_pszSource);
        return ReportError(IDD_INSTALL_ERROR, buffer);
    }






    BOOL copied;
    if (m_dwFlags & FILEUNDO_DISC)
        copied = CopySourceFile(m_pszSource, m_pszPath, m_pszExtra, m_dwFlags);
    else if (m_dwFlags & FILEUNDO_FROMMPQ)
        copied = ExtractArchiveFile(m_pszSource, m_pszPath, m_dwFlags);
    else
        copied = CopySourceFile(m_pszSource, m_pszPath, "", m_dwFlags);
    if (!copied) {
        if (IsInstallAborted())
            return FALSE;
        char buffer[0x1000];
        FormatErrorMessage(__FILE__, __LINE__, GetLastError(), buffer, IDS_CANT_COPY, m_pszSource);
        return ReportError(IDD_INSTALL_ERROR, buffer);
    }
    if (m_dwFlags & FILEUNDO_BOOTDELETE)
        DeleteFileOnReboot(m_pszPath);
    return TRUE;
}

// Only the path goes to the file, and nothing for a file that is not logged or went into an
// archive. The uninstaller's copy has no flag tests. 1.00 INSTALL: 004120d0
BOOL CFileUndo::Write(HANDLE file) {
    if (m_dwFlags & FILEUNDO_NOLOG)
        return TRUE;
    if (m_dwFlags & FILEUNDO_INTOMPQ)
        return TRUE;
    if (!WriteDword(file, UNDO_FILE) || !WriteBlock(file, m_pszPath, lstrlenA(m_pszPath) + 1))
        return FALSE;
    return TRUE;
}

// 1.00 INSTALL: 00412140 1.00 DIIUnin: 00402850
BOOL CFileUndo::Read(HANDLE file) {
    m_pszSource = NULL;
    m_pszArchive = NULL;
    m_dwFlags = 0;
    m_pszExtra = NULL;
    return ReadBlock(file, (void **)&m_pszPath, NULL);
}

// The file's size (encrypted size for encrypted data) plus one cluster of its drive. For a disc
// spec it is the megabytes after the '_'. Unlike DoApply, the size has no byte added for the NUL.
// 1.00 INSTALL: 00412170
DWORD CFileUndo::GetSpace() {
    if (m_dwFlags & FILEUNDO_RESERVE)
        return 0x20000;
    if (m_dwFlags & FILEUNDO_SKIP)
        return 0;
    if (m_dwFlags & FILEUNDO_DISC) {
        long megabytes = 0;
        char label[0x100];
        sscanf(m_pszExtra, "%[^_]_%ld", label, &megabytes);
        return megabytes << 20;
    }

    DWORD size = 0;
    if (m_dwFlags & FILEUNDO_DATA)
        size = EncodedSize(lstrlenA(m_pszExtra));
    else {
        BOOL found;
        if (m_dwFlags & FILEUNDO_FROMMPQ)
            found = GetArchiveFileSize(m_pszSource, &size, FALSE);
        else
            found = GetFileSizeByName(m_pszSource, &size, NULL);
        if (!found)
            return 0;
    }
    if (m_dwFlags & FILEUNDO_ENCRYPT)
        size = EncodedSize(size);
    if (m_dwFlags & FILEUNDO_INTOMPQ)
        return size + GetDriveClusterSize(m_pszArchive[0]);
    return size + GetDriveClusterSize(m_pszPath[0]);
}

// Waits until the source can be found, then adds the space to the target's drive. A missing source
// asks for a retry, three times in the whole install; after that it loops without asking (the copy
// helpers may still prompt for the disc). Without `prompt` a missing source fails at once.
// 1.00 INSTALL: 00412270
BOOL CFileUndo::AddSpace(BOOL prompt) {
    if (m_dwFlags & FILEUNDO_SKIP)
        return TRUE;
    do {
        if (IsInstallAborted())
            return FALSE;
        if (!(m_dwFlags & (FILEUNDO_RESERVE | FILEUNDO_DATA))) {
            BOOL missing;
            if (m_dwFlags & FILEUNDO_FROMMPQ)
                missing = !FileExistsInArchive(m_pszSource);
            else
                missing = !FileExists(m_pszSource, m_pszExtra, TRUE);
            if (missing) {
                if (IsInstallAborted())
                    return FALSE;
                if (++g_dwMissingRetries <= 3) {
                    if (!prompt)
                        return FALSE;
                    if (!PromptRetry(m_pszSource))
                        return FALSE;
                }
                continue;
            }
        }
        if (m_dwFlags & FILEUNDO_INTOMPQ)
            AddDriveNeed(m_pszArchive, GetSpace());
        else
            AddDriveNeed(m_pszPath, GetSpace());
        return TRUE;
    } while (!(m_dwFlags & FILEUNDO_SKIP));
    return TRUE;
}





















































































































// 1.00 INSTALL: 00412350 1.00 DIIUnin: 00402880
CDirUndo::CDirUndo() {
    m_pszPath = NULL;
}

// The scalar deleting destructor is 00412360. 1.00 INSTALL: 00412390 1.00 DIIUnin: 004028c0
CDirUndo::~CDirUndo() {
    SafeFree(m_pszPath);
}

// Drops one trailing backslash. Bug kept: a NULL path reads the byte before address 0.
// 1.00 INSTALL: 004123d0
void CDirUndo::Set(LPCSTR path) {
    SafeFree(m_pszPath);
    m_pszPath = StrDupOrNull(path);
    LPSTR last = m_pszPath + lstrlenA(m_pszPath) - 1;
    if (*last == '\\')
        *last = 0;
}

// 1.00 INSTALL: 00412420 1.00 DIIUnin: 00402900
BOOL CDirUndo::Undo() {
    if (IsDirectory(m_pszPath))
        RemoveDirectoryA(m_pszPath);
    return TRUE;
}

// Creates the directory and its parents. 1.00 INSTALL: 00412450
BOOL CDirUndo::DoApply() {
    char buffer[0x1000];

    if (IsInstallAborted())
        return FALSE;
    if (CreateDirTree(m_pszPath))
        return TRUE;
    FormatErrorMessage(__FILE__, __LINE__, GetLastError(), buffer, IDS_CANT_CREATE_DIR, m_pszPath);
    return ReportError(IDD_INSTALL_ERROR, buffer);
}

// 1.00 INSTALL: 004124d0 1.00 DIIUnin: 00402930
BOOL CDirUndo::Write(HANDLE file) {
    if (!WriteDword(file, UNDO_DIR) || !WriteBlock(file, m_pszPath, lstrlenA(m_pszPath) + 1))
        return FALSE;
    return TRUE;
}

// 1.00 INSTALL: 00412520 1.00 DIIUnin: 00402980
BOOL CDirUndo::Read(HANDLE file) {
    return ReadBlock(file, (void **)&m_pszPath, NULL);
}

// Two clusters. 1.00 INSTALL: 00412540
DWORD CDirUndo::GetSpace() {
    return GetDriveClusterSize(m_pszPath[0]) * 2;
}

// Folded with CLinkUndo::AddSpace; the copy kept is LinkUndo.cpp's. 1.00 INSTALL: 00412970
BOOL CDirUndo::AddSpace(BOOL) {
    AddDriveNeed(m_pszPath, GetSpace());
    return TRUE;
}
