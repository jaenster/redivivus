// DiabInst SafeSF.cpp: the setup archive's Storm SFile calls, wrapped so that a failure first
// checks the drive the archive is on and prompts for the disc. INSTALL.EXE 0x404d20-0x40502f,
// between Procs.cpp and WinUtil.cpp; __FILE__ lines 67 and 71. The trailing BOOL each wrapper
// takes is not used by the release build.
#include "DiabInst.h"























































// Dialog 1304, "Data File Error", for `filename`: TRUE for Retry. Cancel shows error 409 as well
// and returns FALSE. The last error is kept. 1.00 INSTALL: 00404d20
BOOL PromptRetry(LPCSTR filename) {
    char text[0x1000];

    DWORD error = GetLastError();
    BOOL retry = ErrorDialog(IDD_DATAFILE_ERROR, filename, TRUE, GetLastError(), __FILE__, __LINE__);
    if (!retry) {
        // The cancel is reported as a read failure of the same file, without a dialog of its
        // own.
        FormatErrorMessage(__FILE__, __LINE__, GetLastError(), text, IDS_READ_FAILED, filename);
        LogMessage(text, retry);
    }
    SetLastError(error);
    return retry;
}

// SFileOpenFile on the setup archive. A missing file fails at once; other failures wait for the
// drive and retry. 1.00 INSTALL: 00404da0
BOOL SafeSFileOpenFile(LPCSTR filename, HANDLE *file, BOOL) {
    char archivename[MAX_PATH];

    FindSetupArchive();
    if (!g_hSetupArchive)
        return FALSE;
    SFileGetArchiveName(g_hSetupArchive, archivename, MAX_PATH);
    if (!WaitForDrive(archivename))
        return FALSE;
    for (;;) {
        if (SFileOpenFile(filename, file))
            return TRUE;
        if (SErrGetLastError() == ERROR_FILE_NOT_FOUND)
            return FALSE;
        if (!WaitForDrive(archivename))
            return FALSE;
    }
}

// 1.00 INSTALL: 00404e30
BOOL SafeSFileCloseFile(HANDLE file) {
    return SFileCloseFile(file);
}

// SFileGetFileSize, retried while it returns 0. 0 when the archive is not open.
// 1.00 INSTALL: 00404e40
DWORD SafeSFileGetFileSize(HANDLE file, LPDWORD filesizehigh, BOOL) {
    char archivename[MAX_PATH];

    FindSetupArchive();
    if (g_hSetupArchive) {
        SFileGetArchiveName(g_hSetupArchive, archivename, MAX_PATH);
        if (WaitForDrive(archivename)) {
            do {
                DWORD size = SFileGetFileSize(file, filesizehigh);
                if (size)
                    return size;
            } while (WaitForDrive(archivename));
        }
    }
    return 0;
}

// SFileSetFilePointer, retried while it fails; the new position goes to `position`.
// 1.00 INSTALL: 00404eb0
BOOL SafeSFileSetFilePointer(HANDLE file, LONG distance, PLONG distancehigh, DWORD method, DWORD *position, BOOL) {
    char archivename[MAX_PATH];

    FindSetupArchive();
    if (!g_hSetupArchive)
        return FALSE;
    SFileGetArchiveName(g_hSetupArchive, archivename, MAX_PATH);
    DWORD result;
    do {
        if (!WaitForDrive(archivename))
            return FALSE;
        result = SFileSetFilePointer(file, distance, distancehigh, method);
        if (position)
            *position = result;
    } while (result == (DWORD)-1);
    return TRUE;
}

// SFileReadFile of exactly `bytes`; after a short or failed read it waits for the drive, seeks
// back to where the read started and reads again. 1.00 INSTALL: 00404f40
BOOL SafeSFileReadFile(HANDLE file, void *buffer, DWORD bytes, BOOL flag) {
    char archivename[MAX_PATH];
    DWORD read = 0;

    FindSetupArchive();
    if (!g_hSetupArchive)
        return FALSE;
    SFileGetArchiveName(g_hSetupArchive, archivename, MAX_PATH);
    DWORD start = (DWORD)-1;
    if (!SafeSFileSetFilePointer(file, 0, NULL, FILE_CURRENT, &start, flag))
        return FALSE;
    for (;;) {
        if (SFileReadFile(file, buffer, bytes, &read, NULL) && bytes == read)
            return TRUE;
        if (!WaitForDrive(archivename))
            return FALSE;
        DWORD position = (DWORD)-1;
        if (!SafeSFileSetFilePointer(file, (LONG)start, NULL, FILE_BEGIN, &position, flag) || position == (DWORD)-1)
            return FALSE;
    }
}
