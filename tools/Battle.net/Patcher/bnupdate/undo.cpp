// undo.cpp (ours): the records BNUpdate appends to the DiabInst undo file that patch.cmd's
// SetUninstall names (1.10: $(WinDir)\DIIUnin.dat), so the uninstaller also removes what the patch
// created. 2003 BNUpdate 0x408570-0x408790, the last own unit before the CRT; its buffer is .bss
// 0x430ef0. No __FILE__ names it (units.tsv); the +inf initialiser 0x408770/0x408780 comes from
// common.h. A record is DWORD type (UNDO_FILE, UNDO_DIRECTORY), DWORD length, then the name with its
// terminating zero - the shapes tools/DiabInst's uninstaller reads.
#include "bnupdate/bnupdate.h"

static char s_uninstallFile[MAX_PATH];  // 2003 BNUpdate: 0x430ef0

static BOOL WriteUndoRecord(HANDLE file, const char *name, DWORD type);
static BOOL WriteUndoDword(HANDLE file, DWORD value);
static BOOL WriteUndoBlock(HANDLE file, const void *data, DWORD bytes);

// 2003 BNUpdate: 0x408570
void SetUninstallFile(const char *filename) {
    if (!filename) {
        SErrSetLastError(ERROR_INVALID_PARAMETER);
        return;
    }
    SStrCopy(s_uninstallFile, filename, MAX_PATH);
}

// 2003 BNUpdate: 0x4085a0
BOOL HasUninstallFile() {
    return s_uninstallFile[0] != 0;
}

// The undo file opened for writing at its end. NULL when none was named; INVALID_HANDLE_VALUE when
// it does not open or the seek fails (the seek's error is kept).
// 2003 BNUpdate: 0x4085b0
HANDLE OpenUninstallFile() {
    if (!s_uninstallFile[0])
        return NULL;
    HANDLE file = CreateFileA(s_uninstallFile, GENERIC_WRITE, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (file == INVALID_HANDLE_VALUE)
        return file;
    if (SetFilePointer(file, 0, NULL, FILE_END) == INVALID_SET_FILE_POINTER) {
        DWORD error = GetLastError();
        CloseHandle(file);
        SetLastError(error);
        return INVALID_HANDLE_VALUE;
    }
    return file;
}

// 2003 BNUpdate: 0x408620
void CloseUninstallFile(HANDLE file) {
    SetEndOfFile(file);
    CloseHandle(file);
}

// 2003 BNUpdate: 0x408640
BOOL WriteUndoFile(HANDLE file, const char *name) {
    return WriteUndoRecord(file, name, UNDO_FILE);
}

// One record. A failed write moves the file pointer back to the record's start, so the next record
// (or SetEndOfFile) drops the partial one.
// 2003 BNUpdate: 0x408660
static BOOL WriteUndoRecord(HANDLE file, const char *name, DWORD type) {
    DWORD start = SetFilePointer(file, 0, NULL, FILE_CURRENT);
    if (start == INVALID_SET_FILE_POINTER)
        return FALSE;
    if (WriteUndoDword(file, type) && WriteUndoBlock(file, name, SStrLen(name) + 1))
        return TRUE;
    SetFilePointer(file, start, NULL, FILE_BEGIN);
    return FALSE;
}

// 2003 BNUpdate: 0x4086d0
static BOOL WriteUndoDword(HANDLE file, DWORD value) {
    DWORD written;
    if (!WriteFile(file, &value, sizeof(value), &written, NULL))
        return FALSE;
    return written == sizeof(value);
}

// The length as a DWORD, then the data.
// 2003 BNUpdate: 0x408700
static BOOL WriteUndoBlock(HANDLE file, const void *data, DWORD bytes) {
    if (!WriteUndoDword(file, bytes))
        return FALSE;
    DWORD written;
    if (!WriteFile(file, data, bytes, &written, NULL))
        return FALSE;
    return written == bytes;
}

// 2003 BNUpdate: 0x408750
BOOL WriteUndoDirectory(HANDLE file, const char *name) {
    return WriteUndoRecord(file, name, UNDO_DIRECTORY);
}

// Open questions: none.
