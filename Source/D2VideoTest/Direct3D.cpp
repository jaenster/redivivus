// D2VideoTest Direct3D.cpp: the Direct3D test (DirectX 6, IDirectDraw4 and IDirect3D3).
// Reconstructed from the 1.13d D2VidTst.exe (Blizzard's D2VideoTest project); not part
// of the 1.14d byte match; not linked into Game.exe.
//
// Direct3DDetect opens a hidden 640x480 window and enumerates the DirectDraw drivers;
// sEnumerateD3DDevices takes each one through the game's requirements (a game and a
// UI display mode, hardware 3D, textures in video memory, triangles, non-square
// textures, 6 MB of free texture memory, the 1555 texture format) and copies the
// first two that pass into gaVideoDevices[2] and [3]. 1.14d Game.exe's D2Direct3D
// keeps a later fork of the same code (Direct3DCallBack, BootDirect3d in
// Source/D2Direct3D/Renderer/Direct3D.cpp), on IDirectDraw7 and without the vendor
// blacklist or the rating; the two are not shared.
//
// Open questions:
// - Direct3DDetect returns 2 only when dword 0041ba68 is at least 11 MB, and nothing in
//   the program writes 0041ba68, so it returns 1 on every machine that has a device.
//   WinMain ignores the return value; the rating that counts is the per-device one.
// - The mode callback releases the 3D device and the primary surface but only forgets
//   the back buffer (an attached surface, released with the primary). Kept.

#include <cstdio>
#include <cstring>

#include "Source/D2VideoTest/D2VideoTest.h"
#include "Source/D2VideoTest/D2VideoTestImports.h"

namespace D2VideoTest {

using namespace DirectX;

static IDirectDrawV4 * gpD3DDirectDraw4 = nullptr;                  // 1.13d D2VidTst: 0041ba58
static IDirect3DV3 * gpD3DDirect3D3 = nullptr;                      // 1.13d D2VidTst: 0041ba5c
static HWND ghD3DEnumWindow = nullptr;                              // 1.13d D2VidTst: 0041ba60
static int32_t gnD3DDeviceCount = 0;                                // 1.13d D2VidTst: 0041ba64
static uint32_t gdwD3DUnsetTextureMem = 0;                          // 1.13d D2VidTst: 0041ba68 (read, never written)
static D2D3DDeviceSlotStrc gaD3DDeviceSlots[D2VT_MAX_DEVICES_PER_API]; // 1.13d D2VidTst: 0041b270

static const char s_szDirect3DEnumeration[] = "Direct3D Enumeration"; // 1.13d D2VidTst: 00416d04

// The two 16-bit modes the test needs: index 0 the game screens, 1 the UI screens.
static uint32_t s_anD3DModeWidths[4] = { 640, 800, 0, 0 };          // 1.13d D2VidTst: 00416cc4
static uint32_t s_anD3DModeHeights[4] = { 480, 600, 0, 0 };         // 1.13d D2VidTst: 00416cd4

// The one texture format the game needs: 16-bit RGB with a 1-bit alpha (A1R5G5B5).
// dwSize and dwFourCC are not compared.
static const DDPIXELFORMAT_ s_pf1555 = { 0x20, 0x41, 0, 16, 0x7c00, 0x3e0, 0x1f, 0x8000 }; // 1.13d D2VidTst: 00416ce4

const GUID DirectX::IID_IDirect3DHALDevice_ = { 0x84e63de0, 0x46aa, 0x11cf, { 0x81, 0x6f, 0x00, 0x00, 0xc0, 0x20, 0x15, 0x6e } }; // 1.13d D2VidTst: 0041233c
const GUID DirectX::IID_IDirect3D3_ = { 0xbb223240, 0xe72b, 0x11d0, { 0xa9, 0xb4, 0x00, 0xaa, 0x00, 0xc0, 0x99, 0x3e } };         // 1.13d D2VidTst: 0041234c
const GUID DirectX::IID_IDirectDraw4_ = { 0x9c59509a, 0x39bd, 0x11d1, { 0x8c, 0x4a, 0x00, 0xc0, 0x4f, 0xd9, 0x30, 0xc5 } };       // 1.13d D2VidTst: 0041235c

static const float BYTES_TO_MB = 1.0f / 1048576.0f;                 // 1.13d D2VidTst: 00414dc0
static const float TWO_POW_32 = 4294967296.0f;                      // 1.13d D2VidTst: 00414dc4
static const float MIN_SYSTEM_MEMORY = 66060288.0f;                 // 1.13d D2VidTst: 00414dd4 (63 MB)
static const float MIN_LOCAL_TEXTURE_MEMORY = 11534336.0f;          // 1.13d D2VidTst: 00414dd8 (11 MB)

// The compiler's unsigned-to-float conversion, as every memory figure here is printed.
static inline float UnsignedToFloat(uint32_t dwValue) {
    float fValue = (float)(int32_t)dwValue;
    if ((int32_t)dwValue < 0) {
        fValue += TWO_POW_32;
    }
    return fValue;
}

// Sets mask 9 on the slot's flags when the format is the 1555 one.
// 1.13d D2VidTst: 00409240
HRESULT __stdcall D3D_EnumTextureFormatsCallback(DDPIXELFORMAT_ * pFormat, void * pContext) {
    uint32_t * pdwFlags = (uint32_t *)pContext;
    if (pdwFlags != nullptr
        && pFormat->dwFlags == s_pf1555.dwFlags
        && pFormat->dwRGBBitCount == s_pf1555.dwRGBBitCount
        && pFormat->dwRBitMask == s_pf1555.dwRBitMask
        && pFormat->dwGBitMask == s_pf1555.dwGBitMask
        && pFormat->dwBBitMask == s_pf1555.dwBBitMask
        && pFormat->dwRGBAlphaBitMask == s_pf1555.dwRGBAlphaBitMask) {
        *pdwFlags |= Fog::BitBuffer::gadwBitMasks[9];
    }
    return 1;
}

// Names a Direct3D error; anything that is not a negative Direct3D code goes to the
// DirectDraw table. 1.13d D2VidTst: 004092b0
void LogD3DError(HRESULT hResult, const char * szText) {
    char szMessage[256];
    const char * szName;
    if ((int32_t)hResult > 0) {
        LogDDrawError(hResult, szText);
        return;
    }
    if (hResult == 0) {
        szName = "D3D_OK";
    } else {
        switch ((uint32_t)hResult) {
        case 0x887602bc: szName = "D3DERR_BADMAJORVERSION"; break;
        case 0x887602bd: szName = "D3DERR_BADMINORVERSION"; break;
        case 0x887602c1: szName = "D3DERR_INVALID_DEVICE"; break;
        case 0x887602c2: szName = "D3DERR_INITFAILED"; break;
        case 0x887602c3: szName = "D3DERR_DEVICEAGGREGATED"; break;
        case 0x887602c6: szName = "D3DERR_EXECUTE_CREATE_FAILED"; break;
        case 0x887602c7: szName = "D3DERR_EXECUTE_DESTROY_FAILED"; break;
        case 0x887602c8: szName = "D3DERR_EXECUTE_LOCK_FAILED"; break;
        case 0x887602c9: szName = "D3DERR_EXECUTE_UNLOCK_FAILED"; break;
        case 0x887602ca: szName = "D3DERR_EXECUTE_LOCKED"; break;
        case 0x887602cb: szName = "D3DERR_EXECUTE_NOT_LOCKED"; break;
        case 0x887602cc: szName = "D3DERR_EXECUTE_FAILED"; break;
        case 0x887602cd: szName = "D3DERR_EXECUTE_CLIPPED_FAILED"; break;
        case 0x887602d0: szName = "D3DERR_TEXTURE_NO_SUPPORT"; break;
        case 0x887602d1: szName = "D3DERR_TEXTURE_CREATE_FAILED"; break;
        case 0x887602d2: szName = "D3DERR_TEXTURE_DESTROY_FAILED"; break;
        case 0x887602d3: szName = "D3DERR_TEXTURE_LOCK_FAILED"; break;
        case 0x887602d4: szName = "D3DERR_TEXTURE_UNLOCK_FAILED"; break;
        case 0x887602d5: szName = "D3DERR_TEXTURE_LOAD_FAILED"; break;
        case 0x887602d6: szName = "D3DERR_TEXTURE_SWAP_FAILED"; break;
        case 0x887602d7: szName = "D3DERR_TEXTURE_LOCKED"; break;
        case 0x887602d8: szName = "D3DERR_TEXTURE_NOT_LOCKED"; break;
        case 0x887602d9: szName = "D3DERR_TEXTURE_GETSURF_FAILED"; break;
        case 0x887602da: szName = "D3DERR_MATRIX_CREATE_FAILED"; break;
        case 0x887602db: szName = "D3DERR_MATRIX_DESTROY_FAILED"; break;
        case 0x887602dc: szName = "D3DERR_MATRIX_SETDATA_FAILED"; break;
        case 0x887602dd: szName = "D3DERR_MATRIX_GETDATA_FAILED"; break;
        case 0x887602de: szName = "D3DERR_SETVIEWPORTDATA_FAILED"; break;
        case 0x887602df: szName = "D3DERR_INVALIDCURRENTVIEWPORT"; break;
        case 0x887602e0: szName = "D3DERR_INVALIDPRIMITIVETYPE"; break;
        case 0x887602e1: szName = "D3DERR_INVALIDVERTEXTYPE"; break;
        case 0x887602e2: szName = "D3DERR_TEXTURE_BADSIZE"; break;
        case 0x887602e3: szName = "D3DERR_INVALIDRAMPTEXTURE"; break;
        case 0x887602e4: szName = "D3DERR_MATERIAL_CREATE_FAILED"; break;
        case 0x887602e5: szName = "D3DERR_MATERIAL_DESTROY_FAILED"; break;
        case 0x887602e6: szName = "D3DERR_MATERIAL_SETDATA_FAILED"; break;
        case 0x887602e7: szName = "D3DERR_MATERIAL_GETDATA_FAILED"; break;
        case 0x887602e8: szName = "D3DERR_INVALIDPALETTE"; break;
        case 0x887602e9: szName = "D3DERR_ZBUFF_NEEDS_SYSTEMMEMORY"; break;
        case 0x887602ea: szName = "D3DERR_ZBUFF_NEEDS_VIDEOMEMORY"; break;
        case 0x887602eb: szName = "D3DERR_SURFACENOTINVIDMEM"; break;
        case 0x887602ee: szName = "D3DERR_LIGHT_SET_FAILED"; break;
        case 0x887602ef: szName = "D3DERR_LIGHTHASVIEWPORT"; break;
        case 0x887602f0: szName = "D3DERR_LIGHTNOTINTHISVIEWPORT"; break;
        case 0x887602f8: szName = "D3DERR_SCENE_IN_SCENE"; break;
        case 0x887602f9: szName = "D3DERR_SCENE_NOT_IN_SCENE"; break;
        case 0x887602fa: szName = "D3DERR_SCENE_BEGIN_FAILED"; break;
        case 0x887602fb: szName = "D3DERR_SCENE_END_FAILED"; break;
        case 0x88760302: szName = "D3DERR_INBEGIN"; break;
        case 0x88760303: szName = "D3DERR_NOTINBEGIN"; break;
        case 0x88760304: szName = "D3DERR_NOVIEWPORTS"; break;
        case 0x88760305: szName = "D3DERR_VIEWPORTDATANOTSET"; break;
        case 0x88760306: szName = "D3DERR_VIEWPORTHASNODEVICE"; break;
        case 0x88760307: szName = "D3DERR_NOCURRENTVIEWPORT"; break;
        default:
            LogDDrawError(hResult, szText);
            return;
        }
    }
    sprintf(szMessage, "***** Direct3D error: %s - %s (0x%x)", szText, szName, (unsigned)hResult);
    D2VT_TRACE(szMessage);
}

// Tries one display mode: the 16-bit 640x480 and 800x600 modes with a back buffer and
// a hardware 3D device, the 32- and 24-bit 640x480 cutscene modes with a primary
// surface alone. A mode that works is added to the slot's list.
// 1.13d D2VidTst: 00409640
HRESULT __stdcall D3D_EnumDisplayModeCallback(DDSURFACEDESC2_ * pDesc, void * pContext) {
    D2D3DDeviceSlotStrc * pSlot = (D2D3DDeviceSlotStrc *)pContext;
    IDirectDrawSurfaceAny * pPrimary = nullptr;
    IDirectDrawSurfaceAny * pBackBuffer = nullptr;
    IDirect3DDeviceV3 * pDevice = nullptr;
    uint32_t dwModeFlags;
    HRESULT hResult;

    if (pSlot == nullptr) {
        return 1;
    }
    if (pDesc == nullptr || pDesc->dwSize != sizeof(DDSURFACEDESC2_)) {
        return 0;
    }
    if (pSlot->nModeCount >= D2VT_MAX_DISPLAY_MODES) {
        D2VT_TRACE("***** Exceeded Maximum Display Mode Count (%d >= %d)", pSlot->nModeCount, D2VT_MAX_DISPLAY_MODES);
        if (pDevice) {
            pDevice->Release();
            pDevice = nullptr;
        }
        if (pBackBuffer) {
            pBackBuffer = nullptr;
        }
        if (pPrimary) {
            pPrimary->Release();
        }
        return 0;
    }

    uint32_t nBpp = pDesc->ddpfPixelFormat.dwRGBBitCount;
    if (nBpp == 32 && pDesc->dwWidth == 640 && pDesc->dwHeight == 480) {
        dwModeFlags = Fog::BitBuffer::gadwBitMasks[2];
    } else if (nBpp == 24 && pDesc->dwWidth == 640 && pDesc->dwHeight == 480) {
        dwModeFlags = Fog::BitBuffer::gadwBitMasks[3];
    } else {
        if (nBpp != 16) {
            return 1;
        }
        if (pDesc->dwWidth == s_anD3DModeWidths[0] && pDesc->dwHeight == s_anD3DModeHeights[0]) {
            dwModeFlags = Fog::BitBuffer::gadwBitMasks[1];
        } else {
            if (pDesc->dwWidth != s_anD3DModeWidths[1]) {
                return 1;
            }
            if (pDesc->dwHeight != s_anD3DModeHeights[1]) {
                return 1;
            }
            dwModeFlags = Fog::BitBuffer::gadwBitMasks[0];
        }
    }

    hResult = gpD3DDirectDraw4->SetCooperativeLevel(ghD3DEnumWindow, DDSCL_EXCLUSIVE | DDSCL_FULLSCREEN);
    if (hResult != 0 && hResult != DDERR_EXCLUSIVEMODEALREADYSET_) {
        LogDDrawError(hResult, "SetCooperativeLevel (mode enumeration) failed!");
        goto cleanup;
    }
    hResult = gpD3DDirectDraw4->SetDisplayMode(pDesc->dwWidth, pDesc->dwHeight, nBpp, pDesc->dwRefreshRate, 0);
    if (hResult != 0) {
        LogDDrawError(hResult, "SetDisplayMode (mode enumeration) failed!");
        goto cleanup;
    }
    if (!(Fog::BitBuffer::gadwBitMasks[0] & dwModeFlags) && !(Fog::BitBuffer::gadwBitMasks[1] & dwModeFlags)) {
        DDSURFACEDESC2_ sDesc;
        sDesc.dwSize = sizeof(sDesc);
        memset(&sDesc.dwFlags, 0, sizeof(sDesc) - sizeof(sDesc.dwSize));
        sDesc.dwFlags = DDSD_CAPS;
        sDesc.ddsCaps.dwCaps = DDSCAPS_PRIMARYSURFACE | DDSCAPS_VIDEOMEMORY;
        hResult = gpD3DDirectDraw4->CreateSurface(&sDesc, &pPrimary, nullptr);
        if (hResult != 0) {
            LogDDrawError(hResult, "Failed to create primary surface for cutscenes");
            goto cleanup;
        }
    } else {
        DDSURFACEDESC2_ sDesc;
        sDesc.dwSize = sizeof(sDesc);
        memset(&sDesc.dwFlags, 0, sizeof(sDesc) - sizeof(sDesc.dwSize));
        sDesc.dwFlags = DDSD_CAPS | DDSD_BACKBUFFERCOUNT;
        sDesc.ddsCaps.dwCaps = DDSCAPS_PRIMARYSURFACE | DDSCAPS_FLIP | DDSCAPS_COMPLEX | DDSCAPS_3DDEVICE | DDSCAPS_VIDEOMEMORY;
        sDesc.dwBackBufferCount = 1;
        hResult = gpD3DDirectDraw4->CreateSurface(&sDesc, &pPrimary, nullptr);
        if (hResult != 0) {
            LogDDrawError(hResult, "CreateSurface (primary, mode enumeration) failed!");
            goto cleanup;
        }
        DDSCAPS2_ sCaps;
        sCaps.dwCaps2 = 0;
        sCaps.dwCaps3 = 0;
        sCaps.dwCaps4 = 0;
        sCaps.dwCaps = DDSCAPS_BACKBUFFER;
        hResult = pPrimary->GetAttachedSurface(&sCaps, &pBackBuffer);
        if (hResult != 0) {
            LogDDrawError(hResult, "GetAttachedSurface (mode enumeration) failed!");
            goto cleanup;
        }
        gpD3DDirect3D3->CreateDevice(&IID_IDirect3DHALDevice_, pBackBuffer, &pDevice, nullptr);
        if (pDevice == nullptr) {
            LogD3DError(0, "Create 3D HAL Device (mode enumeration) failed!");
            goto cleanup;
        }
    }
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
    if (pDevice) {
        pDevice->Release();
    }
    if (pPrimary) {
        pPrimary->Release();
    }
    return 1;
}

// One DirectDraw driver through the Direct3D requirements. DirectDrawEnumerateA's
// callback; always continues the enumeration.
// 1.13d D2VidTst: 00409960
BOOL __stdcall sEnumerateD3DDevices(GUID * pGuid, char * szDriverDescription, char * szDriverName, void * pContext) {
    (void)szDriverDescription;
    (void)pContext;
    IDirectDrawV1 * pDirectDraw1 = nullptr;
    DDCAPS_ sDDCaps;
    sDDCaps.dwSize = sizeof(sDDCaps);
    memset((uint8_t *)&sDDCaps + sizeof(sDDCaps.dwSize), 0, sizeof(sDDCaps) - sizeof(sDDCaps.dwSize));
    IDirectDrawSurfaceAny * pPrimary = nullptr;
    IDirectDrawSurfaceAny * pBackBuffer = nullptr;
    IDirect3DDeviceV3 * pDevice = nullptr;
    gpD3DDirectDraw4 = nullptr;
    gpD3DDirect3D3 = nullptr;
    try {
        D2SystemInfoStrc * pSystemInfo = Fog::Source::SFile::SFILE_GetGlobalPointer();
        if (gnD3DDeviceCount >= D2VT_MAX_DEVICES_PER_API) {
            D2VT_TRACE("***** Exceeded Maximum Display Count (%d >= %d)", gnD3DDeviceCount, D2VT_MAX_DEVICES_PER_API);
            return 0;
        }
        D2D3DDeviceSlotStrc * pSlot = &gaD3DDeviceSlots[gnD3DDeviceCount];
        memset(pSlot, 0, sizeof(*pSlot));
        if (pGuid == nullptr) {
            pSlot->dwFlags |= Fog::BitBuffer::gadwBitMasks[0];
        } else {
            pSlot->dwFlags &= Fog::BitBuffer::gadwInvBitMasks[0];
            pSlot->guid = *pGuid;
        }

        HRESULT hResult = DirectDrawCreate(pGuid, reinterpret_cast<struct IDirectDraw1 **>(&pDirectDraw1), nullptr);
        if (hResult != 0) {
            LogDDrawError(hResult, "Enumeration DirectDrawCreate failed");
            goto cleanup;
        }
        hResult = pDirectDraw1->QueryInterface(&IID_IDirectDraw4_, (void **)&gpD3DDirectDraw4);
        if (hResult != 0) {
            LogDDrawError(hResult, "Enumeration failed to get DirectDraw4 interface");
            goto cleanup;
        }
        pDirectDraw1->Release();
        pDirectDraw1 = nullptr;

        {
            DDDEVICEIDENTIFIER_ sIdentifier;
            hResult = gpD3DDirectDraw4->GetDeviceIdentifier(&sIdentifier, 0);
            if (hResult == 0) {
                szDriverName = sIdentifier.szDescription;
            }
            strncpy(pSlot->szName, szDriverName, sizeof(pSlot->szName));
            D2VT_TRACE("\tChecking capabilities of %s...", pSlot->szName);
            if (hResult == 0) {
                uint32_t dwVendor = sIdentifier.dwVendorId;
                uint32_t dwDevice = sIdentifier.dwDeviceId;
                if (dwVendor == 0x8086) {
                    if (dwDevice == 0x7800) {
                        D2VT_TRACE("\t\t%s is based on the Intel i740 chipset and has problems running Diablo II under Direct3D.", pSlot->szName);
                        goto cleanup;
                    }
                } else if (dwVendor == 0x1013) {
                    if (dwDevice == 0xd6) {
                        D2VT_TRACE("\t\t%s is based on the Cirrus Logic 546X chipset and has problems running Diablo II under Direct3D.", pSlot->szName);
                        goto cleanup;
                    }
                } else if (dwVendor == 0x1039) {
                    if (dwDevice == 0x6306) {
                        D2VT_TRACE("\t\t%s is based on the SiS 530 chipset and has problems running Diablo II under Direct3D.", pSlot->szName);
                        goto cleanup;
                    }
                } else if (dwVendor == 0x104c) {
                    if (dwDevice == 0x3d07) {
                        D2VT_TRACE("\t\t%s is based on the FireGL 1000 Pro chipset and has problems running Diablo II under Direct3D.", pSlot->szName);
                        goto cleanup;
                    }
                } else if ((dwVendor == 0x121a && (dwDevice == 1 || dwDevice == 2 || dwDevice == 3 || dwDevice == 5))
                           || (dwVendor == 0x1142 && dwDevice == 0x643d)
                           || (dwVendor == 0x10d9 && dwDevice == 0x8626)) {
                    D2VT_TRACE("\t\t%s is based on a 3Dfx chipset and has limited texturing capabilities under Direct3D.", pSlot->szName);
                    goto cleanup;
                } else if (dwVendor == 0x1002 && dwDevice == 0x4755) {
                    D2VT_TRACE("\t\t%s is based on the Ati Rage II+ chipset and has graphic corruption problems running Diablo II under Direct3D.", pSlot->szName);
                    goto cleanup;
                }
                pSlot->dwVendorId = dwVendor;
                pSlot->dwDeviceId = dwDevice;
                D2VT_TRACE("\t\tVendorID = 0x%08x, DeviceID = 0x%08x", pSlot->dwVendorId, pSlot->dwDeviceId);
            }
        }

        hResult = gpD3DDirectDraw4->QueryInterface(&IID_IDirect3D3_, (void **)&gpD3DDirect3D3);
        if (hResult != 0) {
            LogDDrawError(hResult, "Failed to get D3D interface");
            goto cleanup;
        }
        hResult = gpD3DDirectDraw4->SetCooperativeLevel(ghD3DEnumWindow, DDSCL_EXCLUSIVE | DDSCL_FULLSCREEN);
        if (hResult != 0) {
            LogDDrawError(hResult, "SetCooperativeLevel failed");
            goto cleanup;
        }
        hResult = gpD3DDirectDraw4->EnumDisplayModes(0, nullptr, pSlot, D3D_EnumDisplayModeCallback);
        if (hResult != 0) {
            LogDDrawError(hResult, "IDirectDraw_EnumDisplayModes");
            goto cleanup;
        }

        int nModes = pSlot->nModeCount;
        if (nModes == 0) {
            D2VT_TRACE("\t\tCouldn't find any valid display modes.");
            goto cleanup;
        }
        {
            BOOL bUIMode = FALSE;
            BOOL bGameMode = FALSE;
            BOOL b32Bit = FALSE;
            BOOL b24Bit = FALSE;
            BOOL bInvalid = FALSE;
            for (int i = 0; i < nModes; i++) {
                uint32_t dwModeFlags = pSlot->aModes[i].dwModeFlags;
                if (Fog::BitBuffer::gadwBitMasks[2] & dwModeFlags) {
                    b32Bit = TRUE;
                }
                if (Fog::BitBuffer::gadwBitMasks[3] & dwModeFlags) {
                    b24Bit = TRUE;
                }
                if (Fog::BitBuffer::gadwBitMasks[0] & dwModeFlags) {
                    bUIMode = TRUE;
                }
                if (Fog::BitBuffer::gadwBitMasks[1] & dwModeFlags) {
                    bGameMode = TRUE;
                }
            }
            if (b32Bit) {
                D2VT_TRACE("\t\tSupports 32 bit cutscenes.");
                pSlot->dwFlags |= Fog::BitBuffer::gadwBitMasks[7];
            }
            if (b24Bit) {
                D2VT_TRACE("\t\tSupports 24 bit cutscenes.");
                pSlot->dwFlags |= Fog::BitBuffer::gadwBitMasks[8];
            }
            if (!bUIMode) {
                D2VT_TRACE("\t\tCouldn't find valid display mode for user interface screens.");
                bInvalid = TRUE;
            }
            if (!bGameMode) {
                D2VT_TRACE("\t\tCouldn't find valid display mode for game screens.");
                bInvalid = TRUE;
                goto cleanup;
            }
            if (bInvalid) {
                goto cleanup;
            }
        }

        {
            D2VideoModeStrc * pMode = &pSlot->aModes[pSlot->nModeCount - 1];
            hResult = gpD3DDirectDraw4->SetDisplayMode(pMode->dwWidth, pMode->dwHeight, pMode->dwBitsPerPixel, pMode->dwRefreshRate, 0);
            if (hResult != 0) {
                LogDDrawError(hResult, "IDirectDraw4_SetDisplayMode");
                goto cleanup;
            }
        }
        {
            DDSURFACEDESC2_ sDesc;
            sDesc.dwSize = sizeof(sDesc);
            memset(&sDesc.dwFlags, 0, sizeof(sDesc) - sizeof(sDesc.dwSize));
            sDesc.dwFlags = DDSD_CAPS | DDSD_BACKBUFFERCOUNT;
            sDesc.ddsCaps.dwCaps = DDSCAPS_PRIMARYSURFACE | DDSCAPS_FLIP | DDSCAPS_COMPLEX | DDSCAPS_3DDEVICE | DDSCAPS_VIDEOMEMORY;
            sDesc.dwBackBufferCount = 1;
            hResult = gpD3DDirectDraw4->CreateSurface(&sDesc, &pPrimary, nullptr);
            if (hResult != 0) {
                LogDDrawError(hResult, "Failed to create primary surface");
                goto cleanup;
            }
        }
        {
            DDSCAPS2_ sCaps;
            sCaps.dwCaps2 = 0;
            sCaps.dwCaps3 = 0;
            sCaps.dwCaps4 = 0;
            sCaps.dwCaps = DDSCAPS_BACKBUFFER;
            hResult = pPrimary->GetAttachedSurface(&sCaps, &pBackBuffer);
            if (hResult != 0) {
                LogDDrawError(hResult, "Failed to get backbuffer surface");
                goto cleanup;
            }
        }
        hResult = gpD3DDirectDraw4->GetCaps(&sDDCaps, nullptr);
        if (hResult != 0) {
            LogDDrawError(hResult, "Failed to get DD4 Caps");
            goto cleanup;
        }
        if (!(sDDCaps.dwCaps & DDCAPS_3D)) {
            D2VT_TRACE("\t\tDoesn't appear to support 3D.");
            goto cleanup;
        }
        if (sDDCaps.dwCaps2 & DDCAPS2_PRIMARYGAMMA) {
            pSlot->dwFlags |= Fog::BitBuffer::gadwBitMasks[4];
        } else {
            D2VT_TRACE("\t\tDoesn't support gamma control.");
        }
        if (sDDCaps.dwCaps2 & DDCAPS2_CANCALIBRATEGAMMA) {
            pSlot->dwFlags |= Fog::BitBuffer::gadwBitMasks[5];
            D2VT_TRACE("\t\tSupports gamma calibration.");
        }

        gpD3DDirect3D3->CreateDevice(&IID_IDirect3DHALDevice_, pBackBuffer, &pDevice, nullptr);
        if (pDevice == nullptr) {
            D2VT_TRACE("\t\tDoesn't appear to have hardware 3D support");
            goto cleanup;
        }
        {
            D3DDEVICEDESC_ sHalDesc;
            D3DDEVICEDESC_ sHelDesc;
            sHalDesc.dwSize = sizeof(sHalDesc);
            sHelDesc.dwSize = sizeof(sHelDesc);
            hResult = pDevice->GetCaps(&sHalDesc, &sHelDesc);
            if (hResult != 0) {
                LogD3DError(hResult, "Failed to get D3D device caps");
                goto cleanup;
            }
            if (!(sHalDesc.dwDevCaps & D3DDEVCAPS_TEXTUREVIDEOMEMORY)) {
                D2VT_TRACE("\t\tDoesn't support textures in video memory!");
                goto cleanup;
            }
            if (sHalDesc.dwTriTextureCaps & D3DPTEXTURECAPS_NONPOW2CONDITIONAL) {
                D2VT_TRACE("\t\tSupports non-power of two textures.");
            }
            if (!(sHalDesc.dwFlags & D3DDD_TRICAPS)) {
                D2VT_TRACE("\t\tDoes not support triangles!");
                goto cleanup;
            }
            if (!(sHalDesc.dwTriTextureCaps & D3DPTEXTURECAPS_PERSPECTIVE)) {
                D2VT_TRACE("\t\tDoes not support perspective correct textures!");
            }
            if (sHalDesc.dwTriTextureCaps & D3DPTEXTURECAPS_SQUAREONLY) {
                D2VT_TRACE("\t\tRequires square textures!");
                pSlot->dwFlags |= Fog::BitBuffer::gadwBitMasks[2];
                goto cleanup;
            }
            if (sHalDesc.dwTriTextureFilterCaps & D3DPTFILTERCAPS_MIPLINEAR) {
                pSlot->dwFlags |= Fog::BitBuffer::gadwBitMasks[3];
            } else {
                D2VT_TRACE("\t\tDoesn't support mipmapping.");
            }

            pSlot->dwVideoMemTotal = sDDCaps.dwVidMemTotal;
            pSlot->dwVideoMemFree = sDDCaps.dwVidMemFree;
            D2VT_TRACE("\t\tVideo Memory Total= %2.3f MB, Free= %2.3f MB",
                       (double)(UnsignedToFloat(pSlot->dwVideoMemTotal) * BYTES_TO_MB),
                       (double)(UnsignedToFloat(pSlot->dwVideoMemFree) * BYTES_TO_MB));

            DDSCAPS2_ sMemCaps;
            sMemCaps.dwCaps2 = 0;
            sMemCaps.dwCaps3 = 0;
            sMemCaps.dwCaps4 = 0;
            sMemCaps.dwCaps = DDSCAPS_TEXTURE | DDSCAPS_VIDEOMEMORY;
            hResult = gpD3DDirectDraw4->GetAvailableVidMem(&sMemCaps, (DWORD *)&pSlot->dwTextureMemTotal, (DWORD *)&pSlot->dwTextureMemFree);
            if (hResult != 0) {
                LogDDrawError(hResult, "Failed to get available texture memory");
                goto cleanup;
            }
            D2VT_TRACE("\t\tTexture Memory Total= %2.3f MB, Free= %2.3f MB",
                       (double)(UnsignedToFloat(pSlot->dwTextureMemTotal) * BYTES_TO_MB),
                       (double)(UnsignedToFloat(pSlot->dwTextureMemFree) * BYTES_TO_MB));

            sMemCaps.dwCaps2 = 0;
            sMemCaps.dwCaps3 = 0;
            sMemCaps.dwCaps4 = 0;
            sMemCaps.dwCaps = DDSCAPS_TEXTURE | DDSCAPS_VIDEOMEMORY | DDSCAPS_LOCALVIDMEM;
            hResult = gpD3DDirectDraw4->GetAvailableVidMem(&sMemCaps, (DWORD *)&pSlot->dwLocalMemTotal, (DWORD *)&pSlot->dwLocalMemFree);
            if (hResult != 0) {
                LogDDrawError(hResult, "Failed to get available local texture memory");
                goto cleanup;
            }
            D2VT_TRACE("\t\t\tLocal Total= %2.3f MB, Free= %2.3f MB",
                       (double)(UnsignedToFloat(pSlot->dwLocalMemTotal) * BYTES_TO_MB),
                       (double)(UnsignedToFloat(pSlot->dwLocalMemFree) * BYTES_TO_MB));

            if ((sDDCaps.dwCaps2 & DDCAPS2_NONLOCALVIDMEM) && (sHalDesc.dwDevCaps & D3DDEVCAPS_TEXTURENONLOCALVIDMEM)) {
                pSlot->dwFlags |= Fog::BitBuffer::gadwBitMasks[1];
                sMemCaps.dwCaps2 = 0;
                sMemCaps.dwCaps3 = 0;
                sMemCaps.dwCaps4 = 0;
                sMemCaps.dwCaps = DDSCAPS_TEXTURE | DDSCAPS_VIDEOMEMORY | DDSCAPS_NONLOCALVIDMEM;
                hResult = gpD3DDirectDraw4->GetAvailableVidMem(&sMemCaps, (DWORD *)&pSlot->dwAgpMemTotal, (DWORD *)&pSlot->dwAgpMemFree);
                if (hResult == 0) {
                    D2VT_TRACE("\t\t\tAGP Total= %2.3f MB, Free= %2.3f MB",
                               (double)(UnsignedToFloat(pSlot->dwAgpMemTotal) * BYTES_TO_MB),
                               (double)(UnsignedToFloat(pSlot->dwAgpMemFree) * BYTES_TO_MB));
                } else {
                    LogDDrawError(hResult, "Failed to get available AGP texture memory");
                }
            } else {
                D2VT_TRACE("\t\t\tDoes not support texturing from AGP memory.");
            }

            if (pSlot->dwTextureMemFree < 0x600000) {
                D2VT_TRACE("\t\tDoesn't have enough free texture memory (%.1f MB) to adequately run Diablo II!", 6.0);
                goto cleanup;
            }
        }

        hResult = pDevice->EnumTextureFormats(D3D_EnumTextureFormatsCallback, &pSlot->dwFlags);
        if (hResult != 0) {
            LogD3DError(hResult, "EnumTextureFormats() failed");
            goto cleanup;
        }
        if (!(pSlot->dwFlags & Fog::BitBuffer::gadwBitMasks[9])) {
            D2VT_TRACE("\t\tDoes not support any of the necessary texture formats!");
            goto cleanup;
        }
        D2VT_TRACE("\t\tSupports 1555 textures.");

        {
            // Rated 2 with 11 MB of free local texture memory and 63 MB of RAM, else 1.
            D2VideoDeviceStrc * pEntry;
            if (gnD3DDeviceCount == 0) {
                pEntry = &gaVideoDevices[D2VT_DEVICE_D3D0];
            } else if (gnD3DDeviceCount == 1) {
                pEntry = &gaVideoDevices[D2VT_DEVICE_D3D1];
            } else {
                pEntry = nullptr;
            }
            if (pEntry != nullptr) {
                pEntry->dwFlags = pSlot->dwFlags;
                pEntry->guid = pSlot->guid;
                pEntry->dwVendorId = pSlot->dwVendorId;
                pEntry->dwDeviceId = pSlot->dwDeviceId;
                strcpy(pEntry->szName, pSlot->szName);
                int32_t nRecommend = D2VT_RECOMMEND_USABLE;
                if (UnsignedToFloat(pSlot->dwLocalMemFree) >= MIN_LOCAL_TEXTURE_MEMORY
                    && UnsignedToFloat(pSystemInfo->dwTotalPhysicalMemory) >= MIN_SYSTEM_MEMORY) {
                    nRecommend = D2VT_RECOMMEND_YES;
                }
                pEntry->nRecommend = nRecommend;
                if (gnD3DDeviceCount == 0) {
                    gnD3DDevice0Recommend = nRecommend;
                } else {
                    gnD3DDevice1Recommend = nRecommend;
                }
            }
            gnD3DDeviceCount++;
            D2VT_TRACE("\t\tPassed requirements for Diablo II.");
        }
    } catch (...) {
        D2VT_TRACE(" ** Caught a failure in sEnumerateD3DDevices ** ");
        if (gnD3DDeviceCount == 0) {
            gaVideoDevices[D2VT_DEVICE_D3D0].nRecommend = D2VT_RECOMMEND_NONE;
        } else if (gnD3DDeviceCount == 1) {
            gaVideoDevices[D2VT_DEVICE_D3D1].nRecommend = D2VT_RECOMMEND_NONE;
        }
    }

cleanup:
    try {
        if (pDevice) {
            pDevice->Release();
            pDevice = nullptr;
        }
        if (pBackBuffer) {
            pBackBuffer = nullptr;
        }
        if (pPrimary) {
            pPrimary->Release();
            pPrimary = nullptr;
        }
        if (gpD3DDirect3D3) {
            gpD3DDirect3D3->Release();
            gpD3DDirect3D3 = nullptr;
        }
        if (gpD3DDirectDraw4) {
            gpD3DDirectDraw4->Release();
            gpD3DDirectDraw4 = nullptr;
        }
    } catch (...) {
        D2VT_TRACE(" ** Couldn't clean up sEnumerateD3DDevices ** ");
    }
    return 1;
}

// The Direct3D test: none on NT 4, else every DirectDraw driver through
// sEnumerateD3DDevices. 1.13d D2VidTst: 0040a570
int __stdcall Direct3DDetect(HINSTANCE hInstance) {
    D2SystemInfoStrc * pSystemInfo = nullptr;
    try {
        pSystemInfo = Fog::Source::SFile::SFILE_GetGlobalPointer();
        if (pSystemInfo->eOSType == D2VT_FOG_OS_NT4) {
            D2VT_TRACE("***** Windows NT versions less than 5.0 don't support Direct3D acceleration!");
            return 0;
        }
        D2VT_TRACE("Detecting boards which support Direct3D...");
        gnD3DDeviceCount = 0;
        SetLastError(0);
        ghD3DEnumWindow = CreateWindowExA(WS_EX_APPWINDOW, gszEnumerationClass, s_szDirect3DEnumeration,
                                          WS_POPUP | WS_MINIMIZE, 0, 0, 640, 480, nullptr, nullptr, hInstance, nullptr);
        if (ghD3DEnumWindow == nullptr) {
            D2VT_TRACE("***** Failed to create window for D3D enumeration= %d", GetLastError());
            return 0;
        }
        HRESULT hResult = _Wrappers::DirectDrawEnumerateA(sEnumerateD3DDevices, nullptr);
        if (hResult != 0) {
            LogDDrawError(hResult, "DirectDrawEnumerate");
        }
    } catch (...) {
        D2VT_TRACE(" ** Caught a failure in Direct3DDetect ** ");
    }

    try {
        if (ghD3DEnumWindow) {
            DestroyWindow(ghD3DEnumWindow);
            D2VT_TRACE("Destroyed D3D window.");
        }
        if (gnD3DDeviceCount == 0) {
            D2VT_TRACE("Found no valid Direct3D devices to use!");
            return 0;
        }
        if (UnsignedToFloat(pSystemInfo->dwTotalPhysicalMemory) >= MIN_SYSTEM_MEMORY
            && UnsignedToFloat(gdwD3DUnsetTextureMem) >= MIN_LOCAL_TEXTURE_MEMORY) {
            return 2;
        }
        return 1;
    } catch (...) {
        // The handler resumes on the "return 2" path.
        D2VT_TRACE(" ** Couldn't clean up Direct3DDetect ** ");
    }
    return 2;
}

} // namespace D2VideoTest
