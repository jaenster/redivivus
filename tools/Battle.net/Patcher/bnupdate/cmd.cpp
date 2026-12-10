// cmd.cpp (ours; the "cmd" prefix of the handlers is attested by the error texts "cmdDeleteFile[1]"
// and "cmdDeleteFile[2]"): patch.cmd, the command script of a patch archive. 2003 BNUpdate
// 0x401060-0x4019c0, the first BNUpdate unit of the link; its command table (.rdata 0x426308) follows
// its inf constant and its strings sit at .data 0x42a1d4-0x42a450.
//
// pr.cpp runs patch.cmd in pass 2, one line at a time through ExecuteCommand: the first token names
// the command (case-insensitive), the rest of the line is its argument. A handler that returns FALSE
// stops the patch. The version checks
//
//   FileVersionLessThan  "$(InstallPath)\Game.exe"  1.0.10.39  0xffff.0xffff.0xffff.0xffff
//
// read the file's version resource, AND it with the mask, and compare the result with the version
// given, which is not masked. When the comparison does not hold, the patch is not for this
// installation: a dialog says why, the result
// dialog is suppressed (SetPatchFailed), "NOTE: patch not required" is logged and the patch stops
// without a script error. The four parts of the version and of the mask are each read with strtoul
// base 0 (decimal, 0x hex, leading 0 octal), a '.' after each skipped; only their low 16 bits are
// used, so a part above 0xffff is cut without an error.
#include "bnupdate/bnupdate.h"

// s_inf (common.h): 2003 BNUpdate: 0x401710 (initialiser), 0x42ef44

static BOOL ShowVersionMismatch(const char *filename, const VERSION64 *found, const VERSION64 *wanted);
static char *FormatVersion(const VERSION64 *version, char *buffer, unsigned buffersize);
static void GetProductVersion(const VS_FIXEDFILEINFO *info, VERSION64 *out);
static BOOL VersionEqual(const VERSION64 *found, const VERSION64 *wanted);
static BOOL CheckVersion(char *args, SCRIPTCTX *ctx, VERSIONCOMPAREPROC compare, VERSIONGETPROC getversion,
                         VERSIONFAILPROC fail);
static BOOL ParseNumber(char **cursor, DWORD *value);
static BOOL GetArgument(char **cursor, char *buffer, unsigned buffersize);
static BOOL FileExists(const char *filename);
static BOOL ShowVersionTooNew(const char *filename, const VERSION64 *found, const VERSION64 *wanted);
static BOOL VersionLess(const VERSION64 *found, const VERSION64 *wanted);
static BOOL ShowVersionMismatch2(const char *filename, const VERSION64 *found, const VERSION64 *wanted);
static BOOL VersionNotEqual(const VERSION64 *found, const VERSION64 *wanted);
static void GetFileVersion64(const VS_FIXEDFILEINFO *info, VERSION64 *out);
static BOOL cmdProductVersionEqualTo(char *args, SCRIPTCTX *ctx);
static BOOL cmdProductVersionLessThan(char *args, SCRIPTCTX *ctx);
static BOOL cmdProductVersionNotEqualTo(char *args, SCRIPTCTX *ctx);
static BOOL cmdFileVersionEqualTo(char *args, SCRIPTCTX *ctx);
static BOOL cmdFileVersionLessThan(char *args, SCRIPTCTX *ctx);
static BOOL cmdFileVersionNotEqualTo(char *args, SCRIPTCTX *ctx);
static BOOL cmdPatchVersion(char *args, SCRIPTCTX *ctx);
static BOOL cmdSetLauncher(char *args, SCRIPTCTX *ctx);
static BOOL cmdSetUninstall(char *args, SCRIPTCTX *ctx);
static BOOL cmdDeleteFile(char *args, SCRIPTCTX *ctx);
static BOOL cmdFailIfRunning(char *args, SCRIPTCTX *ctx);
static BOOL cmdPrepWar3xBeta(char *args, SCRIPTCTX *ctx);

// The separators of the command name and of an argument: two variables holding the same pooled
// literal. The double quote is in the set; SStrTokenize still reads a quoted argument whole.
static const char *s_commandSpace = " \t\r\n\x1a\"";            // 2003 BNUpdate: 0x42a2b8 -> 0x42a2f8
static const char *s_argumentSpace = " \t\r\n\x1a\"";           // 2003 BNUpdate: 0x42a2bc -> 0x42a2f8
static const char *s_war3xBetaKey = "Warcraft III Expansion Beta"; // 2003 BNUpdate: 0x42a2c0
static const char *s_gatewaysValue = "Battle.net Gateways";     // 2003 BNUpdate: 0x42a2c4

// The commands, in the binary's order. The names are attested (.data 0x42a1d4-0x42a2a4).
static const COMMAND s_commands[] = {                           // 2003 BNUpdate: 0x426308
    {"FileVersionLessThan", cmdFileVersionLessThan},
    {"FileVersionEqualTo", cmdFileVersionEqualTo},
    {"FileVersionNotEqualTo", cmdFileVersionNotEqualTo},
    {"ProductVersionLessThan", cmdProductVersionLessThan},
    {"ProductVersionEqualTo", cmdProductVersionEqualTo},
    {"ProductVersionNotEqualTo", cmdProductVersionNotEqualTo},
    {"PatchVersion", cmdPatchVersion},
    {"SetLauncher", cmdSetLauncher},
    {"SetUninstall", cmdSetUninstall},
    {"DeleteFile", cmdDeleteFile},
    {"FailIfRunning", cmdFailIfRunning},
    {"PrepWar3xBeta", cmdPrepWar3xBeta},
    {0, 0},
};

// 2003 BNUpdate: 0x401060
static BOOL cmdProductVersionEqualTo(char *args, SCRIPTCTX *ctx) {
    return CheckVersion(args, ctx, VersionEqual, GetProductVersion, ShowVersionMismatch);
}

// Dialog 0x7b ("for a different version of the game"), then no result dialog at the end.
// 2003 BNUpdate: 0x401090
static BOOL ShowVersionMismatch(const char *filename, const VERSION64 *found, const VERSION64 *wanted) {
    char wantedtext[0x20];
    char foundtext[0x20];
    FormatVersion(found, foundtext, sizeof(foundtext));
    FormatVersion(wanted, wantedtext, sizeof(wantedtext));
    ShowVersionMismatchDialog(filename, foundtext, wantedtext);
    SetPatchFailed();
    // Ours: the 2003 code returns what SetPatchFailed leaves in eax; CheckVersion does not read it.
    return FALSE;
}

// "a.b.c.d", the four 16-bit parts from the most significant.
// 2003 BNUpdate: 0x4010e0
static char *FormatVersion(const VERSION64 *version, char *buffer, unsigned buffersize) {
    SStrPrintf(buffer, buffersize, "%d.%d.%d.%d", HIWORD(version->ms), LOWORD(version->ms), HIWORD(version->ls),
               LOWORD(version->ls));
    return buffer;
}

// 2003 BNUpdate: 0x401120
static void GetProductVersion(const VS_FIXEDFILEINFO *info, VERSION64 *out) {
    out->ms = info->dwProductVersionMS;
    out->ls = info->dwProductVersionLS;
}

// 2003 BNUpdate: 0x401140
static BOOL VersionEqual(const VERSION64 *found, const VERSION64 *wanted) {
    if (found->ms == wanted->ms && found->ls == wanted->ls)
        return TRUE;
    return FALSE;
}

// The version check behind the six *Version* commands: `args` is "file" a.b.c.d m.m.m.m. `getversion`
// picks the file or the product version, `compare` tests (masked version, wanted version), `fail`
// shows the dialog when the test does not hold.
// 2003 BNUpdate: 0x401160
static BOOL CheckVersion(char *args, SCRIPTCTX *ctx, VERSIONCOMPAREPROC compare, VERSIONGETPROC getversion,
                         VERSIONFAILPROC fail) {
    VERSION64 found;
    VERSION64 masked;
    VERSION64 wanted;
    DWORD id[4];
    DWORD mask[4];
    VS_FIXEDFILEINFO info;
    char text[0x20];
    char filename[MAX_PATH];
    char argument[MAX_PATH];

    if (!GetArgument(&args, argument, MAX_PATH)) {
        ScriptError(ctx, "bad filename argument");
        return FALSE;
    }
    for (unsigned i = 0; i < 4; ++i) {
        if (!ParseNumber(&args, &id[i])) {
            ScriptError(ctx, "bad version id");
            return FALSE;
        }
        if (*args == '.')
            ++args;
    }
    for (unsigned i = 0; i < 4; ++i) {
        if (!ParseNumber(&args, &mask[i])) {
            ScriptError(ctx, "bad version mask");
            return FALSE;
        }
        if (*args == '.')
            ++args;
    }
    if (!ExpandVariables(filename, argument, MAX_PATH))
        return FALSE;
    if (!FileExists(filename)) {
        ShowErrorDialog(IDD_ERROR_FILE, filename, GetLastError(), NULL);
        return FALSE;
    }
    if (!GetVersionInfo(filename, &info)) {
        ShowErrorDialog(IDD_ERROR_CORRUPT, filename, 0, NULL);
        return FALSE;
    }
    getversion(&info, &found);
    masked.ms = found.ms & ((mask[0] << 16) | (mask[1] & 0xffff));
    masked.ls = found.ls & ((mask[2] << 16) | (mask[3] & 0xffff));
    wanted.ms = (id[0] << 16) | (id[1] & 0xffff);
    wanted.ls = (id[2] << 16) | (id[3] & 0xffff);
    if (compare(&masked, &wanted))
        return TRUE;
    fail(filename, &found, &wanted);
    LogPrintf("NOTE: patch not required for file '%s' [version %s]\n\n", filename,
              FormatVersion(&found, text, sizeof(text)));
    return FALSE;
}

// A number as strtoul reads it with base 0 (decimal, 0x hex, 0 octal; leading blanks skipped).
// FALSE when nothing was read; `value` is written either way.
// 2003 BNUpdate: 0x401400
static BOOL ParseNumber(char **cursor, DWORD *value) {
    char *end;
    *value = strtoul(*cursor, &end, 0);
    if (*cursor == end)
        return FALSE;
    *cursor = end;
    return TRUE;
}

// The next token (quotes allowed); FALSE when it is empty.
// 2003 BNUpdate: 0x401440
static BOOL GetArgument(char **cursor, char *buffer, unsigned buffersize) {
    SStrTokenize((const char **)cursor, buffer, buffersize, s_argumentSpace, NULL);
    return *buffer != 0;
}

// 2003 BNUpdate: 0x401470
static BOOL FileExists(const char *filename) {
    DWORD attributes = GetFileAttributesA(filename);
    if (attributes == INVALID_FILE_ATTRIBUTES)
        return FALSE;
    return !(attributes & FILE_ATTRIBUTE_DIRECTORY);
}

// 2003 BNUpdate: 0x401490
static BOOL cmdProductVersionLessThan(char *args, SCRIPTCTX *ctx) {
    return CheckVersion(args, ctx, VersionLess, GetProductVersion, ShowVersionTooNew);
}

// Dialog 0x7a ("more up to date than this patch"), then no result dialog at the end.
// 2003 BNUpdate: 0x4014c0
static BOOL ShowVersionTooNew(const char *filename, const VERSION64 *found, const VERSION64 *wanted) {
    char wantedtext[0x20];
    char foundtext[0x20];
    FormatVersion(found, foundtext, sizeof(foundtext));
    FormatVersion(wanted, wantedtext, sizeof(wantedtext));
    ShowVersionTooNewDialog(filename, foundtext, wantedtext);
    SetPatchFailed();
    // Ours: as ShowVersionMismatch, nothing reads the result.
    return FALSE;
}

// Unsigned 64-bit compare, most significant dword first.
// 2003 BNUpdate: 0x401510
static BOOL VersionLess(const VERSION64 *found, const VERSION64 *wanted) {
    if (found->ms < wanted->ms)
        return TRUE;
    if (found->ms > wanted->ms)
        return FALSE;
    return found->ls < wanted->ls;
}

// 2003 BNUpdate: 0x401540
static BOOL cmdProductVersionNotEqualTo(char *args, SCRIPTCTX *ctx) {
    return CheckVersion(args, ctx, VersionNotEqual, GetProductVersion, ShowVersionMismatch2);
}

// A function of its own whose body is a jump to ShowVersionMismatch (identical-code folding would
// have given it the same address): the NotEqualTo commands use it.
// 2003 BNUpdate: 0x401570
static BOOL ShowVersionMismatch2(const char *filename, const VERSION64 *found, const VERSION64 *wanted) {
    return ShowVersionMismatch(filename, found, wanted);
}

// 2003 BNUpdate: 0x401580
static BOOL VersionNotEqual(const VERSION64 *found, const VERSION64 *wanted) {
    if (found->ms == wanted->ms && found->ls == wanted->ls)
        return FALSE;
    return TRUE;
}

// 2003 BNUpdate: 0x4015a0
static BOOL cmdFileVersionEqualTo(char *args, SCRIPTCTX *ctx) {
    return CheckVersion(args, ctx, VersionEqual, GetFileVersion64, ShowVersionMismatch);
}

// 2003 BNUpdate: 0x4015d0
static void GetFileVersion64(const VS_FIXEDFILEINFO *info, VERSION64 *out) {
    out->ms = info->dwFileVersionMS;
    out->ls = info->dwFileVersionLS;
}

// 2003 BNUpdate: 0x4015f0
static BOOL cmdFileVersionLessThan(char *args, SCRIPTCTX *ctx) {
    return CheckVersion(args, ctx, VersionLess, GetFileVersion64, ShowVersionTooNew);
}

// 2003 BNUpdate: 0x401620
static BOOL cmdFileVersionNotEqualTo(char *args, SCRIPTCTX *ctx) {
    return CheckVersion(args, ctx, VersionNotEqual, GetFileVersion64, ShowVersionMismatch2);
}

// The rest of the line goes into the log as it is. It does not count as a warning.
// 2003 BNUpdate: 0x401650
static BOOL cmdPatchVersion(char *args, SCRIPTCTX *) {
    BOOL nowarnings = LogHasNoWarnings();
    LogPrintf("%s\n\n", args);
    if (nowarnings)
        LogSetNoWarnings();
    return TRUE;
}

// The program run after a successful patch, for this run only (the registry's Launcher is not
// changed).
// 2003 BNUpdate: 0x401680
static BOOL cmdSetLauncher(char *args, SCRIPTCTX *ctx) {
    char argument[MAX_PATH];
    char filename[MAX_PATH];
    if (!GetArgument(&args, argument, MAX_PATH)) {
        ScriptError(ctx, "bad filename argument");
        return FALSE;
    }
    if (!ExpandVariables(filename, argument, MAX_PATH))
        return FALSE;
    SetLauncher(filename);
    return TRUE;
}

// The installer's undo file the created files are added to (undo.cpp).
// 2003 BNUpdate: 0x401730
static BOOL cmdSetUninstall(char *args, SCRIPTCTX *ctx) {
    char argument[MAX_PATH];
    char filename[MAX_PATH];
    if (!GetArgument(&args, argument, MAX_PATH)) {
        ScriptError(ctx, "bad filename argument");
        return FALSE;
    }
    if (!ExpandVariables(filename, argument, MAX_PATH))
        return FALSE;
    SetUninstallFile(filename);
    return TRUE;
}

// Deletes a file now; a failed delete is not an error.
// 2003 BNUpdate: 0x4017c0
static BOOL cmdDeleteFile(char *args, SCRIPTCTX *ctx) {
    char argument[MAX_PATH];
    char filename[MAX_PATH];
    if (!GetArgument(&args, argument, MAX_PATH)) {
        ScriptError(ctx, "cmdDeleteFile[1]");
        return FALSE;
    }
    if (!ExpandVariables(filename, argument, MAX_PATH)) {
        ScriptError(ctx, "cmdDeleteFile[2]");
        return FALSE;
    }
    DeleteFileA(filename);
    return TRUE;
}

// Does nothing in this build.
// 2003 BNUpdate: 0x401860
static BOOL cmdFailIfRunning(char *, SCRIPTCTX *) {
    return TRUE;
}

// Writes the Warcraft III expansion beta's gateway list (a multi-string: a header pair, then address,
// time zone and name per gateway) under Blizzard Entertainment\Warcraft III Expansion Beta, first for
// the user, then the machine (flag 0x80: REG_MULTI_SZ).
// 2003 BNUpdate: 0x401870
static BOOL cmdPrepWar3xBeta(char *, SCRIPTCTX *) {
    char gateways[] =                                           // 2003 BNUpdate: 0x42a3e0, 0x70 bytes
        "6000\0"
        "00\0"
        "use.beta.battle.net\0"
        "6\0"
        "Sunken Ruins (America and Europe)\0"
        "kor.beta.battle.net\0"
        "-9\0"
        "Icecrown Glacier (Asia)\0";
    static_assert(sizeof(gateways) == 0x70, "gateways");
    if (!RegSaveData(s_war3xBetaKey, s_gatewaysValue, 0x80, gateways, sizeof(gateways))) {
        LogPrintf("ERROR: unable to write registry value '%s'\n\n", s_gatewaysValue);
        return FALSE;
    }
    if (!RegSaveData(s_war3xBetaKey, s_gatewaysValue, 0x80 | SREG_FLAG_MACHINEWIDE, gateways, sizeof(gateways))) {
        LogPrintf("ERROR: unable to write registry value '%s'\n\n", s_gatewaysValue);
        return FALSE;
    }
    return TRUE;
}

// One line of patch.cmd. An empty line does nothing; an unknown command is a script error.
// 2003 BNUpdate: 0x401910
BOOL ExecuteCommand(char *line, SCRIPTCTX *ctx) {
    char command[0x80];
    SStrTokenize((const char **)&line, command, sizeof(command), s_commandSpace, NULL);
    if (!command[0])
        return TRUE;
    for (const COMMAND *entry = s_commands; entry->name; ++entry) {
        if (!SStrCmpI(command, entry->name, 0x7fffffff))
            return entry->proc(line, ctx);
    }
    ScriptError(ctx, "unknown command");
    return FALSE;
}

// Open questions
// - none
