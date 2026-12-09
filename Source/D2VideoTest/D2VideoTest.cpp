// D2VideoTest D2VideoTest.cpp: the program - WinMain, its dialogs, the operating system
// check and the VideoConfig registry key.
// Reconstructed from the 1.13d D2VidTst.exe (Blizzard's D2VideoTest project); not part
// of the 1.14d byte match; not linked into Game.exe.
//
// WinMain, in order:
//  1. picks the language from data\local\use in d2data.mpq, or from the command line;
//  2. leaves if another copy runs (the "D2VideoTest" event);
//  3. clears VidTestRequired in HKCU\...\VideoConfig (Game.exe's request for a test);
//  4. shows the intro dialog: Cancel quits, "configuration only" goes straight to the
//     final dialog with the saved configuration;
//  5. offers the crash dialog when a TestDDraw/TestD3D/TestGLIDE flag is still 1, that
//     is when the last run died inside that test (a ticked box sets the flag to 2 so
//     the test runs again; an unticked one stays 1 and is skipped);
//  6. warns when the desktop is under 8 bits per pixel;
//  7. starts the "running" dialog on its own thread;
//  8. checks the operating system and the DirectX version (osDetect), then runs the
//     DirectDraw, Direct3D and Glide tests, each bracketed by its flag (1 before, 2
//     after) and each followed by the device records written to HKLM and HKCU;
//  9. shows the final dialog, where OK stores the chosen renderer ("Render" and the
//     device) in HKCU and HKLM;
// 10. clears VidTestRequired again and returns 0.
//
// Open questions:
// - The crash dialog's IDOK trace reads "Ending final dialog for IDOK."; the string is
//   shared with the final dialog in 1.13d. Kept.
// - UpdateRunningText appends with sprintf(szText, "%s%s", szText, szAdd), source and
//   destination overlapping. Kept; it relies on the CRT copying front to back.
// - WinMain posts WM_D2VT_CLOSE_RUNNING to the running dialog and then calls
//   DestroyWindow on it from the main thread, which Windows refuses for a window of
//   another thread; the posted message is what closes it. Kept.
// - EnumDisplaySettingsA gets a DEVMODEA whose dmSize is never set. Kept.
// - The final dialog's recommendation text is set from the DirectDraw 0 line once
//   more after its own check, whatever that device's rating; later recommended devices
//   overwrite it. Kept.
// - LoadVideoConfig reads DeviceName and GUID with a buffer size of 0x104 into fields
//   of 0x100 and 0x10 bytes. Kept.

#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "Source/D2VideoTest/D2VideoTest.h"
#include "Source/D2VideoTest/D2VideoTestImports.h"
#include "Source/D2VideoTest/RegKey.h"

namespace D2VideoTest {

using Atl::CRegKey;

int32_t gnUnused_00417538 = 0;                                      // 1.13d D2VidTst: 00417538
int32_t gnD3DDevice1Recommend = 0;                                  // 1.13d D2VidTst: 0041753c
char gszProductText[0x1000];                                        // 1.13d D2VidTst: 00417540
int32_t gnOsDetectState = 0;                                        // 1.13d D2VidTst: 00418540
uint8_t gbUnused_00418544 = 0;                                      // 1.13d D2VidTst: 00418544
char gszProductTextNT4[0x1000];                                     // 1.13d D2VidTst: 00418548
char gszSupportText[0x1000];                                        // 1.13d D2VidTst: 00419548
int32_t gnD3DDevice0Recommend = 0;                                  // 1.13d D2VidTst: 0041a548
HINSTANCE ghInstance = nullptr;                                     // 1.13d D2VidTst: 0041a54c
DWORD gdwTestGlide = 0;                                             // 1.13d D2VidTst: 0041a550
uint8_t gbUnused_0041a554 = 0;                                      // 1.13d D2VidTst: 0041a554
int32_t gnDDrawDevice0Recommend = 0;                                // 1.13d D2VidTst: 0041a558
int32_t gnGlideRecommend = 0;                                       // 1.13d D2VidTst: 0041a55c
int32_t gnUnused_0041a560 = 0;                                      // 1.13d D2VidTst: 0041a560
uint8_t gbUnused_0041a564 = 0;                                      // 1.13d D2VidTst: 0041a564
DWORD gdwTestD3D = 0;                                               // 1.13d D2VidTst: 0041a568
HWND ghRunningDialog = nullptr;                                     // 1.13d D2VidTst: 0041a56c
uint8_t gbUnused_0041a570 = 0;                                      // 1.13d D2VidTst: 0041a570
DWORD gdwTestDDraw = 0;                                             // 1.13d D2VidTst: 0041a574
int32_t gnDDrawDevice1Recommend = 0;                                // 1.13d D2VidTst: 0041a578
D2VideoDeviceStrc gaVideoDevices[D2VT_DEVICE_COUNT];                // 1.13d D2VidTst: 0041acc8

static const char s_szVideoConfigKey[] = "SOFTWARE\\Blizzard Entertainment\\Diablo II\\VideoConfig"; // 1.13d D2VidTst: 00412afc
const char * const gpszVideoConfigKey = s_szVideoConfigKey;         // 1.13d D2VidTst: 00416bf8
const char gszEnumerationClass[] = "Enumeration Class";             // 1.13d D2VidTst: 00416bfc

// Appends string nStringId to the running dialog's text. 1.13d D2VidTst: 0040c330
void __stdcall UpdateRunningText(UINT nStringId) {
    char szText[0x1000];
    char szAdd[0x1000];
    if (ghRunningDialog == nullptr) {
        D2VT_TRACE("No running dialog, can't display updatetext.");
        return;
    }
    HWND hText = GetDlgItem(ghRunningDialog, IDC_D2VT_RUNNING_TEXT);
    LoadLocalizedString(ghInstance, nStringId, szAdd, sizeof(szAdd));
    GetWindowTextA(hText, szText, sizeof(szText));
    sprintf(szText, "%s%s", szText, szAdd);
    SetWindowTextA(hText, szText);
}

// The "running" dialog, closed by WM_D2VT_CLOSE_RUNNING. 1.13d D2VidTst: 0040c3d0
INT_PTR __stdcall RunningDialogProc(HWND hDlg, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    (void)lParam;
    char szText[0x1000];
    char szTitle[0x100];
    if (uMsg == WM_INITDIALOG) {
        HWND hText = GetDlgItem(hDlg, IDC_D2VT_RUNNING_TEXT);
        LoadLocalizedString(ghInstance, 0x15, szText, sizeof(szText));
        SetWindowTextA(hText, szText);
        ShowWindow(hText, SW_SHOWNORMAL);
        LoadLocalizedString(ghInstance, 0x14, szTitle, sizeof(szTitle));
        SetWindowTextA(hDlg, szTitle);
        ShowWindow(hDlg, SW_SHOWNORMAL);
        return 1;
    }
    if (uMsg == WM_D2VT_CLOSE_RUNNING) {
        EndDialog(hDlg, LOWORD(wParam));
        ghRunningDialog = nullptr;
        return 0;
    }
    return 0;
}

// Shown when a test flag is still 1. A ticked box sets that flag to 2, so that the
// test runs again. 1.13d D2VidTst: 0040c4b0
INT_PTR __stdcall CrashDialogProc(HWND hDlg, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    (void)lParam;
    char szTitle[0x100];
    char szFormat[0x1000];
    char szText[0x1000];
    if (uMsg == WM_INITDIALOG) {
        LoadLocalizedString(ghInstance, 0x20, szTitle, sizeof(szTitle));
        SetWindowTextA(hDlg, szTitle);
        HWND hItem = GetDlgItem(hDlg, IDC_D2VT_CRASH_DDRAW);
        if (gdwTestDDraw == D2VT_TEST_RUNNING) {
            D2VT_TRACE("Showing ddr as an optional test.");
        } else {
            ShowWindow(hItem, SW_HIDE);
        }
        hItem = GetDlgItem(hDlg, IDC_D2VT_CRASH_D3D);
        if (gdwTestD3D == D2VT_TEST_RUNNING) {
            D2VT_TRACE("Showing d3d as an optional test.");
        } else {
            ShowWindow(hItem, SW_HIDE);
        }
        hItem = GetDlgItem(hDlg, IDC_D2VT_CRASH_GLIDE);
        if (gdwTestGlide == D2VT_TEST_RUNNING) {
            D2VT_TRACE("Showing gld as an optional test.");
        } else {
            ShowWindow(hItem, SW_HIDE);
        }
        D2VT_TRACE("Displaying info message in crash dialog.");
        HWND hInfo = GetDlgItem(hDlg, IDC_D2VT_CRASH_INFO);
        LoadLocalizedString(ghInstance, 0x21, szFormat, sizeof(szFormat));
        if (Fog::Source::SFile::SFILE_GetGlobalPointer()->eOSType == D2VT_FOG_OS_NT4) {
            sprintf(szText, szFormat, gszProductTextNT4, gszSupportText);
        } else {
            sprintf(szText, szFormat, gszProductText, gszSupportText);
        }
        SetWindowTextA(hInfo, szText);
        D2VT_TRACE("Show window in crash dialog.");
        ShowWindow(hDlg, SW_SHOWNORMAL);
        ShowWindow(hDlg, SW_SHOW);
        SetForegroundWindow(hDlg);
        SetActiveWindow(hDlg);
        SetFocus(hDlg);
        BringWindowToTop(hDlg);
        ShowWindow(hDlg, SW_SHOWNORMAL);
        return 1;
    }
    if (uMsg == WM_COMMAND && LOWORD(wParam) == IDOK) {
        CRegKey key;
        if (SendMessageA(GetDlgItem(hDlg, IDC_D2VT_CRASH_DDRAW), BM_GETSTATE, 0, 0) == BST_CHECKED) {
            if (key.Create(HKEY_CURRENT_USER, gpszVideoConfigKey) == ERROR_SUCCESS) {
                key.SetValue(D2VT_TEST_DONE, "TestDDraw");
                key.Close();
            }
        }
        if (SendMessageA(GetDlgItem(hDlg, IDC_D2VT_CRASH_D3D), BM_GETSTATE, 0, 0) == BST_CHECKED) {
            if (key.Create(HKEY_CURRENT_USER, gpszVideoConfigKey) == ERROR_SUCCESS) {
                key.SetValue(D2VT_TEST_DONE, "TestD3D");
                key.Close();
            }
        }
        if (SendMessageA(GetDlgItem(hDlg, IDC_D2VT_CRASH_GLIDE), BM_GETSTATE, 0, 0) == BST_CHECKED) {
            if (key.Create(HKEY_CURRENT_USER, gpszVideoConfigKey) == ERROR_SUCCESS) {
                key.SetValue(D2VT_TEST_DONE, "TestGLIDE");
                key.Close();
            }
        }
        D2VT_TRACE("Ending final dialog for IDOK.");
        EndDialog(hDlg, 1);
        return 1;
    }
    return 0;
}

// The running dialog's thread: the dialog and its message loop.
// 1.13d D2VidTst: 0040c890
DWORD __stdcall RunningDialogThread(void * pParameter) {
    (void)pParameter;
    MSG msg;
    ghRunningDialog = LocalizedCreateDialog(ghInstance, IDD_D2VT_RUNNING, nullptr, RunningDialogProc);
    ShowWindow(ghRunningDialog, SW_SHOWNORMAL);
    if (ghRunningDialog != nullptr) {
        while (GetMessageA(&msg, nullptr, 0, 0) && ghRunningDialog != nullptr) {
            if (!IsDialogMessageA(ghRunningDialog, &msg)) {
                TranslateMessage(&msg);
                DispatchMessageA(&msg);
            }
            if (ghRunningDialog == nullptr) {
                break;
            }
        }
    }
    return 0;
}

// Reads the five device records back from HKCU, and from HKLM for as long as no
// recommended device has been found. Returns whether one was. 1.13d D2VidTst: 0040c930
BOOL LoadVideoConfig() {
    BOOL bRecommended = FALSE;
    for (int nDevice = 0; nDevice < D2VT_DEVICE_COUNT; nDevice++) {
        D2VideoDeviceStrc * pDevice = &gaVideoDevices[nDevice];
        char szName[0x104];
        char szFlags[0x104];
        char szGuid[0x104];
        char szRecommend[0x104];
        sprintf(szName, "DeviceName%d", nDevice);
        sprintf(szFlags, "dwFlags%d", nDevice);
        sprintf(szGuid, "GUID%d", nDevice);
        sprintf(szRecommend, "Recommend%d", nDevice);
        CRegKey key;
        DWORD dwSize;
        if (key.Create(HKEY_CURRENT_USER, gpszVideoConfigKey, KEY_READ) == ERROR_SUCCESS) {
            dwSize = 0x104;
            key.QueryValue(pDevice->szName, szName, &dwSize);
            dwSize = 0x104;
            key.QueryValue(*(DWORD *)&pDevice->dwFlags, szFlags);
            dwSize = 0x104;
            key.QueryValue(*(DWORD *)&pDevice->nRecommend, szRecommend);
            if (pDevice->nRecommend == D2VT_RECOMMEND_YES) {
                bRecommended = TRUE;
            }
            dwSize = 0x104;
            key.QueryValue((LPSTR)&pDevice->guid, szGuid, &dwSize);
            key.Close();
        }
        if (!bRecommended && key.Create(HKEY_LOCAL_MACHINE, gpszVideoConfigKey, KEY_READ) == ERROR_SUCCESS) {
            dwSize = 0x104;
            key.QueryValue(pDevice->szName, szName, &dwSize);
            dwSize = 0x104;
            key.QueryValue(*(DWORD *)&pDevice->dwFlags, szFlags);
            dwSize = 0x104;
            key.QueryValue(*(DWORD *)&pDevice->nRecommend, szRecommend);
            if (pDevice->nRecommend == D2VT_RECOMMEND_YES) {
                bRecommended = TRUE;
            }
            dwSize = 0x104;
            key.QueryValue((LPSTR)&pDevice->guid, szGuid, &dwSize);
            key.Close();
        }
    }
    return bRecommended;
}

// Writes device record nDevice to HKLM, then HKCU. 1.13d D2VidTst: 0040cc40
void SaveVideoDevice(int nDevice) {
    char szName[0x104];
    char szFlags[0x104];
    char szGuid[0x104];
    char szRecommend[0x104];
    sprintf(szName, "DeviceName%d", nDevice);
    sprintf(szFlags, "dwFlags%d", nDevice);
    sprintf(szGuid, "GUID%d", nDevice);
    sprintf(szRecommend, "Recommend%d", nDevice);
    CRegKey key;
    D2VideoDeviceStrc * pDevice = &gaVideoDevices[nDevice];
    if (key.Create(HKEY_LOCAL_MACHINE, gpszVideoConfigKey, KEY_WRITE) == ERROR_SUCCESS) {
        key.SetValue(pDevice->szName, szName);
        key.SetValue(pDevice->dwFlags, szFlags);
        key.SetValue((DWORD)pDevice->nRecommend, szRecommend);
        key.SetBinaryValue(szGuid, &pDevice->guid, sizeof(GUID));
        key.Close();
    }
    if (key.Create(HKEY_CURRENT_USER, gpszVideoConfigKey, KEY_WRITE) == ERROR_SUCCESS) {
        key.SetValue(pDevice->szName, szName);
        key.SetValue(pDevice->dwFlags, szFlags);
        key.SetValue((DWORD)pDevice->nRecommend, szRecommend);
        key.SetBinaryValue(szGuid, &pDevice->guid, sizeof(GUID));
        key.Close();
    }
}

// Stores the renderer the game starts with and its device, in HKCU, then HKLM.
// 1.13d D2VidTst: 0040ceb0
void __stdcall SaveRenderChoice(int nRender, int nDevice) {
    char szName[0x104];
    char szFlags[0x104];
    char szGuid[0x104];
    sprintf(szName, "DeviceName");
    sprintf(szFlags, "dwFlags");
    sprintf(szGuid, "GUID");
    CRegKey key;
    D2VideoDeviceStrc * pDevice = &gaVideoDevices[nDevice];
    if (key.Create(HKEY_CURRENT_USER, gpszVideoConfigKey, KEY_WRITE) == ERROR_SUCCESS) {
        key.SetValue((DWORD)nRender, "Render");
        key.SetValue(pDevice->szName, szName);
        key.SetValue(pDevice->dwFlags, szFlags);
        key.SetBinaryValue(szGuid, &pDevice->guid, sizeof(GUID));
        key.Close();
    }
    if (key.Create(HKEY_LOCAL_MACHINE, gpszVideoConfigKey, KEY_WRITE) == ERROR_SUCCESS) {
        key.SetValue((DWORD)nRender, "Render");
        key.SetValue(pDevice->szName, szName);
        key.SetValue(pDevice->dwFlags, szFlags);
        key.SetBinaryValue(szGuid, &pDevice->guid, sizeof(GUID));
        key.Close();
    }
}

// Windows NT 4 passes as it is; any other system needs DirectX 4.06.02 or later in
// HKLM\SOFTWARE\Microsoft\DirectX "Version", or the player's Yes to go on without it.
// 1.13d D2VidTst: 0040d110
BOOL __stdcall osDetect(HINSTANCE hInstance) {
    D2SystemInfoStrc * pSystemInfo = Fog::Source::SFile::SFILE_GetGlobalPointer();
    CRegKey key;
    BOOL bPassed = FALSE;
    D2VT_TRACE("Detecting Operating System and DirectX...");
    gnOsDetectState = D2VT_OS_UNTESTED;
    D2VT_TRACE("\tosDetect()");
    if (pSystemInfo->eOSType == D2VT_FOG_OS_NT4) {
        D2VT_TRACE("\tAutomatically passed NT 4 version %f.", (double)pSystemInfo->fOSVersion);
        bPassed = TRUE;
        gnOsDetectState = D2VT_OS_PASSED;
        D2VT_TRACE("...Done Detecting Operating System and DirectX: Success");
        return bPassed;
    }
    if (key.Create(HKEY_LOCAL_MACHINE, "SOFTWARE\\Microsoft\\DirectX", KEY_QUERY_VALUE) != ERROR_SUCCESS) {
        D2VT_TRACE("*** DirectX registry key not found!");
        D2VT_TRACE("...Done Detecting Operating System and DirectX: Failed");
        return bPassed;
    }
    {
        char szVersion[0x104];
        DWORD dwSize = sizeof(szVersion);
        int nMajor = 0;
        int nMinor = 0;
        int nBuild = 0;
        int nRevision = 0;
        if (key.QueryValue(szVersion, "Version", &dwSize) == ERROR_SUCCESS) {
            sscanf(szVersion, "%d.%d.%d.%d", &nMajor, &nMinor, &nBuild, &nRevision);
            if (nMajor > 4 || (nMajor == 4 && (nMinor > 6 || (nMinor == 6 && nBuild >= 2)))) {
                D2VT_TRACE("\tValid version of DirectX found. (%d.%d.%d.%d)", nMajor, nMinor, nBuild, nRevision);
                bPassed = TRUE;
                gnOsDetectState = D2VT_OS_PASSED;
            } else {
                char szFormat[0x1000];
                char szCaption[0x100];
                char szText[0x1000];
                D2VT_TRACE("\tWrong version of DirectX found! (%d.%d.%d.%d)", nMajor, nMinor, nBuild, nRevision);
                LoadLocalizedString(hInstance, 0xe, szFormat, sizeof(szFormat));
                LoadLocalizedString(hInstance, 0xf, szCaption, sizeof(szCaption));
                sprintf(szText, szFormat, gszProductText, gszSupportText);
                if (MessageBoxA(nullptr, szText, szCaption, MB_YESNO) == IDYES) {
                    bPassed = TRUE;
                }
                gnOsDetectState = D2VT_OS_OLD_DIRECTX;
            }
        } else {
            D2VT_TRACE("*** DirectX registry version not found!");
        }
    }
    key.Close();
    if (bPassed) {
        D2VT_TRACE("...Done Detecting Operating System and DirectX: Success");
    } else {
        D2VT_TRACE("...Done Detecting Operating System and DirectX: Failed");
    }
    return bPassed;
}

// The last dialog: one line per tested device, the recommended ones ticked; OK
// stores the ticked one as the game's renderer. 1.13d D2VidTst: 0040d390
INT_PTR __stdcall FinalDialogProc(HWND hDlg, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    (void)lParam;
    char szTitle[0x100];
    char szLine[0x1000];
    char szText[0x1000];
    char szRecommend[0x1000];
    char szRecommendFormat[0x1000];
    char szReason[0x1000];

    if (uMsg == WM_INITDIALOG) {
        LoadLocalizedString(ghInstance, 0x25, szLine, sizeof(szLine));
        SetWindowTextA(GetDlgItem(hDlg, IDC_D2VT_HEADER), szLine);
        LoadLocalizedString(ghInstance, 0xc, szTitle, sizeof(szTitle));
        SetWindowTextA(hDlg, szTitle);
        LoadLocalizedString(ghInstance, 0xb, szRecommendFormat, sizeof(szRecommendFormat));

        HWND hItem = GetDlgItem(hDlg, IDC_D2VT_FINAL_DDRAW0);
        sprintf(szLine, "DirectDraw (2D): %s", gaVideoDevices[D2VT_DEVICE_DDRAW0].szName);
        SetWindowTextA(hItem, szLine);
        if (gaVideoDevices[D2VT_DEVICE_DDRAW0].nRecommend == D2VT_RECOMMEND_NONE) {
            ShowWindow(hItem, SW_HIDE);
        }
        if (gaVideoDevices[D2VT_DEVICE_DDRAW0].nRecommend == D2VT_RECOMMEND_YES) {
            sprintf(szRecommend, szRecommendFormat, szLine);
            PostMessageA(hItem, BM_SETCHECK, BST_CHECKED, 0);
            D2VT_TRACE("Recommending ddraw0 in final dialog.");
            SaveRenderChoice(D2VT_RENDER_DDRAW, D2VT_DEVICE_DDRAW0);
        }
        sprintf(szRecommend, szRecommendFormat, szLine);

        hItem = GetDlgItem(hDlg, IDC_D2VT_FINAL_DDRAW1);
        sprintf(szLine, "DirectDraw (2D): %s", gaVideoDevices[D2VT_DEVICE_DDRAW1].szName);
        SetWindowTextA(hItem, szLine);
        if (gaVideoDevices[D2VT_DEVICE_DDRAW1].nRecommend == D2VT_RECOMMEND_NONE) {
            ShowWindow(hItem, SW_HIDE);
        }
        if (gaVideoDevices[D2VT_DEVICE_DDRAW1].nRecommend == D2VT_RECOMMEND_YES) {
            sprintf(szRecommend, szRecommendFormat, szLine);
            PostMessageA(hItem, BM_SETCHECK, BST_CHECKED, 0);
            D2VT_TRACE("Recommending ddraw1 in final dialog.");
            SaveRenderChoice(D2VT_RENDER_DDRAW, D2VT_DEVICE_DDRAW1);
        }

        hItem = GetDlgItem(hDlg, IDC_D2VT_FINAL_D3D0);
        sprintf(szLine, "Direct3D: %s", gaVideoDevices[D2VT_DEVICE_D3D0].szName);
        SetWindowTextA(hItem, szLine);
        if (gaVideoDevices[D2VT_DEVICE_D3D0].nRecommend == D2VT_RECOMMEND_NONE) {
            ShowWindow(hItem, SW_HIDE);
        }
        if (gaVideoDevices[D2VT_DEVICE_D3D0].nRecommend == D2VT_RECOMMEND_YES) {
            sprintf(szRecommend, szRecommendFormat, szLine);
            PostMessageA(hItem, BM_SETCHECK, BST_CHECKED, 0);
            D2VT_TRACE("Recommending d3d0 in final dialog.");
            SaveRenderChoice(D2VT_RENDER_D3D, D2VT_DEVICE_D3D0);
        }

        hItem = GetDlgItem(hDlg, IDC_D2VT_FINAL_D3D1);
        sprintf(szLine, "Direct3D: %s", gaVideoDevices[D2VT_DEVICE_D3D1].szName);
        SetWindowTextA(hItem, szLine);
        if (gaVideoDevices[D2VT_DEVICE_D3D1].nRecommend == D2VT_RECOMMEND_NONE) {
            ShowWindow(hItem, SW_HIDE);
        }
        if (gaVideoDevices[D2VT_DEVICE_D3D1].nRecommend == D2VT_RECOMMEND_YES) {
            sprintf(szRecommend, szRecommendFormat, szLine);
            PostMessageA(hItem, BM_SETCHECK, BST_CHECKED, 0);
            D2VT_TRACE("Recommending d3d1 in final dialog.");
            SaveRenderChoice(D2VT_RENDER_D3D, D2VT_DEVICE_D3D1);
        }

        hItem = GetDlgItem(hDlg, IDC_D2VT_FINAL_GLIDE);
        sprintf(szLine, "3dfx Glide: %s", gaVideoDevices[D2VT_DEVICE_GLIDE].szName);
        SetWindowTextA(hItem, szLine);
        if (gaVideoDevices[D2VT_DEVICE_GLIDE].nRecommend == D2VT_RECOMMEND_NONE) {
            ShowWindow(hItem, SW_HIDE);
        }
        if (gaVideoDevices[D2VT_DEVICE_GLIDE].nRecommend == D2VT_RECOMMEND_YES) {
            sprintf(szRecommend, szRecommendFormat, szLine);
            PostMessageA(hItem, BM_SETCHECK, BST_CHECKED, 0);
            D2VT_TRACE("Recommending glide in final dialog.");
            SaveRenderChoice(D2VT_RENDER_GLIDE, D2VT_DEVICE_GLIDE);
        }

        SetWindowTextA(GetDlgItem(hDlg, IDC_D2VT_FINAL_RECOMMEND), szRecommend);

        if (gaVideoDevices[D2VT_DEVICE_DDRAW0].nRecommend == D2VT_RECOMMEND_NONE
            && gaVideoDevices[D2VT_DEVICE_DDRAW1].nRecommend == D2VT_RECOMMEND_NONE
            && gaVideoDevices[D2VT_DEVICE_D3D0].nRecommend == D2VT_RECOMMEND_NONE
            && gaVideoDevices[D2VT_DEVICE_D3D1].nRecommend == D2VT_RECOMMEND_NONE
            && gaVideoDevices[D2VT_DEVICE_GLIDE].nRecommend == D2VT_RECOMMEND_NONE) {
            D2VT_TRACE("Displaying complete failure message in final dialog.");
            HWND hRecommendText = GetDlgItem(hDlg, IDC_D2VT_FINAL_RECOMMEND);
            LoadLocalizedString(ghInstance, 0xd, szLine, sizeof(szLine));
            if (gnOsDetectState == D2VT_OS_OLD_DIRECTX) {
                LoadLocalizedString(ghInstance, 4, szReason, sizeof(szReason));
            } else if (gnOsDetectState == D2VT_OS_UNTESTED) {
                LoadLocalizedString(ghInstance, 3, szReason, sizeof(szReason));
            } else {
                LoadLocalizedString(ghInstance, 7, szReason, sizeof(szReason));
            }
            sprintf(szText, szLine, szReason);
            SetWindowTextA(hRecommendText, szText);

            HWND hInfo = GetDlgItem(hDlg, IDC_D2VT_FINAL_INFO);
            LoadLocalizedString(ghInstance, 0x1d, szLine, sizeof(szLine));
            if (Fog::Source::SFile::SFILE_GetGlobalPointer()->eOSType == D2VT_FOG_OS_NT4) {
                sprintf(szText, szLine, gszProductTextNT4, gszSupportText);
            } else {
                sprintf(szText, szLine, gszProductText, gszSupportText);
            }
            SetWindowTextA(hInfo, szText);
            LoadLocalizedString(ghInstance, 0x26, szLine, sizeof(szLine));
            SetWindowTextA(GetDlgItem(hDlg, IDC_D2VT_HEADER), szLine);
        } else {
            D2VT_TRACE("Displaying info message in final dialog.");
            HWND hInfo = GetDlgItem(hDlg, IDC_D2VT_FINAL_INFO);
            LoadLocalizedString(ghInstance, 0x11, szLine, sizeof(szLine));
            if (Fog::Source::SFile::SFILE_GetGlobalPointer()->eOSType == D2VT_FOG_OS_NT4) {
                sprintf(szText, szLine, gszProductTextNT4, gszSupportText);
            } else {
                sprintf(szText, szLine, gszProductText, gszSupportText);
            }
            SetWindowTextA(hInfo, szText);
        }
        D2VT_TRACE("Show window in final dialog.");
        ShowWindow(hDlg, SW_SHOWNORMAL);
        ShowWindow(hDlg, SW_SHOW);
        SetForegroundWindow(hDlg);
        SetActiveWindow(hDlg);
        SetFocus(hDlg);
        BringWindowToTop(hDlg);
        ShowWindow(hDlg, SW_SHOWNORMAL);
        return 1;
    }

    if (uMsg == WM_COMMAND && LOWORD(wParam) == IDOK) {
        for (int nDevice = 0; nDevice < D2VT_DEVICE_COUNT; nDevice++) {
            if (gaVideoDevices[nDevice].nRecommend == D2VT_RECOMMEND_YES) {
                switch (nDevice) {
                case D2VT_DEVICE_DDRAW0:
                case D2VT_DEVICE_DDRAW1:
                    SaveRenderChoice(D2VT_RENDER_DDRAW, nDevice);
                    break;
                case D2VT_DEVICE_D3D0:
                case D2VT_DEVICE_D3D1:
                    SaveRenderChoice(D2VT_RENDER_D3D, nDevice);
                    break;
                case D2VT_DEVICE_GLIDE:
                    SaveRenderChoice(D2VT_RENDER_GLIDE, D2VT_DEVICE_GLIDE);
                    break;
                }
            }
        }
        if (SendMessageA(GetDlgItem(hDlg, IDC_D2VT_FINAL_DDRAW0), BM_GETCHECK, 0, 0) == BST_CHECKED) {
            SaveRenderChoice(D2VT_RENDER_DDRAW, D2VT_DEVICE_DDRAW0);
        }
        if (SendMessageA(GetDlgItem(hDlg, IDC_D2VT_FINAL_DDRAW1), BM_GETCHECK, 0, 0) == BST_CHECKED) {
            SaveRenderChoice(D2VT_RENDER_DDRAW, D2VT_DEVICE_DDRAW1);
        }
        if (SendMessageA(GetDlgItem(hDlg, IDC_D2VT_FINAL_D3D0), BM_GETCHECK, 0, 0) == BST_CHECKED) {
            SaveRenderChoice(D2VT_RENDER_D3D, D2VT_DEVICE_D3D0);
        }
        if (SendMessageA(GetDlgItem(hDlg, IDC_D2VT_FINAL_D3D1), BM_GETCHECK, 0, 0) == BST_CHECKED) {
            SaveRenderChoice(D2VT_RENDER_D3D, D2VT_DEVICE_D3D1);
        }
        if (SendMessageA(GetDlgItem(hDlg, IDC_D2VT_FINAL_GLIDE), BM_GETCHECK, 0, 0) == BST_CHECKED) {
            SaveRenderChoice(D2VT_RENDER_GLIDE, D2VT_DEVICE_GLIDE);
        }
        D2VT_TRACE("Ending final dialog for IDOK.");
        EndDialog(hDlg, 1);
        return 1;
    }
    return 0;
}

// The first dialog. Any button ends it with its id; the "configuration only" button
// is hidden unless a saved configuration has a recommended device.
// 1.13d D2VidTst: 0040db10
INT_PTR __stdcall IntroDialogProc(HWND hDlg, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    (void)lParam;
    char szTitle[0x100];
    char szText[0x1000];
    char szAdd[0x1000];
    if (uMsg == WM_INITDIALOG) {
        HWND hText = GetDlgItem(hDlg, IDC_D2VT_INTRO_TEXT);
        LoadLocalizedString(ghInstance, 5, szText, sizeof(szText));
        LoadLocalizedString(ghInstance, 0x27, szAdd, sizeof(szAdd));
        if (LoadVideoConfig()) {
            strcat(szText, szAdd);
        } else {
            ShowWindow(GetDlgItem(hDlg, IDC_D2VT_CONFIGURE_ONLY), SW_HIDE);
        }
        SetWindowTextA(hText, szText);
        LoadLocalizedString(ghInstance, 6, szTitle, sizeof(szTitle));
        SetWindowTextA(hDlg, szTitle);
        ShowWindow(hDlg, SW_SHOWNORMAL);
        ShowWindow(hDlg, SW_SHOW);
        ShowWindow(hDlg, SW_SHOWNORMAL);
        ShowWindow(hDlg, SW_SHOW);
        SetForegroundWindow(hDlg);
        SetActiveWindow(hDlg);
        SetFocus(hDlg);
        BringWindowToTop(hDlg);
        ShowWindow(hDlg, SW_SHOWNORMAL);
        return 1;
    }
    if (uMsg == WM_COMMAND) {
        EndDialog(hDlg, LOWORD(wParam));
        return 0;
    }
    return 0;
}

} // namespace D2VideoTest

using namespace D2VideoTest;

// 1.13d D2VidTst: 0040dc70
int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPSTR lpCmdLine, int nShowCmd) {
    (void)hPrevInstance;
    (void)nShowCmd;
    char szText[0x1000];
    char szCaption[0x100];
    D2ArchiveStrc * pArchive = nullptr;
    D2MPQFileStrc * pFile = nullptr;

    if (Storm::Source::SFile::SFileOpenArchive(const_cast<char *>("d2data.mpq"), 0, 0, &pArchive)) {
        if (Storm::Source::SFile::SFileOpenFile(const_cast<char *>("data\\local\\use"), &pFile)) {
            uint8_t nLanguage = 0;
            if (Storm::Source::SFile::SFileReadFile(pFile, &nLanguage, 1, nullptr, nullptr) && nLanguage < D2VT_LANGUAGE_COUNT) {
                gwLanguageId = gaLanguages[nLanguage].wLanguageId;
                gnCodePage = gaLanguages[nLanguage].nCodePage;
            }
            Storm::Source::SFile::SFileCloseFile(pFile);
        }
        Storm::Source::SFile::SFileCloseArchive(pArchive);
    }
    if (lpCmdLine != nullptr && *lpCmdLine != '\0') {
        uint8_t nLanguage = (uint8_t)atol(lpCmdLine);
        if (nLanguage < D2VT_LANGUAGE_COUNT) {
            gwLanguageId = gaLanguages[nLanguage].wLanguageId;
            gnCodePage = gaLanguages[nLanguage].nCodePage;
        }
    }

    HANDLE hEvent = CreateEventA(nullptr, TRUE, TRUE, "D2VideoTest");
    if (hEvent == nullptr || GetLastError() == ERROR_ALREADY_EXISTS) {
        D2VT_TRACE("Already running Video Test");
        LoadLocalizedString(hInstance, 0x1e, szText, sizeof(szText));
        LoadLocalizedString(hInstance, 0x1f, szCaption, sizeof(szCaption));
        return MessageBoxA(nullptr, szText, szCaption, MB_SYSTEMMODAL);
    }

    Fog::Src::ErrorManager::ERRORMANAGER_InitErrorManager(const_cast<char *>("D2VideoTest"), nullptr, TRUE);
    gbUnused_0041a564 = 0;
    gbUnused_0041a570 = 0;
    gbUnused_0041a554 = 0;
    gbUnused_00418544 = 0;
    ghInstance = hInstance;
    gnUnused_00417538 = -1;
    gnGlideRecommend = 0;
    gnUnused_0041a560 = 0;
    gnD3DDevice1Recommend = 0;
    gnD3DDevice0Recommend = 0;
    gnDDrawDevice1Recommend = 0;
    gnDDrawDevice0Recommend = 0;
    gaVideoDevices[D2VT_DEVICE_GLIDE].nRecommend = 0;
    gaVideoDevices[D2VT_DEVICE_D3D1].nRecommend = 0;
    gaVideoDevices[D2VT_DEVICE_D3D0].nRecommend = 0;
    gaVideoDevices[D2VT_DEVICE_DDRAW1].nRecommend = 0;
    gaVideoDevices[D2VT_DEVICE_DDRAW0].nRecommend = 0;
    LoadLocalizedString(hInstance, 0x22, gszProductText, sizeof(gszProductText));
    LoadLocalizedString(hInstance, 0x24, gszSupportText, sizeof(gszSupportText));
    LoadLocalizedString(hInstance, 0x23, gszProductTextNT4, sizeof(gszProductTextNT4));

    CRegKey key;
    if (key.Create(HKEY_CURRENT_USER, gpszVideoConfigKey) == ERROR_SUCCESS) {
        D2VT_TRACE("Able to access user registry to delete flag");
        if (key.DeleteValue("VidTestRequired") == ERROR_SUCCESS) {
            D2VT_TRACE("Deleted vidtestrequiredflag");
        }
        key.Close();
    }
    D2VT_TRACE("... continuing Video Test");

    INT_PTR nIntro = LocalizedDialogBox(hInstance, IDD_D2VT_INTRO, nullptr, IntroDialogProc);
    if (nIntro == IDCANCEL) {
        return -1;
    }
    if (nIntro == IDC_D2VT_CONFIGURE_ONLY) {
        D2VT_TRACE("User selected configuration only.");
        LoadVideoConfig();
        INT_PTR nResult = LocalizedDialogBox(hInstance, IDD_D2VT_FINAL, nullptr, FinalDialogProc);
        if (key.Create(HKEY_CURRENT_USER, gpszVideoConfigKey) == ERROR_SUCCESS) {
            D2VT_TRACE("Able to access user registry to delete flag");
            if (key.DeleteValue("VidTestRequired") == ERROR_SUCCESS) {
                D2VT_TRACE("Deleted vidtestrequiredflag");
            }
            key.Close();
        }
        return (int)nResult;
    }

    gdwTestDDraw = D2VT_TEST_NONE;
    gdwTestD3D = D2VT_TEST_NONE;
    gdwTestGlide = D2VT_TEST_NONE;
    if (key.Create(HKEY_CURRENT_USER, gpszVideoConfigKey) == ERROR_SUCCESS) {
        if (key.QueryValue(gdwTestDDraw, "TestDDraw") != ERROR_SUCCESS) {
            gdwTestDDraw = D2VT_TEST_NONE;
        }
        if (key.QueryValue(gdwTestD3D, "TestD3D") != ERROR_SUCCESS) {
            gdwTestD3D = D2VT_TEST_NONE;
        }
        if (key.QueryValue(gdwTestGlide, "TestGLIDE") != ERROR_SUCCESS) {
            gdwTestGlide = D2VT_TEST_NONE;
        }
        if (gdwTestDDraw == D2VT_TEST_RUNNING || gdwTestD3D == D2VT_TEST_RUNNING || gdwTestGlide == D2VT_TEST_RUNNING) {
            LocalizedDialogBox(hInstance, IDD_D2VT_CRASH, nullptr, CrashDialogProc);
        }
        key.Close();
    }

    D2VT_TRACE("Enumerating display device");
    DEVMODEA sDevMode;
    if (!EnumDisplaySettingsA(nullptr, ENUM_CURRENT_SETTINGS, &sDevMode) || sDevMode.dmBitsPerPel < 8) {
        LoadLocalizedString(hInstance, 0x13, szText, sizeof(szText));
        LoadLocalizedString(hInstance, 0x12, szCaption, sizeof(szCaption));
        if (MessageBoxA(nullptr, szText, szCaption, MB_OKCANCEL) == IDCANCEL) {
            return -1;
        }
    }

    D2VT_TRACE("Creating running dialog");
    DWORD dwThreadId;
    CreateThread(nullptr, 0, RunningDialogThread, nullptr, 0, &dwThreadId);
    int nWait = 0;
    while (ghRunningDialog == nullptr) {
        if (++nWait > 10) {
            D2VT_TRACE("Failed to display running dialog, trying to continue anyway.");
            if (ghRunningDialog == nullptr) {
                goto cursor;
            }
            break;
        }
        SleepEx(1000, TRUE);
    }
    D2VT_TRACE("Running dialog displayed, continuing ...");
cursor:
    HCURSOR hOldCursor;
    hOldCursor = SetCursor(LoadCursorA(nullptr, IDC_WAIT));
    UpdateRunningText(0x16);
    SleepEx(1000, TRUE);
    D2VT_TRACE("Ready to detect operating system");
    if (osDetect(hInstance)) {
        D2VT_TRACE("OSDetect passed: Registering window class...");
        WNDCLASSA wndClass;
        wndClass.style = 0;
        wndClass.lpfnWndProc = DefWindowProcA;
        wndClass.cbClsExtra = 0;
        wndClass.cbWndExtra = 0;
        wndClass.hInstance = hInstance;
        wndClass.hIcon = nullptr;
        wndClass.hCursor = LoadCursorA(nullptr, IDC_ARROW);
        wndClass.hbrBackground = (HBRUSH)GetStockObject(NULL_BRUSH);
        wndClass.lpszMenuName = nullptr;
        wndClass.lpszClassName = gszEnumerationClass;
        if (!RegisterClassA(&wndClass)) {
            D2Hell::FAULT_ShowFormattedErrorWithArgs(GetLastError());
            return -1;
        }
        D2VT_TRACE("... Done Registering window class");
        for (int nDevice = 0; nDevice < D2VT_DEVICE_COUNT; nDevice++) {
            D2VideoDeviceStrc * pDevice = &gaVideoDevices[nDevice];
            pDevice->dwDeviceId = 0;
            pDevice->dwFlags = 0;
            pDevice->dwVendorId = 0;
            pDevice->nRecommend = 0;
            memset(&pDevice->guid, 0, sizeof(pDevice->guid));
            pDevice->szName[0] = '\0';
        }

        D2VT_TRACE("DDrawDetect...");
        if (key.Create(HKEY_CURRENT_USER, gpszVideoConfigKey) == ERROR_SUCCESS) {
            if (key.QueryValue(gdwTestDDraw, "TestDDraw") != ERROR_SUCCESS) {
                gdwTestDDraw = D2VT_TEST_NONE;
            }
            if (gdwTestDDraw != D2VT_TEST_RUNNING) {
                key.SetValue(D2VT_TEST_RUNNING, "TestDDraw");
                UpdateRunningText(0x17);
                SleepEx(1000, TRUE);
                DDrawDetect(hInstance);
                key.SetValue(D2VT_TEST_DONE, "TestDDraw");
            }
            key.Close();
        }
        SleepEx(2000, TRUE);
        SaveVideoDevice(D2VT_DEVICE_DDRAW0);
        SaveVideoDevice(D2VT_DEVICE_DDRAW1);

        D2VT_TRACE("Direct3DDetect...");
        if (key.Create(HKEY_CURRENT_USER, gpszVideoConfigKey) == ERROR_SUCCESS) {
            if (key.QueryValue(gdwTestD3D, "TestD3D") != ERROR_SUCCESS) {
                gdwTestD3D = D2VT_TEST_NONE;
            }
            if (gdwTestD3D != D2VT_TEST_RUNNING) {
                key.SetValue(D2VT_TEST_RUNNING, "TestD3D");
                UpdateRunningText(0x18);
                SleepEx(1000, TRUE);
                Direct3DDetect(hInstance);
                key.SetValue(D2VT_TEST_DONE, "TestD3D");
            }
            key.Close();
        }
        SleepEx(2000, TRUE);
        SaveVideoDevice(D2VT_DEVICE_D3D0);
        SaveVideoDevice(D2VT_DEVICE_D3D1);

        D2VT_TRACE("GlideDetect...");
        if (key.Create(HKEY_CURRENT_USER, gpszVideoConfigKey) == ERROR_SUCCESS) {
            if (key.QueryValue(gdwTestGlide, "TestGLIDE") != ERROR_SUCCESS) {
                gdwTestGlide = D2VT_TEST_NONE;
            }
            if (gdwTestGlide != D2VT_TEST_RUNNING) {
                key.SetValue(D2VT_TEST_RUNNING, "TestGLIDE");
                UpdateRunningText(0x19);
                SleepEx(1000, TRUE);
                GlideDetect(hInstance);
                key.SetValue(D2VT_TEST_DONE, "TestGLIDE");
            }
            key.Close();
        }
        SleepEx(2000, TRUE);
        SaveVideoDevice(D2VT_DEVICE_GLIDE);
    }

    UpdateRunningText(0xc);
    SleepEx(1000, TRUE);
    D2VT_TRACE("Done with Detection phase...");
    if (ghRunningDialog != nullptr) {
        PostMessageA(ghRunningDialog, WM_D2VT_CLOSE_RUNNING, 0, 0);
        DestroyWindow(ghRunningDialog);
    }
    SetCursor(hOldCursor);
    D2VT_TRACE("Creating final dialog ...");
    LocalizedDialogBox(hInstance, IDD_D2VT_FINAL, nullptr, FinalDialogProc);
    D2VT_TRACE("Done with Interactive phase...");
    UnregisterClassA(gszEnumerationClass, hInstance);
    if (key.Create(HKEY_CURRENT_USER, gpszVideoConfigKey) == ERROR_SUCCESS) {
        D2VT_TRACE("Able to access user registry to delete flag");
        if (key.DeleteValue("VidTestRequired") == ERROR_SUCCESS) {
            D2VT_TRACE("Deleted vidtestrequiredflag");
        }
        key.Close();
    }
    D2VT_TRACE("Video Test application completed without error.");
    return 0;
}
