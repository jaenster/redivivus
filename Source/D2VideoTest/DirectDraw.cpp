// D2VideoTest DirectDraw.cpp: the DirectDraw (2D) test, on the DirectX 3 interface.
// Reconstructed from the 1.13d D2VidTst.exe (Blizzard's D2VideoTest project); not part
// of the 1.14d byte match; not linked into Game.exe.
//
// DDrawDetect opens a hidden 640x480 window and enumerates the DirectDraw drivers;
// sEnumerateDDrawDevices needs the two 8-bit modes the game draws in (640x480 for the
// game screens, 800x600 for the UI) and a 16-, 24- or 32-bit 640x480 mode for the
// cutscenes, each with a page-flipped primary surface. The first two drivers that
// pass are copied into gaVideoDevices[0] and [1], always rated 2. On Windows NT 4 the
// test stays on DirectX 3 and does not ask for the IDirectDraw4 device identifier.
//
// Open questions:
// - The cleanup releases a surface pointer (local [ebp-0x2c]) that nothing in the
//   function ever sets; it is kept as an always-null local.
// - DDraw_EnumDisplayModeCallback forgets the back buffer without releasing it, as the
//   Direct3D one does.

#include <cstdio>
#include <cstring>

#include "Source/D2VideoTest/D2VideoTest.h"
#include "Source/D2VideoTest/D2VideoTestImports.h"

namespace D2VideoTest {

using namespace DirectX;

static BOOL gbDDrawDirectX3Only = FALSE;                            // 1.13d D2VidTst: 0041ba08
static IDirectDrawV1 * gpDDrawDirectDraw = nullptr;                 // 1.13d D2VidTst: 0041ba0c
static IDirectDrawV4 * gpDDrawDirectDraw4 = nullptr;                // 1.13d D2VidTst: 0041ba10
static HWND ghDDrawEnumWindow = nullptr;                            // 1.13d D2VidTst: 0041ba14
static int32_t gnDDrawDeviceCount = 0;                              // 1.13d D2VidTst: 0041ba1c
static D2DDrawDeviceSlotStrc gaDDrawDeviceSlots[D2VT_MAX_DEVICES_PER_API]; // 1.13d D2VidTst: 0041a580

static const char s_szDirectDrawEnumeration[] = "DirectDraw Enumeration"; // 1.13d D2VidTst: 00416c30

// The two 8-bit modes the test needs: index 0 the game screens, 1 the UI screens.
static uint32_t s_anDDrawModeWidths[4] = { 640, 800, 0, 0 };        // 1.13d D2VidTst: 00416c10
static uint32_t s_anDDrawModeHeights[4] = { 480, 600, 0, 0 };       // 1.13d D2VidTst: 00416c20

static const float BYTES_TO_MB = 1.0f / 1048576.0f;                 // 1.13d D2VidTst: 00414dc0
static const float TWO_POW_32 = 4294967296.0f;                      // 1.13d D2VidTst: 00414dc4

static inline float UnsignedToFloat(uint32_t dwValue) {
    float fValue = (float)(int32_t)dwValue;
    if ((int32_t)dwValue < 0) {
        fValue += TWO_POW_32;
    }
    return fValue;
}

// Names a DirectDraw error and writes it to the log. 1.13d D2VidTst: 0040af00
void LogDDrawError(HRESULT hResult, const char * szText) {
    char szMessage[256];
    const char * szName;
    switch ((uint32_t)hResult) {
    case 0x00000000: szName = "DD_OK"; break;
        case 0x80004001: szName = "DDERR_UNSUPPORTED"; break;
        case 0x80004005: szName = "DDERR_GENERIC"; break;
        case 0x800401f0: szName = "DDERR_NOTINITIALIZED"; break;
        case 0x8007000e: szName = "DDERR_OUTOFMEMORY"; break;
        case 0x80070057: szName = "DDERR_INVALIDPARAMS"; break;
        case 0x88760005: szName = "DDERR_ALREADYINITIALIZED"; break;
        case 0x8876000a: szName = "DDERR_CANNOTATTACHSURFACE"; break;
        case 0x88760014: szName = "DDERR_CANNOTDETACHSURFACE"; break;
        case 0x88760028: szName = "DDERR_CURRENTLYNOTAVAIL"; break;
        case 0x88760037: szName = "DDERR_EXCEPTION"; break;
        case 0x8876005a: szName = "DDERR_HEIGHTALIGN"; break;
        case 0x8876005f: szName = "DDERR_INCOMPATIBLEPRIMARY"; break;
        case 0x88760064: szName = "DDERR_INVALIDCAPS"; break;
        case 0x8876006e: szName = "DDERR_INVALIDCLIPLIST"; break;
        case 0x88760078: szName = "DDERR_INVALIDMODE"; break;
        case 0x88760082: szName = "DDERR_INVALIDOBJECT"; break;
        case 0x88760091: szName = "DDERR_INVALIDPIXELFORMAT"; break;
        case 0x88760096: szName = "DDERR_INVALIDRECT"; break;
        case 0x887600a0: szName = "DDERR_LOCKEDSURFACES"; break;
        case 0x887600aa: szName = "DDERR_NO3D"; break;
        case 0x887600b4: szName = "DDERR_NOALPHAHW"; break;
        case 0x887600cd: szName = "DDERR_NOCLIPLIST"; break;
        case 0x887600d2: szName = "DDERR_NOCOLORCONVHW"; break;
        case 0x887600d4: szName = "DDERR_NOCOOPERATIVELEVELSET"; break;
        case 0x887600d7: szName = "DDERR_NOCOLORKEY"; break;
        case 0x887600dc: szName = "DDERR_NOCOLORKEYHW"; break;
        case 0x887600de: szName = "DDERR_NODIRECTDRAWSUPPORT"; break;
        case 0x887600e1: szName = "DDERR_NOEXCLUSIVEMODE"; break;
        case 0x887600e6: szName = "DDERR_NOFLIPHW"; break;
        case 0x887600f0: szName = "DDERR_NOGDI"; break;
        case 0x887600fa: szName = "DDERR_NOMIRRORHW"; break;
        case 0x887600ff: szName = "DDERR_NOTFOUND"; break;
        case 0x88760104: szName = "DDERR_NOOVERLAYHW"; break;
        case 0x88760118: szName = "DDERR_NORASTEROPHW"; break;
        case 0x88760122: szName = "DDERR_NOROTATIONHW"; break;
        case 0x88760136: szName = "DDERR_NOSTRETCHHW"; break;
        case 0x8876013c: szName = "DDERR_NOT4BITCOLOR"; break;
        case 0x8876013d: szName = "DDERR_NOT4BITCOLORINDEX"; break;
        case 0x88760140: szName = "DDERR_NOT8BITCOLOR"; break;
        case 0x8876014a: szName = "DDERR_NOTEXTUREHW"; break;
        case 0x8876014f: szName = "DDERR_NOVSYNCHW"; break;
        case 0x88760154: szName = "DDERR_NOZBUFFERHW"; break;
        case 0x8876015e: szName = "DDERR_NOZOVERLAYHW"; break;
        case 0x88760168: szName = "DDERR_OUTOFCAPS"; break;
        case 0x8876017c: szName = "DDERR_OUTOFVIDEOMEMORY"; break;
        case 0x8876017e: szName = "DDERR_OVERLAYCANTCLIP"; break;
        case 0x88760180: szName = "DDERR_OVERLAYCOLORKEYONLYONEACTIVE"; break;
        case 0x88760183: szName = "DDERR_PALETTEBUSY"; break;
        case 0x88760190: szName = "DDERR_COLORKEYNOTSET"; break;
        case 0x8876019a: szName = "DDERR_SURFACEALREADYATTACHED"; break;
        case 0x887601a4: szName = "DDERR_SURFACEALREADYDEPENDENT"; break;
        case 0x887601ae: szName = "DDERR_SURFACEBUSY"; break;
        case 0x887601b3: szName = "DDERR_CANTLOCKSURFACE"; break;
        case 0x887601b8: szName = "DDERR_SURFACEISOBSCURED"; break;
        case 0x887601c2: szName = "DDERR_SURFACELOST"; break;
        case 0x887601cc: szName = "DDERR_SURFACENOTATTACHED"; break;
        case 0x887601d6: szName = "DDERR_TOOBIGHEIGHT"; break;
        case 0x887601e0: szName = "DDERR_TOOBIGSIZE"; break;
        case 0x887601ea: szName = "DDERR_TOOBIGWIDTH"; break;
        case 0x887601fe: szName = "DDERR_UNSUPPORTEDFORMAT"; break;
        case 0x88760208: szName = "DDERR_UNSUPPORTEDMASK"; break;
        case 0x88760219: szName = "DDERR_VERTICALBLANKINPROGRESS"; break;
        case 0x8876021c: szName = "DDERR_WASSTILLDRAWING"; break;
        case 0x88760230: szName = "DDERR_XALIGN"; break;
        case 0x88760231: szName = "DDERR_INVALIDDIRECTDRAWGUID"; break;
        case 0x88760232: szName = "DDERR_DIRECTDRAWALREADYCREATED"; break;
        case 0x88760233: szName = "DDERR_NODIRECTDRAWHW"; break;
        case 0x88760234: szName = "DDERR_PRIMARYSURFACEALREADYEXISTS"; break;
        case 0x88760235: szName = "DDERR_NOEMULATION"; break;
        case 0x88760236: szName = "DDERR_REGIONTOOSMALL"; break;
        case 0x88760237: szName = "DDERR_CLIPPERISUSINGHWND"; break;
        case 0x88760238: szName = "DDERR_NOCLIPPERATTACHED"; break;
        case 0x88760239: szName = "DDERR_NOHWND"; break;
        case 0x8876023a: szName = "DDERR_HWNDSUBCLASSED"; break;
        case 0x8876023b: szName = "DDERR_HWNDALREADYSET"; break;
        case 0x8876023c: szName = "DDERR_NOPALETTEATTACHED"; break;
        case 0x8876023d: szName = "DDERR_NOPALETTEHW"; break;
        case 0x8876023e: szName = "DDERR_BLTFASTCANTCLIP"; break;
        case 0x8876023f: szName = "DDERR_NOBLTHW"; break;
        case 0x88760240: szName = "DDERR_NODDROPSHW"; break;
        case 0x88760241: szName = "DDERR_OVERLAYNOTVISIBLE"; break;
        case 0x88760242: szName = "DDERR_NOOVERLAYDEST"; break;
        case 0x88760243: szName = "DDERR_INVALIDPOSITION"; break;
        case 0x88760244: szName = "DDERR_NOTAOVERLAYSURFACE"; break;
        case 0x88760245: szName = "DDERR_EXCLUSIVEMODEALREADYSET"; break;
        case 0x88760246: szName = "DDERR_NOTFLIPPABLE"; break;
        case 0x88760247: szName = "DDERR_CANTDUPLICATE"; break;
        case 0x88760248: szName = "DDERR_NOTLOCKED"; break;
        case 0x88760249: szName = "DDERR_CANTCREATEDC"; break;
        case 0x8876024a: szName = "DDERR_NODC"; break;
        case 0x8876024b: szName = "DDERR_WRONGMODE"; break;
        case 0x8876024c: szName = "DDERR_IMPLICITLYCREATED"; break;
        case 0x8876024d: szName = "DDERR_NOTPALETTIZED"; break;
        case 0x8876024e: szName = "DDERR_UNSUPPORTEDMODE"; break;
        case 0x8876024f: szName = "DDERR_NOMIPMAPHW"; break;
        case 0x88760250: szName = "DDERR_INVALIDSURFACETYPE"; break;
        case 0x88760258: szName = "DDERR_NOOPTIMIZEHW"; break;
        case 0x88760259: szName = "DDERR_NOTLOADED"; break;
        case 0x8876026c: szName = "DDERR_DCALREADYCREATED"; break;
        case 0x88760276: szName = "DDERR_NONONLOCALVIDMEM"; break;
        case 0x88760280: szName = "DDERR_CANTPAGELOCK"; break;
        case 0x88760294: szName = "DDERR_CANTPAGEUNLOCK"; break;
        case 0x887602a8: szName = "DDERR_NOTPAGELOCKED"; break;
        case 0x887602b2: szName = "DDERR_MOREDATA"; break;
        case 0x887602b7: szName = "DDERR_VIDEONOTACTIVE"; break;
        case 0x887602bb: szName = "DDERR_DEVICEDOESNTOWNSURFACE"; break;
    default: szName = "< unknown >"; break;
    }
    sprintf(szMessage, "***** DirectDraw error: %s - %s (0x%x)", szText, szName, (unsigned)hResult);
    D2VT_TRACE(szMessage);
}

// Tries one display mode: the 8-bit 640x480 and 800x600 modes with a triple-, double-
// or single-buffered primary surface, the 32-, 24- and 16-bit 640x480 cutscene modes
// with a single one. A mode that works is added to the slot's list.
// 1.13d D2VidTst: 0040b870
HRESULT __stdcall DDraw_EnumDisplayModeCallback(DDSURFACEDESC1 * pDesc, void * pContext) {
    D2DDrawDeviceSlotStrc * pSlot = (D2DDrawDeviceSlotStrc *)pContext;
    IDirectDrawSurfaceAny * pPrimary = nullptr;
    IDirectDrawSurfaceAny * pBackBuffer = nullptr;
    uint32_t dwModeFlags;
    HRESULT hResult;

    if (pSlot == nullptr) {
        return 1;
    }
    if (pDesc == nullptr || pDesc->dwSize != sizeof(DDSURFACEDESC1)) {
        return 0;
    }
    if (pSlot->nModeCount >= D2VT_MAX_DISPLAY_MODES) {
        D2VT_TRACE("***** Exceeded Maximum Display Mode Count (%d >= %d)", pSlot->nModeCount, D2VT_MAX_DISPLAY_MODES);
        return 0;
    }

    uint32_t nBpp = pDesc->ddpfPixelFormat.dwRGBBitCount;
    if (nBpp == 32 && pDesc->dwWidth == 640 && pDesc->dwHeight == 480) {
        dwModeFlags = Fog::BitBuffer::gadwBitMasks[0];
    } else if (nBpp == 24 && pDesc->dwWidth == 640 && pDesc->dwHeight == 480) {
        dwModeFlags = Fog::BitBuffer::gadwBitMasks[1];
    } else if (nBpp == 16 && pDesc->dwWidth == 640 && pDesc->dwHeight == 480) {
        dwModeFlags = Fog::BitBuffer::gadwBitMasks[2];
    } else {
        if (nBpp != 8) {
            return 1;
        }
        if (pDesc->dwWidth == s_anDDrawModeWidths[0] && pDesc->dwHeight == s_anDDrawModeHeights[0]) {
            dwModeFlags = Fog::BitBuffer::gadwBitMasks[4];
        } else {
            if (nBpp != 8 || pDesc->dwWidth != s_anDDrawModeWidths[1] || pDesc->dwHeight != s_anDDrawModeHeights[1]) {
                return 1;
            }
            dwModeFlags = Fog::BitBuffer::gadwBitMasks[3];
        }
    }

    hResult = gpDDrawDirectDraw->SetCooperativeLevel(ghDDrawEnumWindow, DDSCL_EXCLUSIVE | DDSCL_FULLSCREEN);
    if (hResult != 0 && hResult != DDERR_EXCLUSIVEMODEALREADYSET_) {
        LogDDrawError(hResult, "SetCooperativeLevel (mode enumeration) failed!");
        goto cleanup;
    }
    hResult = gpDDrawDirectDraw->SetDisplayMode(pDesc->dwWidth, pDesc->dwHeight, nBpp);
    if (hResult != 0) {
        LogDDrawError(hResult, "SetDisplayMode (mode enumeration) failed!");
        goto cleanup;
    }
    if (!(Fog::BitBuffer::gadwBitMasks[3] & dwModeFlags) && !(Fog::BitBuffer::gadwBitMasks[4] & dwModeFlags)) {
        DDSURFACEDESC1 sDesc;
        sDesc.dwSize = sizeof(sDesc);
        memset(&sDesc.dwFlags, 0, sizeof(sDesc) - sizeof(sDesc.dwSize));
        sDesc.dwFlags = DDSD_CAPS;
        sDesc.ddsCaps.dwCaps = DDSCAPS_PRIMARYSURFACE | DDSCAPS_VIDEOMEMORY;
        hResult = gpDDrawDirectDraw->CreateSurface(&sDesc, &pPrimary, nullptr);
        if (hResult != 0) {
            LogDDrawError(hResult, "Failed to create primary surface for cutscenes");
            goto cleanup;
        }
    } else {
        DDSURFACEDESC1 sDesc;
        memset(&sDesc, 0, sizeof(sDesc));
        sDesc.dwSize = sizeof(sDesc);
        sDesc.dwFlags = DDSD_CAPS | DDSD_BACKBUFFERCOUNT;
        sDesc.ddsCaps.dwCaps = DDSCAPS_PRIMARYSURFACE | DDSCAPS_FLIP | DDSCAPS_COMPLEX | DDSCAPS_VIDEOMEMORY;
        sDesc.dwBackBufferCount = 2;
        if (gpDDrawDirectDraw->CreateSurface(&sDesc, &pPrimary, nullptr) != 0) {
            D2VT_TRACE("Failed to open window for triple buffering.  Trying double buffered...");
            memset(&sDesc, 0, sizeof(sDesc));
            sDesc.ddsCaps.dwCaps = DDSCAPS_PRIMARYSURFACE | DDSCAPS_FLIP | DDSCAPS_COMPLEX | DDSCAPS_VIDEOMEMORY;
            sDesc.dwSize = sizeof(sDesc);
            sDesc.dwFlags = DDSD_CAPS | DDSD_BACKBUFFERCOUNT;
            sDesc.dwBackBufferCount = 1;
            if (gpDDrawDirectDraw->CreateSurface(&sDesc, &pPrimary, nullptr) != 0) {
                D2VT_TRACE("Failed to open window for double buffering.  Trying single buffered...");
                memset(&sDesc, 0, sizeof(sDesc));
                sDesc.dwSize = sizeof(sDesc);
                sDesc.dwFlags = DDSD_CAPS;
                sDesc.ddsCaps.dwCaps = DDSCAPS_PRIMARYSURFACE | DDSCAPS_VIDEOMEMORY;
                hResult = gpDDrawDirectDraw->CreateSurface(&sDesc, &pPrimary, nullptr);
                if (hResult != 0) {
                    LogDDrawError(hResult, "CreateSurface (primary single buffered) failed!");
                    goto cleanup;
                }
                goto record;
            }
        }
        DDSCAPS1 sCaps;
        sCaps.dwCaps = DDSCAPS_BACKBUFFER;
        hResult = pPrimary->GetAttachedSurface(&sCaps, &pBackBuffer);
        if (hResult != 0) {
            LogDDrawError(hResult, "Failed to get back buffer (mode enumeration)!");
            goto cleanup;
        }
    }

record:
    {
        D2VideoModeStrc * pMode = &pSlot->aModes[pSlot->nModeCount];
        pMode->dwModeFlags = dwModeFlags;
        pMode->dwWidth = pDesc->dwWidth;
        pMode->dwHeight = pDesc->dwHeight;
        pMode->dwBitsPerPixel = nBpp;
        pMode->dwRefreshRate = pDesc->dwRefreshRate;
        pSlot->nModeCount++;
    }

cleanup:
    if (pBackBuffer) {
        pBackBuffer = nullptr;
    }
    if (pPrimary) {
        pPrimary->Release();
    }
    return 1;
}

// One DirectDraw driver through the 2D requirements. DirectDrawEnumerateA's callback;
// always continues the enumeration. 1.13d D2VidTst: 0040bc00
BOOL __stdcall sEnumerateDDrawDevices(GUID * pGuid, char * szDriverDescription, char * szDriverName, void * pContext) {
    (void)szDriverDescription;
    (void)pContext;
    DDCAPS_ sDDCaps;
    sDDCaps.dwSize = sizeof(sDDCaps);
    memset((uint8_t *)&sDDCaps + sizeof(sDDCaps.dwSize), 0, sizeof(sDDCaps) - sizeof(sDDCaps.dwSize));
    IDirectDrawSurfaceAny * pUnusedSurface = nullptr;
    gpDDrawDirectDraw = nullptr;
    gpDDrawDirectDraw4 = nullptr;
    try {
        if (gnDDrawDeviceCount >= D2VT_MAX_DEVICES_PER_API) {
            D2VT_TRACE("***** Exceeded Maximum Display Count (%d >= %d)", gnDDrawDeviceCount, D2VT_MAX_DEVICES_PER_API);
            return 0;
        }
        D2DDrawDeviceSlotStrc * pSlot = &gaDDrawDeviceSlots[gnDDrawDeviceCount];
        memset(pSlot, 0, sizeof(*pSlot));
        if (pGuid == nullptr) {
            pSlot->dwFlags |= Fog::BitBuffer::gadwBitMasks[0];
        } else {
            pSlot->dwFlags &= Fog::BitBuffer::gadwInvBitMasks[0];
            pSlot->guid = *pGuid;
        }

        HRESULT hResult = DirectDrawCreate(pGuid, reinterpret_cast<struct IDirectDraw1 **>(&gpDDrawDirectDraw), nullptr);
        if (hResult != 0) {
            LogDDrawError(hResult, "Enumeration DirectDrawCreate failed");
            goto cleanup;
        }
        if (!gbDDrawDirectX3Only) {
            hResult = gpDDrawDirectDraw->QueryInterface(&IID_IDirectDraw4_, (void **)&gpDDrawDirectDraw4);
            if (hResult != 0) {
                LogDDrawError(hResult, "Enumeration failed to get DirectDraw4 interface");
                goto cleanup;
            }
            DDDEVICEIDENTIFIER_ sIdentifier;
            hResult = gpDDrawDirectDraw4->GetDeviceIdentifier(&sIdentifier, 0);
            strncpy(pSlot->szName, hResult == 0 ? sIdentifier.szDescription : szDriverName, sizeof(pSlot->szName));
            D2VT_TRACE("\tChecking capabilities of %s...", pSlot->szName);
        } else {
            strncpy(pSlot->szName, szDriverName, sizeof(pSlot->szName));
            D2VT_TRACE("\tChecking capabilities of %s...", pSlot->szName);
        }

        hResult = gpDDrawDirectDraw->SetCooperativeLevel(ghDDrawEnumWindow, DDSCL_EXCLUSIVE | DDSCL_FULLSCREEN);
        if (hResult != 0) {
            LogDDrawError(hResult, "SetCooperativeLevel failed");
            goto cleanup;
        }
        hResult = gpDDrawDirectDraw->EnumDisplayModes(0, nullptr, pSlot, DDraw_EnumDisplayModeCallback);
        if (hResult != 0) {
            LogDDrawError(hResult, "EnumDisplayModes");
            goto cleanup;
        }

        int nModes = pSlot->nModeCount;
        if (nModes == 0) {
            D2VT_TRACE("\t\tCouldn't find any valid display modes.");
            goto cleanup;
        }
        {
            BOOL b32Bit = FALSE;
            BOOL b24Bit = FALSE;
            BOOL b16Bit = FALSE;
            BOOL bUIMode = FALSE;
            BOOL bGameMode = FALSE;
            BOOL bInvalid = FALSE;
            for (int i = 0; i < nModes; i++) {
                uint32_t dwModeFlags = pSlot->aModes[i].dwModeFlags;
                if (Fog::BitBuffer::gadwBitMasks[0] & dwModeFlags) {
                    b32Bit = TRUE;
                }
                if (Fog::BitBuffer::gadwBitMasks[1] & dwModeFlags) {
                    b24Bit = TRUE;
                }
                if (Fog::BitBuffer::gadwBitMasks[2] & dwModeFlags) {
                    b16Bit = TRUE;
                }
                if (Fog::BitBuffer::gadwBitMasks[3] & dwModeFlags) {
                    bUIMode = TRUE;
                }
                if (Fog::BitBuffer::gadwBitMasks[4] & dwModeFlags) {
                    bGameMode = TRUE;
                }
            }
            if (b32Bit) {
                D2VT_TRACE("\t\tSupports 32 bit cutscenes.");
                pSlot->dwFlags |= Fog::BitBuffer::gadwBitMasks[1];
            } else if (b24Bit) {
                D2VT_TRACE("\t\tSupports 24 bit cutscenes.");
                pSlot->dwFlags |= Fog::BitBuffer::gadwBitMasks[2];
            } else if (!b16Bit) {
                D2VT_TRACE("\t\tCouldn't find valid display mode for cutscenes.");
                bInvalid = TRUE;
            }
            if (!bUIMode) {
                D2VT_TRACE("\t\tCouldn't find valid display mode for user interface screens.");
                bInvalid = TRUE;
            }
            if (!bGameMode) {
                D2VT_TRACE("\t\tCouldn't find valid display mode for game screens.");
                bInvalid = TRUE;
            }
            if (bInvalid) {
                goto cleanup;
            }
        }

        hResult = gpDDrawDirectDraw->GetCaps(&sDDCaps, nullptr);
        if (hResult != 0) {
            LogDDrawError(hResult, "Failed to get DD Caps");
            goto cleanup;
        }
        if (!gbDDrawDirectX3Only) {
            // Literal bits 3 and 4 here, not gadwBitMasks.
            if (sDDCaps.dwCaps2 & DDCAPS2_PRIMARYGAMMA) {
                pSlot->dwFlags |= 8;
            }
            if (sDDCaps.dwCaps2 & DDCAPS2_CANCALIBRATEGAMMA) {
                pSlot->dwFlags |= 0x10;
            }
        }
        pSlot->dwVideoMemTotal = sDDCaps.dwVidMemTotal;
        pSlot->dwVideoMemFree = sDDCaps.dwVidMemFree;
        D2VT_TRACE("\t\tVideo Memory Total= %2.3f MB, Free= %2.3f MB",
                   (double)(UnsignedToFloat(pSlot->dwVideoMemTotal) * BYTES_TO_MB),
                   (double)(UnsignedToFloat(pSlot->dwVideoMemFree) * BYTES_TO_MB));

        D2VideoDeviceStrc * pEntry = nullptr;
        if (gnDDrawDeviceCount == 0) {
            pEntry = &gaVideoDevices[D2VT_DEVICE_DDRAW0];
        } else if (gnDDrawDeviceCount == 1) {
            pEntry = &gaVideoDevices[D2VT_DEVICE_DDRAW1];
        }
        if (pEntry != nullptr) {
            pEntry->dwFlags = pSlot->dwFlags;
            pEntry->guid = pSlot->guid;
            strcpy(pEntry->szName, pSlot->szName);
            pEntry->nRecommend = D2VT_RECOMMEND_YES;
            if (gnDDrawDeviceCount == 0) {
                gnDDrawDevice0Recommend = D2VT_RECOMMEND_YES;
            } else {
                gnDDrawDevice1Recommend = D2VT_RECOMMEND_YES;
            }
        }
        gnDDrawDeviceCount++;
        D2VT_TRACE("\t\tPassed requirements for Diablo II.");
    } catch (...) {
        D2VT_TRACE(" ** Caught a failure in sEnumerateDDrawDevices ** ");
        if (gnDDrawDeviceCount == 0) {
            gaVideoDevices[D2VT_DEVICE_DDRAW0].nRecommend = D2VT_RECOMMEND_NONE;
        } else if (gnDDrawDeviceCount == 1) {
            gaVideoDevices[D2VT_DEVICE_DDRAW1].nRecommend = D2VT_RECOMMEND_NONE;
        }
    }

cleanup:
    try {
        if (pUnusedSurface) {
            pUnusedSurface->Release();
            pUnusedSurface = nullptr;
        }
        if (gpDDrawDirectDraw4) {
            gpDDrawDirectDraw4->Release();
            gpDDrawDirectDraw4 = nullptr;
        }
        if (gpDDrawDirectDraw) {
            gpDDrawDirectDraw->Release();
            gpDDrawDirectDraw = nullptr;
        }
    } catch (...) {
        D2VT_TRACE(" ** Couldn't clean up sEnumerateDDrawDevices ** ");
    }
    return 1;
}

// The DirectDraw test. On NT 4 it stays on the DirectX 3 interface.
// 1.13d D2VidTst: 0040c1a0
int __stdcall DDrawDetect(HINSTANCE hInstance) {
    try {
        D2SystemInfoStrc * pSystemInfo = Fog::Source::SFile::SFILE_GetGlobalPointer();
        if (pSystemInfo->eOSType == D2VT_FOG_OS_NT4) {
            gbDDrawDirectX3Only = TRUE;
            D2VT_TRACE("Restricted to DirectX 3 support.");
        } else if (gbDDrawDirectX3Only) {
            D2VT_TRACE("Restricted to DirectX 3 support.");
        }
        D2VT_TRACE("Detecting boards which support DirectDraw...");
        gnDDrawDeviceCount = 0;
        SetLastError(0);
        ghDDrawEnumWindow = CreateWindowExA(WS_EX_APPWINDOW, gszEnumerationClass, s_szDirectDrawEnumeration,
                                            WS_POPUP | WS_MINIMIZE, 0, 0, 640, 480, nullptr, nullptr, hInstance, nullptr);
        if (ghDDrawEnumWindow == nullptr) {
            D2VT_TRACE("***** Failed to create window for DirectDraw enumeration= %d", GetLastError());
            return 0;
        }
        HRESULT hResult = _Wrappers::DirectDrawEnumerateA(sEnumerateDDrawDevices, nullptr);
        if (hResult != 0) {
            LogDDrawError(hResult, "DirectDrawEnumerate");
        }
    } catch (...) {
        D2VT_TRACE(" ** Caught a failure in DDrawDetect ** ");
    }

    try {
        if (ghDDrawEnumWindow) {
            DestroyWindow(ghDDrawEnumWindow);
            D2VT_TRACE("Destroyed DDraw window.");
        }
        if (gnDDrawDeviceCount == 0) {
            D2VT_TRACE("Found no valid DirectDraw devices to use!");
            return 0;
        }
    } catch (...) {
        D2VT_TRACE(" ** Couldn't clean up DDrawDetect ** ");
    }
    return 1;
}

} // namespace D2VideoTest
