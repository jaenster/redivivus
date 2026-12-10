// DiabInst.h (ours): what the uninstaller's units share. Names are ours unless the README's name
// table says otherwise.
#pragma once
#include "predefs.h"

// Dialog and control ids (DIIUnin.rc).
#define IDD_UNINSTALL       1000
#define IDD_ERROR           1001
#define IDD_UNINSTALL_ERROR 1002
#define IDC_ERROR_TEXT      2002
#define IDC_DELOPT_CHECK0   2100
#define IDC_DELOPT_SIZE0    2200

// String ids (DIIUnin.rc).
#define IDS_INSUFFICIENT_PARAMS 202
#define IDS_NO_UNDO_FILE        301
#define IDS_TITLE_SUCCESS       400
#define IDS_UNINSTALL_OK        401
#define IDS_UNINSTALL_FAILED    402
#define IDS_TITLE_ERROR         404
#define IDS_DELOPT_KEY          500
#define IDS_DELOPT_DEFAULTS     501

#define DELOPT_COUNT     8      // the optional deletions the dialog offers
#define DELOPT_MAXPATHS  100    // Path%d/File%d values read per option

// UninMain.cpp
extern HWND g_hWndSetup;
extern HINSTANCE g_hInstance;

// Error.cpp
LPSTR FormatErrorText(DWORD error, LPSTR buffer, int buffersize);
void FatalError(LPCSTR format, ...);
int ErrorDialog(UINT dialogid, LPCSTR message, BOOL showerror, DWORD error, LPCSTR filename, int linenumber);
int ErrDlg(UINT dialogid, LPCSTR text);

// FileUtil.cpp
void AppendPath(LPSTR path, LPCSTR name, int pathsize);
BOOL IsDirectory(LPCSTR path);
BOOL DeleteDirTree(LPCSTR path, BOOL *removed);
BOOL DeleteFilesByExt(LPCSTR path, LPCSTR extension);
BOOL HasExtension(LPCSTR filename, LPCSTR extension);
BOOL GetDirSize(LPCSTR path, DWORD *size, LPCSTR extension);
BOOL FileExists(LPCSTR filename, LPCSTR, DWORD);
BOOL GetFileSizeByName(LPCSTR filename, DWORD *size, DWORD *sizehigh);
BOOL WriteDword(HANDLE file, DWORD value);
BOOL WriteBlock(HANDLE file, const void *data, DWORD bytes);
BOOL ReadDword(HANDLE file, DWORD *value);
BOOL ReadBlock(HANDLE file, void **data, DWORD *bytes);

// MiscSupp.cpp
void TerminateStrList(LPSTR list);
LPSTR NextStr(LPCSTR str);
BOOL RegKeyExists(HKEY root, LPCSTR subkey);
HKEY RegOpen(HKEY root, LPCSTR subkey, BOOL readonly);
BOOL RegClose(HKEY key);
BOOL RegReadString(HKEY key, LPCSTR name, LPSTR buffer, DWORD buffersize);
BOOL RegDeleteKeyIfEmpty(HKEY root, LPCSTR subkey);
BOOL RegDeleteVal(HKEY key, LPCSTR name);
BOOL RegDeleteAllValues(HKEY root, LPCSTR subkey);
BOOL RegDeleteKeyTree(HKEY root, LPCSTR subkey);
BOOL RegQueryCounts(HKEY key, DWORD *subkeys, DWORD *values);
BOOL RegGetKeyCounts(HKEY root, LPCSTR subkey, DWORD *subkeys, DWORD *values);

// WinUtil.cpp
LPSTR LoadStr(UINT id, LPSTR buffer, UINT buffersize);
int MsgBoxText(UINT titleid, LPCSTR text, HWND parent);
int MsgBoxIds(UINT titleid, UINT textid, HWND parent);
void CenterWindow(HWND window, HWND parent);
LPSTR GetDelOptPath(int option, int index, LPSTR buffer, DWORD buffersize);
LPSTR GetDelOptFile(int option, int index, LPSTR buffer, DWORD buffersize);
