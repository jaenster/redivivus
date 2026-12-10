// DiabInst FileUtil.cpp (D:\D2\Tools\DiabInst\Source\FileUtil.cpp): paths, directory walks and
// the dword/block reads and writes of the undo file. The uninstaller links only part of the unit;
// the blank stretches stand for the code it leaves out, so that ReadDword's error report sits on
// line 1311 and ReadBlock's allocation on line 1340, the lines the 1.00 binary passes. The
// installer's newer FileUtil.cpp has the same two at lines 1404 and 1433.
#include <string.h>
#include "DiabInst.h"

// Appends `name` to `path`, with a backslash between them when neither has one; a path of "." or
// ".\" is replaced. `pathsize` is not used. 1.00 DIIUnin: 004012e0
void AppendPath(LPSTR path, LPCSTR name, int) {
    int pathlength = lstrlenA(path);
    int namelength = lstrlenA(name);
    lstrlenA(name);
    if (!lstrcmpA(path, ".") || !lstrcmpA(path, ".\\")) {
        lstrcpyA(path, name);
        return;
    }
    if (pathlength > 0 && path[pathlength - 1] != '\\' && namelength > 0 && name[0] != '\\')
        lstrcatA(path, "\\");
    lstrcatA(path, name);
}

// TRUE when `path` can be made the current directory; the current directory and the last error
// are kept. 1.00 DIIUnin: 00401360
BOOL IsDirectory(LPCSTR path) {
    char current[MAX_PATH];
    GetCurrentDirectoryA(MAX_PATH, current);
    BOOL result = (SetCurrentDirectoryA(path) == TRUE);
    DWORD error = GetLastError();
    SetCurrentDirectoryA(current);
    SetLastError(error);
    return result;
}

// Removes the directories under `path` and then `path` itself, as far as they are empty: no file is
// deleted. *removed says whether `path` went; the recursion passes the same pointer, so the
// innermost call resets it first. 1.00 DIIUnin: 004013c0
BOOL DeleteDirTree(LPCSTR path, BOOL *removed) {
    WIN32_FIND_DATAA find;
    char search[MAX_PATH];
    char subdir[MAX_PATH];

    strcpy(search, path);
    AppendPath(search, "*", MAX_PATH);
    if (removed)
        *removed = FALSE;

    HANDLE handle = FindFirstFileA(search, &find);
    if (handle == INVALID_HANDLE_VALUE)
        return TRUE;
    do {
        if (find.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            if (strcmp(find.cFileName, ".") && strcmp(find.cFileName, "..")) {
                strcpy(subdir, path);
                AppendPath(subdir, find.cFileName, MAX_PATH);
                if (!DeleteDirTree(subdir, removed)) {
                    DWORD error = GetLastError();
                    FindClose(handle);
                    SetLastError(error);
                    return FALSE;
                }
            }
        }
    } while (FindNextFileA(handle, &find));
    if (!FindClose(handle))
        return FALSE;

    if (RemoveDirectoryA(path) && removed)
        *removed = TRUE;
    return TRUE;
}

// Deletes the files with extension `extension` under `path`, recursively. 1.00 DIIUnin: 00401590
BOOL DeleteFilesByExt(LPCSTR path, LPCSTR extension) {
    WIN32_FIND_DATAA find;
    char subdir[MAX_PATH];
    char filename[MAX_PATH];
    char search[MAX_PATH];

    strcpy(search, path);
    AppendPath(search, "*", MAX_PATH);

    HANDLE handle = FindFirstFileA(search, &find);
    if (handle == INVALID_HANDLE_VALUE)
        return TRUE;
    do {
        if (find.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            if (strcmp(find.cFileName, ".") && strcmp(find.cFileName, "..")) {
                strcpy(subdir, path);
                AppendPath(subdir, find.cFileName, MAX_PATH);
                if (!DeleteFilesByExt(subdir, extension)) {
                    DWORD error = GetLastError();
                    FindClose(handle);
                    SetLastError(error);
                    return FALSE;
                }
            }
        } else if (HasExtension(find.cFileName, extension)) {
            strcpy(filename, path);
            AppendPath(filename, find.cFileName, MAX_PATH);
            if (!DeleteFileA(filename)) {
                DWORD error = GetLastError();
                FindClose(handle);
                SetLastError(error);
                return FALSE;
            }
        }
    } while (FindNextFileA(handle, &find));
    return FindClose(handle) ? TRUE : FALSE;
}

// TRUE when the text after the last '.' of `filename` is `extension`, ignoring case.
// 1.00 DIIUnin: 004017d0
BOOL HasExtension(LPCSTR filename, LPCSTR extension) {
    LPCSTR dot = strrchr(filename, '.');
    if (!dot)
        return FALSE;
    return !lstrcmpiA(dot + 1, extension);
}

// The bytes in the files under `path`, recursively; with an extension only the files that have it
// count in each directory. Directories are walked whatever their name. 1.00 DIIUnin: 00401800
BOOL GetDirSize(LPCSTR path, DWORD *size, LPCSTR extension) {
    WIN32_FIND_DATAA find;
    char filename[MAX_PATH];
    char search[MAX_PATH];
    DWORD bytes;

    VALIDATEBEGIN;
    VALIDATE(size);
    VALIDATEEND;

    *size = 0;
    if (extension)
        wsprintfA(search, "%s\\*.%s", path, extension);
    else
        wsprintfA(search, "%s\\*", path);

    HANDLE handle = FindFirstFileA(search, &find);
    if (handle != INVALID_HANDLE_VALUE) {
        do {
            if (!(find.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) {
                strcpy(filename, path);
                AppendPath(filename, find.cFileName, MAX_PATH);
                if (!GetFileSizeByName(filename, &bytes, NULL)) {
                    DWORD error = GetLastError();
                    FindClose(handle);
                    SetLastError(error);
                    return FALSE;
                }
                *size += bytes;
            }
        } while (FindNextFileA(handle, &find));
        if (!FindClose(handle))
            return FALSE;
    }

    wsprintfA(search, "%s\\*", path);
    handle = FindFirstFileA(search, &find);
    if (handle == INVALID_HANDLE_VALUE)
        return TRUE;
    do {
        if (find.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            if (strcmp(find.cFileName, ".") && strcmp(find.cFileName, "..")) {
                strcpy(filename, path);
                AppendPath(filename, find.cFileName, MAX_PATH);
                if (!GetDirSize(filename, &bytes, extension)) {
                    DWORD error = GetLastError();
                    FindClose(handle);
                    SetLastError(error);
                    return FALSE;
                }
                *size += bytes;
            }
        }
    } while (FindNextFileA(handle, &find));
    if (!FindClose(handle))
        return FALSE;
    return TRUE;
}

// TRUE when `filename` opens for reading. Every caller passes two more arguments ("" and 0) that the
// 1.00 function does not read. 1.00 DIIUnin: 00401ad0
BOOL FileExists(LPCSTR filename, LPCSTR, DWORD) {
    VALIDATEBEGIN;
    VALIDATE(filename);
    VALIDATEEND;

    HANDLE handle = CreateFileA(filename, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (handle == INVALID_HANDLE_VALUE)
        return FALSE;
    CloseHandle(handle);
    return TRUE;
}

// 1.00 DIIUnin: 00401b20
BOOL GetFileSizeByName(LPCSTR filename, DWORD *size, DWORD *sizehigh) {
    VALIDATEBEGIN;
    VALIDATE(filename);
    VALIDATE(size);
    VALIDATEEND;

    HANDLE handle = CreateFileA(filename, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_ARCHIVE, NULL);
    if (handle == INVALID_HANDLE_VALUE)
        return FALSE;
    *size = GetFileSize(handle, sizehigh);
    if (!CloseHandle(handle))
        return FALSE;
    if (*size == INVALID_FILE_SIZE && (!sizehigh || GetLastError() != NO_ERROR))
        return FALSE;
    return TRUE;
}

// 1.00 DIIUnin: 00401bb0
BOOL WriteDword(HANDLE file, DWORD value) {
    DWORD written;

    VALIDATEBEGIN;
    VALIDATE(file);
    VALIDATEEND;

    if (!WriteFile(file, &value, sizeof(value), &written, NULL))
        return FALSE;
    return written == sizeof(value);
}

// A block is its length as a dword, then the bytes. 1.00 DIIUnin: 00401bf0
BOOL WriteBlock(HANDLE file, const void *data, DWORD bytes) {
    DWORD written;

    VALIDATEBEGIN;
    VALIDATE(file);
    VALIDATE(data);
    VALIDATEEND;

    if (!WriteDword(file, bytes))
        return FALSE;
    if (!WriteFile(file, data, bytes, &written, NULL))
        return FALSE;
    return written == bytes;
}
































































































































































































































































































































































































































































































































































































































































































































































































































































































































































































































































































// A read error is reported in the error dialog. At the end of the file the last error is
// ERROR_HANDLE_EOF. 1.00 DIIUnin: 00401c60
BOOL ReadDword(HANDLE file, DWORD *value) {
    DWORD read;

    VALIDATEBEGIN;
    VALIDATE(file);
    VALIDATE(value);
    VALIDATEEND;

    if (!ReadFile(file, value, sizeof(*value), &read, NULL)) {
        DWORD error = GetLastError();
        ErrorDialog(IDD_ERROR, NULL, TRUE, GetLastError(), __FILE__, __LINE__);
        SetLastError(error);
        return FALSE;
    }
    if (!read)
        SetLastError(ERROR_HANDLE_EOF);
    return read == sizeof(*value);
}




// Reads a block of under 4 KB into a new Storm allocation. 1.00 DIIUnin: 00401cf0
BOOL ReadBlock(HANDLE file, void **data, DWORD *size) {
    char buffer[0x1000];
    DWORD bytes;
    DWORD read;

    VALIDATEBEGIN;
    VALIDATE(file != INVALID_HANDLE_VALUE);
    VALIDATE(data);
    VALIDATEEND;

    if (!ReadDword(file, &bytes) || bytes >= sizeof(buffer))
        return FALSE;
    if (!ReadFile(file, buffer, bytes, &read, NULL) || read != bytes)
        return FALSE;
    if (size)
        *size = bytes;
    *data = SMemAlloc(bytes, __FILE__, __LINE__, 0);
    memcpy(*data, buffer, bytes);
    return TRUE;
}
