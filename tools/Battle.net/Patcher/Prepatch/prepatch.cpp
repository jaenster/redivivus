// Prepatch prepatch.cpp (C:\Src\Battle.net\Patcher\Prepatch\prepatch.cpp, attested by the
// allocation tags at lines 277 and 511): the stub's script. 2003 Prepatch 0x401300-0x402200.
//
// Each patch archive in the list (the stub itself, its MPQ appended) is opened with Storm and must
// authenticate; its prepatch.lst is run line by line. The commands (table at .rdata 0x41c24c) are
// Delete, Extract, Execute, Backup and MustExist, case-insensitive, each followed by one or two
// arguments relative to the game's install directory. Execute only collects a command line; when the
// scripts are done the collected lines run one after the other with CreateProcessA in the install
// directory, BNUPDATE.EXE when there was none. The 1.10 prepatch.lst is
//     extract BNUpdate.exe
//     extract Patch.txt
//     execute BNUpdate
//
// The command lines collect in g_commands, a TSGrowableArray<char> holding a multi-string. Its
// out-of-line members are COMDATs of this object because it is their first user (destructor
// 0x401340, constructor 0x402170, ReallocData 0x402180); they come from common/stpl.h, nothing is
// written for them here.
//
// The unit's `dynamic initializer for inf' (2003 Prepatch: 0x401610, body 0x401620) is the
// compiler's, from common/common.h's s_inf. It sits mid-unit in the binary.
#include <ctype.h>
#include <string.h>
#include "Prepatch/prepatch.h"

































// The separator sets are pointer variables, not literals (.data 0x41f2c0-0x41f2cc).
static const char *s_commandSeparators = " \t\r\n\x1a\"";  // 2003 Prepatch: 0x41f2c0
static const char *s_argumentSeparators = "\t\r\n\x1a\"";  // 2003 Prepatch: 0x41f2c4
static const char *s_lineEnds = "\r\n\x1a";                // 2003 Prepatch: 0x41f2c8
static const char *s_listEnd = "";                         // 2003 Prepatch: 0x41f2cc

// The archive being run (the stub's own exe), open only while its prepatch.lst runs.
HSARCHIVE g_archive;                                        // 2003 Prepatch: 0x423528
// The collected command lines, a multi-string. Its constructor runs from the static-init table
// (0x401300: construct 0x401310, then atexit 0x401320 registers the destructor 0x401330).
TSGrowableArray<char> g_commands;                           // 2003 Prepatch: 0x42352c
// The game's install directory while the scripts run; every argument is relative to it.
const char *g_targetDir;                                    // 2003 Prepatch: 0x42353c

static BOOL GetArgument(char **cursor, char *buffer, unsigned buffersize);
static void AddCommand(const char *command);
static BOOL IsDirectory(const char *path);
static BOOL PathExists(const char *path, BOOL exists);
static BOOL CopyDirectory(const char *source, const char *dest);
static BOOL RunPrepatchArchive(const char *archive);
static BOOL ExecutePrepatchLine(char **cursor);
static BOOL ExecuteCommands();

// Delete <file>: a file that cannot be deleted is only a warning.
// Name inferred from BNUpdate's attested "cmdDeleteFile". 2003 Prepatch: 0x401360
static BOOL cmdDelete(char *args) {
    char path[MAX_PATH];
    char name[MAX_PATH];

    if (!GetArgument(&args, name, MAX_PATH)) {
        LogPrintf("ERROR: invalid argument to delete command\n\n");
        return FALSE;
    }
    SStrCopy(path, g_targetDir, MAX_PATH);
    AppendPath(path, name, MAX_PATH);
    if (!DeleteFileA(path))
        LogPrintf("WARNING: unable to delete file '%s'\n%s\n\n", path, LastErrorString());
    return TRUE;
}

// The next argument: leading white space skipped, a token up to a tab, line end, ^Z or quote, and
// trailing white space cut. A space does not end an argument. FALSE when it is empty.
// The trimming loop has no lower bound once it starts; the token's first character is never white
// space (it was skipped), so it stops there. 2003 Prepatch: 0x401400
static BOOL GetArgument(char **cursor, char *buffer, unsigned buffersize) {
    while (isspace(**cursor))
        ++*cursor;
    SStrTokenize((const char **)cursor, buffer, buffersize, s_argumentSeparators, NULL);
    char *end = buffer + SStrLen(buffer);
    if (end != buffer)
        while (isspace(*--end))
            *end = 0;
    return *buffer != 0;
}






























































































































// Extract <member>: the member of the patch archive written to the same name below the install
// directory, replacing what is there. Name inferred from BNUpdate's attested "cmdDeleteFile".
// 2003 Prepatch: 0x401490
static BOOL cmdExtract(char *args) {
    void *data;
    DWORD bytes;
    DWORD written;
    char path[MAX_PATH];
    char name[MAX_PATH];

    if (!GetArgument(&args, name, MAX_PATH)) {
        LogPrintf("ERROR: invalid argument to EXTRACT command\n\n");
        return FALSE;
    }
    BOOL result = FALSE;
    HANDLE file = INVALID_HANDLE_VALUE;
    data = NULL;
    if (!SFileLoadFileEx(g_archive, name, &data, &bytes, 0, 0, NULL)) {
        LogPrintf("ERROR: unable to load file '%s' from patch archive\n%s\n\n", name, LastErrorString());
    }
    else {
        SStrCopy(path, g_targetDir, MAX_PATH);
        AppendPath(path, name, MAX_PATH);
        file = CreateFileA(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
        if (file == INVALID_HANDLE_VALUE) {
            LogPrintf("ERROR: unable to create file '%s'\n%s\n\n", path, LastErrorString());
        }
        else if (!WriteFile(file, data, bytes, &written, NULL) || bytes != written) {
            LogPrintf("ERROR: unable to write file '%s'\n%s\n\n", path, LastErrorString());
        }
        else {
            BOOL closed = CloseHandle(file);
            file = INVALID_HANDLE_VALUE;
            if (!closed)
                LogPrintf("ERROR: unable to output file '%s'\n%s\n\n", path, LastErrorString());
            else
                result = TRUE;
        }
    }
    if (data)
        SMemFree(data, __FILE__, __LINE__, 0);
    if (file != INVALID_HANDLE_VALUE)
        CloseHandle(file);
    return result;
}

// Execute <command>: the command, below the install directory, is collected for ExecuteCommands.
// Name inferred from BNUpdate's attested "cmdDeleteFile". 2003 Prepatch: 0x401630
static BOOL cmdExecute(char *args) {
    char command[MAX_PATH];

    if (!GetArgument(&args, command, MAX_PATH)) {
        LogPrintf("ERROR: invalid argument to EXECUTE command\n\n");
        return FALSE;
    }
    AddCommand(command);
    return TRUE;
}

// Appends install directory + command, with its terminator, to g_commands. The path is not quoted:
// CreateProcessA takes the command line as it is. 2003 Prepatch: 0x401690
static void AddCommand(const char *command) {
    char path[MAX_PATH];

    SStrCopy(path, g_targetDir, MAX_PATH);
    AppendPath(path, command, MAX_PATH);
    g_commands.Add(SStrLen(path) + 1, path);
}

// Backup <source> <folder>: the file or directory <source> copied into the folder <folder>, both
// below the install directory; the folder is created. A missing source is only a warning, and a
// file already in the folder is kept (CopyFileA fails with ERROR_FILE_EXISTS, which is not an
// error). A file goes to <folder>\<source>, so a source with a directory part needs that directory
// to exist in the folder. Name inferred from BNUpdate's attested "cmdDeleteFile".
// 2003 Prepatch: 0x401780
static BOOL cmdBackup(char *args) {
    char sourcepath[MAX_PATH];
    char destpath[MAX_PATH];
    char dest[MAX_PATH];
    char source[MAX_PATH];

    if (!GetArgument(&args, source, MAX_PATH)) {
        LogPrintf("ERROR: invalid source argument to backup command\n\n");
        return FALSE;
    }
    if (!GetArgument(&args, dest, MAX_PATH)) {
        LogPrintf("ERROR: invalid destination folder argument to backup command\n\n");
        return FALSE;
    }
    SStrCopy(sourcepath, g_targetDir, MAX_PATH);
    SStrCopy(destpath, g_targetDir, MAX_PATH);
    AppendPath(sourcepath, source, MAX_PATH);
    AppendPath(destpath, dest, MAX_PATH);
    if (!CreateDirectoryA(destpath, NULL) && GetLastError() != ERROR_ALREADY_EXISTS) {
        LogPrintf("ERROR: unable to create directory '%s'\n%s\n\n", dest, LastErrorString());
        return FALSE;
    }
    if (!PathExists(sourcepath, TRUE)) {
        LogPrintf("WARNING: unable to backup '%s'\n%s\n\n", sourcepath, LastErrorString());
        return TRUE;
    }
    if (IsDirectory(sourcepath)) {
        if (!CopyDirectory(source, dest))
            return FALSE;
        return TRUE;
    }
    AppendPath(destpath, source, MAX_PATH);
    if (!CopyFileA(sourcepath, destpath, TRUE) && GetLastError() != ERROR_FILE_EXISTS) {
        LogPrintf("ERROR: unable to copy file '%s' to '%s'\n%s\n\n", source, dest, LastErrorString());
        return FALSE;
    }
    return TRUE;
}

// 2003 Prepatch: 0x401980
static BOOL IsDirectory(const char *path) {
    DWORD attributes = GetFileAttributesA(path);
    if (attributes == INVALID_FILE_ATTRIBUTES)
        return FALSE;
    return attributes & FILE_ATTRIBUTE_DIRECTORY;
}

// TRUE when the path's existence is what `exists` asks for: PathExists(path, FALSE) is TRUE for a
// missing path. 2003 Prepatch: 0x4019a0
static BOOL PathExists(const char *path, BOOL exists) {
    DWORD attributes = GetFileAttributesA(path);
    if (exists)
        return attributes != INVALID_FILE_ATTRIBUTES;
    return attributes == INVALID_FILE_ATTRIBUTES;
}

// Copies the directory <source> (relative to the install directory) into <dest>\<source>, recursing
// into subdirectories with the source path extended; the destination keeps the whole relative
// source path below <dest>. Existing files are kept. 2003 Prepatch: 0x4019d0
static BOOL CopyDirectory(const char *source, const char *dest) {
    char sourcepath[MAX_PATH];
    char destpath[MAX_PATH];
    WIN32_FIND_DATAA find;

    SStrCopy(destpath, g_targetDir, MAX_PATH);
    AppendPath(destpath, dest, MAX_PATH);
    AppendPath(destpath, source, MAX_PATH);
    if (!CreateDirectoryA(destpath, NULL) && GetLastError() != ERROR_ALREADY_EXISTS) {
        LogPrintf("ERROR: unable to create directory '%s'\n%s\n\n", destpath, LastErrorString());
        return FALSE;
    }
    SStrCopy(sourcepath, g_targetDir, MAX_PATH);
    AppendPath(sourcepath, source, MAX_PATH);
    AppendPath(sourcepath, "*", MAX_PATH);
    HANDLE handle = FindFirstFileA(sourcepath, &find);
    if (handle == INVALID_HANDLE_VALUE)
        return TRUE;
    do {
        if (find.dwFileAttributes == INVALID_FILE_ATTRIBUTES)
            continue;
        if (find.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            if (!strcmp(find.cFileName, ".") || !strcmp(find.cFileName, ".."))
                continue;
            SStrCopy(sourcepath, source, MAX_PATH);
            AppendPath(sourcepath, find.cFileName, MAX_PATH);
            if (!CopyDirectory(sourcepath, dest)) {
                FindClose(handle);
                return FALSE;
            }
        }
        else {
            SStrCopy(sourcepath, g_targetDir, MAX_PATH);
            SStrCopy(destpath, g_targetDir, MAX_PATH);
            AppendPath(sourcepath, source, MAX_PATH);
            AppendPath(destpath, dest, MAX_PATH);
            AppendPath(destpath, source, MAX_PATH);
            AppendPath(sourcepath, find.cFileName, MAX_PATH);
            AppendPath(destpath, find.cFileName, MAX_PATH);
            if (!CopyFileA(sourcepath, destpath, TRUE) && GetLastError() != ERROR_FILE_EXISTS) {
                FindClose(handle);
                LogPrintf("ERROR: unable to copy file '%s' to '%s'\n%s\n\n", sourcepath, destpath,
                          LastErrorString());
                return FALSE;
            }
        }
    } while (FindNextFileA(handle, &find));
    FindClose(handle);
    if (GetLastError() == ERROR_NO_MORE_FILES)
        return TRUE;
    LogPrintf("ERROR: unable to find next file\n%s\n\n", LastErrorString());
    return FALSE;
}

// MustExist <path>: stops the run when the file or directory is missing.
// Name inferred from BNUpdate's attested "cmdDeleteFile". 2003 Prepatch: 0x401cd0
static BOOL cmdMustExist(char *args) {
    char path[MAX_PATH];
    char name[MAX_PATH];

    if (!GetArgument(&args, name, MAX_PATH)) {
        LogPrintf("ERROR: invalid argument to mustexist command\n\n");
        return FALSE;
    }
    SStrCopy(path, g_targetDir, MAX_PATH);
    AppendPath(path, name, MAX_PATH);
    if (PathExists(path, FALSE)) {
        LogPrintf("ERROR: '%s' does not exist\n%s\n\n", path, LastErrorString());
        return FALSE;
    }
    return TRUE;
}

// The prepatch.lst commands, in the binary's order.
static const PREPATCHCOMMAND s_commands[] = {               // 2003 Prepatch: 0x41c24c
    { "Delete",     cmdDelete },
    { "Extract",    cmdExtract },
    { "Execute",    cmdExecute },
    { "Backup",     cmdBackup },
    { "MustExist",  cmdMustExist },
    { NULL,         NULL },
};

// Runs prepatch.lst of every archive in the multi-string `archives`, with `targetdir` as the
// directory the commands work in, then the collected commands. The run stops at the first archive
// that fails. g_commands is emptied and g_targetDir cleared on the way out.
// 2003 Prepatch: 0x401d80
BOOL RunPrepatchScripts(const char *archives, const char *targetdir) {
    if (!archives || !targetdir) {
        SErrSetLastError(ERROR_INVALID_PARAMETER);
        return FALSE;
    }
    g_targetDir = targetdir;
    g_commands.m_chunk = 0x400;
    BOOL result = FALSE;
    for (; *archives; archives += SStrLen(archives) + 1)
        if (!RunPrepatchArchive(archives))
            goto done;
    if (!g_commands.m_count)
        AddCommand("BNUPDATE.EXE");
    g_commands.Add(*s_listEnd);
    if (ExecuteCommands())
        result = TRUE;
done:
    g_targetDir = NULL;
    g_commands.Clear();
    return result;
}






// Opens one patch archive, requires it to authenticate (result 0, not an archive Storm checks, or 5,
// signed), and runs its prepatch.lst. The authentication result is not initialised before the
// call. 2003 Prepatch: 0x401ed0
static BOOL RunPrepatchArchive(const char *archive) {
    char *script = NULL;
    DWORD authresult;

    BOOL result = FALSE;
    if (!SFileOpenArchive(archive, 0, 0, &g_archive)) {
        LogPrintf("ERROR: unable to open patch archive '%s'\n%s\n\n", archive, LastErrorString());
    }
    else {
        SFileAuthenticateArchive(g_archive, &authresult);
        if (authresult && authresult < SFILE_AUTH_SIGNED) {
            LogPrintf("ERROR: unable to authenticate archive\n\n");
        }
        else if (SFileLoadFileEx(g_archive, "prepatch.lst", (void **)&script, NULL, 1, 0, NULL)) {
            char *cursor = script;
            while (cursor)
                if (!ExecutePrepatchLine(&cursor))
                    goto done;
            result = TRUE;
        }
    }
done:
    if (script)
        SMemFree(script, __FILE__, __LINE__, 0);
    if (g_archive) {
        SFileCloseArchive(g_archive);
        g_archive = NULL;
    }
    return result;
}

// One line of prepatch.lst: the line is cut at CR, LF or ^Z and the cursor moved past the run of
// line ends (0 at the end of the script). The first token, up to white space, a line end or a
// quote, is the command; the rest of the line is its argument. An empty line is skipped.
// 2003 Prepatch: 0x401fc0
static BOOL ExecutePrepatchLine(char **cursor) {
    char command[0x80];

    char *line = *cursor;
    char *end = strpbrk(line, s_lineEnds);
    if (end) {
        *end++ = 0;
        *cursor = end + strspn(end, s_lineEnds);
    }
    else {
        *cursor = NULL;
    }
    SStrTokenize((const char **)&line, command, sizeof(command), s_commandSeparators, NULL);
    if (!command[0])
        return TRUE;
    for (const PREPATCHCOMMAND *entry = s_commands; entry->name; ++entry)
        if (!SStrCmpI(command, entry->name, 0x7fffffff))
            return entry->proc(line);
    LogPrintf("ERROR: unknown command '%s' in prepatch script\n\n", command);
    return FALSE;
}

// Starts each collected command line in the install directory and gives it two seconds before the
// next. The first that cannot start stops the run. The stub does not wait for BNUpdate to finish.
// 2003 Prepatch: 0x4020b0
static BOOL ExecuteCommands() {
    PROCESS_INFORMATION process;
    STARTUPINFOA startup;

    for (char *command = g_commands.m_data; *command; command += SStrLen(command) + 1) {
        memset(&startup, 0, sizeof(startup));
        startup.cb = sizeof(startup);
        if (!CreateProcessA(NULL, command, NULL, NULL, FALSE, NORMAL_PRIORITY_CLASS, NULL, g_targetDir, &startup,
                            &process)) {
            LogPrintf("ERROR: unable to execute command '%s'\n%s\n\n", command, LastErrorString());
            return FALSE;
        }
        WaitForSingleObject(process.hProcess, 2000);
        CloseHandle(process.hThread);
        CloseHandle(process.hProcess);
    }
    return TRUE;
}

// Open questions
// - The Extract/Delete/... handler names follow BNUpdate's attested cmd prefix; the Prepatch has no
//   name for them.
