// BNUpdate file.cpp (attested: C:\Src\Battle.net\Patcher\bnupdate\file.cpp at .data 0x42aacc, line 657).
// Everything BNUpdate writes goes through here: the Patch registry values (ReadPatchInfo,
// ReadPatchSet, DeletePatchKey), the patch archives (OpenPatchArchive, mpqs.lst), and the three lists
// that make a run all-or-nothing - files to delete, files written under a temporary name (each a
// MOVENODE: temp and target) and files that must be closable before the commit - plus the temporary
// copy of Patch_D2.mpq that the patched members go into. CommitFiles either deletes and moves
// everything into place or throws the temporaries away. 2003 BNUpdate 0x402630-0x4040a0.
//
// The node type names DELETENODE, MOVENODE and CHECKNODE are attested (RTTI raw names as SMem tags);
// all function and variable names are ours.
//
// Compiler-generated code of this unit, from the source below:
//   the three list definitions give `dynamic initializer for g_deleteList' 0x4027c0 (construct
//   0x4027d0, atexit registration 0x4027e0, atexit destructor 0x4027f0), the same for g_moveList
//   0x402800-0x402830 and g_checkList 0x402840-0x402870; they sit between InitErrorDlg and SetLauncher,
//   which is where the definitions stand. The destructor is TSList<T>::~TSList (0x422f40, folded with
//   the Mopaq-API's);
//   `dynamic initializer for inf' 0x402aa0 (body 0x402ab0) comes from common/common.h's s_inf;
//   common/stpl.h's templates, instantiated here and placed at the end of the unit:
//   TSList<DELETENODE>::NewNode 0x403de0 (AddDeleteFile), TSList<MOVENODE>::NewNode 0x403ec0
//   (GetTempName), TSList<T>::TSList 0x403fa0 (the list definitions; folded with Storm's identical
//   instances, which 0x4162e0 and 0x420a10 call) and TSList<CHECKNODE>::NewNode 0x403fc0 (AddCheckFile).
#include <ctype.h>
#include <string.h>
#include "bnupdate/bnupdate.h"

// ShowErrorDialog templates the header does not name (ours, by what this unit reports with them).
#define IDD_ERROR_DIRECTORY     0x7d    // a directory cannot be created
#define IDD_ERROR_CREATE        0x7e    // a file or archive cannot be created or written to
#define IDD_ERROR_WRITE         0x7f    // a file cannot be written, moved or copied

// Controls of the error dialogs (ours).
#define IDC_ERROR_ARCHIVE       0x41b
#define IDC_ERROR_NAME          0x41c
#define IDC_ERROR_TEXT          0x41d
#define IDC_ERROR_ARCHIVELABEL  0x41e
#define IDC_ERROR_NAMELABEL     0x41f
#define IDC_ERROR_TEXTLABEL     0x420

// Controls of the files-open dialog (ours): the list of open files, whose text at start-up is the
// format the list is printed with, and the retry button.
#define IDC_FILESOPEN_LIST      0x408
#define IDC_FILESOPEN_RETRY     0x40d

#define FILESOPEN_TIMER         1
#define FILESOPEN_INTERVAL      500     // ms
#define FILESOPEN_TIMEOUT       8000    // ms until the list is shown

#define WRITE_CHUNK             0x40000

// What an error dialog shows (ours). A 0 field hides its control and the control's label.
struct ERRORDLGPARAMS {
    const char *name;
    DWORD error;
    const char *archive;
};

// The registry values of one patch set (ours).
struct PATCHVALUE {
    char name[16];
    char *buffer;
    unsigned buffersize;
};

static const char *s_patchKey = "Patch";                // 2003 BNUpdate: 0x42a948 (-> 0x42a950)
static DWORD s_tempCounter = 0x840;                     // 2003 BNUpdate: 0x42a94c
static char s_srcData[0x800];                           // 2003 BNUpdate: 0x42ef70 (Patch\SrcData)
static char s_filesOpenFormat[0x100];                   // 2003 BNUpdate: 0x42f780
static HARCHIVE s_patchArchive;                         // 2003 BNUpdate: 0x42f880 (the temporary Patch_D2.mpq)
static char s_patchArchivePath[MAX_PATH];               // 2003 BNUpdate: 0x42f888 (Patch\DstData)
static char s_launcher[MAX_PATH];                       // 2003 BNUpdate: 0x42f998
static char s_windowsPath[MAX_PATH];                    // 2003 BNUpdate: 0x42faa0
static char s_patches[0x800];                           // 2003 BNUpdate: 0x42fba8 (Patch\Patches, a multi-string)
static char s_patchesCopy[0x800];                       // 2003 BNUpdate: 0x4303a8 (what DeletePatchKey deletes)
static char s_installPath[MAX_PATH];                    // 2003 BNUpdate: 0x430ba8
static DWORD s_filesOpenDeadline;                       // 2003 BNUpdate: 0x430cac
static char s_openFiles[0x100];                         // 2003 BNUpdate: 0x430cb0 (", "-separated)
static BOOL s_filesOpenWaiting;                         // 2003 BNUpdate: 0x430db0
static DWORD s_keepFiles;                               // 2003 BNUpdate: 0x430dc0 (Patch\KeepFiles)
static BOOL s_hasContainers;                            // 2003 BNUpdate: 0x430dc4 (written, never read)

static BOOL CALLBACK ErrorDlgProc(HWND dlg, UINT msg, WPARAM wparam, LPARAM lparam);
static void InitErrorDlg(HWND dlg, const ERRORDLGPARAMS *params);
static void GetFallbackPath(const char *filename, char *buffer, unsigned buffersize);
static BOOL IsDeleted(const char *filename);
static char *GetTempName(const char *target);
static BOOL ReadWindowsDirectory();
static BOOL AddContainerArchive(char *line, SCRIPTCTX *ctx);
static void DeletePatchRegistryKey();
static BOOL CanOpenForWrite(const char *filename);
static BOOL IsCompressedType(const char *name);
static BOOL AreFilesClosed();
static BOOL CALLBACK FilesOpenDlgProc(HWND dlg, UINT msg, WPARAM wparam, LPARAM lparam);
static void FilesOpenInit(HWND dlg);
static void FilesOpenShowControls(HWND dlg, BOOL waiting, BOOL hidecancel);
static void FilesOpenTimer(HWND dlg);
static void FilesOpenCommand(HWND dlg, int id);

// Shows one of the error dialogs (templates 0x7d-0x83). Nothing when quiet. Returns whether the
// dialog ended with a non-zero result. 2003 BNUpdate: 0x402630
BOOL ShowErrorDialog(WORD templateid, const char *name, DWORD error, const char *archive) {
    ERRORDLGPARAMS params;

    if (IsQuiet())
        return FALSE;
    params.name = name;
    params.error = error;
    params.archive = archive;
    return DialogBoxParamA(GetModuleHandleA(NULL), MAKEINTRESOURCE(templateid), GetMainWnd(), ErrorDlgProc,
                           (LPARAM)&params) != 0;
}

// 2003 BNUpdate: 0x402690
static BOOL CALLBACK ErrorDlgProc(HWND dlg, UINT msg, WPARAM wparam, LPARAM lparam) {
    switch (msg) {
    case WM_INITDIALOG:
        InitErrorDlg(dlg, (const ERRORDLGPARAMS *)lparam);
        return TRUE;
    case WM_COMMAND:
        switch (LOWORD(wparam)) {
        case IDOK:
            EndDialog(dlg, 1);
            return TRUE;
        case IDCANCEL:
            EndDialog(dlg, 0);
            return TRUE;
        }
        return TRUE;
    }
    return FALSE;
}

// 2003 BNUpdate: 0x402700
static void InitErrorDlg(HWND dlg, const ERRORDLGPARAMS *params) {
    if (params->name)
        SetDlgItemTextA(dlg, IDC_ERROR_NAME, params->name);
    else {
        ShowWindow(GetDlgItem(dlg, IDC_ERROR_NAME), SW_HIDE);
        ShowWindow(GetDlgItem(dlg, IDC_ERROR_NAMELABEL), SW_HIDE);
    }
    if (params->error)
        SetDlgItemTextA(dlg, IDC_ERROR_TEXT, ErrorString(params->error));
    else {
        ShowWindow(GetDlgItem(dlg, IDC_ERROR_TEXT), SW_HIDE);
        ShowWindow(GetDlgItem(dlg, IDC_ERROR_TEXTLABEL), SW_HIDE);
    }
    if (params->archive)
        SetDlgItemTextA(dlg, IDC_ERROR_ARCHIVE, params->archive);
    else {
        ShowWindow(GetDlgItem(dlg, IDC_ERROR_ARCHIVE), SW_HIDE);
        ShowWindow(GetDlgItem(dlg, IDC_ERROR_ARCHIVELABEL), SW_HIDE);
    }
}

// The node type names are attested (RTTI). 2003 BNUpdate: 0x430db4, 0x42f98c, 0x42f770
TSList<DELETENODE> g_deleteList;
TSList<MOVENODE> g_moveList;
TSList<CHECKNODE> g_checkList;

// patch.cmd's SetLauncher: replaces Patch\Launcher for this run. 2003 BNUpdate: 0x402880
void SetLauncher(const char *filename) {
    SStrCopy(s_launcher, filename, MAX_PATH);
}

// 2003 BNUpdate: 0x4028a0
char *GetLauncher() {
    return s_launcher;
}

// 2003 BNUpdate: 0x4028b0
char *GetPatchArchives() {
    return s_patches;
}

// 2003 BNUpdate: 0x4028c0
char *GetInstallPath() {
    return s_installPath;
}

// 2003 BNUpdate: 0x4028d0
char *GetWindowsPath() {
    return s_windowsPath;
}

// Opens a file for reading; failing that, the file of the same name in the install path.
// 2003 BNUpdate: 0x4028e0
BOOL OpenPatchFile(const char *filename, HANDLE *file) {
    char path[MAX_PATH];

    for (;;) {
        *file = CreateFileA(filename, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
        if (*file != INVALID_HANDLE_VALUE)
            return TRUE;
        if (filename == path)
            return FALSE;
        GetFallbackPath(filename, path, MAX_PATH);
        filename = path;
    }
}

// The install path with the file name of `filename`. 2003 BNUpdate: 0x402970
static void GetFallbackPath(const char *filename, char *buffer, unsigned buffersize) {
    char name[MAX_PATH];

    SStrCopy(name, filename, MAX_PATH);
    StripPath(name);
    SStrCopy(buffer, GetInstallPath(), buffersize);
    AppendPath(buffer, name, buffersize);
}

// Opens a Patches entry: "file", or "file,inner" for an archive stored in another archive (then
// `container` gets the outer one). A plain archive that does not open is retried in the install path;
// a container that does not open is not. The comma is put back. 2003 BNUpdate: 0x4029d0
BOOL OpenPatchArchive(const char *spec, HSARCHIVE *archive, HSARCHIVE *container) {
    char path[MAX_PATH];
    BOOL result;

    for (;;) {
        char *comma = SStrChr(spec, ',');
        if (container && comma) {
            *comma = 0;
            if (!SFileOpenArchive(spec, 0, 0, container)) {
                *comma = ',';
                return FALSE;
            }
            result = SFileOpenFileAsArchive(*container, comma + 1, 0, 0, archive);
            if (!result)
                SFileCloseArchive(*container);
            *comma = ',';
        }
        else
            result = SFileOpenArchive(spec, 0, 0, archive);
        if (result)
            return TRUE;
        if (spec == path)
            return FALSE;
        GetFallbackPath(spec, path, MAX_PATH);
        spec = path;
    }
}

// A file delete.lst names, deleted by a successful commit (patch.cmd's DeleteFile deletes at once).
// 2003 BNUpdate: 0x402ac0
void AddDeleteFile(const char *filename) {
    if (!filename) {
        SErrSetLastError(ERROR_INVALID_PARAMETER);
        return;
    }
    DELETENODE *node = g_deleteList.NewNode(STPL_LINK_TAIL, 0, 0);
    SStrCopy(node->name, filename, MAX_PATH);
}

// A file that must be closable before the commit (hdfiles.lst). 2003 BNUpdate: 0x402b00
void AddCheckFile(const char *filename) {
    if (!filename) {
        SErrSetLastError(ERROR_INVALID_PARAMETER);
        return;
    }
    CHECKNODE *node = g_checkList.NewNode(STPL_LINK_TAIL, 0, 0);
    SStrCopy(node->name, filename, MAX_PATH);
}

// 2003 BNUpdate: 0x402b40
static BOOL IsDeleted(const char *filename) {
    for (DELETENODE *node = g_deleteList.Head(); node; node = g_deleteList.Next(node))
        if (!SStrCmpI(node->name, filename, 0x7fffffff))
            return TRUE;
    return FALSE;
}

// Ends a patch set. Closes the source archives and the temporary Patch_D2.mpq (a failed close fails
// the set). On success deletes every DELETENODE file, then replaces each MOVENODE target by its
// temporary file; a temporary of zero length (a GetTempFileNameA name nothing was written to) is
// deleted instead, and one that cannot be opened is left alone. A failed move fails the set, and
// from then on, as after a failed set, the remaining temporaries are deleted. The three lists are
// emptied either way. Returns the result. 2003 BNUpdate: 0x402b90
BOOL CommitFiles(BOOL success) {
    FreeSourceArchives();
    if (s_patchArchive) {
        if (!MPQCloseArchive(s_patchArchive, FALSE, NULL))
            success = FALSE;
        s_patchArchive = 0;
    }

    DELETENODE *deletenode, *nextdelete;
    for (deletenode = g_deleteList.Head(); deletenode; deletenode = nextdelete) {
        if (success)
            DeleteFileA(deletenode->name);
        nextdelete = g_deleteList.Next(deletenode);
        g_deleteList.DeleteNode(deletenode);
    }

    MOVENODE *movenode, *nextmove;
    for (movenode = g_moveList.Head(); movenode; movenode = nextmove) {
        if (success) {
            DeleteFileA(movenode->target);
            HANDLE file = CreateFileA(movenode->temp, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING,
                                      FILE_FLAG_SEQUENTIAL_SCAN, NULL);
            if (file != INVALID_HANDLE_VALUE) {
                DWORD size = GetFileSize(file, NULL);
                CloseHandle(file);
                if (!size) {
                    DeleteFileA(movenode->temp);
                    LogPrintf("WARNING: file '%s' is zero length,\ndid not move it\n\n", movenode->temp);
                }
                else if (size != INVALID_FILE_SIZE && !MoveFileA(movenode->temp, movenode->target)) {
                    DWORD error = GetLastError();
                    ShowErrorDialog(IDD_ERROR_WRITE, movenode->target, error, NULL);
                    LogPrintf("ERROR: unable to move file '%s'\nto '%s'\n%s\n\n", movenode->temp, movenode->target,
                              ErrorString(error));
                    success = FALSE;
                }
            }
        }
        if (!success)
            DeleteFileA(movenode->temp);
        nextmove = g_moveList.Next(movenode);
        g_moveList.DeleteNode(movenode);
    }

    CHECKNODE *checknode, *nextcheck;
    for (checknode = g_checkList.Head(); checknode; checknode = nextcheck) {
        nextcheck = g_checkList.Next(checknode);
        g_checkList.DeleteNode(checknode);
    }
    return success;
}

// Opens the source archives and creates the temporary Patch_D2.mpq the patched members go into: a
// copy of DstData under a temporary name (none when DstData does not exist or the patch deletes it),
// opened with the Mopaq-API for a hash table of 0x4000 entries. 2003 BNUpdate: 0x402d90
BOOL CreatePatchArchive() {
    if (!OpenSourceArchives(s_srcData, sizeof(s_srcData), s_patchArchivePath))
        return FALSE;
    char *temp = GetTempName(s_patchArchivePath);
    if (!IsDeleted(s_patchArchivePath) && !CopyFileA(s_patchArchivePath, temp, FALSE) &&
        GetLastError() != ERROR_FILE_NOT_FOUND) {
        DWORD error = GetLastError();
        ShowErrorDialog(IDD_ERROR_WRITE, "temporary archive file", error, NULL);
        LogPrintf("ERROR: unable to create temporary patch archive\n%s\n\n", ErrorString(error));
        return FALSE;
    }
    s_patchArchive = MPQCreateArchive(temp, g_archiveFlags | MPQAPI_ARCHIVE_OPEN_ALWAYS, 0x4000, TRUE, 0);
    if (!s_patchArchive) {
        DWORD error = GetLastError();
        ShowErrorDialog(IDD_ERROR_CREATE, "temporary archive file", error, NULL);
        LogPrintf("ERROR: unable to create archive '%s'\n%s\n\n", temp, ErrorString(error));
        return FALSE;
    }
    return TRUE;
}

// The temporary name a target is written under, the same one for every call with the same target
// (case-sensitive). A new one is a GetTempFileNameA name in the target's directory, which creates
// the file empty; failing that, "~PTC<n>.TMP" counting from 2112.
// Bug kept: the fallback name has no directory, so it is relative to the current directory, and the
// commit's MoveFileA fails when that is on another volume than the target.
// 2003 BNUpdate: 0x402e70
static char *GetTempName(const char *target) {
    char directory[MAX_PATH];

    for (MOVENODE *node = g_moveList.Head(); node; node = g_moveList.Next(node))
        if (!SStrCmp(target, node->target, 0x7fffffff))
            return node->temp;
    MOVENODE *node = g_moveList.NewNode(STPL_LINK_TAIL, 0, 0);
    SStrCopy(node->target, target, MAX_PATH);
    SStrCopy(directory, target, MAX_PATH);
    StripFileName(directory);
    if (!GetTempFileNameA(directory, "PTC", 0, node->temp))
        SStrPrintf(node->temp, MAX_PATH, "~PTC%d.TMP", s_tempCounter++);
    return node->temp;
}

// The start of a run: the Windows directory, Patch\Patches (missing: the no-registry dialog),
// Patch\KeepFiles, the history text of the patch archives, the mpqs.lst of the first archive (each
// line becomes a patch set: see AddContainerArchive) and the first set's values.
// 2003 BNUpdate: 0x402f50
BOOL ReadPatchInfo(char **history) {
    HSARCHIVE archive;
    HSFILE file;
    SCRIPTCTX ctx;
    void *data;
    BOOL result;

    if (!ReadWindowsDirectory())
        return FALSE;
    char patches[] = "Patches";
    if (!RegLoadData(s_patchKey, patches, PATCH_REGFLAGS_MULTISZ, s_patches, sizeof(s_patches), NULL, TRUE)) {
        ShowRegistryDialog();
        SetPatchFailed();
        return FALSE;
    }
    memcpy(s_patchesCopy, s_patches, sizeof(s_patchesCopy));
    if (s_patches[0]) {
        *history = LoadHistory(s_patches);
        char keepfiles[] = "KeepFiles";
        if (!RegLoadValue(s_patchKey, keepfiles, PATCH_REGFLAGS, &s_keepFiles, FALSE))
            s_keepFiles = 0;
        if (!SFileOpenArchive(s_patches, 0, 0, &archive)) {
            ShowErrorDialog(IDD_ERROR_ARCHIVE, s_patches, 0, NULL);
            LogPrintf("ERROR: unable to open archive '%s'\n\n", s_patches);
            return FALSE;
        }
        result = TRUE;
        if (SFileOpenFileEx(archive, "mpqs.lst", 0, &file)) {
            SFileCloseFile(file);
            s_hasContainers = TRUE;
            if (SFileLoadFileEx(archive, "mpqs.lst", &data, NULL, 1, 0, NULL)) {
                // Only the archive name is set: ParseScript numbers the lines, and the handler reads
                // nothing else.
                ctx.file = s_patches;
                result = ParseScript((char *)data, &ctx, AddContainerArchive);




















































































































































































































































                SMemFree(data, __FILE__, __LINE__, 0);
            }
            else
                result = FALSE;
        }
        SFileCloseArchive(archive);
        if (!result) {
            ShowErrorDialog(IDD_ERROR_ARCHIVE, s_patches, 0, NULL);
            LogPrintf("ERROR: unable to process container archive '%s'\n\n", s_patches);
            return FALSE;
        }
    }
    if (!ReadPatchSet(0)) {
        ShowRegistryDialog();
        SetPatchFailed();
        return FALSE;
    }
    return TRUE;
}

// 2003 BNUpdate: 0x403150
static BOOL ReadWindowsDirectory() {
    if (!GetWindowsDirectoryA(s_windowsPath, MAX_PATH)) {
        LogPrintf("ERROR: unable to get Windows Directory\n%s\n\n", LastErrorString());
        return FALSE;
    }
    return TRUE;
}

// Loads patch set `set`: Patches<n>, SrcData<n>, DstData<n> and Launcher, where <n> is the set's
// digit for sets above 1 and nothing for 0 and 1. A missing Patches<n> is logged only for sets above
// 1 (RunPatch reads sets until one is missing). Launcher never gets the digit: every set reads the
// same value. $(InstallPath) is DstData's directory.
// The names are 9-byte literals ("Patches\0": room for the digit and its terminator), which is why
// this "Patches" is a literal of its own beside ReadPatchInfo's 8-byte one (0x42ab90 vs 0x42ab38).
// 2003 BNUpdate: 0x403180
BOOL ReadPatchSet(int set) {
    char patches[] = "Patches\0";
    if (set > 1)
        patches[SStrLen(patches)] = (char)('0' + set);
    if (!RegLoadData(s_patchKey, patches, PATCH_REGFLAGS_MULTISZ, s_patches, sizeof(s_patches), NULL, set <= 1))
        return FALSE;
    PATCHVALUE values[3] = {
        { "SrcData\0", s_srcData, sizeof(s_srcData) },
        { "DstData\0", s_patchArchivePath, MAX_PATH },
        { "Launcher", s_launcher, MAX_PATH },
    };
    for (int i = 0; i < 3; ++i) {
        if (set > 1 && i < 2)
            values[i].name[SStrLen(values[i].name)] = (char)('0' + set);
        if (!RegLoadString(s_patchKey, values[i].name, PATCH_REGFLAGS, values[i].buffer, values[i].buffersize, TRUE))
            return FALSE;
    }
    SStrCopy(s_installPath, s_patchArchivePath, MAX_PATH);
    StripFileName(s_installPath);
    return TRUE;
}

// mpqs.lst line handler: line n names an archive inside the first patch archive; it becomes patch set
// n, saved as Patches<n> = "<first archive>,<line>" with trailing blanks removed.
// Bug kept: the copies are unbounded (0x7fffffff), so a line longer than the 520-byte buffer
// overruns the stack.
// 2003 BNUpdate: 0x403330
static BOOL AddContainerArchive(char *line, SCRIPTCTX *ctx) {
    char patches[] = "Patches\0";
    char buffer[2 * MAX_PATH];

    if ((unsigned)ctx->line > 1)
        patches[SStrLen(patches)] = (char)('0' + ctx->line);
    SStrCopy(buffer, ctx->file, 0x7fffffff);
    SStrPack(buffer, ",", 0x7fffffff);
    SStrPack(buffer, line, 0x7fffffff);
    int length = (int)SStrLen(buffer);
    buffer[length + 1] = 0;
    while (length > 1 && isspace(buffer[length - 1]))
        buffer[--length] = 0;
    if (!RegSaveData(s_patchKey, patches, PATCH_REGFLAGS_MULTISZ, buffer, length + 2)) {
        LogPrintf("ERROR: unable to write registry value '%s'\n\n", patches);
        return FALSE;
    }
    return TRUE;
}

// RunPatch's entry to ReadPatchSet (one jump). 2003 BNUpdate: 0x403440
BOOL ReadPatchSetN(int set) {
    return ReadPatchSet(set);
}

// The end of every run: deletes the patch archives as they were at the start (unless KeepFiles),
// then the Patch key. 2003 BNUpdate: 0x403450 (tail call to 0x403490)
void DeletePatchKey() {
    if (!s_keepFiles)
        for (char *archive = s_patchesCopy; *archive; archive += SStrLen(archive) + 1)
            DeleteFileA(archive);
    DeletePatchRegistryKey();
}

// Deletes Software\Battle.net\Patch under HKEY_LOCAL_MACHINE and HKEY_CURRENT_USER. A warning is
// logged when neither hive could be opened or nothing was deleted.
// Bug kept: when HKEY_CURRENT_USER does not open, its warning is logged, and when HKEY_LOCAL_MACHINE
// did not open either, the same warning is logged a second time with that hive's error.
// A function of its own (own frame; notes.tsv counts it into 0x403450). 2003 BNUpdate: 0x403490
static void DeletePatchRegistryKey() {
    char basekey[0x200];
    HKEY key;
    LONG machineresult, userresult;
    BOOL opened = FALSE, deleted = FALSE;

    SRegGetBaseKey(SREG_FLAG_BATTLENET, basekey, sizeof(basekey));
    machineresult = RegOpenKeyExA(HKEY_LOCAL_MACHINE, basekey, 0, KEY_ALL_ACCESS, &key);
    if (machineresult == ERROR_SUCCESS) {
        opened = TRUE;
        machineresult = RegDeleteKeyA(key, s_patchKey);
        if (machineresult == ERROR_SUCCESS)
            deleted = TRUE;
        RegCloseKey(key);
    }
    userresult = RegOpenKeyExA(HKEY_CURRENT_USER, basekey, 0, KEY_ALL_ACCESS, &key);
    if (userresult != ERROR_SUCCESS)
        LogPrintf("WARNING: couldn't open registry key for deletion\n%s\n\n", ErrorString(userresult));
    else {
        opened = TRUE;
        userresult = RegDeleteKeyA(key, s_patchKey);
        if (userresult != ERROR_SUCCESS)
            LogPrintf("WARNING: couldn't delete registry key\n%s\n\n", ErrorString(userresult));
        else
            deleted = TRUE;
        RegCloseKey(key);
    }
    if (!opened)
        LogPrintf("WARNING: couldn't open registry key for deletion\n%s\n\n",
                  ErrorString(machineresult ? machineresult : userresult));
    else if (!deleted)
        LogPrintf("WARNING: couldn't delete registry key\n%s\n\n", ErrorString(machineresult ? machineresult : userresult));
}

// The temporary name `target` is being written under, or 0 (case-sensitive). 2003 BNUpdate: 0x4035d0
char *FindMoveTarget(const char *target) {
    for (MOVENODE *node = g_moveList.Head(); node; node = g_moveList.Next(node))
        if (!SStrCmp(target, node->target, 0x7fffffff))
            return node->temp;
    return NULL;
}

// Writes a patched file to disk: creates its directories, checks it can be opened for writing (or does
// not exist), and writes it - under its temporary name when `usetemp` - in 256 KiB pieces, with the
// patch's file time. The file (its real name) goes on the uninstall list. 2003 BNUpdate: 0x403630
BOOL WritePatchedFile(const char *filename, const void *data, DWORD bytes, const FILETIME *filetime, BOOL usetemp) {
    char directory[MAX_PATH];
    DWORD written;
    BOOL result;

    VALIDATEBEGIN;
    VALIDATE(filename);
    VALIDATE(data);
    VALIDATE(bytes);
    VALIDATEEND;

    SStrCopy(directory, filename, MAX_PATH);
    char *slash = SStrChrR(directory, '\\');
    if (slash) {
        *slash = 0;
        if (!CreateDirectories(directory)) {
            DWORD error = GetLastError();
            ShowErrorDialog(IDD_ERROR_DIRECTORY, directory, error, NULL);
            LogPrintf("ERROR: unable to create directory '%s'\n%s\n\n", directory, ErrorString(error));
            return FALSE;
        }
    }
    result = FALSE;
    if (!CanOpenForWrite(filename)) {
        DWORD error = GetLastError();
        ShowErrorDialog(IDD_ERROR_CREATE, filename, error, NULL);
        LogPrintf("ERROR: unable to get write permission on file '%s'\n%s\n\n", filename, ErrorString(error));
        return result;
    }
    HANDLE file = CreateFileA(usetemp ? GetTempName(filename) : filename, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0,
                              NULL);
    if (file == INVALID_HANDLE_VALUE) {
        DWORD error = GetLastError();
        ShowErrorDialog(IDD_ERROR_CREATE, filename, error, NULL);
        LogPrintf("ERROR: unable to create file '%s'\n%s\n\n", filename, ErrorString(error));
        return result;
    }
    const BYTE *source = (const BYTE *)data;
    DWORD left = bytes, total = 0;
    while (left) {
        DWORD chunk = (left < WRITE_CHUNK) ? left : WRITE_CHUNK;
        if (!WriteFile(file, source, chunk, &written, NULL) || chunk != written)
            break;
        left -= written;
        source += written;
        total += written;
    }
    BOOL closed;
    if (total != bytes) {
        CloseHandle(file);
        closed = FALSE;
    }
    else {
        if (filetime)
            SetFileTime(file, filetime, filetime, filetime);
        closed = CloseHandle(file);
    }
    if (!closed) {
        DWORD error = GetLastError();
        ShowErrorDialog(IDD_ERROR_WRITE, filename, error, NULL);
        LogPrintf("ERROR: unable to write file '%s'\n%s\n\n", filename, ErrorString(error));
        return result;
    }
    AddCreatedFile(filename);
    result = TRUE;
    return result;
}

// Whether the file can be opened for writing, or does not exist. 2003 BNUpdate: 0x403880
static BOOL CanOpenForWrite(const char *filename) {
    HANDLE file = CreateFileA(filename, GENERIC_WRITE, 0, NULL, OPEN_EXISTING, 0, NULL);
    if (file != INVALID_HANDLE_VALUE) {
        CloseHandle(file);
        return TRUE;
    }
    return GetLastError() == ERROR_FILE_NOT_FOUND;
}

// Adds a patched member to the temporary Patch_D2.mpq. 2003 BNUpdate: 0x4038c0
BOOL AddToPatchArchive(const char *name, const void *data, DWORD bytes) {
    return AddToArchive(s_patchArchive, s_patchArchivePath, name, data, bytes);
}

// Adds a member, replacing one of the same name: imploded (0x101), or stored (1) when its type is
// compressed already. 2003 BNUpdate: 0x4038f0
BOOL AddToArchive(HARCHIVE archive, const char *archivename, const char *name, const void *data, DWORD bytes) {
    VALIDATEBEGIN;
    VALIDATE(name);
    VALIDATE(data);
    VALIDATE(bytes);
    VALIDATEEND;

    DWORD flags = MPQAPI_FILE_FLAG_1;
    if (IsCompressedType(name))
        flags = MPQ_COMPRESSED_PKWARE | MPQAPI_FILE_FLAG_1;
    if (!MPQCreateFileFromMemory(archive, name, flags, (LPBYTE)data, bytes)) {
        DWORD error = GetLastError();
        ShowErrorDialog(IDD_ERROR_CREATE, name, error, archivename);
        LogPrintf("ERROR: unable to add file '%s' to archive '%s'\n%s\n\n", name, archivename, ErrorString(error));
        return FALSE;
    }
    return TRUE;
}

// Whether a member is worth imploding: not when its extension (after the last '\', the last '.') is
// .MPQ, .SMK, .MP3 or .W3M. A name without a '.' is compared whole. 2003 BNUpdate: 0x403990
static BOOL IsCompressedType(const char *name) {
    const char *slash = SStrChrR(name, '\\');
    if (slash)
        name = slash;
    const char *dot = SStrChrR(name, '.');
    if (dot)
        name = dot;
    if (!SStrCmpI(name, ".MPQ", 0x7fffffff) || !SStrCmpI(name, ".SMK", 0x7fffffff) ||
        !SStrCmpI(name, ".MP3", 0x7fffffff) || !SStrCmpI(name, ".W3M", 0x7fffffff))
        return FALSE;
    return TRUE;
}

// Whether every CHECKNODE file can be opened; the names (without path) of those that cannot go into
// s_openFiles, ", "-separated. IsFileFree is FALSE only for a sharing violation. 2003 BNUpdate: 0x403a10
static BOOL AreFilesClosed() {
    char name[0x100];
    BOOL open = FALSE;

    s_openFiles[0] = 0;
    for (CHECKNODE *node = g_checkList.Head(); node; node = g_checkList.Next(node)) {
        if (!IsFileFree(node->name)) {
            open = TRUE;
            SStrCopy(name, node->name, sizeof(name));
            StripPath(name);
            if (s_openFiles[0])
                SStrPack(s_openFiles, ", ", sizeof(s_openFiles));
            SStrPack(s_openFiles, name, sizeof(s_openFiles));
        }
    }
    return !open;
}

// Before the commit: while a file to be patched is open, the files-open dialog waits for it (and the
// user may cancel). Cancelled: the run fails.
// Bug kept: a dialog that cannot be created (-1) counts as closed. 2003 BNUpdate: 0x403ac0
BOOL WaitFilesClosed() {
    if (AreFilesClosed())
        return TRUE;
    INT_PTR result = DialogBoxParamA(GetModuleHandleA(NULL), MAKEINTRESOURCE(IDD_FILESOPEN), GetMainWnd(),
                                     FilesOpenDlgProc, 0);
    if (!result) {
        SetPatchFailed();
        LogPrintf("ERROR: file did not exit -- cannot proceed with patch\n\n");
    }
    return result != 0;
}

// 2003 BNUpdate: 0x403b20
static BOOL CALLBACK FilesOpenDlgProc(HWND dlg, UINT msg, WPARAM wparam, LPARAM) {
    switch (msg) {
    case WM_INITDIALOG:
        FilesOpenInit(dlg);
        return TRUE;
    case WM_COMMAND:
        FilesOpenCommand(dlg, LOWORD(wparam));
        return TRUE;
    case WM_TIMER:
        FilesOpenTimer(dlg);
        return TRUE;
    }
    return FALSE;
}

// 2003 BNUpdate: 0x403b80
static void FilesOpenInit(HWND dlg) {
    if (!SetTimer(dlg, FILESOPEN_TIMER, FILESOPEN_INTERVAL, NULL))
        EndDialog(dlg, 1);
    GetDlgItemTextA(dlg, IDC_FILESOPEN_LIST, s_filesOpenFormat, sizeof(s_filesOpenFormat));
    FilesOpenShowControls(dlg, TRUE, TRUE);
}

// The waiting controls (0x409-0x40d, .rdata 0x426384). 2003 BNUpdate: 0x426384
static const int s_waitControls[5] = { 0x409, 0x40a, 0x40b, 0x40c, IDC_FILESOPEN_RETRY };

// Shows or hides a control, disabled while hidden. Inlined into its one caller.
static inline void ShowControl(HWND control, BOOL show) {
    if (!show)
        EnableWindow(control, FALSE);
    ShowWindow(control, show ? SW_SHOW : SW_HIDE);
    if (show)
        EnableWindow(control, TRUE);
}

// Waiting: the file list blinks and the other controls are hidden; not waiting: the reverse. Restarts
// the 8-second timeout. 2003 BNUpdate: 0x403bd0
static void FilesOpenShowControls(HWND dlg, BOOL waiting, BOOL hidecancel) {
    for (unsigned i = 0; i < sizeof(s_waitControls) / sizeof(s_waitControls[0]); ++i)
        ShowControl(GetDlgItem(dlg, s_waitControls[i]), !waiting);
    ShowControl(GetDlgItem(dlg, IDC_FILESOPEN_LIST), waiting);
    ShowControl(GetDlgItem(dlg, IDCANCEL), !hidecancel);
    s_filesOpenWaiting = waiting;
    s_filesOpenDeadline = GetTickCount() + FILESOPEN_TIMEOUT;
}

// Every 500 ms: closes the dialog once the files are closed, else refreshes the list, blinks it, and
// after the timeout shows the other controls. 2003 BNUpdate: 0x403cc0
static void FilesOpenTimer(HWND dlg) {
    char text[0x100];

    if (AreFilesClosed()) {
        EndDialog(dlg, 1);
        return;
    }
    HWND list = GetDlgItem(dlg, IDC_FILESOPEN_LIST);
    if (list) {
        SStrPrintf(text, sizeof(text), s_filesOpenFormat, s_openFiles);
        SetWindowTextA(list, text);
    }
    if (s_filesOpenWaiting) {
        if (TimeElapsed(s_filesOpenDeadline)) {
            FilesOpenShowControls(dlg, FALSE, FALSE);
            return;
        }
        list = GetDlgItem(dlg, IDC_FILESOPEN_LIST);
        ShowWindow(list, IsWindowVisible(list) ? SW_HIDE : SW_SHOW);
    }
}

// Whether the tick count has passed `deadline` (signed difference: right across the wrap). Also used
// by launch.cpp. 2003 BNUpdate: 0x403d90
BOOL TimeElapsed(DWORD deadline) {
    return (LONG)(GetTickCount() - deadline) > 0;
}

// 2003 BNUpdate: 0x403db0
static void FilesOpenCommand(HWND dlg, int id) {
    if (id == IDCANCEL)
        EndDialog(dlg, 0);
    else if (id == IDC_FILESOPEN_RETRY)
        FilesOpenShowControls(dlg, TRUE, FALSE);
}

// Open questions
// - notes.tsv names 0x403990 IsStoredType, but it returns TRUE for the types that are imploded (1 for
//   .MPQ .SMK .MP3 .W3M), so it is IsCompressedType here.
// - TimeElapsed is given a deadline (start + 8000), not a start: notes.tsv's "GetTickCount()-start >
//   8000" describes the pair, not the function.
// - 0x42f780 is the files-open format text (GetDlgItemTextA 0x100 bytes), not a tick (model.md).
// - s_hasContainers (0x430dc4) is set when mpqs.lst exists and read nowhere.
// - The control ids and dialog parameter blocks are ours.
