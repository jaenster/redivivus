// Launcher Launcher.cpp: Diablo II.exe, the stub that starts Game.exe and waits for it.
// Reconstructed from the LoD 1.07 Diablo II.exe (2001-05-01, 1.0.0.2), whose code is the
// same compile as the classic 1.00 one; not part of the 1.14d byte match; not linked into
// Game.exe. The file name and every name below other than WinMain are ours.
//
// WinMain, in order:
//  1. creates the auto-reset event "DIABLO_II_OK"; when it already exists another launcher
//     is waiting, and this one closes its handle and returns 0;
//  2. loads "Game.exe" (string 1) and "Diablo II.exe" (string 7) from its string table;
//  3. builds the command line: the part of its own command line up to "Diablo II.exe",
//     then "Game.exe", a closing quote and a space, then its own arguments;
//  4. starts that with CreateProcessA (no application name, handles inherited, working
//     directory inherited); when that fails it offers Retry/Cancel, and Cancel returns the
//     CreateProcessA error;
//  5. waits for either the process to end or the event to be set. Game.exe sets the event
//     when it has started (PreInitApplication opens and sets DIABLO_II_OK), and then the
//     launcher returns 1 and leaves the game running;
//  6. when the process ends first, its exit code picks a "CD-ROM drive error." message
//     with Retry/Cancel; Retry starts Game.exe again, Cancel returns 0.
//
// Blizzard's bugs, kept:
//  - When its command line has no '"', the line is meant to be quoted, but each piece is
//    strcpy'd over the last and the buffer ends as a lone '"'. The search for
//    "Diablo II.exe" in it then fails.
//  - The search is case-sensitive. When it fails (above, or the program was started under
//    another name, a short name, or another case), the count given to _mbsnbcat is the
//    null pointer minus the buffer, a huge count, and the whole buffer is appended.
//  - STARTUPINFO.cb is left 0.
//  - The process and thread handles are never closed, also not before a retry.
//  - A wait result other than the process or the event (WAIT_FAILED) starts Game.exe again
//    without asking.
//  - An exit code of 0 also gets the "Please verify ... Disc" message: only the event
//    tells the launcher that the game ran.

#include <windows.h>
#include <mbstring.h>
#include <stdint.h>
#include <string.h>

#include "Launcher.h"

// Copied in front of the command line and never written: an empty string. Four bytes,
// the whole of the program's own uninitialised data.
static char gszPrefix[4];                                           // 1.07 Diablo II: 004064b0

// 1.07 Diablo II: 00401000
int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPSTR lpCmdLine, int nShowCmd)
{
    DWORD dwExitCode = 0;
    HANDLE hEvent;
    char *pszCommandLine;
    PROCESS_INFORMATION pi;
    HANDLE ahWait[2];
    char szText[MAX_PATH];
    STARTUPINFOA si;
    char szOwnLine[MAX_PATH];
    char szGameLine[MAX_PATH];
    char szCaption[MAX_PATH];
    char szOwnName[MAX_PATH];
    char szGameName[MAX_PATH];
    DWORD dwResult = 0;
    BOOL bOtherInstance;

    (void)hPrevInstance;
    (void)nShowCmd;

    hEvent = CreateEventA(NULL, FALSE, FALSE, "DIABLO_II_OK");
    bOtherInstance = FALSE;
    if (GetLastError() == ERROR_ALREADY_EXISTS)
        bOtherInstance = TRUE;

    if (!bOtherInstance) {
        for (;;) {
            memset(&si, 0, sizeof(si));
            memset(&pi, 0, sizeof(pi));
            LoadStringA(hInstance, IDS_GAME_EXE, szGameName, MAX_PATH);
            LoadStringA(hInstance, IDS_OWN_EXE, szOwnName, MAX_PATH);

            pszCommandLine = GetCommandLineA();
            if (_mbsstr((unsigned char *)pszCommandLine, (const unsigned char *)"\"") != NULL) {
                strcpy(szOwnLine, pszCommandLine);
            } else {
                strcpy(szOwnLine, "\"");
                strcpy(szOwnLine, pszCommandLine);
                strcpy(szOwnLine, "\"");
            }

            // The count is the offset of the own name in szOwnLine. The subtraction is done
            // on integers so that a failed search gives the original's count (0 minus the
            // buffer's address) without undefined pointer arithmetic.
            strcpy(szGameLine, gszPrefix);
            _mbsnbcat((unsigned char *)szGameLine, (const unsigned char *)szOwnLine,
                (size_t)((uintptr_t)_mbsstr((unsigned char *)szOwnLine, (const unsigned char *)szOwnName)
                    - (uintptr_t)szOwnLine));
            strcat(szGameLine, szGameName);
            strcat(szGameLine, "\" ");
            strcat(szGameLine, lpCmdLine);

            if (!CreateProcessA(NULL, szGameLine, NULL, NULL, TRUE, 0, NULL, NULL, &si, &pi)) {
                dwResult = GetLastError();
                LoadStringA(hInstance, IDS_CAPTION, szCaption, MAX_PATH);
                LoadStringA(hInstance, IDS_NO_GAME_EXE, szText, MAX_PATH);
                if (MessageBoxA(NULL, szText, szCaption, MB_RETRYCANCEL) == IDCANCEL)
                    break;
                continue;
            }

            ahWait[0] = pi.hProcess;
            ahWait[1] = hEvent;
            dwResult = WaitForMultipleObjects(2, ahWait, FALSE, INFINITE);
            LoadStringA(hInstance, IDS_CAPTION, szCaption, MAX_PATH);
            if (dwResult == WAIT_OBJECT_0 + 1)
                break;
            if (dwResult != WAIT_OBJECT_0)
                continue;

            GetExitCodeProcess(pi.hProcess, &dwExitCode);
            switch (dwExitCode) {
            case 1:
                LoadStringA(hInstance, IDS_NO_DRIVE, szText, MAX_PATH);
                break;
            case 2:
                LoadStringA(hInstance, IDS_NO_DISC, szText, MAX_PATH);
                break;
            case 5:
                LoadStringA(hInstance, IDS_INSERT_DISC, szText, MAX_PATH);
                break;
            case 0:
            case 3:
            case 4:
            case 6:
            case 7:
            case 8:
            case 9:
            case 10:
            case 11:
            case 12:
                LoadStringA(hInstance, IDS_VERIFY_DISC, szText, MAX_PATH);
                break;
            default:
                LoadStringA(hInstance, IDS_FAILED_TO_RUN, szText, MAX_PATH);
                break;
            }
            if (MessageBoxA(NULL, szText, szCaption, MB_RETRYCANCEL) == IDCANCEL)
                break;
        }
    }

    CloseHandle(hEvent);
    return (int)dwResult;
}
