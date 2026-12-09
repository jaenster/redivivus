// D2VideoTest: the types, globals and functions the video test's source files share.
// Reconstructed from the 1.13d D2VidTst.exe (Blizzard's D2VideoTest project); not part
// of the 1.14d byte match; not linked into Game.exe.
//
// D2VidTst.exe is the "Diablo II Video Test" the installer and Game.exe run before the
// first start (Game.exe sets VidTestRequired in HKCU\...\VideoConfig and launches it).
// It checks the operating system and the DirectX version, then probes each DirectDraw,
// Direct3D and Glide device, rates each one (0 unusable, 1 usable, 2 recommended),
// writes the results under SOFTWARE\Blizzard Entertainment\Diablo II\VideoConfig in
// HKLM and HKCU, and lets the player pick the renderer the game starts with ("Render").
// Every address in this module is a 1.13d D2VidTst.exe address; offsets are 32-bit.
//
// The program links its own copy of D2Hell's Fault code and of ATL's CRegKey, imports
// Fog (10019, 10022, 10029 and the bit-mask tables) and Storm (252, 253, 266, 267, 269,
// 401, 403, 501). Here it links the tree's 1.14d Fog, Storm and D2Hell instead; every
// place where those differ from the 1.13 DLLs is noted in D2VideoTestImports.h.
//
// Open questions:
// - The globals at 0041a554, 0041a560, 0041a564, 0041a570, 00417538 and the byte at
//   00418544 are written by WinMain and read by nothing in the program. Their names
//   say only that.
// - 0041ba68 is read by Direct3DDetect and written by nothing, so Direct3DDetect can
//   never return 2. Kept as it is.

#pragma once

#include <cstdint>
#include "Source/D2Headers/d2_platform.h"
#include "Source/D2VideoTest/DirectX.h"

namespace D2VideoTest {

#pragma pack(push, 1)

// One display mode a device passed with: which of the program's modes it is (a bit
// from Fog's gadwBitMasks), and the mode itself.
struct D2VideoModeStrc {
    uint32_t dwModeFlags;           // 0x00
    uint32_t dwBitsPerPixel;        // 0x04
    uint32_t dwWidth;               // 0x08
    uint32_t dwHeight;              // 0x0C
    uint32_t dwRefreshRate;         // 0x10
};
static_assert(sizeof(D2VideoModeStrc) == 0x14, "a mode record is 0x14 bytes");

constexpr int D2VT_MAX_DISPLAY_MODES = 0x20;
constexpr int D2VT_MAX_DEVICES_PER_API = 2;

// A DirectDraw device under test. 1.13d D2VidTst: 0041a580 (two of them)
struct D2DDrawDeviceSlotStrc {
    uint32_t dwFlags;               // 0x000 mask 0 primary (no GUID), 1 32-bit cutscenes, 2 24-bit cutscenes, 3 gamma, 4 gamma calibration
    GUID guid;                      // 0x004
    char szName[0x100];             // 0x014
    uint32_t dwVideoMemTotal;       // 0x114
    uint32_t dwVideoMemFree;        // 0x118
    D2VideoModeStrc aModes[D2VT_MAX_DISPLAY_MODES]; // 0x11C
    int32_t nModeCount;             // 0x39C
};
static_assert(sizeof(D2DDrawDeviceSlotStrc) == 0x3A0, "a DirectDraw slot is 0x3a0 bytes");

// A Direct3D device under test. 1.13d D2VidTst: 0041b270 (two of them)
struct D2D3DDeviceSlotStrc {
    uint32_t dwFlags;               // 0x000 mask 0 primary, 1 AGP texturing, 2 square textures, 3 mipmapping, 4 gamma, 5 calibration, 7/8 32/24-bit cutscenes, 9 1555 textures
    GUID guid;                      // 0x004
    uint32_t dwVendorId;            // 0x014
    uint32_t dwDeviceId;            // 0x018
    char szName[0x100];             // 0x01C
    uint32_t dwVideoMemTotal;       // 0x11C
    uint32_t dwVideoMemFree;        // 0x120
    uint32_t dwTextureMemTotal;     // 0x124
    uint32_t dwTextureMemFree;      // 0x128
    uint32_t dwLocalMemTotal;       // 0x12C
    uint32_t dwLocalMemFree;        // 0x130
    uint32_t dwAgpMemTotal;         // 0x134
    uint32_t dwAgpMemFree;          // 0x138
    D2VideoModeStrc aModes[D2VT_MAX_DISPLAY_MODES]; // 0x13C
    int32_t nModeCount;             // 0x3BC
};
static_assert(sizeof(D2D3DDeviceSlotStrc) == 0x3C0, "a Direct3D slot is 0x3c0 bytes");

// A tested device as the dialogs show it and the registry stores it: DirectDraw 0 and
// 1, Direct3D 0 and 1, Glide. 1.13d D2VidTst: 0041acc8 (five of them)
struct D2VideoDeviceStrc {
    uint32_t dwFlags;               // 0x000
    GUID guid;                      // 0x004
    uint32_t dwVendorId;            // 0x014
    uint32_t dwDeviceId;            // 0x018
    char szName[0x100];             // 0x01C
    int32_t nRecommend;             // 0x11C 0 failed, 1 usable, 2 recommended
};
static_assert(sizeof(D2VideoDeviceStrc) == 0x120, "a device record is 0x120 bytes");

#pragma pack(pop)

enum D2VideoDeviceIndex {
    D2VT_DEVICE_DDRAW0 = 0,
    D2VT_DEVICE_DDRAW1 = 1,
    D2VT_DEVICE_D3D0 = 2,
    D2VT_DEVICE_D3D1 = 3,
    D2VT_DEVICE_GLIDE = 4,
    D2VT_DEVICE_COUNT = 5,
};

// The "Render" value the final dialog stores: Game.exe's video mode.
enum D2VideoRender {
    D2VT_RENDER_DDRAW = 0,
    D2VT_RENDER_D3D = 1,
    D2VT_RENDER_GLIDE = 3,
};

enum D2VideoRecommend {
    D2VT_RECOMMEND_NONE = 0,
    D2VT_RECOMMEND_USABLE = 1,
    D2VT_RECOMMEND_YES = 2,
};

// The per-API test flags (TestDDraw, TestD3D, TestGLIDE): 1 while a test runs, 2 once
// it returned. A 1 left behind means the last run died inside that test.
enum D2VideoTestFlag {
    D2VT_TEST_NONE = 0,
    D2VT_TEST_RUNNING = 1,
    D2VT_TEST_DONE = 2,
};

// osDetect's verdict, read by the final dialog: 0 passed, 1 DirectX too old, 2 not
// reached (osDetect sets 2 on entry).
enum D2VideoOsState {
    D2VT_OS_PASSED = 0,
    D2VT_OS_OLD_DIRECTX = 1,
    D2VT_OS_UNTESTED = 2,
};

// Dialog and control identifiers (the .rc's).
enum {
    IDD_D2VT_INTRO = 101,
    IDD_D2VT_FINAL = 102,
    IDD_D2VT_RUNNING = 104,
    IDD_D2VT_CRASH = 105,

    IDC_D2VT_CONFIGURE_ONLY = 4,     // intro: the "change settings" button, hidden without a saved config
    IDC_D2VT_INTRO_TEXT = 1000,
    IDC_D2VT_FINAL_DDRAW0 = 1006,
    IDC_D2VT_FINAL_D3D0 = 1007,
    IDC_D2VT_FINAL_GLIDE = 1008,
    IDC_D2VT_FINAL_DDRAW1 = 1009,
    IDC_D2VT_FINAL_D3D1 = 1010,
    IDC_D2VT_FINAL_INFO = 1011,
    IDC_D2VT_FINAL_RECOMMEND = 1012,
    IDC_D2VT_RUNNING_TEXT = 1016,
    IDC_D2VT_CRASH_DDRAW = 1017,
    IDC_D2VT_CRASH_D3D = 1018,
    IDC_D2VT_CRASH_GLIDE = 1019,
    IDC_D2VT_CRASH_INFO = 1020,
    IDC_D2VT_HEADER = 1021,
};

// Sent by WinMain to close the running dialog.
constexpr UINT WM_D2VT_CLOSE_RUNNING = 0x4C9;

// ---- Globals (1.13d .data/.bss)
extern int32_t gnUnused_00417538;                                   // 1.13d D2VidTst: 00417538
extern int32_t gnD3DDevice1Recommend;                               // 1.13d D2VidTst: 0041753c
extern char gszProductText[0x1000];                                 // 1.13d D2VidTst: 00417540 (string 0x22)
extern int32_t gnOsDetectState;                                     // 1.13d D2VidTst: 00418540
extern uint8_t gbUnused_00418544;                                   // 1.13d D2VidTst: 00418544
extern char gszProductTextNT4[0x1000];                              // 1.13d D2VidTst: 00418548 (string 0x23)
extern char gszSupportText[0x1000];                                 // 1.13d D2VidTst: 00419548 (string 0x24)
extern int32_t gnD3DDevice0Recommend;                               // 1.13d D2VidTst: 0041a548
extern HINSTANCE ghInstance;                                        // 1.13d D2VidTst: 0041a54c
extern DWORD gdwTestGlide;                                          // 1.13d D2VidTst: 0041a550
extern uint8_t gbUnused_0041a554;                                   // 1.13d D2VidTst: 0041a554
extern int32_t gnDDrawDevice0Recommend;                             // 1.13d D2VidTst: 0041a558
extern int32_t gnGlideRecommend;                                    // 1.13d D2VidTst: 0041a55c
extern int32_t gnUnused_0041a560;                                   // 1.13d D2VidTst: 0041a560
extern uint8_t gbUnused_0041a564;                                   // 1.13d D2VidTst: 0041a564
extern DWORD gdwTestD3D;                                            // 1.13d D2VidTst: 0041a568
extern HWND ghRunningDialog;                                        // 1.13d D2VidTst: 0041a56c
extern uint8_t gbUnused_0041a570;                                   // 1.13d D2VidTst: 0041a570
extern DWORD gdwTestDDraw;                                          // 1.13d D2VidTst: 0041a574
extern int32_t gnDDrawDevice1Recommend;                             // 1.13d D2VidTst: 0041a578
extern D2VideoDeviceStrc gaVideoDevices[D2VT_DEVICE_COUNT];         // 1.13d D2VidTst: 0041acc8
extern WORD gwLanguageId;                                           // 1.13d D2VidTst: 0041ba78
extern UINT gnCodePage;                                             // 1.13d D2VidTst: 0041ba74

extern const char * const gpszVideoConfigKey;                       // 1.13d D2VidTst: 00416bf8
extern const char gszEnumerationClass[];                            // 1.13d D2VidTst: 00416bfc

// The language table: one entry per value of data\local\use (D2's language index).
struct D2VideoLanguageStrc {
    WORD wLanguageId;               // 0x00
    WORD wPad;                      // 0x02
    UINT nCodePage;                 // 0x04
};
constexpr int D2VT_LANGUAGE_COUNT = 13;
extern const D2VideoLanguageStrc gaLanguages[D2VT_LANGUAGE_COUNT];  // 1.13d D2VidTst: 00416c48

// ---- Direct3D.cpp
HRESULT __stdcall D3D_EnumTextureFormatsCallback(DirectX::DDPIXELFORMAT_ * pFormat, void * pContext);
void LogD3DError(HRESULT hResult, const char * szText);
HRESULT __stdcall D3D_EnumDisplayModeCallback(DirectX::DDSURFACEDESC2_ * pDesc, void * pContext);
BOOL __stdcall sEnumerateD3DDevices(GUID * pGuid, char * szDriverDescription, char * szDriverName, void * pContext);
int __stdcall Direct3DDetect(HINSTANCE hInstance);

// ---- Glide.cpp
int __stdcall GlideDetect(HINSTANCE hInstance);

// ---- Localize.cpp
HCURSOR LoadCursorWrapper(HINSTANCE hInstance, LPCSTR lpCursorName);
void * FindLocalizedResource(HMODULE hModule, LPCSTR lpType, LPCSTR lpName);
WORD SetLanguage(uint8_t nLanguage);
int LoadLocalizedString(HINSTANCE hInstance, UINT nId, LPSTR szBuffer, int nBufferMax);
INT_PTR LocalizedDialogBox(HINSTANCE hInstance, UINT nId, HWND hParent, DLGPROC pfnDialogProc);
HWND LocalizedCreateDialog(HINSTANCE hInstance, UINT nId, HWND hParent, DLGPROC pfnDialogProc);

// ---- DirectDraw.cpp
void LogDDrawError(HRESULT hResult, const char * szText);
HRESULT __stdcall DDraw_EnumDisplayModeCallback(DirectX::DDSURFACEDESC1 * pDesc, void * pContext);
BOOL __stdcall sEnumerateDDrawDevices(GUID * pGuid, char * szDriverDescription, char * szDriverName, void * pContext);
int __stdcall DDrawDetect(HINSTANCE hInstance);

// ---- D2VideoTest.cpp
void __stdcall UpdateRunningText(UINT nStringId);
INT_PTR __stdcall RunningDialogProc(HWND hDlg, UINT uMsg, WPARAM wParam, LPARAM lParam);
INT_PTR __stdcall CrashDialogProc(HWND hDlg, UINT uMsg, WPARAM wParam, LPARAM lParam);
DWORD __stdcall RunningDialogThread(void * pParameter);
BOOL LoadVideoConfig();
void SaveVideoDevice(int nDevice);
void __stdcall SaveRenderChoice(int nRender, int nDevice);
BOOL __stdcall osDetect(HINSTANCE hInstance);
INT_PTR __stdcall FinalDialogProc(HWND hDlg, UINT uMsg, WPARAM wParam, LPARAM lParam);
INT_PTR __stdcall IntroDialogProc(HWND hDlg, UINT uMsg, WPARAM wParam, LPARAM lParam);

} // namespace D2VideoTest
