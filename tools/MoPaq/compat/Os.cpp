// Ours, not original: the 2024 Storm/OsClient/bc API the MoPaq tools were written against, mapped
// onto Redivivus's 1.14d Storm.
//
// The 2024 OsClient W32 file layer (OsClient.dir src/W32/OsFile.cpp, src/OsFile.cpp, Path.obj,
// Time.obj) over Win32, written from the W3 2.0.1 debug disassembly. Paths are UTF-8 and go to the W
// APIs through a 260-character buffer, as OsClient does; OsClient's own converter (SUniConvertUTF8to16)
// rejects malformed UTF-8 where MultiByteToWideChar substitutes, which only matters for non-UTF-8
// input. Every constant the tools pass is the Win32 value and is passed through untranslated.
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include "storm.h"

namespace {

struct WidePath {
    wchar_t text[MAX_PATH];
    explicit WidePath(const char *utf8) {
        text[0] = 0;
        if (utf8 && !MultiByteToWideChar(CP_UTF8, 0, utf8, -1, text, MAX_PATH))
            text[MAX_PATH - 1] = 0;
    }
};

// UTF16ToUTF8: convert, then force a terminator at min(length - 1, size - 1).
void ToUtf8(const wchar_t *wide, char *dest, size_t destsize) {
    if (!destsize)
        return;
    int length = WideCharToMultiByte(CP_UTF8, 0, wide, -1, dest, (int)destsize, NULL, NULL);
    if (length <= 0) {
        length = WideCharToMultiByte(CP_UTF8, 0, wide, -1, NULL, 0, NULL, NULL);
        dest[destsize - 1] = 0;
        return;
    }
    size_t end = (size_t)length - 1 < destsize - 1 ? (size_t)length - 1 : destsize - 1;
    dest[end] = 0;
}

HANDLE H(HOSFILE file) {
    return (HANDLE)file;
}

} // namespace

HOSFILE OSAPI OsCreateFile(const char *filename, unsigned long access, unsigned long sharemode,
                           unsigned long disposition, unsigned long attributes) {
    if (!filename || disposition < CREATE_NEW || disposition > TRUNCATE_EXISTING)
        return (HOSFILE)INVALID_HANDLE_VALUE;
    WidePath path(filename);
    return (HOSFILE)CreateFileW(path.text, access, sharemode, NULL, disposition, attributes, NULL);
}

void OSAPI OsCloseFile(HOSFILE file) {
    if (H(file) != INVALID_HANDLE_VALUE)
        CloseHandle(H(file));
}

// Up to three attempts: a read failing with ERROR_INVALID_USER_BUFFER (0x6F8) or
// ERROR_NOT_ENOUGH_MEMORY (8) is retried after 10 ms from the saved position.
int OSAPI OsReadFile(HOSFILE file, void *buffer, unsigned long bytes, unsigned long *bytesread) {
    if (!buffer || !bytesread) {
        SErrSetLastError(87);
        return 0;
    }
    unsigned __int64 position = OsSetFilePointer(file, 0, FILE_CURRENT);
    BOOL result = FALSE;
    for (int attempt = 0; attempt < 3; ++attempt) {
        result = ReadFile(H(file), buffer, bytes, bytesread, NULL);
        if (result)
            break;
        DWORD error = GetLastError();
        if (error != ERROR_INVALID_USER_BUFFER && error != ERROR_NOT_ENOUGH_MEMORY)
            break;
        Sleep(10);
        OsSetFilePointer(file, (__int64)position, FILE_BEGIN);
    }
    return result;
}

int OSAPI OsWriteFile(HOSFILE file, const void *buffer, unsigned long bytes, unsigned long *byteswritten) {
    if (!buffer || !byteswritten) {
        SErrSetLastError(87);
        return 0;
    }
    return WriteFile(H(file), buffer, bytes, byteswritten, NULL);
}

unsigned __int64 OSAPI OsGetFileSize(HOSFILE file, unsigned __int64 errorresult) {
    if (H(file) == INVALID_HANDLE_VALUE)
        return errorresult;
    DWORD high = 0;
    DWORD low = GetFileSize(H(file), &high);
    if (low == INVALID_FILE_SIZE && GetLastError())
        return errorresult;
    return ((unsigned __int64)high << 32) | low;
}

unsigned __int64 OSAPI OsSetFilePointer(HOSFILE file, __int64 distance, unsigned long method) {
    LONG high = (LONG)(distance >> 32);
    DWORD low = SetFilePointer(H(file), (LONG)distance, &high, method);
    if (low == INVALID_SET_FILE_POINTER && GetLastError())
        return ~0ull;
    return ((unsigned __int64)(DWORD)high << 32) | low;
}

int OSAPI OsGetFileTime(HOSFILE file, OSFILETIME *creation, OSFILETIME *access, OSFILETIME *write) {
    return GetFileTime(H(file), (FILETIME *)creation, (FILETIME *)access, (FILETIME *)write);
}

int OSAPI OsGetFileTime(const char *filename, OSFILETIME *creation, OSFILETIME *access, OSFILETIME *write) {
    if (creation)
        creation->m_value = 0;
    if (access)
        access->m_value = 0;
    if (write)
        write->m_value = 0;
    HOSFILE file = OsCreateFile(filename, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, OPEN_EXISTING,
                                FILE_FLAG_SEQUENTIAL_SCAN);
    if (H(file) == INVALID_HANDLE_VALUE)
        return 0;
    int result = OsGetFileTime(file, creation, access, write);
    OsCloseFile(file);
    return result;
}

int OSAPI OsSetFileTime(HOSFILE file, const OSFILETIME *creation, const OSFILETIME *access,
                        const OSFILETIME *write) {
    return SetFileTime(H(file), (const FILETIME *)creation, (const FILETIME *)access, (const FILETIME *)write);
}

unsigned long OSAPI OsGetFileAttributes(const char *filename) {
    if (!filename) {
        SErrSetLastError(87);
        return 0;
    }
    WidePath path(filename);
    return GetFileAttributesW(path.text);
}

int OSAPI OsDeleteFile(const char *filename) {
    if (!filename) {
        SErrSetLastError(87);
        return 0;
    }
    WidePath path(filename);
    return DeleteFileW(path.text);
}

int OSAPI OsFileExists(const char *filename) {
    if (!filename || !*filename)
        return 0;
    WidePath path(filename);
    DWORD attributes = GetFileAttributesW(path.text);
    return attributes != INVALID_FILE_ATTRIBUTES && !(attributes & FILE_ATTRIBUTE_DIRECTORY);
}

// src/OsFile.cpp: both paths with '\' turned into '/', then CopyFileW. Returns non-zero on success.
int OSAPI OsCopyFile(const char *source, const char *dest, int failifexists) {
    if (!source || !dest) {
        SErrSetLastError(87);
        return 0;
    }
    char from[MAX_PATH], to[MAX_PATH];
    SStrCopySafe(from, source);
    SStrCopySafe(to, dest);
    for (char *p = from; *p; ++p)
        if (*p == '\\')
            *p = '/';
    for (char *p = to; *p; ++p)
        if (*p == '\\')
            *p = '/';
    WidePath wfrom(from), wto(to);
    return CopyFileW(wfrom.text, wto.text, failifexists) != 0;
}

// recursive: create every parent first, skipping the root ("C:\", "C:", or a "\\server\share\" prefix).
// A failure ends it unless !failifexists and the directory already exists.
int OSAPI OsCreateDirectory(const char *pathname, int recursive, int failifexists) {
    if (!pathname) {
        SErrSetLastError(87);
        return 0;
    }
    if (recursive) {
        char path[MAX_PATH];
        SStrCopySafe(path, pathname);
        char *curr = path;
        if (path[0] && path[1] == ':')
            curr = path + ((path[2] == '\\' || path[2] == '/') ? 3 : 2);
        else if ((path[0] == '\\' || path[0] == '/') && (path[1] == '\\' || path[1] == '/')) {
            int separators = 0;
            for (curr = path + 2; *curr && separators < 2; ++curr)
                if (*curr == '\\' || *curr == '/')
                    ++separators;
        }
        for (; *curr; ++curr) {
            if (*curr != '\\' && *curr != '/')
                continue;
            char saved = *curr;
            *curr = 0;
            WidePath prefix(path);
            if (!CreateDirectoryW(prefix.text, NULL) && (failifexists || GetLastError() != ERROR_ALREADY_EXISTS))
                return 0;
            *curr = saved;
        }
    }
    WidePath full(pathname);
    if (!CreateDirectoryW(full.text, NULL) && (failifexists || GetLastError() != ERROR_ALREADY_EXISTS))
        return 0;
    return 1;
}

int OSAPI OsGetCurrentDirectory(unsigned long buffersize, char *buffer) {
    if (!buffer) {
        SErrSetLastError(87);
        return 0;
    }
    wchar_t wide[MAX_PATH];
    if (!GetCurrentDirectoryW(MAX_PATH, wide))
        return 0;
    ToUtf8(wide, buffer, buffersize);
    return 1;
}

bool OSAPI OsGetFullPathName(const char *path, char *buffer, size_t buffersize) {
    WidePath wide(path);
    wchar_t full[MAX_PATH];
    DWORD length = GetFullPathNameW(wide.text, MAX_PATH, full, NULL);
    if (!length || length >= MAX_PATH)
        return false;
    int bytes = WideCharToMultiByte(CP_UTF8, 0, full, -1, NULL, 0, NULL, NULL);
    if (bytes <= 0 || (size_t)bytes > buffersize)
        return false;
    WideCharToMultiByte(CP_UTF8, 0, full, -1, buffer, bytes, NULL, NULL);
    return true;
}

// extension comes without the dot; an empty one strips the extension. The extension is the last '.'
// after the last separator. Works in place.
void OSAPI OsPathReplaceExtension(char *dest, size_t destsize, const char *source, const char *extension) {
    char temp[MAX_PATH * 2];
    SStrCopySafe(temp, source);
    char *dot = strrchr(temp, '.');
    char *slash = strrchr(temp, '\\');
    char *fslash = strrchr(temp, '/');
    if (fslash > slash)
        slash = fslash;
    if (dot && (!slash || dot > slash))
        *dot = 0;
    if (extension && *extension)
        SStrPrintf(dest, destsize, "%s.%s", temp, extension);
    else
        SStrPrintf(dest, destsize, "%s", temp);
}

// Not recursive. dir + '\' (unless it ends in a separator) + pattern; '.' and '..' skipped; an entry is
// passed when (attributes & attributemask) == attributes; name is the leaf only. Order is
// FindNextFile's.
bool OSAPI OsIterateFiles(const char *directory, const char *pattern,
                          bcFunction<bool(const OS_FILE_DATA64 &), 4> callback, unsigned long attributemask,
                          unsigned long attributes) {
    // 2024 OsFile.cpp:534-544: the directory in UTF-16, a '\\' added only when it is not empty and does
    // not already end in a separator (so "" searches the current directory), then the pattern.
    wchar_t search[MAX_PATH];
    int length = MultiByteToWideChar(CP_UTF8, 0, directory, -1, search, MAX_PATH);
    if (!length)
        return false;
    --length;
    if (length > 0 && search[length - 1] != L'/' && search[length - 1] != L'\\')
        search[length++] = L'\\';
    if (!MultiByteToWideChar(CP_UTF8, 0, pattern, -1, search + length, MAX_PATH - length))
        return false;
    WIN32_FIND_DATAW data;
    HANDLE find = FindFirstFileExW(search, FindExInfoBasic, &data, FindExSearchNameMatch, NULL, 0);
    if (find == INVALID_HANDLE_VALUE) {
        DWORD error = GetLastError();
        return error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND;
    }
    bool result = true;
    do {
        if (!wcscmp(data.cFileName, L".") || !wcscmp(data.cFileName, L".."))
            continue;
        if ((data.dwFileAttributes & attributemask) != attributes)
            continue;
        OS_FILE_DATA64 entry;
        entry.size = ((unsigned __int64)data.nFileSizeHigh << 32) | data.nFileSizeLow;
        entry.attributes = data.dwFileAttributes;
        if (!WideCharToMultiByte(CP_UTF8, 0, data.cFileName, -1, entry.name, sizeof(entry.name), NULL, NULL))
            continue;
        if (!callback(entry)) {
            result = false;
            break;
        }
    } while (FindNextFileW(find, &data));
    FindClose(find);
    return result;
}

FILE *OSAPI OsFOpen(const char *filename, const char *mode) {
    return fopen(filename, mode);
}

unsigned long OSAPI OsGetAsyncTimeMsPrecise() {
    static LARGE_INTEGER frequency;
    if (!frequency.QuadPart)
        QueryPerformanceFrequency(&frequency);
    LARGE_INTEGER counter;
    QueryPerformanceCounter(&counter);
    return (unsigned long)((counter.QuadPart * 1000) / frequency.QuadPart);
}
