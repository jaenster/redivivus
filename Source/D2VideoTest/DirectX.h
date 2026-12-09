// D2VideoTest DirectX.h: the DirectDraw and Direct3D interfaces the video test calls,
// declared by vtable slot.
// Reconstructed from the 1.13d D2VidTst.exe (Blizzard's D2VideoTest project); not part
// of the 1.14d byte match; not linked into Game.exe.
//
// The program talks to three interface generations: IDirectDraw (DirectX 3, the 2D
// test and DirectDrawCreate), IDirectDraw4 with IDirect3D3 and IDirect3DDevice3
// (DirectX 6, the 3D test). The tree's DirectX declarations belong to the D2DDraw
// and D2Direct3D modules and are not visible here, and mingw's <ddraw.h> would clash
// with the forward declarations in d2_platform.h, so each interface is declared again,
// slot for slot, up to the last slot the program calls. Every slot offset below is
// the one the 1.13d call sites use. The structures carry only the fields the program
// reads or writes; the rest is padding of the original size.
//
// Open questions:
// - None about the layouts: each size is asserted against the dwSize the program
//   stores, and each field offset against the call site that reads it.

#pragma once

#include <cstdint>
#include "Source/D2Headers/d2_platform.h"

// The DirectX SDK flag values the program passes and tests, by their SDK names. Guarded:
// <ddraw.h> is not included, but a header that did include it would define them first.
#ifndef DDSCL_FULLSCREEN
#define DDSCL_FULLSCREEN                    0x00000001
#define DDSCL_EXCLUSIVE                     0x00000010
#define DDSD_CAPS                           0x00000001
#define DDSD_BACKBUFFERCOUNT                0x00000020
#define DDSCAPS_COMPLEX                     0x00000008
#define DDSCAPS_FLIP                        0x00000010
#define DDSCAPS_BACKBUFFER                  0x00000004
#define DDSCAPS_PRIMARYSURFACE              0x00000200
#define DDSCAPS_TEXTURE                     0x00001000
#define DDSCAPS_3DDEVICE                    0x00002000
#define DDSCAPS_VIDEOMEMORY                 0x00004000
#define DDSCAPS_LOCALVIDMEM                 0x10000000
#define DDSCAPS_NONLOCALVIDMEM              0x20000000
#define DDCAPS_3D                           0x00000001
#define DDCAPS2_NONLOCALVIDMEM              0x00000200
#define DDCAPS2_PRIMARYGAMMA                0x00020000
#define DDCAPS2_CANCALIBRATEGAMMA           0x00100000
#endif
#ifndef D3DDD_TRICAPS
#define D3DDD_TRICAPS                       0x00000040
#define D3DDEVCAPS_TEXTUREVIDEOMEMORY       0x00000200
#define D3DDEVCAPS_TEXTURENONLOCALVIDMEM    0x00001000
#define D3DPTEXTURECAPS_PERSPECTIVE         0x00000001
#define D3DPTEXTURECAPS_SQUAREONLY          0x00000020
#define D3DPTEXTURECAPS_NONPOW2CONDITIONAL  0x00000100
#define D3DPTFILTERCAPS_MIPLINEAR           0x00000020
#endif

namespace D2VideoTest::DirectX {

// DirectDraw and Direct3D return codes the program tests for by value.
constexpr HRESULT DDERR_EXCLUSIVEMODEALREADYSET_ = (HRESULT)0x88760245;

// DDSCAPS / DDSCAPS2: only dwCaps is ever set (DDSCAPS_BACKBUFFER = 4 for the
// GetAttachedSurface calls, the memory classes for GetAvailableVidMem).
struct DDSCAPS1 {
    uint32_t dwCaps;                // 0x00
};
struct DDSCAPS2_ {
    uint32_t dwCaps;                // 0x00
    uint32_t dwCaps2;               // 0x04
    uint32_t dwCaps3;               // 0x08
    uint32_t dwCaps4;               // 0x0C
};
static_assert(sizeof(DDSCAPS2_) == 0x10, "DDSCAPS2 is 0x10 bytes");

// DDPIXELFORMAT, as the texture format callback compares it.
struct DDPIXELFORMAT_ {
    uint32_t dwSize;                // 0x00
    uint32_t dwFlags;               // 0x04
    uint32_t dwFourCC;              // 0x08
    uint32_t dwRGBBitCount;         // 0x0C
    uint32_t dwRBitMask;            // 0x10
    uint32_t dwGBitMask;            // 0x14
    uint32_t dwBBitMask;            // 0x18
    uint32_t dwRGBAlphaBitMask;     // 0x1C
};
static_assert(sizeof(DDPIXELFORMAT_) == 0x20, "DDPIXELFORMAT is 0x20 bytes");

// DDSURFACEDESC (DirectX 3, dwSize 0x6C): the 2D test's mode list and surfaces.
struct DDSURFACEDESC1 {
    uint32_t dwSize;                // 0x00 0x6C
    uint32_t dwFlags;               // 0x04
    uint32_t dwHeight;              // 0x08
    uint32_t dwWidth;               // 0x0C
    int32_t lPitch;                 // 0x10
    uint32_t dwBackBufferCount;     // 0x14
    uint32_t dwRefreshRate;         // 0x18
    uint32_t dwAlphaBitDepth;       // 0x1C
    uint32_t dwReserved;            // 0x20
    void * lpSurface;               // 0x24
    uint32_t aColorKeys[8];         // 0x28 dest overlay, dest blt, src overlay, src blt
    DDPIXELFORMAT_ ddpfPixelFormat; // 0x48
    DDSCAPS1 ddsCaps;               // 0x68
};
static_assert(sizeof(DDSURFACEDESC1) == 0x6C, "DDSURFACEDESC is 0x6C bytes");

// DDSURFACEDESC2 (DirectX 6, dwSize 0x7C): the 3D test's mode list and surfaces.
struct DDSURFACEDESC2_ {
    uint32_t dwSize;                // 0x00 0x7C
    uint32_t dwFlags;               // 0x04
    uint32_t dwHeight;              // 0x08
    uint32_t dwWidth;               // 0x0C
    int32_t lPitch;                 // 0x10
    uint32_t dwBackBufferCount;     // 0x14
    uint32_t dwRefreshRate;         // 0x18
    uint32_t dwAlphaBitDepth;       // 0x1C
    uint32_t dwReserved;            // 0x20
    void * lpSurface;               // 0x24
    uint32_t aColorKeys[8];         // 0x28
    DDPIXELFORMAT_ ddpfPixelFormat; // 0x48
    DDSCAPS2_ ddsCaps;              // 0x68
    uint32_t dwTextureStage;        // 0x78
};
static_assert(sizeof(DDSURFACEDESC2_) == 0x7C, "DDSURFACEDESC2 is 0x7C bytes");

// DDCAPS as DirectX 6 sizes it (dwSize 0x17C), for both GetCaps calls.
struct DDCAPS_ {
    uint32_t dwSize;                // 0x00 0x17C
    uint32_t dwCaps;                // 0x04 DDCAPS_3D = 1
    uint32_t dwCaps2;               // 0x08 0x200 NONLOCALVIDMEM, 0x20000 PRIMARYGAMMA, 0x100000 CANCALIBRATEGAMMA
    uint8_t aPad0C[0x30];           // 0x0C
    uint32_t dwVidMemTotal;         // 0x3C
    uint32_t dwVidMemFree;          // 0x40
    uint8_t aPad44[0x17C - 0x44];   // 0x44
};
static_assert(sizeof(DDCAPS_) == 0x17C, "DDCAPS is 0x17C bytes");

// DDDEVICEIDENTIFIER (DirectX 6).
struct DDDEVICEIDENTIFIER_ {
    char szDriver[512];             // 0x000
    char szDescription[512];        // 0x200
    uint32_t liDriverVersion[2];    // 0x400
    uint32_t dwVendorId;            // 0x408
    uint32_t dwDeviceId;            // 0x40C
    uint32_t dwSubSysId;            // 0x410
    uint32_t dwRevision;            // 0x414
    GUID guidDeviceIdentifier;      // 0x418
};
static_assert(sizeof(DDDEVICEIDENTIFIER_) == 0x428, "DDDEVICEIDENTIFIER is 0x428 bytes");

// D3DDEVICEDESC as Direct3D 3 sizes it (dwSize 0xFC), for IDirect3DDevice3::GetCaps.
struct D3DDEVICEDESC_ {
    uint32_t dwSize;                // 0x00 0xFC
    uint32_t dwFlags;               // 0x04 D3DDD_TRICAPS = 0x40
    uint32_t dcmColorModel;         // 0x08
    uint32_t dwDevCaps;             // 0x0C 0x200 TEXTUREVIDEOMEMORY, 0x1000 TEXTURENONLOCALVIDMEM
    uint8_t aPad10[0x84 - 0x10];    // 0x10 transform, clipping, lighting, line caps, tri caps head
    uint32_t dwTriTextureCaps;      // 0x84 dpcTriCaps.dwTextureCaps: 1 PERSPECTIVE, 0x20 SQUAREONLY, 0x100 NONPOW2CONDITIONAL
    uint32_t dwTriTextureFilterCaps; // 0x88 dpcTriCaps.dwTextureFilterCaps: 0x20 MIPLINEAR
    uint8_t aPad8C[0xFC - 0x8C];    // 0x8C
};
static_assert(sizeof(D3DDEVICEDESC_) == 0xFC, "D3DDEVICEDESC is 0xFC bytes");

typedef HRESULT (__stdcall * DDEnumModesCallback1)(DDSURFACEDESC1 * pDesc, void * pContext);
typedef HRESULT (__stdcall * DDEnumModesCallback2)(DDSURFACEDESC2_ * pDesc, void * pContext);
typedef HRESULT (__stdcall * D3DEnumPixelFormatsCallback)(DDPIXELFORMAT_ * pFormat, void * pContext);

struct IUnknown_ {
    virtual HRESULT __stdcall QueryInterface(const GUID * riid, void ** ppvObject) = 0;     // 0x00
    virtual ULONG __stdcall AddRef() = 0;                                                     // 0x04
    virtual ULONG __stdcall Release() = 0;                                                    // 0x08
};

// IDirectDrawSurface and IDirectDrawSurface4 agree up to GetAttachedSurface.
struct IDirectDrawSurfaceAny : IUnknown_ {
    virtual HRESULT __stdcall AddAttachedSurface(void *) = 0;                                 // 0x0C
    virtual HRESULT __stdcall AddOverlayDirtyRect(void *) = 0;                                // 0x10
    virtual HRESULT __stdcall Blt(void *, void *, void *, DWORD, void *) = 0;                 // 0x14
    virtual HRESULT __stdcall BltBatch(void *, DWORD, DWORD) = 0;                             // 0x18
    virtual HRESULT __stdcall BltFast(DWORD, DWORD, void *, void *, DWORD) = 0;               // 0x1C
    virtual HRESULT __stdcall DeleteAttachedSurface(DWORD, void *) = 0;                       // 0x20
    virtual HRESULT __stdcall EnumAttachedSurfaces(void *, void *) = 0;                       // 0x24
    virtual HRESULT __stdcall EnumOverlayZOrders(DWORD, void *, void *) = 0;                  // 0x28
    virtual HRESULT __stdcall Flip(void *, DWORD) = 0;                                        // 0x2C
    virtual HRESULT __stdcall GetAttachedSurface(void * pCaps, IDirectDrawSurfaceAny ** ppSurface) = 0; // 0x30
};

// IDirectDraw (DirectX 1-3): the 2D test. SetDisplayMode takes width, height, depth.
struct IDirectDrawV1 : IUnknown_ {
    virtual HRESULT __stdcall Compact() = 0;                                                  // 0x0C
    virtual HRESULT __stdcall CreateClipper(DWORD, void **, void *) = 0;                      // 0x10
    virtual HRESULT __stdcall CreatePalette(DWORD, void *, void **, void *) = 0;              // 0x14
    virtual HRESULT __stdcall CreateSurface(DDSURFACEDESC1 * pDesc, IDirectDrawSurfaceAny ** ppSurface, void * pOuter) = 0; // 0x18
    virtual HRESULT __stdcall DuplicateSurface(void *, void **) = 0;                          // 0x1C
    virtual HRESULT __stdcall EnumDisplayModes(DWORD dwFlags, DDSURFACEDESC1 * pDesc, void * pContext, DDEnumModesCallback1 pfnCallback) = 0; // 0x20
    virtual HRESULT __stdcall EnumSurfaces(DWORD, void *, void *, void *) = 0;                // 0x24
    virtual HRESULT __stdcall FlipToGDISurface() = 0;                                         // 0x28
    virtual HRESULT __stdcall GetCaps(DDCAPS_ * pDriverCaps, DDCAPS_ * pHelCaps) = 0;         // 0x2C
    virtual HRESULT __stdcall GetDisplayMode(void *) = 0;                                     // 0x30
    virtual HRESULT __stdcall GetFourCCCodes(DWORD *, DWORD *) = 0;                           // 0x34
    virtual HRESULT __stdcall GetGDISurface(void **) = 0;                                     // 0x38
    virtual HRESULT __stdcall GetMonitorFrequency(DWORD *) = 0;                               // 0x3C
    virtual HRESULT __stdcall GetScanLine(DWORD *) = 0;                                       // 0x40
    virtual HRESULT __stdcall GetVerticalBlankStatus(BOOL *) = 0;                             // 0x44
    virtual HRESULT __stdcall Initialize(GUID *) = 0;                                         // 0x48
    virtual HRESULT __stdcall RestoreDisplayMode() = 0;                                       // 0x4C
    virtual HRESULT __stdcall SetCooperativeLevel(HWND hWnd, DWORD dwFlags) = 0;              // 0x50
    virtual HRESULT __stdcall SetDisplayMode(DWORD dwWidth, DWORD dwHeight, DWORD dwBpp) = 0; // 0x54
};

// IDirectDraw4 (DirectX 6): the 3D test and the 2D test's device identifier.
struct IDirectDrawV4 : IUnknown_ {
    virtual HRESULT __stdcall Compact() = 0;                                                  // 0x0C
    virtual HRESULT __stdcall CreateClipper(DWORD, void **, void *) = 0;                      // 0x10
    virtual HRESULT __stdcall CreatePalette(DWORD, void *, void **, void *) = 0;              // 0x14
    virtual HRESULT __stdcall CreateSurface(DDSURFACEDESC2_ * pDesc, IDirectDrawSurfaceAny ** ppSurface, void * pOuter) = 0; // 0x18
    virtual HRESULT __stdcall DuplicateSurface(void *, void **) = 0;                          // 0x1C
    virtual HRESULT __stdcall EnumDisplayModes(DWORD dwFlags, DDSURFACEDESC2_ * pDesc, void * pContext, DDEnumModesCallback2 pfnCallback) = 0; // 0x20
    virtual HRESULT __stdcall EnumSurfaces(DWORD, void *, void *, void *) = 0;                // 0x24
    virtual HRESULT __stdcall FlipToGDISurface() = 0;                                         // 0x28
    virtual HRESULT __stdcall GetCaps(DDCAPS_ * pDriverCaps, DDCAPS_ * pHelCaps) = 0;         // 0x2C
    virtual HRESULT __stdcall GetDisplayMode(void *) = 0;                                     // 0x30
    virtual HRESULT __stdcall GetFourCCCodes(DWORD *, DWORD *) = 0;                           // 0x34
    virtual HRESULT __stdcall GetGDISurface(void **) = 0;                                     // 0x38
    virtual HRESULT __stdcall GetMonitorFrequency(DWORD *) = 0;                               // 0x3C
    virtual HRESULT __stdcall GetScanLine(DWORD *) = 0;                                       // 0x40
    virtual HRESULT __stdcall GetVerticalBlankStatus(BOOL *) = 0;                             // 0x44
    virtual HRESULT __stdcall Initialize(GUID *) = 0;                                         // 0x48
    virtual HRESULT __stdcall RestoreDisplayMode() = 0;                                       // 0x4C
    virtual HRESULT __stdcall SetCooperativeLevel(HWND hWnd, DWORD dwFlags) = 0;              // 0x50
    virtual HRESULT __stdcall SetDisplayMode(DWORD dwWidth, DWORD dwHeight, DWORD dwBpp, DWORD dwRefreshRate, DWORD dwFlags) = 0; // 0x54
    virtual HRESULT __stdcall WaitForVerticalBlank(DWORD, HANDLE) = 0;                        // 0x58
    virtual HRESULT __stdcall GetAvailableVidMem(DDSCAPS2_ * pCaps, DWORD * pdwTotal, DWORD * pdwFree) = 0; // 0x5C
    virtual HRESULT __stdcall GetSurfaceFromDC(HDC, void **) = 0;                             // 0x60
    virtual HRESULT __stdcall RestoreAllSurfaces() = 0;                                       // 0x64
    virtual HRESULT __stdcall TestCooperativeLevel() = 0;                                     // 0x68
    virtual HRESULT __stdcall GetDeviceIdentifier(DDDEVICEIDENTIFIER_ * pIdentifier, DWORD dwFlags) = 0; // 0x6C
};

// IDirect3DDevice3, up to EnumTextureFormats.
struct IDirect3DDeviceV3 : IUnknown_ {
    virtual HRESULT __stdcall GetCaps(D3DDEVICEDESC_ * pHalDesc, D3DDEVICEDESC_ * pHelDesc) = 0; // 0x0C
    virtual HRESULT __stdcall GetStats(void *) = 0;                                           // 0x10
    virtual HRESULT __stdcall AddViewport(void *) = 0;                                        // 0x14
    virtual HRESULT __stdcall DeleteViewport(void *) = 0;                                     // 0x18
    virtual HRESULT __stdcall NextViewport(void *, void **, DWORD) = 0;                       // 0x1C
    virtual HRESULT __stdcall EnumTextureFormats(D3DEnumPixelFormatsCallback pfnCallback, void * pContext) = 0; // 0x20
};

// IDirect3D3, up to CreateDevice.
struct IDirect3DV3 : IUnknown_ {
    virtual HRESULT __stdcall EnumDevices(void *, void *) = 0;                                // 0x0C
    virtual HRESULT __stdcall CreateLight(void **, void *) = 0;                               // 0x10
    virtual HRESULT __stdcall CreateMaterial(void **, void *) = 0;                            // 0x14
    virtual HRESULT __stdcall CreateViewport(void **, void *) = 0;                            // 0x18
    virtual HRESULT __stdcall FindDevice(void *, void *) = 0;                                 // 0x1C
    virtual HRESULT __stdcall CreateDevice(const GUID * rclsid, IDirectDrawSurfaceAny * pSurface, IDirect3DDeviceV3 ** ppDevice, void * pOuter) = 0; // 0x20
};

// The interface identifiers the program embeds (1.13d .rdata).
extern const GUID IID_IDirect3DHALDevice_;                          // 1.13d D2VidTst: 0041233c
extern const GUID IID_IDirect3D3_;                                  // 1.13d D2VidTst: 0041234c
extern const GUID IID_IDirectDraw4_;                                // 1.13d D2VidTst: 0041235c

// DirectDrawCreate and DirectDrawEnumerateA are the ddraw.dll imports d2_platform.h
// declares for the whole tree (DirectDrawCreate with the tree's own IDirectDraw1 tag);
// the call sites cast to and from the interfaces above.

} // namespace D2VideoTest::DirectX
