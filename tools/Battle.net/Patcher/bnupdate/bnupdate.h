// bnupdate.h (ours): BNUpdate.exe 2.72 (2003-10-16), C:\Src\Battle.net\Patcher\bnupdate\. The
// shared types, the globals other units read, and every function one unit calls in another, unit by
// unit in link order. Unit-local helpers are declared static in their unit, not here. The FILENAME
// hash table is in filelist.h. Names are ours unless a comment says attested; the struct names that
// are RTTI raw names (UNINSTALLNODE, DELETENODE, MOVENODE, CHECKNODE, ARCHIVENODE) are attested,
// their fields are ours.
//
// Include root: tools/Battle.net/Patcher.
#pragma once
#include <windows.h>
#include "compat/storm.h"
#include "Mopaq2003/mpqapi.h"
#include "common/common.h"
#include "common/stpl.h"

// ---------------------------------------------------------------------------------------------
// Resource ids (BNUpdate.rc)
// ---------------------------------------------------------------------------------------------
#define IDS_MAINWND_TITLE           4       // fallback "Battle.net Update Program"
#define IDI_BNUPDATE                0x72    // the program icon (group icon 114); not carried in bnupdate.rc
#define IDD_DISKSPACE_UNKNOWN       0x70    // "unable to determine the amount of free space"
#define IDD_PROGRESS                0x74
#define IDD_RESULT_FAILED           0x76
#define IDD_RESULT                  0x77
#define IDD_GAMERUNNING             0x78
#define IDD_DISKSPACE               0x79
#define IDD_VERSION_TOONEW          0x7a
#define IDD_VERSION_MISMATCH        0x7b
#define IDD_NO_REGISTRY             0x7c
#define IDD_ERROR_FILE              0x80    // ShowErrorDialog templates 0x7d-0x83
#define IDD_ERROR_ARCHIVE           0x81
#define IDD_ERROR_CORRUPT           0x82
#define IDD_ERROR_INSERTCD          0x83
#define IDD_FILESOPEN               0x84
#define IDC_PROGRESS_BAR            0x3f3
#define IDC_DISK_REQUIRED           0x3fd   // "Space required:"
#define IDC_DISK_FREE               0x3fe   // "Space available:"
#define IDC_DISK_DRIVE              0x3ff   // "Drive:" (dialog 112 calls it driveName)
#define IDC_WAIT_TEXT               0x408   // "Waiting for the game to close..."
#define IDC_WAIT_FIRST              0x409   // 0x409-0x40d: the two wait dialogs' controls
#define IDC_WAIT_RETRY              0x40d   // "&Try again"
#define IDC_RESULT_SYSDESC          0x426

// SReg flags the patcher passes: the Patch key is under Software\Battle.net\, multi-strings use
// SRegSaveData's alternative value type.
#define PATCH_REGFLAGS              SREG_FLAG_BATTLENET
#define PATCH_REGFLAGS_MULTISZ      (SREG_FLAG_BATTLENET | 0x80)

// ---------------------------------------------------------------------------------------------
// Types
// ---------------------------------------------------------------------------------------------
struct SCRIPTCTX;
typedef BOOL (*SCRIPTLINEPROC)(char *line, SCRIPTCTX *ctx);
typedef BOOL (*SCRIPTDONEPROC)();

// The context a script line handler gets (RunScripts 0x4065b0 and ReadPatchInfo 0x402f50 build it
// on the stack).
struct SCRIPTCTX {
    void *user;                 // 0x00 the caller's value (CountLine: the line counter)
    const char *archive;        // 0x04 archive name, for messages
    HSARCHIVE harchive;         // 0x08
    const char *file;           // 0x0c script file name
    int line;                   // 0x10 from 1
};

// One script of a pass. A 0 file ends a table.
struct SCRIPTENTRY {
    const char *file;
    SCRIPTLINEPROC line;
    SCRIPTDONEPROC done;        // called after the file, may be 0
    BOOL required;              // a missing file is an error
};

// One patch.cmd command (.rdata 0x426308).
struct COMMAND {
    const char *name;
    BOOL (*proc)(char *args, SCRIPTCTX *ctx);
};

struct VERSION64 {
    DWORD ms;
    DWORD ls;
};
typedef BOOL (*VERSIONCOMPAREPROC)(const VERSION64 *found, const VERSION64 *wanted);
typedef void (*VERSIONGETPROC)(const VS_FIXEDFILEINFO *info, VERSION64 *out);
typedef BOOL (*VERSIONFAILPROC)(const char *filename, const VERSION64 *found, const VERSION64 *wanted);

struct UNINSTALLNODE : TSLink<UNINSTALLNODE> {
    char name[MAX_PATH];        // 0x08
};
struct DELETENODE : TSLink<DELETENODE> {
    char name[MAX_PATH];        // 0x08
};
struct CHECKNODE : TSLink<CHECKNODE> {
    char name[MAX_PATH];        // 0x08
};
struct MOVENODE : TSLink<MOVENODE> {
    char temp[MAX_PATH];        // 0x08
    char target[MAX_PATH];      // 0x10c
};
struct ARCHIVENODE : TSLink<ARCHIVENODE> {
    HSARCHIVE archive;          // 0x08
    char *name;                 // 0x0c SStrDup srcfile.cpp 215 / 240
    BOOL listed;                // 0x10 1: from SrcData or the product list; 0: the destination archive
    ~ARCHIVENODE();             // 2003 BNUpdate: 0x408280
};

// The 24-byte header of a .ptc member (ptc.cpp).
#pragma pack(push, 1)
struct PTCHEADER {
    WORD headersize;            // 0x00 0x18
    BYTE version;               // 0x02 4 to apply, < 5 to read
    BYTE flags;                 // 0x03 1: the file is stored whole after the header
    DWORD crc;                  // 0x04 CRC-32 of the source
    DWORD sourcesize;           // 0x08
    DWORD destsize;             // 0x0c
    FILETIME filetime;          // 0x10
};
#pragma pack(pop)

// One registry value and file of a product's archive list (game.cpp, .rdata 0x4263b0).
struct PRODUCTFILE {
    const char *regvalue;
    const char *file;
};

static_assert(sizeof(SCRIPTCTX) == 0x14, "SCRIPTCTX");
static_assert(sizeof(SCRIPTENTRY) == 0x10, "SCRIPTENTRY");
static_assert(sizeof(UNINSTALLNODE) == 0x10c, "UNINSTALLNODE");
static_assert(sizeof(MOVENODE) == 0x210, "MOVENODE");
static_assert(sizeof(ARCHIVENODE) == 0x14, "ARCHIVENODE");
static_assert(sizeof(PTCHEADER) == 0x18, "PTCHEADER");

class FILENAMETABLE;            // filelist.h

// ---------------------------------------------------------------------------------------------
// cmd.cpp: patch.cmd
// ---------------------------------------------------------------------------------------------
BOOL ExecuteCommand(char *line, SCRIPTCTX *ctx);                // 2003 BNUpdate: 0x401910

// ---------------------------------------------------------------------------------------------
// crc.cpp
// ---------------------------------------------------------------------------------------------
DWORD Crc32(const BYTE *data, DWORD bytes);                     // 2003 BNUpdate: 0x4019c0

// ---------------------------------------------------------------------------------------------
// created.cpp: the uninstall list of created files and directories
// ---------------------------------------------------------------------------------------------
extern TSList<UNINSTALLNODE> g_createdDirs;                     // 2003 BNUpdate: 0x42ef50
extern TSList<UNINSTALLNODE> g_createdFiles;                    // 2003 BNUpdate: 0x42ef5c
void WriteUninstallList();                                      // 2003 BNUpdate: 0x401ac0
void FreeUninstallLists();                                      // 2003 BNUpdate: 0x401b80
void AddCreatedFile(const char *filename);                      // 2003 BNUpdate: 0x401bd0

// ---------------------------------------------------------------------------------------------
// disk.cpp (attested, lines 187 and 196)
// ---------------------------------------------------------------------------------------------
BOOL GetRootPath(const char *path, char **root);                // 2003 BNUpdate: 0x401ff0
void FreeRootPath(char *root);                                  // 2003 BNUpdate: 0x402060
BOOL CreateDirectories(const char *path);                       // 2003 BNUpdate: 0x402090
BOOL CheckDiskSpace(const char *path, DWORD required);          // 2003 BNUpdate: 0x402180

// ---------------------------------------------------------------------------------------------
// dlg.cpp
// ---------------------------------------------------------------------------------------------
void ShowVersionTooNewDialog(const char *filename, const char *found, const char *wanted);   // 2003 BNUpdate: 0x402440
void ShowVersionMismatchDialog(const char *filename, const char *found, const char *wanted); // 2003 BNUpdate: 0x402540
void ShowRegistryDialog();                                      // 2003 BNUpdate: 0x402590

// ---------------------------------------------------------------------------------------------
// file.cpp (attested, line 657)
// ---------------------------------------------------------------------------------------------
extern TSList<DELETENODE> g_deleteList;                         // 2003 BNUpdate: 0x430db4
extern TSList<MOVENODE> g_moveList;                             // 2003 BNUpdate: 0x42f98c
extern TSList<CHECKNODE> g_checkList;                           // 2003 BNUpdate: 0x42f770
BOOL ShowErrorDialog(WORD templateid, const char *name, DWORD error, const char *archive); // 2003 BNUpdate: 0x402630
void SetLauncher(const char *filename);                         // 2003 BNUpdate: 0x402880
char *GetLauncher();                                            // 2003 BNUpdate: 0x4028a0
char *GetPatchArchives();                                       // 2003 BNUpdate: 0x4028b0
char *GetInstallPath();                                         // 2003 BNUpdate: 0x4028c0
char *GetWindowsPath();                                         // 2003 BNUpdate: 0x4028d0
BOOL OpenPatchFile(const char *filename, HANDLE *file);         // 2003 BNUpdate: 0x4028e0
BOOL OpenPatchArchive(const char *spec, HSARCHIVE *archive, HSARCHIVE *container); // 2003 BNUpdate: 0x4029d0
void AddDeleteFile(const char *filename);                       // 2003 BNUpdate: 0x402ac0
void AddCheckFile(const char *filename);                        // 2003 BNUpdate: 0x402b00
BOOL CommitFiles(BOOL success);                                 // 2003 BNUpdate: 0x402b90
BOOL CreatePatchArchive();                                      // 2003 BNUpdate: 0x402d90
BOOL ReadPatchInfo(char **history);                             // 2003 BNUpdate: 0x402f50
BOOL ReadPatchSet(int set);                                     // 2003 BNUpdate: 0x403180
BOOL ReadPatchSetN(int set);                                    // 2003 BNUpdate: 0x403440 (a tail call of ReadPatchSet)
void DeletePatchKey();                                          // 2003 BNUpdate: 0x403450
char *FindMoveTarget(const char *target);                       // 2003 BNUpdate: 0x4035d0
BOOL WritePatchedFile(const char *filename, const void *data, DWORD bytes, const FILETIME *filetime,
                      BOOL usetemp);                            // 2003 BNUpdate: 0x403630
BOOL AddToPatchArchive(const char *name, const void *data, DWORD bytes); // 2003 BNUpdate: 0x4038c0
BOOL AddToArchive(HARCHIVE archive, const char *archivename, const char *name, const void *data,
                  DWORD bytes);                                 // 2003 BNUpdate: 0x4038f0
BOOL WaitFilesClosed();                                         // 2003 BNUpdate: 0x403ac0
BOOL TimeElapsed(DWORD deadline);                               // 2003 BNUpdate: 0x403d90

// ---------------------------------------------------------------------------------------------
// filelist.cpp (attested, lines 17 and 137; stpl.h 2601, 2616, 2617): see filelist.h
// ---------------------------------------------------------------------------------------------
BOOL ExpandVariables(char *dest, const char *source, unsigned destsize); // 2003 BNUpdate: 0x4040a0
BOOL LookupFile(FILENAMETABLE *table, char *dest, const char *key, unsigned destsize, BOOL *found); // 2003 BNUpdate: 0x4041e0
void AddFileName(FILENAMETABLE *table, const char *key, const char *value); // 2003 BNUpdate: 0x4042d0
void DestroyFileNames(FILENAMETABLE *table);                    // 2003 BNUpdate: 0x404440
void CreateFileNames(FILENAMETABLE **table);                    // 2003 BNUpdate: 0x4044d0

// ---------------------------------------------------------------------------------------------
// game.cpp
// ---------------------------------------------------------------------------------------------
BOOL BuildSourceList(char *dest, unsigned destsize, const char *dstdata); // 2003 BNUpdate: 0x405070

// ---------------------------------------------------------------------------------------------
// history.cpp (attested, line 15)
// ---------------------------------------------------------------------------------------------
void FreeHistory(char *text);                                   // 2003 BNUpdate: 0x4055e0
char *LoadHistory(const char *archives);                         // 2003 BNUpdate: 0x405600

// ---------------------------------------------------------------------------------------------
// launch.cpp
// ---------------------------------------------------------------------------------------------
BOOL WaitGameExit(const char *launcher);                        // 2003 BNUpdate: 0x4056a0
BOOL IsFileFree(const char *filename);                           // 2003 BNUpdate: 0x405710
void RunLauncher(const char *launcher);                         // 2003 BNUpdate: 0x405990

// ---------------------------------------------------------------------------------------------
// main.cpp
// ---------------------------------------------------------------------------------------------
extern BOOL g_quiet;                                            // 2003 BNUpdate: 0x430dec "-q"
extern DWORD g_archiveFlags;                                    // 2003 BNUpdate: 0x430df0 0x80 with "-l"
BOOL IsQuiet();                                                 // 2003 BNUpdate: 0x4059d0

// ---------------------------------------------------------------------------------------------
// mainwnd.cpp
// ---------------------------------------------------------------------------------------------
HWND GetMainWnd();                                              // 2003 BNUpdate: 0x405ba0
const char *GetMainWndClassName();                              // 2003 BNUpdate: 0x405bb0
void CreateMainWnd();                                           // 2003 BNUpdate: 0x405bf0
void PumpMessages();                                            // 2003 BNUpdate: 0x405d90
void DestroyMainWnd();                                          // 2003 BNUpdate: 0x405da0

// ---------------------------------------------------------------------------------------------
// patch.cpp
// ---------------------------------------------------------------------------------------------
void SetPatchFailed();                                          // 2003 BNUpdate: 0x405dd0
void RunPatch();                                                // 2003 BNUpdate: 0x405de0

// ---------------------------------------------------------------------------------------------
// pr.cpp (attested, lines 158 and 195)
// ---------------------------------------------------------------------------------------------
BOOL ParseScript(char *text, SCRIPTCTX *ctx, SCRIPTLINEPROC proc); // 2003 BNUpdate: 0x4062c0
BOOL ProcessPatches();                                          // 2003 BNUpdate: 0x4063a0

// ---------------------------------------------------------------------------------------------
// process.cpp (attested, lines 290, 398, 508-510). The line handlers are reached through pr.cpp's
// script tables.
// ---------------------------------------------------------------------------------------------
extern FILENAMETABLE *g_revertFiles;                            // 2003 BNUpdate: 0x430e7c
extern FILENAMETABLE *g_hdFiles;                                // 2003 BNUpdate: 0x430e80
void FreeFileLists();                                           // 2003 BNUpdate: 0x406810
void ScriptError(SCRIPTCTX *ctx, const char *message);          // 2003 BNUpdate: 0x406850
BOOL DeleteListLine(char *line, SCRIPTCTX *ctx);                // 2003 BNUpdate: 0x406880
BOOL HdFilesLine(char *line, SCRIPTCTX *ctx);                   // 2003 BNUpdate: 0x4068d0
BOOL RevertLine(char *line, SCRIPTCTX *ctx);                    // 2003 BNUpdate: 0x406a00
BOOL CountLine(char *line, SCRIPTCTX *ctx);                     // 2003 BNUpdate: 0x406a20
BOOL CheckFileLine(char *line, SCRIPTCTX *ctx);                 // 2003 BNUpdate: 0x406a30
BOOL CheckFilesDone();                                          // 2003 BNUpdate: 0x406ab0
BOOL ProcessPatchLine(char *line, SCRIPTCTX *ctx);              // 2003 BNUpdate: 0x406ad0

// ---------------------------------------------------------------------------------------------
// progress.cpp
// ---------------------------------------------------------------------------------------------
BOOL CreateProgressWnd();                                       // 2003 BNUpdate: 0x406fc0
void DestroyProgressWnd();                                      // 2003 BNUpdate: 0x407210
void SetProgressRange(WORD count);                              // 2003 BNUpdate: 0x407230
void StepProgress();                                            // 2003 BNUpdate: 0x407280

// ---------------------------------------------------------------------------------------------
// ptc.cpp (attested, lines 359-391)
// ---------------------------------------------------------------------------------------------
BOOL ApplyPatch(const BYTE *patch, DWORD patchsize, BYTE *dest, const BYTE *source, DWORD sourcesize); // 2003 BNUpdate: 0x4072d0
BOOL PtcGetInfo(const BYTE *patch, DWORD patchsize, DWORD *destsize, BOOL *wholefile, FILETIME *filetime); // 2003 BNUpdate: 0x407a80

// ---------------------------------------------------------------------------------------------
// result.cpp
// ---------------------------------------------------------------------------------------------
void ShowResultDialog(WORD templateid, const char *text);       // 2003 BNUpdate: 0x407b30

// ---------------------------------------------------------------------------------------------
// srcfile.cpp (attested, lines 26, 215, 240, 326, 352, 364, 365)
// ---------------------------------------------------------------------------------------------
extern TSList<ARCHIVENODE> g_sourceArchives;                    // 2003 BNUpdate: 0x430edc
BOOL OpenSourceArchives(char *srcdata, unsigned srcdatasize, const char *dstdata); // 2003 BNUpdate: 0x407f10
void FreeSourceArchives();                                      // 2003 BNUpdate: 0x408250
BOOL LoadFromSourceArchives(const char *name, void **data, DWORD *bytes, BOOL listedonly); // 2003 BNUpdate: 0x4082e0
BOOL LoadDiskFile(const char *filename, void **data, DWORD *bytes, BOOL unused); // 2003 BNUpdate: 0x408370

// ---------------------------------------------------------------------------------------------
// undo.cpp: DiabInst undo records appended to the file SetUninstall names
// ---------------------------------------------------------------------------------------------
#define UNDO_FILE       1
#define UNDO_DIRECTORY  2
typedef BOOL (*UNDOWRITEPROC)(HANDLE file, const char *name);
void SetUninstallFile(const char *filename);                    // 2003 BNUpdate: 0x408570
BOOL HasUninstallFile();                                        // 2003 BNUpdate: 0x4085a0
HANDLE OpenUninstallFile();                                     // 2003 BNUpdate: 0x4085b0
void CloseUninstallFile(HANDLE file);                           // 2003 BNUpdate: 0x408620
BOOL WriteUndoFile(HANDLE file, const char *name);              // 2003 BNUpdate: 0x408640
BOOL WriteUndoDirectory(HANDLE file, const char *name);         // 2003 BNUpdate: 0x408750
