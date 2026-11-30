// The DirectDraw COM interfaces D2DDraw and D2Direct3D call, as C++ classes: pure virtual
// __stdcall methods in the SDK's slot order, so a call reads p->Blt(...) as the original's C++
// calls through ddraw.h's interfaces did. Included only by the TUs that call them, first, so the
// module headers' C records of the same types (their D2_DEFINED_ guards) stay out of those TUs
// and every other TU sees exactly the declarations it saw before.
#pragma once

#include "Source/D2Headers/d2_platform.h"

struct DDSCAPS;
struct DDSURFACEDESC;
struct DDSURFACEDESC2;
struct IDirectDraw1;
struct IDirectDrawPalette;
struct IDirectDrawSurface1;
struct IDirectDrawSurface7;
struct IUnknown;

#ifndef D2_DEFINED_IDirectDraw
#define D2_DEFINED_IDirectDraw
#define D2_DEFINED_IDirectDrawVtbl
struct IDirectDraw {
    /* 0x00 */ virtual HRESULT __stdcall QueryInterface(IID *, LPVOID *) = 0;
    /* 0x04 */ virtual ULONG __stdcall AddRef() = 0;
    /* 0x08 */ virtual ULONG __stdcall Release() = 0;
    /* 0x0C */ virtual HRESULT __stdcall Compact() = 0; // signature not recovered
    /* 0x10 */ virtual HRESULT __stdcall CreateClipper() = 0; // signature not recovered
    /* 0x14 */ virtual HRESULT __stdcall CreatePalette() = 0; // signature not recovered
    /* 0x18 */ virtual HRESULT __stdcall CreateSurface(void *, void * *, void *) = 0;
    /* 0x1C */ virtual HRESULT __stdcall DuplicateSurface() = 0; // signature not recovered
    /* 0x20 */ virtual HRESULT __stdcall EnumDisplayModes(DWORD, void *, void *, void *) = 0;
    /* 0x24 */ virtual HRESULT __stdcall EnumSurfaces() = 0; // signature not recovered
    /* 0x28 */ virtual HRESULT __stdcall FlipToGDISurface() = 0; // signature not recovered
    /* 0x2C */ virtual HRESULT __stdcall GetCaps(void *, void *) = 0;
    /* 0x30 */ virtual HRESULT __stdcall GetDisplayMode() = 0; // signature not recovered
    /* 0x34 */ virtual HRESULT __stdcall GetFourCCCodes() = 0; // signature not recovered
    /* 0x38 */ virtual HRESULT __stdcall GetGDISurface() = 0; // signature not recovered
    /* 0x3C */ virtual HRESULT __stdcall GetMonitorFrequency() = 0; // signature not recovered
    /* 0x40 */ virtual HRESULT __stdcall GetScanLine() = 0; // signature not recovered
    /* 0x44 */ virtual HRESULT __stdcall GetVerticalBlankStatus() = 0; // signature not recovered
    /* 0x48 */ virtual HRESULT __stdcall Initialize() = 0; // signature not recovered
    /* 0x4C */ virtual HRESULT __stdcall RestoreDisplayMode() = 0; // signature not recovered
    /* 0x50 */ virtual HRESULT __stdcall SetCooperativeLevel(HWND, DWORD) = 0;
    /* 0x54 */ virtual HRESULT __stdcall SetDisplayMode(DWORD, DWORD, DWORD, DWORD, DWORD) = 0;
    /* 0x58 */ virtual HRESULT __stdcall WaitForVerticalBlank() = 0; // signature not recovered
    /* 0x5C */ virtual HRESULT __stdcall GetAvailableVidMem(void *, DWORD *, DWORD *) = 0;
    /* 0x60 */ virtual HRESULT __stdcall GetSurfaceFromDC() = 0; // signature not recovered
    /* 0x64 */ virtual HRESULT __stdcall RestoreAllSurfaces() = 0; // signature not recovered
    /* 0x68 */ virtual HRESULT __stdcall TestCooperativeLevel() = 0; // signature not recovered
    /* 0x6C */ virtual HRESULT __stdcall GetDeviceIdentifier(void *, DWORD) = 0;
    /* 0x70 */ virtual HRESULT __stdcall StartModeTest() = 0; // signature not recovered
    /* 0x74 */ virtual HRESULT __stdcall EvaluateMode() = 0; // signature not recovered
};
#endif // D2_DEFINED_IDirectDraw

#ifndef D2_DEFINED_IDirectDraw1
#define D2_DEFINED_IDirectDraw1
#define D2_DEFINED_IDirectDraw1Vtbl
struct IDirectDraw1 {
    /* 0x00 */ virtual HRESULT __stdcall QueryInterface(IID *, LPVOID *) = 0;
    /* 0x04 */ virtual ULONG __stdcall AddRef() = 0;
    /* 0x08 */ virtual ULONG __stdcall Release() = 0;
    /* 0x0C */ virtual HRESULT __stdcall Compact() = 0;
    /* 0x10 */ virtual HRESULT __stdcall CreateClipper(DWORD, void * *, struct IUnknown *) = 0;
    /* 0x14 */ virtual HRESULT __stdcall CreatePalette(DWORD, PALETTEENTRY *, struct IDirectDrawPalette * *, struct IUnknown *) = 0;
    /* 0x18 */ virtual HRESULT __stdcall CreateSurface(void *, void * *, void *) = 0;
    /* 0x1C */ virtual HRESULT __stdcall DuplicateSurface(struct IDirectDrawSurface1 *, struct IDirectDrawSurface1 * *) = 0;
    /* 0x20 */ virtual HRESULT __stdcall EnumDisplayModes(DWORD, void *, void *, void *) = 0;
    /* 0x24 */ virtual HRESULT __stdcall EnumSurfaces(DWORD, struct DDSURFACEDESC *, LPVOID, void *) = 0;
    /* 0x28 */ virtual HRESULT __stdcall FlipToGDISurface() = 0;
    /* 0x2C */ virtual HRESULT __stdcall GetCaps(void *, void *) = 0;
    /* 0x30 */ virtual HRESULT __stdcall GetDisplayMode(struct DDSURFACEDESC *) = 0;
    /* 0x34 */ virtual HRESULT __stdcall GetFourCCCodes(DWORD *, DWORD *) = 0;
    /* 0x38 */ virtual HRESULT __stdcall GetGDISurface(struct IDirectDrawSurface1 * *) = 0;
    /* 0x3C */ virtual HRESULT __stdcall GetMonitorFrequency(DWORD *) = 0;
    /* 0x40 */ virtual HRESULT __stdcall GetScanLine(DWORD *) = 0;
    /* 0x44 */ virtual HRESULT __stdcall GetVerticalBlankStatus(BOOL *) = 0;
    /* 0x48 */ virtual HRESULT __stdcall Initialize(void *) = 0;
    /* 0x4C */ virtual HRESULT __stdcall RestoreDisplayMode() = 0;
    /* 0x50 */ virtual HRESULT __stdcall SetCooperativeLevel(HWND, DWORD) = 0;
    /* 0x54 */ virtual HRESULT __stdcall SetDisplayMode(DWORD, DWORD, DWORD) = 0;
    /* 0x58 */ virtual HRESULT __stdcall WaitForVerticalBlank(DWORD, HANDLE) = 0;
};
#endif // D2_DEFINED_IDirectDraw1

#ifndef D2_DEFINED_IDirectDrawPalette
#define D2_DEFINED_IDirectDrawPalette
#define D2_DEFINED_IDirectDrawPaletteVtbl
struct IDirectDrawPalette {
    /* 0x00 */ virtual HRESULT __stdcall QueryInterface(void *, void * *) = 0;
    /* 0x04 */ virtual ULONG __stdcall AddRef() = 0;
    /* 0x08 */ virtual ULONG __stdcall Release() = 0;
    /* 0x0C */ virtual HRESULT __stdcall GetCaps(DWORD *) = 0;
    /* 0x10 */ virtual HRESULT __stdcall GetEntries(DWORD, DWORD, DWORD, PALETTEENTRY *) = 0;
    /* 0x14 */ virtual HRESULT __stdcall Initialize(struct IDirectDraw1 *, DWORD, PALETTEENTRY *) = 0;
    /* 0x18 */ virtual HRESULT __stdcall SetEntries(DWORD, DWORD, DWORD, PALETTEENTRY *) = 0;
};
#endif // D2_DEFINED_IDirectDrawPalette

#ifndef D2_DEFINED_IDirectDrawSurface1
#define D2_DEFINED_IDirectDrawSurface1
#define D2_DEFINED_IDirectDrawSurface1Vtbl
struct IDirectDrawSurface1 {
    /* 0x00 */ virtual HRESULT __stdcall QueryInterface(void *, void * *) = 0;
    /* 0x04 */ virtual ULONG __stdcall AddRef() = 0;
    /* 0x08 */ virtual ULONG __stdcall Release() = 0;
    /* 0x0C */ virtual HRESULT __stdcall AddAttachedSurface(struct IDirectDrawSurface1 *) = 0;
    /* 0x10 */ virtual HRESULT __stdcall AddOverlayDirtyRect(RECT *) = 0;
    /* 0x14 */ virtual HRESULT __stdcall Blt(RECT *, struct IDirectDrawSurface1 *, RECT *, DWORD, void *) = 0;
    /* 0x18 */ virtual HRESULT __stdcall BltBatch(void *, DWORD, DWORD) = 0;
    /* 0x1C */ virtual HRESULT __stdcall BltFast(DWORD, DWORD, struct IDirectDrawSurface1 *, RECT *, DWORD) = 0;
    /* 0x20 */ virtual HRESULT __stdcall DeleteAttachedSurface(DWORD, struct IDirectDrawSurface1 *) = 0;
    /* 0x24 */ virtual HRESULT __stdcall EnumAttachedSurfaces(LPVOID, void *) = 0;
    /* 0x28 */ virtual HRESULT __stdcall EnumOverlayZOrders(DWORD, LPVOID, void *) = 0;
    /* 0x2C */ virtual HRESULT __stdcall Flip(struct IDirectDrawSurface1 *, DWORD) = 0;
    /* 0x30 */ virtual HRESULT __stdcall GetAttachedSurface(struct DDSCAPS *, struct IDirectDrawSurface1 * *) = 0;
    /* 0x34 */ virtual HRESULT __stdcall GetBltStatus(DWORD) = 0;
    /* 0x38 */ virtual HRESULT __stdcall GetCaps(struct DDSCAPS *) = 0;
    /* 0x3C */ virtual HRESULT __stdcall GetClipper(void * *) = 0;
    /* 0x40 */ virtual HRESULT __stdcall GetColorKey(DWORD, void *) = 0;
    /* 0x44 */ virtual HRESULT __stdcall GetDC(HDC *) = 0;
    /* 0x48 */ virtual HRESULT __stdcall GetFlipStatus(DWORD) = 0;
    /* 0x4C */ virtual HRESULT __stdcall GetOverlayPosition(long *, long *) = 0;
    /* 0x50 */ virtual HRESULT __stdcall GetPalette(struct IDirectDrawPalette * *) = 0;
    /* 0x54 */ virtual HRESULT __stdcall GetPixelFormat(void *) = 0;
    /* 0x58 */ virtual HRESULT __stdcall GetSurfaceDesc(struct DDSURFACEDESC *) = 0;
    /* 0x5C */ virtual HRESULT __stdcall Initialize(struct IDirectDraw1 *, struct DDSURFACEDESC *) = 0;
    /* 0x60 */ virtual HRESULT __stdcall IsLost() = 0;
    /* 0x64 */ virtual HRESULT __stdcall Lock(RECT *, struct DDSURFACEDESC *, DWORD, HANDLE) = 0;
    /* 0x68 */ virtual HRESULT __stdcall ReleaseDC(HDC) = 0;
    /* 0x6C */ virtual HRESULT __stdcall Restore() = 0;
    /* 0x70 */ virtual HRESULT __stdcall SetClipper(void *) = 0;
    /* 0x74 */ virtual HRESULT __stdcall SetColorKey(DWORD, void *) = 0;
    /* 0x78 */ virtual HRESULT __stdcall SetOverlayPosition(long, long) = 0;
    /* 0x7C */ virtual HRESULT __stdcall SetPalette(struct IDirectDrawPalette *) = 0;
    /* 0x80 */ virtual HRESULT __stdcall Unlock(LPVOID) = 0;
    /* 0x84 */ virtual HRESULT __stdcall UpdateOverlay(RECT *, struct IDirectDrawSurface1 *, RECT *, DWORD, void *) = 0;
    /* 0x88 */ virtual HRESULT __stdcall UpdateOverlayDisplay(DWORD) = 0;
    /* 0x8C */ virtual HRESULT __stdcall UpdateOverlayZOrder(DWORD, struct IDirectDrawSurface1 *) = 0;
};
#endif // D2_DEFINED_IDirectDrawSurface1

#ifndef D2_DEFINED_IDirectDrawSurface7
#define D2_DEFINED_IDirectDrawSurface7
#define D2_DEFINED_IDirectDrawSurface7Vtbl
struct IDirectDrawSurface7 {
    /* 0x00 */ virtual HRESULT __stdcall QueryInterface(GUID *, void * *) = 0;
    /* 0x04 */ virtual ULONG __stdcall AddRef() = 0;
    /* 0x08 */ virtual ULONG __stdcall Release() = 0;
    /* 0x0C */ virtual HRESULT __stdcall AddAttachedSurface(struct IDirectDrawSurface7 *) = 0;
    /* 0x10 */ virtual HRESULT __stdcall AddOverlayDirtyRect(RECT *) = 0;
    /* 0x14 */ virtual HRESULT __stdcall Blt(RECT *, struct IDirectDrawSurface7 *, RECT *, DWORD, void *) = 0;
    /* 0x18 */ virtual HRESULT __stdcall BltBatch(void *, DWORD, DWORD) = 0;
    /* 0x1C */ virtual HRESULT __stdcall BltFast(DWORD, DWORD, struct IDirectDrawSurface7 *, RECT *, DWORD) = 0;
    /* 0x20 */ virtual HRESULT __stdcall DeleteAttachedSurface(DWORD, struct IDirectDrawSurface7 *) = 0;
    /* 0x24 */ virtual HRESULT __stdcall EnumAttachedSurfaces(LPVOID, void *) = 0;
    /* 0x28 */ virtual HRESULT __stdcall EnumOverlayZOrders(DWORD, LPVOID, void *) = 0;
    /* 0x2C */ virtual HRESULT __stdcall Flip(void *, DWORD) = 0;
    /* 0x30 */ virtual HRESULT __stdcall GetAttachedSurface(void *, void * *) = 0;
    /* 0x34 */ virtual HRESULT __stdcall GetBltStatus(DWORD) = 0;
    /* 0x38 */ virtual HRESULT __stdcall GetCaps(void *) = 0;
    /* 0x3C */ virtual HRESULT __stdcall GetClipper(void * *) = 0;
    /* 0x40 */ virtual HRESULT __stdcall GetColorKey(DWORD, void *) = 0;
    /* 0x44 */ virtual HRESULT __stdcall GetDC(HDC *) = 0;
    /* 0x48 */ virtual HRESULT __stdcall GetFlipStatus(DWORD) = 0;
    /* 0x4C */ virtual HRESULT __stdcall GetOverlayPosition(long *, long *) = 0;
    /* 0x50 */ virtual HRESULT __stdcall GetPalette(struct IDirectDrawPalette * *) = 0;
    /* 0x54 */ virtual HRESULT __stdcall GetPixelFormat(void *) = 0;
    /* 0x58 */ virtual HRESULT __stdcall GetSurfaceDesc(struct DDSURFACEDESC2 *) = 0;
    /* 0x5C */ virtual HRESULT __stdcall Initialize(void *, struct DDSURFACEDESC2 *) = 0;
    /* 0x60 */ virtual HRESULT __stdcall IsLost() = 0;
    /* 0x64 */ virtual HRESULT __stdcall Lock(void *, struct DDSURFACEDESC2 *, DWORD, void *) = 0;
    /* 0x68 */ virtual HRESULT __stdcall ReleaseDC(HDC) = 0;
    /* 0x6C */ virtual HRESULT __stdcall Restore() = 0;
    /* 0x70 */ virtual HRESULT __stdcall SetClipper(void *) = 0;
    /* 0x74 */ virtual HRESULT __stdcall SetColorKey(DWORD, void *) = 0;
    /* 0x78 */ virtual HRESULT __stdcall SetOverlayPosition(long, long) = 0;
    /* 0x7C */ virtual HRESULT __stdcall SetPalette(struct IDirectDrawPalette *) = 0;
    /* 0x80 */ virtual HRESULT __stdcall Unlock(void *) = 0;
    /* 0x84 */ virtual HRESULT __stdcall UpdateOverlay(RECT *, struct IDirectDrawSurface7 *, RECT *, DWORD, void *) = 0;
    /* 0x88 */ virtual HRESULT __stdcall UpdateOverlayDisplay(DWORD) = 0;
    /* 0x8C */ virtual HRESULT __stdcall UpdateOverlayZOrder(DWORD, struct IDirectDrawSurface7 *) = 0;
    /* 0x90 */ virtual HRESULT __stdcall GetDDInterface(LPVOID *) = 0;
    /* 0x94 */ virtual HRESULT __stdcall PageLock(DWORD) = 0;
    /* 0x98 */ virtual HRESULT __stdcall PageUnlock(DWORD) = 0;
    /* 0x9C */ virtual HRESULT __stdcall SetSurfaceDesc(struct DDSURFACEDESC2 *, DWORD) = 0;
    /* 0xA0 */ virtual HRESULT __stdcall SetPrivateData(void *, LPVOID, DWORD, DWORD) = 0;
    /* 0xA4 */ virtual HRESULT __stdcall GetPrivateData(void *, LPVOID, DWORD *) = 0;
    /* 0xA8 */ virtual HRESULT __stdcall FreePrivateData(void *) = 0;
    /* 0xAC */ virtual HRESULT __stdcall GetUniquenessValue(DWORD *) = 0;
    /* 0xB0 */ virtual HRESULT __stdcall ChangeUniquenessValue() = 0;
    /* 0xB4 */ virtual HRESULT __stdcall SetPriority(DWORD) = 0;
    /* 0xB8 */ virtual HRESULT __stdcall GetPriority(DWORD *) = 0;
    /* 0xBC */ virtual HRESULT __stdcall SetLOD(DWORD) = 0;
    /* 0xC0 */ virtual HRESULT __stdcall GetLOD(DWORD *) = 0;
};
#endif // D2_DEFINED_IDirectDrawSurface7

#ifndef D2_DEFINED_IDirectDrawGammaControl
#define D2_DEFINED_IDirectDrawGammaControl
#define D2_DEFINED_IDirectDrawGammaControlVtbl
struct IDirectDrawGammaControl {
    /* 0x00 */ virtual HRESULT __stdcall QueryInterface(GUID *, void * *) = 0;
    /* 0x04 */ virtual ULONG __stdcall AddRef() = 0;
    /* 0x08 */ virtual ULONG __stdcall Release() = 0;
    /* 0x0C */ virtual HRESULT __stdcall GetGammaRamp(DWORD, void *) = 0;
    /* 0x10 */ virtual HRESULT __stdcall SetGammaRamp(DWORD, void *) = 0;
};
#endif // D2_DEFINED_IDirectDrawGammaControl
