// DiabInst FileUtil.cpp (D:\D2\Tools\DiabInst\Source\FileUtil.cpp): paths, directories, finding
// and copying the install files, and the undo file's dword/block I/O. This is the installer's
// copy (1.00 INSTALL 0x401c30-0x403890), newer than the uninstaller's; the blank stretch stands
// for code neither binary links, so that AppendPath's report sits on line 30, ReadDword's on 1404
// and ReadBlock's allocation on 1433, the lines INSTALL.EXE passes (the uninstaller: 1311, 1340).
#include <stdio.h>
#include <string.h>
#include "DiabInst.h"



// The install source last found: "<drive>:\" and the directory under it, with a backslash.
static char s_szSourceDrive[0x1000];
static char s_szSourceDir[0x1000];







// Appends `name` to `path`, with a backslash between them when neither has one; a path of "." or
// ".\" is replaced. 1.00 INSTALL: 00401c30
// Bug kept: a result longer than `pathsize` is only logged; the strings are joined anyway.
void AppendPath(LPSTR path, LPCSTR name, int pathsize) {
    int pathlength = lstrlenA(path);
    int namelength = lstrlenA(name);
    if (pathlength + lstrlenA(name) + 1 > pathsize) {
        char text[0x1000];
        FormatErrorMessage(__FILE__, __LINE__, 0, text, IDS_PATH_TOO_LONG, path, name);
        LogMessage(text, FALSE);
    }
    if (!lstrcmpA(path, ".") || !lstrcmpA(path, ".\\")) {
        lstrcpyA(path, name);
        return;
    }
    if (pathlength > 0 && path[pathlength - 1] != '\\' && namelength > 0 && name[0] != '\\')
        lstrcatA(path, "\\");
    lstrcatA(path, name);
}

// TRUE when `path` can be made the current directory; the current directory and the last error
// are kept. 1.00 INSTALL: 00401d00  1.00 DIIUnin: 00401360
BOOL IsDirectory(LPCSTR path) {
    char current[MAX_PATH];
    GetCurrentDirectoryA(MAX_PATH, current);
    BOOL result = (SetCurrentDirectoryA(path) == TRUE);
    DWORD error = GetLastError();
    SetCurrentDirectoryA(current);
    SetLastError(error);
    return result;
}

// Creates `path` and the directories above it. A path that already exists is fine unless it
// opens as a file. 1.00 INSTALL: 00401d60
BOOL CreateDirTree(LPSTR path) {
    BOOL parentmade = FALSE;
    for (;;) {
        if (CreateDirectoryA(path, NULL))
            return TRUE;
        if (GetLastError() == ERROR_ALREADY_EXISTS)
            return !CanOpenFile(path);
        if (parentmade)
            return FALSE;
        LPSTR slash = strrchr(path, '\\');
        if (!slash)
            return FALSE;
        *slash = '\0';
        BOOL made = CreateDirTree(path);
        *slash = '\\';
        if (!made)
            return FALSE;
        parentmade = TRUE;
    }
}

// Removes the directories under `path` and then `path` itself, as far as they are empty: no file is
// deleted. *removed says whether `path` went; the recursion passes the same pointer, so the
// innermost call resets it first. 1.00 INSTALL: 00401de0  1.00 DIIUnin: 004013c0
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

// Deletes the files with extension `extension` under `path`, recursively. Not linked by the
// installer. 1.00 DIIUnin: 00401590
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

// TRUE when the text after the last '.' of `filename` is `extension`, ignoring case. Not linked
// by the installer. 1.00 DIIUnin: 004017d0
BOOL HasExtension(LPCSTR filename, LPCSTR extension) {
    LPCSTR dot = strrchr(filename, '.');
    if (!dot)
        return FALSE;
    return !lstrcmpiA(dot + 1, extension);
}

// The bytes in the files under `path`, recursively; with an extension only the files that have it
// count in each directory. Directories are walked whatever their name. Not linked by the
// installer. 1.00 DIIUnin: 00401800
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

// TRUE when `filename` exists and opens for reading and writing: FALSE for a directory.
// 1.00 INSTALL: 00401fb0
BOOL CanOpenFile(LPCSTR filename) {
    if (GetFileAttributesA(filename) == INVALID_FILE_ATTRIBUTES)
        return FALSE;
    HANDLE file = CreateFileA(filename, GENERIC_READ | GENERIC_WRITE, 0, NULL, OPEN_EXISTING, 0, NULL);
    if (file == INVALID_HANDLE_VALUE)
        return FALSE;
    CloseHandle(file);
    return TRUE;
}

// TRUE when `filename` opens in the install archive. 1.00 INSTALL: 00402000
BOOL FileExistsInArchive(LPCSTR filename) {
    HANDLE file;
    VALIDATEBEGIN;
    VALIDATE(filename);
    VALIDATEEND;
    if (!SafeSFileOpenFile(filename, &file, FALSE))
        return FALSE;
    SafeSFileCloseFile(file);
    return TRUE;
}

// TRUE when `filename` opens for reading, as given or on the install source. A path that starts
// with a backslash is on disk "Install_1". While it is missing the user is asked for `disk`;
// with `checkneeded`, a disk that is not needed counts as found. The uninstaller's older copy
// reads only the file name. 1.00 INSTALL: 00402040  1.00 DIIUnin: 00401ad0 (older)
BOOL FileExists(LPCSTR filename, LPCSTR disk, DWORD checkneeded) {
    char sourcename[0x1000];
    VALIDATEBEGIN;
    VALIDATE(filename);
    VALIDATEEND;

    if (!strcmp(filename, "Invalid"))
        return FALSE;
    if (filename[0] == '\\')
        disk = "Install_1";
    for (;;) {
        if (GetFileAttributesA(filename) != INVALID_FILE_ATTRIBUTES) {
            HANDLE file = CreateFileA(filename, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
            if (file != INVALID_HANDLE_VALUE) {
                CloseHandle(file);
                if (disk && strcmp(disk, ""))
                    SetCurrentVolume(disk);
                return TRUE;
            }
        }
        if (disk && *disk && FindSourceFile(filename, sourcename) &&
            GetFileAttributesA(sourcename) != INVALID_FILE_ATTRIBUTES) {
            HANDLE file = CreateFileA(sourcename, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
            if (file != INVALID_HANDLE_VALUE) {
                CloseHandle(file);
                if (disk && strcmp(disk, ""))
                    SetCurrentVolume(disk);
                return TRUE;
            }
        }
        if (IsInstallAborted())
            return FALSE;
        if (checkneeded && !IsVolumeInDrive(disk))
            return TRUE;
        if (!disk || !strcmp(disk, "") || !PromptForVolume(disk))
            break;
    }
    RequestInstallAbort();
    return FALSE;
}

// TRUE when `filename` can be opened or created for writing; a file it creates is deleted.
// 1.00 INSTALL: 00402250
BOOL CanCreateFile(LPCSTR filename) {
    VALIDATEBEGIN;
    VALIDATE(filename);
    VALIDATEEND;
    HANDLE file = CreateFileA(filename, GENERIC_READ | GENERIC_WRITE, 0, NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (file == INVALID_HANDLE_VALUE)
        return FALSE;
    BOOL existed = (GetLastError() == ERROR_ALREADY_EXISTS);
    CloseHandle(file);
    if (!existed)
        DeleteFileA(filename);
    return TRUE;
}

// 1.00 INSTALL: 004022c0
BOOL FileExistsEither(LPCSTR filename, BOOL inarchive) {
    if (inarchive)
        return FileExistsInArchive(filename);
    return FileExists(filename, "", 0);
}

// TRUE unless both files exist and have the same bytes. 1.00 INSTALL: 004022f0
BOOL FilesDiffer(LPCSTR filename1, BOOL inarchive1, LPCSTR filename2, BOOL inarchive2) {
    if (!FileExistsEither(filename1, inarchive1))
        return TRUE;
    if (!FileExistsEither(filename2, inarchive2))
        return TRUE;

    DWORD bytes1 = 0;
    void *data1 = inarchive1 ? LoadMpqFile(filename1, &bytes1) : LoadFile(filename1, &bytes1);
    DWORD bytes2 = 0;
    void *data2 = inarchive2 ? LoadMpqFile(filename2, &bytes2) : LoadFile(filename2, &bytes2);
    BOOL differ = (bytes1 == bytes2 && !memcmp(data1, data2, bytes1)) ? FALSE : TRUE;
    SafeFree(data1);
    SafeFree(data2);
    return differ;
}

// Copies `archivename` from the install archive to the disk file `filename`, with progress.
// 1.00 INSTALL: 004023e0
// Bug kept: WriteFile's result is not checked; only the count it wrote is.
BOOL ExtractArchiveFile(LPCSTR archivename, LPCSTR filename, DWORD flags) {
    HANDLE archivefile;
    DWORD written;
    char buffer[0x1000];
    VALIDATEBEGIN;
    VALIDATE(archivename);
    VALIDATE(filename);
    VALIDATEEND;

    HANDLE file = CreateFileA(filename, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_ARCHIVE, NULL);
    if (file == INVALID_HANDLE_VALUE)
        return FALSE;
    if (!SafeSFileOpenFile(archivename, &archivefile, TRUE)) {
        DWORD error = GetLastError();
        CloseHandle(file);
        SetLastError(error);
        return FALSE;
    }

    DWORD remaining = SafeSFileGetFileSize(archivefile, NULL, TRUE);
    DWORD filesize = remaining;
    if (IsProgressShown())
        ProgressBeginFile((flags & COPY_NOPROGRESSNAME) ? NULL : filename, remaining);
    while (remaining) {
        if (!(flags & COPY_NOCANCEL) && IsInstallAborted())
            break;
        DWORD bytes = remaining < sizeof(buffer) ? remaining : sizeof(buffer);
        written = 0;
        if (!SafeSFileReadFile(archivefile, buffer, bytes, TRUE))
            break;
        WriteFile(file, buffer, bytes, &written, NULL);
        if (written == (DWORD)-1 || written != bytes)
            break;
        if (IsProgressShown())
            ProgressAdvance(bytes);
        remaining -= bytes;
    }

    DWORD error = GetLastError();
    SafeSFileCloseFile(archivefile);
    if (!FlushFileBuffers(file)) {
        DWORD flusherror = GetLastError();
        CloseHandle(file);
        SetLastError(flusherror);
        return FALSE;
    }
    if (!CloseHandle(file))
        return FALSE;
    if (!(flags & COPY_NOCANCEL) && IsInstallAborted())
        return FALSE;
    SetLastError(error);
    if (remaining && filesize)
        return FALSE;
    return TRUE;
}

// Finds an install file on the install source. `filename` is split into drive, directory and name
// ("C:\" when it has no drive). The candidates, in order: as given; the source found last time,
// with and without the directory; the current directory plus the directory; the directory of the
// running program; every drive from C: on, with and without the directory. The first that opens
// goes to `found`, and its drive and directory become the source for the next call.
// 1.00 INSTALL: 004025e0
// Bug kept: an empty directory part reads the byte before its buffer for the trailing-backslash test.
// Bug kept: the program-directory candidate is joined to the name without a backslash, and with a
// quoted command line its length is not checked.
bool FindSourceFile(LPCSTR filename, LPSTR found) {
    char test[0x1000];
    char work[0x1000];
    char dir[0x1000];
    char name[0x1000];
    char path[0x1000];
    char drive[0x1000];
    char drives[0x1000];
    HANDLE file;
    char last;

    bool result = false;
    drive[0] = '\0';
    dir[0] = '\0';
    name[0] = '\0';
    path[0] = '\0';

    LPCSTR colon = strchr(filename, ':');
    if (colon) {
        int length = (int)(colon - filename) + 1;
        strncpy(drive, filename, length);
        drive[length] = '\0';
        if (!strchr(drive, '\\'))
            strcat(drive, "\\");
        strcpy(path, filename);
    } else {
        strcpy(drive, "C:\\");
        if (filename[0] != '\\')
            strcpy(path, "\\");
        strcat(path, filename);
    }

    LPSTR firstslash = strchr(path, '\\');
    LPSTR lastslash = strrchr(path, '\\');
    if (firstslash && lastslash) {
        if (firstslash == lastslash) {
            strncat(dir, path, firstslash - path);
            dir[firstslash - path] = '\0';
        } else {
            strncpy(dir, firstslash + 1, lastslash - firstslash);
            dir[lastslash - firstslash] = '\0';
        }
        last = dir[strlen(dir) - 1];
        if (last != '\0' && last != '\\')
            strcat(dir, "\\");
    } else {
        strcpy(dir, "");
    }
    strcpy(name, lastslash ? lastslash + 1 : filename);

    strcpy(test, drive);
    strcat(test, dir);
    strcat(test, name);
    if (GetFileAttributesA(test) != INVALID_FILE_ATTRIBUTES &&
        (file = CreateFileA(test, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL)) != INVALID_HANDLE_VALUE)
        goto opened;

    if (strlen(s_szSourceDrive)) {
        if (strlen(s_szSourceDir)) {
            strcpy(test, "");
            strcpy(test, s_szSourceDrive);
            strcat(test, s_szSourceDir);
            strcat(test, name);
            file = CreateFileA(test, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
            if (file != INVALID_HANDLE_VALUE)
                goto opened;
        }
        strcpy(test, "");
        strcpy(test, s_szSourceDrive);
        strcat(test, name);
        file = CreateFileA(test, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
        if (file != INVALID_HANDLE_VALUE)
            goto opened;
    }

    strcpy(test, "");
    GetCurrentDirectoryA(sizeof(work), work);
    strcpy(test, work);
    last = test[strlen(test) - 1];
    if (last != '\0' && last != '\\')
        strcat(test, "\\");
    strcat(test, dir);
    strcat(test, name);
    file = CreateFileA(test, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (file != INVALID_HANDLE_VALUE)
        goto opened;

    {
        strcpy(test, "");
        LPSTR commandline = GetCommandLineA();
        if (commandline) {
            strcpy(work, commandline);
            if (work[strlen(work) - 1] == '"')
                work[strlen(work) - 1] = '\0';
            LPSTR slash = strrchr(work, '\\');
            if (slash) {
                if (work[0] == '"') {
                    int length = (int)(slash - (work + 1));
                    strncpy(test, work + 1, length);
                    test[length] = '\0';
                } else {
                    int length = (int)(slash - work);
                    if (length > 0 && (unsigned)length < sizeof(work)) {
                        strncpy(test, work, length);
                        test[length] = '\0';
                    }
                }
                strcat(test, name);
                file = CreateFileA(test, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
                if (file != INVALID_HANDLE_VALUE)
                    goto opened;
            }
        }
    }
    goto searchdrives;

opened:
    result = true;
    strcpy(found, test);
    CloseHandle(file);

searchdrives:
    GetLogicalDriveStringsA(sizeof(drives), drives);
    if (!result) {
        LPSTR next = drives;
        while (*next) {
            strcpy(test, "");
            strcpy(work, next);
            next += strlen(next) + 1;
            if (work[0] == 'a' || work[0] == 'b' || work[0] == 'A' || work[0] == 'B')
                continue;

            strcpy(test, work);
            strcat(test, dir);
            strcat(test, name);
            file = CreateFileA(test, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
            if (file != INVALID_HANDLE_VALUE) {
                result = true;
                strcpy(found, test);
                CloseHandle(file);
                break;
            }

            strcpy(test, "");
            strcpy(test, work);
            strcat(test, name);
            file = CreateFileA(test, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
            if (file != INVALID_HANDLE_VALUE) {
                result = true;
                strcpy(found, test);
                CloseHandle(file);
                break;
            }
        }
        if (!result)
            return result;
    }

    colon = strchr(found, ':');
    if (colon) {
        int length = (int)(colon - found) + 1;
        strncpy(s_szSourceDrive, found, length);
        s_szSourceDrive[length] = '\0';
        if (!strchr(s_szSourceDrive, '\\'))
            strcat(s_szSourceDrive, "\\");
    } else {
        strcpy(s_szSourceDrive, "");
    }
    LPSTR firstfound = strchr(found, '\\');
    LPSTR lastfound = strrchr(found, '\\');
    if (firstfound && lastfound) {
        int length = (int)(lastfound - firstfound);
        strncpy(s_szSourceDir, firstfound + 1, length);
        s_szSourceDir[length] = '\0';
        last = s_szSourceDir[strlen(s_szSourceDir) - 1];
        if (last != '\0' && last != '\\')
            strcat(s_szSourceDir, "\\");
    } else {
        strcpy(s_szSourceDir, "");
    }
    return result;
}

// Copies `source`, found on the install source, to the disk file `target`, with progress. While
// the source is missing the user is asked for `disk`; a failed read asks to retry.
// 1.00 INSTALL: 00403100
// Bug kept: the count ReadFile read is not checked; `bytes` are written whatever it read.
BOOL CopySourceFile(LPCSTR source, LPCSTR target, LPCSTR disk, DWORD flags) {
    DWORD remaining;
    DWORD filesize;
    DWORD written;
    DWORD read;
    char buffer[0x1000];
    char sourcename[0x1000];
    HANDLE in;
    VALIDATEBEGIN;
    VALIDATE(source);
    VALIDATE(target);
    VALIDATEEND;

    for (;;) {
        if (IsInstallAborted())
            return FALSE;
        if (FindSourceFile(source, sourcename)) {
            in = CreateFileA(sourcename, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING,
                             FILE_FLAG_SEQUENTIAL_SCAN | FILE_ATTRIBUTE_ARCHIVE, NULL);
            if (in != INVALID_HANDLE_VALUE)
                break;
        }
        if (IsInstallAborted())
            return FALSE;
        if (!disk || !strcmp(disk, "") || !PromptForVolume(disk)) {
            RequestInstallAbort();
            return FALSE;
        }
    }
    if (IsInstallAborted()) {
        CloseHandle(in);
        return FALSE;
    }
    if (disk && strcmp(disk, ""))
        SetCurrentVolume(disk);

    HANDLE out = CreateFileA(target, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_ARCHIVE, NULL);
    if (out == INVALID_HANDLE_VALUE) {
        DWORD error = GetLastError();
        CloseHandle(in);
        SetLastError(error);
        return FALSE;
    }

    filesize = remaining = GetFileSize(in, NULL);
    if (IsProgressShown())
        ProgressBeginFile((flags & COPY_NOPROGRESSNAME) ? NULL : target, filesize);
    while (remaining) {
        if (!(flags & COPY_NOCANCEL) && IsInstallAborted())
            break;
        DWORD bytes = remaining < sizeof(buffer) ? remaining : sizeof(buffer);
        read = 0;
        written = 0;
        while (!ReadFile(in, buffer, bytes, &read, NULL)) {
            if (!PromptRetry(source))
                goto failboth;
        }
        if (!WriteFile(out, buffer, bytes, &written, NULL))
            goto failboth;
        if (written == (DWORD)-1 || written != bytes)
            break;
        if (IsProgressShown())
            ProgressAdvance(bytes);
        remaining -= bytes;
    }

    if (!CloseHandle(in)) {
        DWORD error = GetLastError();
        CloseHandle(out);
        SetLastError(error);
        return FALSE;
    }
    if (!FlushFileBuffers(out)) {
        DWORD error = GetLastError();
        CloseHandle(out);
        SetLastError(error);
        return FALSE;
    }
    if (!CloseHandle(out))
        return FALSE;
    if (!(flags & COPY_NOCANCEL) && IsInstallAborted())
        return FALSE;
    if (remaining && filesize)
        return FALSE;
    return TRUE;

failboth: {
        DWORD error = GetLastError();
        CloseHandle(in);
        CloseHandle(out);
        SetLastError(error);
        return FALSE;
    }
}

// Writes `bytes` of `data` to a new file `filename`, with progress. 1.00 INSTALL: 004034a0
// Bug kept: the count WriteFile wrote is not checked.
BOOL WriteMemoryToFile(LPCSTR filename, const void *data, DWORD bytes, DWORD flags) {
    DWORD written;
    VALIDATEBEGIN;
    VALIDATE(filename);
    VALIDATE(data);
    VALIDATEEND;

    HANDLE file = CreateFileA(filename, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_ARCHIVE, NULL);
    if (file == INVALID_HANDLE_VALUE)
        return FALSE;
    if (IsProgressShown())
        ProgressBeginFile((flags & COPY_NOPROGRESSNAME) ? NULL : filename, bytes);
    written = 0;
    if (WriteFile(file, data, bytes, &written, NULL)) {
        if (IsProgressShown())
            ProgressAdvance(bytes);
        if (FlushFileBuffers(file))
            return CloseHandle(file) ? TRUE : FALSE;
    }
    DWORD error = GetLastError();
    CloseHandle(file);
    SetLastError(error);
    return FALSE;
}

// The size of `filename` in the install archive. `sizehigh` only says whether a size of
// 0xffffffff may be real. 1.00 INSTALL: 00403580
BOOL GetArchiveFileSize(LPCSTR filename, DWORD *size, DWORD *sizehigh) {
    HANDLE file;
    if (!SafeSFileOpenFile(filename, &file, TRUE))
        return FALSE;
    *size = SafeSFileGetFileSize(file, NULL, TRUE);
    SafeSFileCloseFile(file);
    if (*size == INVALID_FILE_SIZE && (!sizehigh || GetLastError() != NO_ERROR))
        return FALSE;
    return TRUE;
}

// The installer's copy checks the attributes first. 1.00 INSTALL: 004035e0
// 1.00 DIIUnin: 00401b20 (older)
BOOL GetFileSizeByName(LPCSTR filename, DWORD *size, DWORD *sizehigh) {
    VALIDATEBEGIN;
    VALIDATE(filename);
    VALIDATE(size);
    VALIDATEEND;
    if (GetFileAttributesA(filename) == INVALID_FILE_ATTRIBUTES)
        return FALSE;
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

// 1.00 INSTALL: 00403680  1.00 DIIUnin: 00401bb0
BOOL WriteDword(HANDLE file, DWORD value) {
    DWORD written;
    VALIDATEBEGIN;
    VALIDATE(file);
    VALIDATEEND;
    if (!WriteFile(file, &value, sizeof(value), &written, NULL))
        return FALSE;
    return written == sizeof(value);
}

// A block is its length as a dword, then the bytes. 1.00 INSTALL: 004036c0  1.00 DIIUnin: 00401bf0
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
// ERROR_HANDLE_EOF. 1.00 INSTALL: 00403730  1.00 DIIUnin: 00401c60 (other dialog)
BOOL ReadDword(HANDLE file, DWORD *value) {
    DWORD read;
    VALIDATEBEGIN;
    VALIDATE(file);
    VALIDATE(value);
    VALIDATEEND;
    if (!ReadFile(file, value, sizeof(*value), &read, NULL)) {
        DWORD error = GetLastError();
        ErrorDialog(IDD_INST_ERROR, NULL, TRUE, GetLastError(), __FILE__, __LINE__);
        SetLastError(error);
        return FALSE;
    }
    if (!read)
        SetLastError(ERROR_HANDLE_EOF);
    return read == sizeof(*value);
}





// Reads a block of under 4 KB into a new Storm allocation. 1.00 INSTALL: 004037c0
// 1.00 DIIUnin: 00401cf0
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
