// process.cpp (attested: "C:\Src\Battle.net\Patcher\bnupdate\process.cpp" at .data 0x42b430, lines
// 290, 398, 508-510): the line handlers of the patch archive's lists (delete.lst, hdfiles.lst,
// revert.lst, patch.lst), reached through pr.cpp's script tables. 2003 BNUpdate 0x406810-0x406fc0,
// between pr.cpp and progress.cpp; the +inf initialiser 0x406fa0/0x406fb0 comes from common.h.
// Names ours.
//
// hdfiles.lst and revert.lst fill two file-name tables, `name;target`: hdfiles maps a member to the
// file on disk it patches, revert maps it to its name in the source archives. A patch.lst line is
// `[archive:]name;ptcmember;locale`. Its new file goes to disk when the name (or the archive) is in
// the hdfiles table, else into the temporary Patch_D2 archive; with an archive prefix, the member is
// patched inside a temporary copy of that archive.
#include "bnupdate/bnupdate.h"
#include "bnupdate/filelist.h"

FILENAMETABLE *g_revertFiles;                                   // 2003 BNUpdate: 0x430e7c
FILENAMETABLE *g_hdFiles;                                       // 2003 BNUpdate: 0x430e80

static BOOL AddFileLine(char *line, SCRIPTCTX *ctx, FILENAMETABLE **table, const char *message);
static void ParseFileLine(char *line, char **name, char **target, DWORD *number, char **prefix);

// 2003 BNUpdate: 0x406810
void FreeFileLists() {
    if (g_revertFiles) {
        DestroyFileNames(g_revertFiles);
        g_revertFiles = NULL;
    }
    if (g_hdFiles) {
        DestroyFileNames(g_hdFiles);
        g_hdFiles = NULL;
    }
}

// 2003 BNUpdate: 0x406850
void ScriptError(SCRIPTCTX *ctx, const char *message) {
    LogPrintf("ERROR: %s on line %d of file %s in archive %s\n\n", message, ctx->line, ctx->file, ctx->archive);
}

// delete.lst: a path below the install directory, deleted at commit.
// 2003 BNUpdate: 0x406880
BOOL DeleteListLine(char *line, SCRIPTCTX *) {
    char path[MAX_PATH];
    SStrCopy(path, GetInstallPath(), MAX_PATH);
    AppendPath(path, line, MAX_PATH);
    AddDeleteFile(path);
    return TRUE;
}

// hdfiles.lst, first read.
// 2003 BNUpdate: 0x4068d0
BOOL HdFilesLine(char *line, SCRIPTCTX *ctx) {
    return AddFileLine(line, ctx, &g_hdFiles, "Invalid hdfiles command");
}

// `name;target` into *table, which is created on first use.
// 2003 BNUpdate: 0x4068f0
static BOOL AddFileLine(char *line, SCRIPTCTX *ctx, FILENAMETABLE **table, const char *message) {
    char *name;
    char *target;
    DWORD number;
    ParseFileLine(line, &name, &target, &number, NULL);
    if (!name || !target) {
        ScriptError(ctx, message);
        return FALSE;
    }
    if (!*table)
        CreateFileNames(table);
    AddFileName(*table, name, target);
    return TRUE;
}

// Split `[prefix:]name;target;number` in place. A missing target or number is 0 (the number is read
// with strtoul base 0); the prefix is only looked for when `prefix` is not NULL, and only in the
// part before the first ';'.
// 2003 BNUpdate: 0x406970
static void ParseFileLine(char *line, char **name, char **target, DWORD *number, char **prefix) {
    *name = line;
    char *next = SStrChr(line, ';');
    if (!next) {
        *target = NULL;
        *number = 0;
    } else {
        *next++ = 0;
        *target = next;
        next = SStrChr(next, ';');
        if (!next) {
            *number = 0;
        } else {
            *next++ = 0;
            *number = strtoul(next, NULL, 0);
        }
    }
    if (prefix) {
        char *colon = SStrChr(*name, ':');
        if (colon) {
            *colon = 0;
            *prefix = *name;
            *name = colon + 1;
        } else {
            *prefix = NULL;
        }
    }
}

// revert.lst.
// 2003 BNUpdate: 0x406a00
BOOL RevertLine(char *line, SCRIPTCTX *ctx) {
    return AddFileLine(line, ctx, &g_revertFiles, "Invalid revert command");
}

// patch.lst, pass 1: count the lines for the progress range.
// 2003 BNUpdate: 0x406a20
BOOL CountLine(char *, SCRIPTCTX *ctx) {
    ++*(int *)ctx->user;
    return TRUE;
}

// hdfiles.lst, second read: every disk target that exists must be closeable before the commit.
// 2003 BNUpdate: 0x406a30
BOOL CheckFileLine(char *line, SCRIPTCTX *) {
    char *name;
    char *target;
    DWORD number;
    char path[MAX_PATH];
    BOOL found;
    ParseFileLine(line, &name, &target, &number, NULL);
    if (!LookupFile(g_hdFiles, path, name, MAX_PATH, &found))
        return FALSE;
    if (found)
        AddCheckFile(path);
    return TRUE;
}

// 2003 BNUpdate: 0x406ab0
BOOL CheckFilesDone() {
    if (!WaitFilesClosed()) {
        LogPrintf("Some files are still open!\n");
        return FALSE;
    }
    return TRUE;
}
















































































































// patch.lst, pass 3: build one new file from its .ptc member and the old file, and store it.
// 2003 BNUpdate: 0x406ad0
BOOL ProcessPatchLine(char *line, SCRIPTCTX *ctx) {
    char *name;
    char *ptcname;
    DWORD locale;
    char *prefix;
    ParseFileLine(line, &name, &ptcname, &locale, &prefix);

    BOOL result = FALSE;
    BYTE *patch = NULL;
    DWORD patchsize;
    BYTE *source = NULL;
    DWORD sourcesize = 0;
    BYTE *dest = NULL;
    HARCHIVE mpq = NULL;
    HSARCHIVE archive = NULL;
    DWORD destsize;
    BOOL wholefile;
    FILETIME filetime;
    BOOL ondisk;
    BOOL reverted;
    char diskpath[MAX_PATH];
    char revertpath[MAX_PATH];

    if (!SFileLoadFileEx(ctx->harchive, ptcname, (LPVOID *)&patch, &patchsize, 0, 0, NULL)) {
        DWORD error = GetLastError();
        ShowErrorDialog(IDD_ERROR_FILE, ptcname, error, ctx->archive);
        LogPrintf("ERROR: unable to load patch file '%s' from archive '%s'\n%s\n\n", ptcname, ctx->archive,
                  ErrorString(error));
        goto done;
    }
    if (!PtcGetInfo(patch, patchsize, &destsize, &wholefile, &filetime) || !destsize) {
        ShowErrorDialog(IDD_ERROR_ARCHIVE, ptcname, 0, ctx->archive);
        LogPrintf("ERROR: patch file '%s' in archive '%s' is corrupt\n\n", ptcname, ctx->archive);
        goto done;
    }
    dest = (BYTE *)SMemAlloc(destsize, __FILE__, __LINE__, 0);
    if (!LookupFile(g_hdFiles, diskpath, prefix ? prefix : name, MAX_PATH, &ondisk))
        goto done;
    SFileSetLocale(locale);
    MPQSetLocale(locale);

    if (!wholefile) {
        if (!LookupFile(g_revertFiles, revertpath, prefix ? prefix : name, MAX_PATH, &reverted))
            goto done;
        // With a prefix the old file is a member of the archive `diskpath`, which is first copied
        // to a temporary file unless an earlier line already did.
        if (!prefix || !FindMoveTarget(diskpath)) {
            BOOL loaded;
            if (ondisk) {
                if (reverted)
                    loaded = LoadFromSourceArchives(revertpath, (void **)&source, &sourcesize, TRUE);
                else
                    loaded = LoadDiskFile(diskpath, (void **)&source, &sourcesize, FALSE);
            } else {
                loaded = LoadFromSourceArchives(revertpath, (void **)&source, &sourcesize, reverted);
            }
            if (!loaded) {
                DWORD error = GetLastError();
                ShowErrorDialog(IDD_ERROR_FILE, revertpath, error, NULL);
                LogPrintf("ERROR: unable to load file '%s' from %s\n%s\n\n", revertpath,
                          (ondisk && !reverted) ? "disk" : "archive", ErrorString(error));
                goto done;
            }
        }
        if (prefix) {
            if (source) {
                WritePatchedFile(diskpath, source, sourcesize, &filetime, TRUE);












































































                SMemFree(source, __FILE__, __LINE__, 0);
                source = NULL;
            }
            if (!SFileOpenArchive(FindMoveTarget(diskpath), 0, 0, &archive)) {
                ShowErrorDialog(IDD_ERROR_ARCHIVE, diskpath, 0, NULL);
                LogPrintf("ERROR: unable to open archive '%s'\n\n", diskpath);
                goto done;
            }
            if (!SFileLoadFileEx(archive, name, (LPVOID *)&source, &sourcesize, 0, 0, NULL)) {
                DWORD error = GetLastError();
                ShowErrorDialog(IDD_ERROR_FILE, name, error, diskpath);
                LogPrintf("ERROR: unable to load patch file '%s' from archive '%s'\n%s\n\n", name, diskpath,
                          ErrorString(error));
                goto done;
            }
            SFileCloseArchive(archive);
            archive = NULL;
        }
    }

    if (!ApplyPatch(patch, patchsize, dest, source, sourcesize)) {
        ShowErrorDialog(IDD_ERROR_CORRUPT, diskpath, 0, NULL);
        LogPrintf("ERROR: unable to apply patch to file '%s'\n\n", diskpath);
        goto done;
    }
    {
        BOOL written;
        if (prefix) {
            mpq = MPQCreateArchive(FindMoveTarget(diskpath), g_archiveFlags | 4, 0x10, TRUE, 0);
            if (!mpq) {
                ShowErrorDialog(IDD_ERROR_ARCHIVE, diskpath, 0, NULL);
                LogPrintf("ERROR: unable to open archive '%s'\n\n", diskpath);
                goto done;
            }
            written = AddToArchive(mpq, diskpath, name, dest, destsize);
        } else if (ondisk) {
            written = WritePatchedFile(diskpath, dest, destsize, &filetime, TRUE);
        } else {
            written = AddToPatchArchive(diskpath, dest, destsize);
        }
        if (written) {
            if (!IsQuiet())
                StepProgress();
            result = TRUE;
        }
    }

done:




























































    SFileSetLocale(0);
    MPQSetLocale(0);
    if (patch) SMemFree(patch, __FILE__, __LINE__, 0);
    if (source) SMemFree(source, __FILE__, __LINE__, 0);
    if (dest) SMemFree(dest, __FILE__, __LINE__, 0);
    if (mpq)
        MPQCloseArchive(mpq, FALSE, NULL);
    if (archive)
        SFileCloseArchive(archive);
    return result;
}

// Open questions:
// - The load-failure message names `revertpath` even when the file was read from `diskpath`.
