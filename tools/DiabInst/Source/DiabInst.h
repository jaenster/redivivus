// DiabInst.h (ours): the installer's free functions and globals, unit by unit in link order, and
// its resource ids. The classes are in the headers named after their units (Script.h, VScript.h,
// IScript.h, ScreenStack.h, MediaEx.h, PalWork.h, Undo.h, UserDlg.h, Crypt.h). Names are ours
// unless a unit's comments say they are attested.
#pragma once
#include "predefs.h"

class CUndo;

// ---------------------------------------------------------------------------------------------
// Resource ids (Install.rc).
// ---------------------------------------------------------------------------------------------
#define IDS_INSTALL_ABORTED     204     // "\n\nInstallation aborted."
#define IDS_READ_FAILED         409     // "Setup was unable to read the following data file. ..."
#define IDS_EXEC_FAILED         410     // "Setup was unable to launch the following program: ..."
#define IDS_PATH_TOO_LONG       704     // "The specified path ('%s'+'%s') is too long."
#define IDS_DISK_NEEDED         705
#define IDS_DISK_UNKNOWN        706
#define IDS_DISK_LOW_WARNING    707
#define IDS_NO_PROGRAMS_DIR     901
#define IDS_NO_WINDOWS_DIR      902
#define IDS_NO_UNINSTALL_KEY    903
#define IDS_NO_SETUP_DIR        904
#define IDS_NO_CURRENT_DIR      905
#define IDS_NO_SYSTEM_DIR       907
#define IDS_NO_DESKTOP_DIR      909
#define IDS_KILOBYTES           1001
#define IDS_MEGABYTES           1002
#define IDS_URL_SHORTCUT        1005    // "[InternetShortcut]\r\nURL=%s"
#define IDS_SHELL_FOLDERS_KEY   1101
#define IDS_UNINSTALL_KEY       1104
#define IDS_PROGRAMS_VALUE      1105
#define IDS_DESKTOP_VALUE       1107
#define IDS_PERSONAL_VALUE      1108
#define IDS_LOG_FILENAME        1207    // "Install.log"
#define IDS_LOG_PATH_SYMBOL     1208    // "instlogpath"
#define IDS_LOG_CREATED         1210    // "Log created %s at %s.\n\n"
#define IDD_DATAFILE_ERROR      1304    // "Data File Error", Retry/Cancel
#define IDD_INST_DISKSPACE      1305    // "Out of Disk Space"
#define IDD_INST_ERROR          1309    // "Error"
#define IDD_SETUP_ERROR         1309
#define IDD_INST_DISKUNKNOWN    1317    // "Unable to determine available disk space"
#define IDD_MSGBOX              1324
#define IDC_INST_ERROR_TEXT     2005
#define IDC_DISKFREE_MSG        2011
#define IDC_MSGBOX_TEXT         2108

// The uninstaller's string with the DelOpt key name. WinUtil.cpp's DelOpt functions use it; only
// the uninstaller links them.
#define IDS_DELOPT_KEY          500

// Copy flags (the script's file flags as the copy functions read them).
#define COPY_NOPROGRESSNAME     0x008   // the progress bar shows no file name
#define COPY_NOCANCEL           0x200   // the cancel button is not polled

#define EXEC_TIMER              1       // the setup window's timer while Exec waits

// ---------------------------------------------------------------------------------------------
// Error.cpp
// ---------------------------------------------------------------------------------------------
LPSTR FormatErrorText(DWORD error, LPSTR buffer, int buffersize);
LPSTR FormatLastErrorText(LPSTR buffer, int buffersize);
void FatalError(LPCSTR format, ...);
void FatalErrorId(UINT stringid);
int ErrorDialog(UINT dialogid, LPCSTR message, BOOL showerror, DWORD error, LPCSTR filename, int linenumber);
int ErrDlg(UINT dialogid, LPCSTR text);
LPSTR FormatSize(DWORD kilobytes, LPSTR buffer, UINT buffersize);
INT_PTR DiskSpaceDialog(char drive, DWORD needed, DWORD available);
INT_PTR DiskUnknownDialog(char drive, DWORD needed);
void SetShowErrors(BOOL show);
BOOL GetShowErrors();
void FormatErrorMessage(LPCSTR filename, int linenumber, DWORD error, LPSTR buffer, UINT formatid, ...);
void AppendErrorLocation(LPSTR text, DWORD error, LPCSTR filename, int linenumber);
BOOL LogMessage(LPCSTR text, BOOL keepsaved);
BOOL ReportError(UINT dialogid, LPSTR text);
void LogWrite(LPCSTR text, BOOL keepsaved);
BOOL SaveLogFile();
BOOL OpenDocument(LPCSTR document);
extern const LPCSTR g_pszBrowserProbeFile;

// ---------------------------------------------------------------------------------------------
// FileUtil.cpp
// ---------------------------------------------------------------------------------------------
void AppendPath(LPSTR path, LPCSTR name, int pathsize);
BOOL IsDirectory(LPCSTR path);
BOOL CreateDirTree(LPSTR path);
BOOL DeleteDirTree(LPCSTR path, BOOL *removed);
BOOL DeleteFilesByExt(LPCSTR path, LPCSTR extension);
BOOL HasExtension(LPCSTR filename, LPCSTR extension);
BOOL GetDirSize(LPCSTR path, DWORD *size, LPCSTR extension);
BOOL CanOpenFile(LPCSTR filename);
BOOL FileExistsInArchive(LPCSTR filename);
BOOL FileExists(LPCSTR filename, LPCSTR, DWORD);
BOOL CanCreateFile(LPCSTR filename);
BOOL FileExistsEither(LPCSTR filename, BOOL inarchive);
BOOL FilesDiffer(LPCSTR filename1, BOOL inarchive1, LPCSTR filename2, BOOL inarchive2);
BOOL ExtractArchiveFile(LPCSTR archivename, LPCSTR filename, DWORD flags);
bool FindSourceFile(LPCSTR filename, LPSTR found);
BOOL GetFileSizeByName(LPCSTR filename, DWORD *size, DWORD *sizehigh);
BOOL CopySourceFile(LPCSTR source, LPCSTR target, LPCSTR disk, DWORD flags);
BOOL WriteMemoryToFile(LPCSTR filename, const void *data, DWORD bytes, DWORD flags);
BOOL GetArchiveFileSize(LPCSTR filename, DWORD *size, DWORD *sizehigh);
BOOL WriteDword(HANDLE file, DWORD value);
BOOL WriteBlock(HANDLE file, const void *data, DWORD bytes);
BOOL ReadDword(HANDLE file, DWORD *value);
BOOL ReadBlock(HANDLE file, void **data, DWORD *bytes);

// ---------------------------------------------------------------------------------------------
// MiscSupp.cpp
// ---------------------------------------------------------------------------------------------
LPSTR StrDup(LPCSTR str);
LPSTR StrDupOrNull(LPCSTR str);
char HexDigit(char ch);
LPBYTE HexToBin(LPCSTR hex, DWORD *bytes);
LPSTR StrDupJoin(LPCSTR first, LPCSTR last, LPCSTR separator);
void TerminateStrList(LPSTR list);
LPSTR NextStr(LPCSTR str);
LPSTR StrListDup(LPCSTR list);
DWORD StrListSize(LPCSTR list);
BOOL CheckDrive(LPCSTR root);
BOOL CheckPathDrive(LPCSTR path);
BOOL WaitForDrive(LPCSTR path);
LPSTR LoadFile(LPCSTR filename, DWORD *size);
LPSTR LoadMpqFile(LPCSTR filename, DWORD *size);
BOOL PtInRectIncl(int x, int y, RECT rect);
HKEY RegRootFromName(LPCSTR name);
LPCSTR RegRootName(HKEY root);
BOOL RegKeyExists(HKEY root, LPCSTR subkey);
BOOL RegValueExists(HKEY root, LPCSTR subkey, LPCSTR name);
HKEY RegOpen(HKEY root, LPCSTR subkey, BOOL readonly);
HKEY RegCreate(HKEY root, LPCSTR subkey);
BOOL RegClose(HKEY key);
BOOL RegWriteValue(HKEY key, LPCSTR name, DWORD type, const BYTE *data, DWORD size);
BOOL RegReadValue(HKEY key, LPCSTR name, LPDWORD type, LPBYTE data, LPDWORD size);
BOOL RegReadString(HKEY key, LPCSTR name, LPSTR buffer, DWORD buffersize);
BOOL RegDeleteKeyIfEmpty(HKEY root, LPCSTR subkey);
BOOL RegDeleteVal(HKEY key, LPCSTR name);
BOOL RegDeleteAllValues(HKEY root, LPCSTR subkey);
BOOL RegDeleteKeyTree(HKEY root, LPCSTR subkey);
BOOL RegQueryCounts(HKEY key, DWORD *subkeys, DWORD *values);
BOOL RegGetKeyCounts(HKEY root, LPCSTR subkey, DWORD *subkeys, DWORD *values);

// ---------------------------------------------------------------------------------------------
// Procs.cpp
// ---------------------------------------------------------------------------------------------
struct RCEntry;
BOOL Exec(LPCSTR dir, LPCSTR file, LPCSTR args, BOOL wait);
BOOL PollExec();
void ProcsShutdown();
void RCFreeAll();
void RCFreeData(void **data);
RCEntry *RCFind(LPCSTR name);
DWORD RCHash(LPCSTR name);
BOOL RCIsCached(void *data);
RCEntry *RCFindData(void *data);
void RCRelease(RCEntry *entry);
RCEntry *RCAdd(LPCSTR name, void *data, DWORD size, void (*freefn)(void **data));
void *RCLoad(LPCSTR name, DWORD *size);

// ---------------------------------------------------------------------------------------------
// SafeSF.cpp
// ---------------------------------------------------------------------------------------------
BOOL PromptRetry(LPCSTR filename);
BOOL SafeSFileOpenFile(LPCSTR filename, HANDLE *file, BOOL flag);
BOOL SafeSFileCloseFile(HANDLE file);
DWORD SafeSFileGetFileSize(HANDLE file, LPDWORD filesizehigh, BOOL flag);
BOOL SafeSFileSetFilePointer(HANDLE file, LONG distance, PLONG distancehigh, DWORD method, DWORD *position, BOOL flag);
BOOL SafeSFileReadFile(HANDLE file, void *buffer, DWORD bytes, BOOL flag);

// ---------------------------------------------------------------------------------------------
// WinUtil.cpp
// ---------------------------------------------------------------------------------------------
BOOL CreateShortcut(LPCSTR linkname, LPCSTR target, LPCSTR arguments);
BOOL CreateUrlShortcut(LPCSTR filename, LPCSTR url);
BOOL IsUrl(LPCSTR str);
BOOL GetLogCreatedText(LPSTR buffer, DWORD buffersize);
LPSTR LoadStr(UINT id, LPSTR buffer, UINT buffersize);
int MsgBoxText(UINT titleid, LPCSTR text, HWND parent);
int MsgBoxIds(UINT titleid, UINT textid, HWND parent);
BOOL GetWinVersion(DWORD *platform, DWORD *major, DWORD *minor);
void CenterWindow(HWND window, HWND parent);
LPSTR GetDelOptPath(int option, int index, LPSTR buffer, DWORD buffersize);
LPSTR GetDelOptFile(int option, int index, LPSTR buffer, DWORD buffersize);
BOOL RebootWindows();
BOOL EnablePrivilege(LPCSTR name, BOOL enable);
void CloseHandleKeepError(HANDLE handle);
LPSTR GetProgramsDir(LPSTR buffer, DWORD buffersize, BOOL fatal);
LPSTR GetDesktopDir(LPSTR buffer, DWORD buffersize, BOOL fatal);
LPSTR GetPersonalDir(LPSTR buffer, DWORD buffersize, BOOL fatal);
LPSTR GetProgramFilesDir(LPSTR buffer, DWORD buffersize, BOOL fatal);
LPSTR GetUninstallKey(LPSTR buffer, UINT buffersize, BOOL fatal);
void SetSetupDir(LPCSTR path);
LPSTR GetSetupDir(LPSTR buffer, DWORD buffersize, BOOL fatal);
LPSTR GetModuleDir(LPSTR buffer, DWORD buffersize, BOOL fatal);
LPSTR GetCurDirRoot(LPSTR buffer, DWORD buffersize, BOOL fatal);
LPSTR GetWindowsDir(LPSTR buffer, UINT buffersize, BOOL fatal);
LPSTR GetSystemDir(LPSTR buffer, UINT buffersize, BOOL fatal);

// ---------------------------------------------------------------------------------------------
// IScript.cpp
// ---------------------------------------------------------------------------------------------
extern DWORD g_dwMinDriveKB;            // the least KB a drive with any need must have free
extern BOOL g_bIgnoreDriveSpace;        // set: a short drive does not stop CheckDriveSpace (never set)

// ---------------------------------------------------------------------------------------------
// MpqUtil.cpp
// ---------------------------------------------------------------------------------------------
BOOL MpqAddData(LPCSTR archive, LPCSTR name, void *data, DWORD size, DWORD maxfiles, DWORD flags);

// ---------------------------------------------------------------------------------------------
// DxSetup.cpp
// ---------------------------------------------------------------------------------------------
DWORD GetDirectXVersion(void);
DWORD GetNTDirectXVersion(void);
BOOL GetSystemFileVersion(LPCSTR name, DWORD *versionms, DWORD *versionls);
DWORD DirectXVersionFromMinor(DWORD minor);
BOOL CheckDirectXOnNT(void);
BOOL InstallDirectX(void);
BOOL RunDirectXSetup(int *result);
void AskRestartForDirectX(void);
BOOL ConfirmInstallDirectX(void);
int AskInstallDirectX(void);

// ---------------------------------------------------------------------------------------------
// InstSys.cpp
// ---------------------------------------------------------------------------------------------
BOOL CheckFileVersion(LPCSTR filename, LPCSTR version);
BOOL GetFileProductVersion(LPCSTR filename, DWORD *versionms, DWORD *versionls);
int CompareFileVersions(LPCSTR newfile, LPCSTR oldfile);
BOOL DeleteFileOnReboot(LPCSTR filename);
BOOL InstallSystemFile(LPCSTR source, LPCSTR tempfile, BOOL frommpq);
void DeleteFileKeepError(LPCSTR filename);
void ClearDriveNeeds(void);
void AddDriveNeed(LPCSTR path, int bytes);
BOOL CheckDriveSpace(BOOL showdialog);
DWORD GetDriveClusterSize(char drive);
BOOL GetDriveFreeKB(char drive, DWORD *freekb);
BOOL GetDriveFreeKBEx(char drive, DWORD *freekb);

// ---------------------------------------------------------------------------------------------
// Explore.cpp
// ---------------------------------------------------------------------------------------------
struct DIBSURFACE;
extern char g_szCreatedDir[MAX_PATH];
extern DWORD g_dwMissingRetries;
extern int g_nScreenHeight;
extern int g_nScreenWidth;
extern HANDLE g_hSetupArchive;
extern char g_szTitle[0x100];
extern HWND g_hWndSetup;
extern HINSTANCE g_hInstance;

LRESULT CALLBACK MainWndProc(HWND window, UINT message, WPARAM wparam, LPARAM lparam);
INT_PTR ChooseDirectory(LPSTR path, int pathsize, LPCSTR initial);
HWND GetProgressDialog();
BOOL IsInstallAborted();
void RequestInstallAbort();
void DisableProgressCancel();
INT_PTR RunInstallDialog(CUndo *undo);
BOOL IsProgressShown();
void ProgressBeginFile(LPCSTR name, DWORD bytes);
void ProgressAdvance(int bytes);
DWORD IsVolumeInDrive(LPCSTR volume);
void SetArchiveCloseAllowed(BOOL allowed);
void CloseSetupArchiveIfAllowed();
void CloseSetupArchive();
void FindSetupArchive();
void SetCurrentVolume(LPCSTR volume);
BOOL PromptForVolume(LPCSTR volume);

// ---------------------------------------------------------------------------------------------
// LOGFILE.CPP
// ---------------------------------------------------------------------------------------------
void LogClear();
BOOL LogIsEmpty();
void LogSetEmpty();
void LogAppend(LPCSTR text);
void LogPrintf(LPCSTR format, ...);
LPSTR LogCopyText();
void LogFreeText(LPSTR text);
BOOL LogWriteFile(LPCSTR filename);
void MsgBoxPrintf(LPCSTR title, HWND parent, LPCSTR format, ...);
void ShowLogDialog(HWND parent, UINT dialogid, LPCSTR text);
