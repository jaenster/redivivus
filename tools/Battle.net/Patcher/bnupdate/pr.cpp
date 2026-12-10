// pr.cpp (attested: "C:\Src\Battle.net\Patcher\bnupdate\pr.cpp" at .data 0x42b304, lines 158 and
// 195): the script runner. 2003 BNUpdate 0x4062c0-0x406810, between mainwnd.cpp/patch.cpp and
// process.cpp; the +inf initialiser 0x4067f0/0x406800 comes from common.h. Names ours.
//
// ProcessPatches runs three passes over every patch archive, each a table of scripts (members of
// the archive) and their line handlers: 1 counts patch.lst for the progress bar; 2 runs patch.cmd
// and delete.lst; then the temporary Patch_D2 archive is created; 3 reads revert.lst and hdfiles.lst
// (twice) and applies patch.lst. The tables are function-local statics: their entries name the
// script files through the pointer variables below, which are not constants, so the compiler fills
// them at first use behind guard bits 1, 2 and 4 of one guard byte (0x430e04). Only the pass-2
// table's first entry, whose name is the literal "patch.cmd", is static data (.data 0x42b1ec).
#include "bnupdate/bnupdate.h"

static const char *s_lineSeparators = "\r\n\x1a";              // 2003 BNUpdate: 0x42b1d8
static const char *s_revertLst = "revert.lst";                  // 2003 BNUpdate: 0x42b1dc
static const char *s_patchLst = "patch.lst";                    // 2003 BNUpdate: 0x42b1e0
static const char *s_deleteLst = "delete.lst";                  // 2003 BNUpdate: 0x42b1e4
static const char *s_hdfilesLst = "hdfiles.lst";                // 2003 BNUpdate: 0x42b1e8

static BOOL IsComment(const char *line);
static char *SkipBlanks(char *line);
static BOOL RunScripts(const char *archives, const SCRIPTENTRY *table, void *user);

// Split `text` in place into lines at any run of CR, LF and ^Z, and call `proc` with each line that
// is not empty or a comment, blanks skipped. ctx->line counts from 1, one per separator run. FALSE
// as soon as `proc` returns FALSE.
// 2003 BNUpdate: 0x4062c0
BOOL ParseScript(char *text, SCRIPTCTX *ctx, SCRIPTLINEPROC proc) {
    ctx->line = 1;
    while (text) {
        char *next = strpbrk(text, s_lineSeparators);
        if (next) {
            *next++ = 0;
            next += strspn(next, s_lineSeparators);
        }
        char *line = SkipBlanks(text);
        if (*line && !IsComment(line)) {
            if (!proc(line, ctx))
                return FALSE;
        }
        ctx->line++;
        text = next;
    }
    return TRUE;
}

// 2003 BNUpdate: 0x406360
static BOOL IsComment(const char *line) {
    return *line == '*' || *line == '#';
}

// 2003 BNUpdate: 0x406380
static char *SkipBlanks(char *line) {
    while (*line == ' ' || *line == '\t')
        line++;
    return line;
}

// The three passes over the Patches archives, then the commit (or the rollback: CommitFiles(FALSE))
// of everything they did.
// 2003 BNUpdate: 0x4063a0
BOOL ProcessPatches() {
    BOOL result = FALSE;
    char *archives = GetPatchArchives();
    if (archives) {
        int count = 0;
        static SCRIPTENTRY s_pass1[] = {                        // 2003 BNUpdate: 0x430e08 (guard bit 1)
            {s_patchLst, CountLine, NULL, TRUE},
            {NULL, NULL, NULL, FALSE},
        };
        if (!RunScripts(archives, s_pass1, &count))
            goto done;

        static SCRIPTENTRY s_pass2[] = {                        // 2003 BNUpdate: 0x42b1ec (guard bit 2)
            {"patch.cmd", ExecuteCommand, NULL, FALSE},
            {s_deleteLst, DeleteListLine, NULL, FALSE},
            {NULL, NULL, NULL, FALSE},
        };
        if (!RunScripts(archives, s_pass2, NULL))
            goto done;
        if (!CreatePatchArchive())
            goto done;
        if (!IsQuiet()) {
            CreateProgressWnd();
            SetProgressRange((WORD)count);
        }

        static SCRIPTENTRY s_pass3[] = {                        // 2003 BNUpdate: 0x430e28 (guard bit 4)
            {s_revertLst, RevertLine, NULL, FALSE},
            {s_hdfilesLst, HdFilesLine, NULL, TRUE},
            {s_hdfilesLst, CheckFileLine, CheckFilesDone, TRUE},
            {s_patchLst, ProcessPatchLine, NULL, TRUE},
            {NULL, NULL, NULL, FALSE},
        };
        if (!RunScripts(archives, s_pass3, NULL))
            goto done;
        if (!WaitFilesClosed()) {
            LogPrintf("Some files are still open!\n");
            goto done;
        }
        result = TRUE;
    }
done:
    result = CommitFiles(result);
    // Not created when a pass failed before pass 3; DestroyProgressWnd does nothing then.
    if (!IsQuiet())
        DestroyProgressWnd();
    return result;
}

















// For each archive of the multi-string `archives`: open it (and its container), require a
// signature, and run each script of `table` through ParseScript with the entry's line handler, then
// its done handler. A missing script is an error when the entry is required or when the failure is
// not "file not found". Both file-name tables are freed after each archive and at the end.
// 2003 BNUpdate: 0x4065b0
static BOOL RunScripts(const char *archives, const SCRIPTENTRY *table, void *user) {
    BOOL result = FALSE;
    char *text = NULL;
    SCRIPTCTX ctx = { NULL, NULL, NULL, NULL, 0 };
    ctx.user = user;
    ctx.archive = archives;
    for (; *ctx.archive; ctx.archive += SStrLen(ctx.archive) + 1) {
        HSARCHIVE container = NULL;
        if (!OpenPatchArchive(ctx.archive, &ctx.harchive, &container)) {
            DWORD error = GetLastError();
            ShowErrorDialog(IDD_ERROR_FILE, ctx.archive, error, NULL);
            LogPrintf("ERROR: unable to open archive '%s'\n%s\n\n", ctx.archive, ErrorString(error));
            goto done;
        }
        DWORD authresult;
        SFileAuthenticateArchive(ctx.harchive, &authresult);
        if (authresult != SFILE_AUTH_UNCHECKED && authresult < SFILE_AUTH_SIGNED) {
            ShowErrorDialog(IDD_ERROR_ARCHIVE, ctx.archive, 0, NULL);
            LogPrintf("ERROR: unable to authenticate archive '%s'\n\n", ctx.archive);
            goto done;
        }
        for (const SCRIPTENTRY *entry = table; entry->file; entry++) {
            ctx.file = entry->file;
            if (SFileLoadFileEx(ctx.harchive, entry->file, (LPVOID *)&text, NULL, 1, 0, NULL)) {
                if (!ParseScript(text, &ctx, entry->line))
                    goto done;
                SMemFree(text, __FILE__, __LINE__, 0);
                text = NULL;
            } else if (entry->required || SErrGetLastError() != ERROR_FILE_NOT_FOUND) {
                DWORD error = SErrGetLastError();
                ShowErrorDialog(IDD_ERROR_FILE, ctx.file, error, ctx.archive);
                LogPrintf("ERROR: patch archive '%s' missing file '%s'\n%s\n\n", ctx.archive, ctx.file,
                          ErrorString(error));
                goto done;
            }
            if (entry->done && !entry->done())
                goto done;
        }
        FreeFileLists();
        SFileCloseArchive(ctx.harchive);
        if (container)
            SFileCloseArchive(container);
        ctx.harchive = NULL;
    }
    result = TRUE;
    // Bug kept: on every failure after the archive opened, its container stays open.
done:















    if (text)
        SMemFree(text, __FILE__, __LINE__, 0);
    if (ctx.harchive)
        SFileCloseArchive(ctx.harchive);
    FreeFileLists();
    return result;
}

// Open questions:
// - SFileAuthenticateArchive's own result is not checked; a failed call leaves authresult as it was
//   (uninitialised in the original too).
