// D2VideoTest Glide.cpp: the 3dfx Glide test.
// Reconstructed from the 1.13d D2VidTst.exe (Blizzard's D2VideoTest project); not part
// of the 1.14d byte match; not linked into Game.exe.
//
// GlideDetect loads glide3x.dll by name, resolves the nine Glide 3 entry points it uses
// by their decorated names, opens a 640x480 window on the first board and adds up the
// texture memory of every TMU. Under 3.5 MB the board fails; over 5 MB it is
// recommended, otherwise usable. The result goes to gaVideoDevices[4] as "3dfx Glide".
//
// Open questions:
// - When grSstWinOpen returns no context the board still "passes": the function goes
//   on to shut Glide down and rate the board on a texture total of 0, which makes it
//   usable (1). Kept as it is.
// - grTexMinAddress is called before grTexMaxAddress for each TMU; the order is the
//   1.13d one.

#include <cstring>

#include "Source/D2VideoTest/D2VideoTest.h"
#include "Source/D2VideoTest/D2VideoTestImports.h"

namespace D2VideoTest {

typedef void (__stdcall * pfnGrGlideInit)();
typedef void (__stdcall * pfnGrGlideShutdown)();
typedef int (__stdcall * pfnGrSstWinClose)(uint32_t hContext);
typedef uint32_t (__stdcall * pfnGrTexAddress)(int32_t nTmu);
typedef uint32_t (__stdcall * pfnGrSstWinOpen)(uint32_t hWnd, int32_t nResolution, int32_t nRefresh, int32_t nColorFormat, int32_t nOrigin, int32_t nColorBuffers, int32_t nAuxBuffers);
typedef const char * (__stdcall * pfnGrGetString)(uint32_t nName);
typedef uint32_t (__stdcall * pfnGrGet)(uint32_t nName, uint32_t nBytes, int32_t * pValues);
typedef void (__stdcall * pfnGrSstSelect)(int32_t nBoard);

// Glide 3 constants the test passes.
enum {
    GR_NUM_BOARDS = 0x0F,
    GR_NUM_TMU = 0x13,
    GR_HARDWARE = 0xA1,
    GR_RENDERER = 0xA2,
    GR_VENDOR = 0xA3,
    GR_VERSION = 0xA4,
    GR_RESOLUTION_640x480 = 7,
    GR_REFRESH_60Hz = 0,
    GR_COLORFORMAT_ABGR = 2,
    GR_ORIGIN_UPPER_LEFT = 0,
};

static int32_t gnGlideBoards = 0;                                   // 1.13d D2VidTst: 0041ba20
static uint32_t ghGlideContext = 0;                                 // 1.13d D2VidTst: 0041ba24
static BOOL gbGlideInitialized = FALSE;                             // 1.13d D2VidTst: 0041ba28
static BOOL gbGlideWindowOpen = FALSE;                              // 1.13d D2VidTst: 0041ba2c
static HWND ghGlideEnumWindow = nullptr;                            // 1.13d D2VidTst: 0041ba30
static pfnGrGlideShutdown gpfnGrGlideShutdown = nullptr;            // 1.13d D2VidTst: 0041ba34
static pfnGrSstWinClose gpfnGrSstWinClose = nullptr;                // 1.13d D2VidTst: 0041ba38
static pfnGrTexAddress gpfnGrTexMaxAddress = nullptr;               // 1.13d D2VidTst: 0041ba3c
static pfnGrTexAddress gpfnGrTexMinAddress = nullptr;               // 1.13d D2VidTst: 0041ba40
static pfnGrSstWinOpen gpfnGrSstWinOpen = nullptr;                  // 1.13d D2VidTst: 0041ba44
static pfnGrGetString gpfnGrGetString = nullptr;                    // 1.13d D2VidTst: 0041ba48
static pfnGrSstSelect gpfnGrSstSelect = nullptr;                    // 1.13d D2VidTst: 0041ba4c
static pfnGrGlideInit gpfnGrGlideInit = nullptr;                    // 1.13d D2VidTst: 0041ba50
static pfnGrGet gpfnGrGet = nullptr;                                // 1.13d D2VidTst: 0041ba54

static const char s_szGlideEnumeration[] = "Glide Enumeration";     // 1.13d D2VidTst: 00416cb0

static const float BYTES_TO_MB = 1.0f / 1048576.0f;                 // 1.13d D2VidTst: 00414dc0
static const float TWO_POW_32 = 4294967296.0f;                      // 1.13d D2VidTst: 00414dc4
static const float RECOMMENDED_TEXTURE_MEMORY = 5242880.0f;         // 1.13d D2VidTst: 00414db8 (5 MB)
static const float MIN_TEXTURE_MEMORY = 3670016.0f;                 // 1.13d D2VidTst: 00414dbc (3.5 MB)

// 1.13d D2VidTst: 0040a760
int __stdcall GlideDetect(HINSTANCE hInstance) {
    try {
        D2VT_TRACE("Detecting boards which support Glide...");
        HMODULE hGlide = LoadLibraryA("glide3x.dll");
        if (hGlide == nullptr) {
            D2VT_TRACE("Missing glide3x.dll.  Assuming no 3dfx boards present!");
            gnGlideRecommend = D2VT_RECOMMEND_NONE;
            gaVideoDevices[D2VT_DEVICE_GLIDE].nRecommend = D2VT_RECOMMEND_NONE;
            return 0;
        }
        BOOL bComplete = TRUE;
        gpfnGrGlideInit = (pfnGrGlideInit)GetProcAddress(hGlide, "_grGlideInit@0");
        bComplete = gpfnGrGlideInit != nullptr;
        gpfnGrGlideShutdown = (pfnGrGlideShutdown)GetProcAddress(hGlide, "_grGlideShutdown@0");
        bComplete = bComplete && gpfnGrGlideShutdown != nullptr;
        gpfnGrSstWinClose = (pfnGrSstWinClose)GetProcAddress(hGlide, "_grSstWinClose@4");
        bComplete = bComplete && gpfnGrSstWinClose != nullptr;
        gpfnGrTexMaxAddress = (pfnGrTexAddress)GetProcAddress(hGlide, "_grTexMaxAddress@4");
        bComplete = bComplete && gpfnGrTexMaxAddress != nullptr;
        gpfnGrTexMinAddress = (pfnGrTexAddress)GetProcAddress(hGlide, "_grTexMinAddress@4");
        bComplete = bComplete && gpfnGrTexMinAddress != nullptr;
        gpfnGrSstWinOpen = (pfnGrSstWinOpen)GetProcAddress(hGlide, "_grSstWinOpen@28");
        bComplete = bComplete && gpfnGrSstWinOpen != nullptr;
        gpfnGrGetString = (pfnGrGetString)GetProcAddress(hGlide, "_grGetString@4");
        bComplete = bComplete && gpfnGrGetString != nullptr;
        gpfnGrGet = (pfnGrGet)GetProcAddress(hGlide, "_grGet@12");
        bComplete = bComplete && gpfnGrGet != nullptr;
        gpfnGrSstSelect = (pfnGrSstSelect)GetProcAddress(hGlide, "_grSstSelect@4");
        bComplete = bComplete && gpfnGrSstSelect != nullptr;
        if (!bComplete) {
            D2VT_TRACE("Missing or incomplete glide3x.dll.  Assuming no 3dfx boards present!");
            gnGlideRecommend = D2VT_RECOMMEND_NONE;
            gaVideoDevices[D2VT_DEVICE_GLIDE].nRecommend = D2VT_RECOMMEND_NONE;
            return 0;
        }

        gpfnGrGet(GR_NUM_BOARDS, sizeof(gnGlideBoards), &gnGlideBoards);
        if (gnGlideBoards <= 0) {
            gnGlideRecommend = D2VT_RECOMMEND_NONE;
            gaVideoDevices[D2VT_DEVICE_GLIDE].nRecommend = D2VT_RECOMMEND_NONE;
            return 0;
        }

        uint32_t dwTextureMemory = 0;
        gpfnGrGlideInit();
        gbGlideInitialized = TRUE;
        gpfnGrSstSelect(0);
        D2VT_TRACE("\tHardware: %s", gpfnGrGetString(GR_HARDWARE));
        D2VT_TRACE("\tVendor: %s", gpfnGrGetString(GR_VENDOR));
        D2VT_TRACE("\tRenderer: %s", gpfnGrGetString(GR_RENDERER));
        D2VT_TRACE("\tVersion: %s", gpfnGrGetString(GR_VERSION));
        SetLastError(0);
        ghGlideEnumWindow = CreateWindowExA(WS_EX_APPWINDOW, gszEnumerationClass, s_szGlideEnumeration, WS_POPUP,
                                            0, 0, 640, 480, nullptr, nullptr, hInstance, nullptr);
        if (ghGlideEnumWindow == nullptr) {
            goto cleanup;
        }
        ghGlideContext = gpfnGrSstWinOpen((uint32_t)(uintptr_t)ghGlideEnumWindow, GR_RESOLUTION_640x480, GR_REFRESH_60Hz,
                                          GR_COLORFORMAT_ABGR, GR_ORIGIN_UPPER_LEFT, 2, 0);
        if (ghGlideContext != 0) {
            gbGlideWindowOpen = TRUE;
            int32_t nTmus;
            gpfnGrGet(GR_NUM_TMU, sizeof(nTmus), &nTmus);
            D2VT_TRACE("\tTMU Count= %d", nTmus);
            if (nTmus < 1) {
                goto cleanup;
            }
            for (int32_t nTmu = 0; nTmu < nTmus; nTmu++) {
                uint32_t dwMin = gpfnGrTexMinAddress(nTmu);
                uint32_t dwMax = gpfnGrTexMaxAddress(nTmu);
                dwTextureMemory += dwMax - dwMin;
            }
            float fTextureMemory = (float)(int32_t)dwTextureMemory;
            if ((int32_t)dwTextureMemory < 0) {
                fTextureMemory += TWO_POW_32;
            }
            D2VT_TRACE("\tTotal Texture Memory= %3.2f", (double)(fTextureMemory * BYTES_TO_MB));
            if (fTextureMemory < MIN_TEXTURE_MEMORY) {
                D2VT_TRACE("\t\tDoesn't have enough video memory (3.5 MB) to adequately run Diablo II!\n");
                goto cleanup;
            }
            if (gpfnGrSstWinClose(ghGlideContext) != 1) {
                D2VT_TRACE("grSstWinClose failed, context= %d", ghGlideContext);
            }
            gbGlideWindowOpen = FALSE;
        }
        gpfnGrGlideShutdown();
        gbGlideInitialized = FALSE;
        D2VT_TRACE("\tPassed requirements for Diablo II.");
        if (ghGlideEnumWindow) {
            DestroyWindow(ghGlideEnumWindow);
            D2VT_TRACE("Destroyed Glide window.");
        }
        strcpy(gaVideoDevices[D2VT_DEVICE_GLIDE].szName, "3dfx Glide");
        float fTextureMemory = (float)(int32_t)dwTextureMemory;
        if ((int32_t)dwTextureMemory < 0) {
            fTextureMemory += TWO_POW_32;
        }
        if (fTextureMemory > RECOMMENDED_TEXTURE_MEMORY) {
            D2VT_TRACE(" Glide: Sufficient Texture memory, recommended. ");
            gaVideoDevices[D2VT_DEVICE_GLIDE].nRecommend = D2VT_RECOMMEND_YES;
            gnGlideRecommend = D2VT_RECOMMEND_YES;
            return D2VT_RECOMMEND_YES;
        }
        D2VT_TRACE(" Glide: InSufficient Texture memory, enabled. ");
        gaVideoDevices[D2VT_DEVICE_GLIDE].nRecommend = D2VT_RECOMMEND_USABLE;
        gnGlideRecommend = D2VT_RECOMMEND_USABLE;
        return D2VT_RECOMMEND_USABLE;
    } catch (...) {
        D2VT_TRACE(" ** Caught a failure in GlideDetect ** ");
        gnGlideRecommend = D2VT_RECOMMEND_NONE;
        gaVideoDevices[D2VT_DEVICE_GLIDE].nRecommend = D2VT_RECOMMEND_NONE;
    }

cleanup:
    try {
        if (gbGlideWindowOpen) {
            if (gpfnGrSstWinClose(ghGlideContext) != 1) {
                D2VT_TRACE("grSstWinClose failed, context= %d", ghGlideContext);
            }
            gbGlideWindowOpen = FALSE;
        }
        if (gbGlideInitialized) {
            gpfnGrGlideShutdown();
            gbGlideInitialized = FALSE;
        }
        if (ghGlideEnumWindow) {
            DestroyWindow(ghGlideEnumWindow);
            D2VT_TRACE("Destroyed bad Glide window.");
        }
    } catch (...) {
        D2VT_TRACE(" ** Couldn't clean up GlideDetect ** ");
        gnGlideRecommend = D2VT_RECOMMEND_NONE;
        gaVideoDevices[D2VT_DEVICE_GLIDE].nRecommend = D2VT_RECOMMEND_NONE;
    }
    return 0;
}

} // namespace D2VideoTest
