// The Direct3D COM interfaces D2Direct3D calls, as C++ classes: pure virtual __stdcall methods
// in the SDK's slot order, so a call reads p->DrawPrimitive(...) as the original's C++ calls
// through d3d.h's interfaces did. Included only by the TUs that call them, first, so the module
// headers' C records of the same types (their D2_DEFINED_ guards) stay out of those TUs and
// every other TU sees exactly the declarations it saw before. IDirect3DDevice and
// IDirect3DInterface7 have the slot layout of DirectX 6's IDirect3DDevice3 and IDirect3D3.
#pragma once

#include "Source/D2DDraw/DDrawInterfaces.h"

struct DDPIXELFORMAT;
struct IDirect3DDevice;
struct IDirect3DVertexBuffer;
struct IDirect3DViewport3;

#ifndef RECON_FPTD_D3DEnumPixelFormatsCallback
#define RECON_FPTD_D3DEnumPixelFormatsCallback
typedef HRESULT (__stdcall *D3DEnumPixelFormatsCallback)(struct DDPIXELFORMAT * lpDDPixFmt, DWORD * lpContext);
#endif

#ifndef D2_DEFINED_IDirect3DTexture2
#define D2_DEFINED_IDirect3DTexture2
#define D2_DEFINED_IDirect3DTexture2Vtbl
struct IDirect3DTexture2 {
    /* 0x00 */ virtual HRESULT __stdcall QueryInterface(GUID *, void * *) = 0;
    /* 0x04 */ virtual ULONG __stdcall AddRef() = 0;
    /* 0x08 */ virtual ULONG __stdcall Release() = 0;
    /* 0x0C */ virtual HRESULT __stdcall GetHandle(struct IDirect3DDevice *, DWORD *) = 0;
    /* 0x10 */ virtual HRESULT __stdcall PaletteChanged(DWORD, DWORD) = 0;
    /* 0x14 */ virtual HRESULT __stdcall Load(void *) = 0; // Load(This, lpD3DTextureSrc)
};
#endif // D2_DEFINED_IDirect3DTexture2

#ifndef D2_DEFINED_IDirect3DVertexBuffer
#define D2_DEFINED_IDirect3DVertexBuffer
#define D2_DEFINED_IDirect3DVertexBufferVtbl
struct IDirect3DVertexBuffer {
    /* 0x00 */ virtual HRESULT __stdcall QueryInterface(GUID *, void * *) = 0;
    /* 0x04 */ virtual ULONG __stdcall AddRef() = 0;
    /* 0x08 */ virtual ULONG __stdcall Release() = 0;
    /* 0x0C */ virtual HRESULT __stdcall Lock(DWORD, void * *, DWORD *) = 0; // dwFlags, out data ptr, out size
    /* 0x10 */ virtual HRESULT __stdcall Unlock() = 0;
    /* 0x14 */ virtual HRESULT __stdcall ProcessVertices() = 0; // signature not recovered
    /* 0x18 */ virtual HRESULT __stdcall GetVertexBufferDesc() = 0; // signature not recovered
    /* 0x1C */ virtual HRESULT __stdcall Optimize() = 0; // signature not recovered
};
#endif // D2_DEFINED_IDirect3DVertexBuffer

#ifndef D2_DEFINED_IDirect3DViewport3
#define D2_DEFINED_IDirect3DViewport3
#define D2_DEFINED_IDirect3DViewport3Vtbl
struct IDirect3DViewport3 {
    /* 0x00 */ virtual HRESULT __stdcall QueryInterface(GUID *, void * *) = 0;
    /* 0x04 */ virtual ULONG __stdcall AddRef() = 0;
    /* 0x08 */ virtual ULONG __stdcall Release() = 0;
    /* 0x0C */ virtual HRESULT __stdcall Initialize() = 0; // signature not recovered
    /* 0x10 */ virtual HRESULT __stdcall GetViewport() = 0; // signature not recovered
    /* 0x14 */ virtual HRESULT __stdcall SetViewport() = 0; // signature not recovered
    /* 0x18 */ virtual HRESULT __stdcall TransformVertices() = 0; // signature not recovered
    /* 0x1C */ virtual HRESULT __stdcall LightElements() = 0; // signature not recovered
    /* 0x20 */ virtual HRESULT __stdcall SetBackground() = 0; // signature not recovered
    /* 0x24 */ virtual HRESULT __stdcall GetBackground() = 0; // signature not recovered
    /* 0x28 */ virtual HRESULT __stdcall SetBackgroundDepth() = 0; // signature not recovered
    /* 0x2C */ virtual HRESULT __stdcall GetBackgroundDepth() = 0; // signature not recovered
    /* 0x30 */ virtual HRESULT __stdcall Clear() = 0; // signature not recovered
    /* 0x34 */ virtual HRESULT __stdcall AddLight() = 0; // signature not recovered
    /* 0x38 */ virtual HRESULT __stdcall DeleteLight() = 0; // signature not recovered
    /* 0x3C */ virtual HRESULT __stdcall NextLight() = 0; // signature not recovered
    /* 0x40 */ virtual HRESULT __stdcall GetViewport2() = 0; // signature not recovered
    /* 0x44 */ virtual HRESULT __stdcall SetViewport2(void *) = 0;
    /* 0x48 */ virtual HRESULT __stdcall SetBackgroundDepth2() = 0; // signature not recovered
    /* 0x4C */ virtual HRESULT __stdcall GetBackgroundDepth2() = 0; // signature not recovered
    /* 0x50 */ virtual HRESULT __stdcall Clear2(DWORD, void *, DWORD, DWORD, float, DWORD) = 0;
};
#endif // D2_DEFINED_IDirect3DViewport3

#ifndef D2_DEFINED_IDirect3DDevice
#define D2_DEFINED_IDirect3DDevice
#define D2_DEFINED_Direct3DDevice7Vtable
struct IDirect3DDevice {
    /* 0x00 */ virtual HRESULT __stdcall QueryInterface(GUID *, void * *) = 0;
    /* 0x04 */ virtual ULONG __stdcall AddRef() = 0;
    /* 0x08 */ virtual ULONG __stdcall Release() = 0;
    /* 0x0C */ virtual HRESULT __stdcall GetCaps(void *, void *) = 0;
    /* 0x10 */ virtual HRESULT __stdcall field4() = 0; // signature not recovered
    /* 0x14 */ virtual HRESULT __stdcall AddViewport(void *) = 0;
    /* 0x18 */ virtual HRESULT __stdcall field6() = 0; // signature not recovered
    /* 0x1C */ virtual HRESULT __stdcall field7() = 0; // signature not recovered
    /* 0x20 */ virtual HRESULT __stdcall EnumTextureFormats(D3DEnumPixelFormatsCallback, DWORD *) = 0;
    /* 0x24 */ virtual HRESULT __stdcall BeginScene() = 0;
    /* 0x28 */ virtual HRESULT __stdcall EndScene() = 0;
    /* 0x2C */ virtual HRESULT __stdcall field11() = 0; // signature not recovered
    /* 0x30 */ virtual HRESULT __stdcall SetCurrentViewport(void *) = 0;
    /* 0x34 */ virtual HRESULT __stdcall field13() = 0; // signature not recovered
    /* 0x38 */ virtual HRESULT __stdcall field14() = 0; // signature not recovered
    /* 0x3C */ virtual HRESULT __stdcall field15() = 0; // signature not recovered
    /* 0x40 */ virtual HRESULT __stdcall field16() = 0; // signature not recovered
    /* 0x44 */ virtual HRESULT __stdcall field17() = 0; // signature not recovered
    /* 0x48 */ virtual HRESULT __stdcall field18() = 0; // signature not recovered
    /* 0x4C */ virtual HRESULT __stdcall field19() = 0; // signature not recovered
    /* 0x50 */ virtual HRESULT __stdcall field20() = 0; // signature not recovered
    /* 0x54 */ virtual HRESULT __stdcall field21() = 0; // signature not recovered
    /* 0x58 */ virtual HRESULT __stdcall SetRenderState(DWORD, DWORD) = 0;
    /* 0x5C */ virtual HRESULT __stdcall field23() = 0; // signature not recovered
    /* 0x60 */ virtual HRESULT __stdcall field24() = 0; // signature not recovered
    /* 0x64 */ virtual HRESULT __stdcall field25() = 0; // signature not recovered
    /* 0x68 */ virtual HRESULT __stdcall field26() = 0; // signature not recovered
    /* 0x6C */ virtual HRESULT __stdcall field27() = 0; // signature not recovered
    /* 0x70 */ virtual HRESULT __stdcall DrawPrimitive(DWORD, DWORD, void *, DWORD, DWORD) = 0;
    /* 0x74 */ virtual HRESULT __stdcall DrawIndexedPrimitive(DWORD, DWORD, void *, DWORD, WORD *, DWORD, DWORD) = 0;
    /* 0x78 */ virtual HRESULT __stdcall field30() = 0; // signature not recovered
    /* 0x7C */ virtual HRESULT __stdcall field31() = 0; // signature not recovered
    /* 0x80 */ virtual HRESULT __stdcall field32() = 0; // signature not recovered
    /* 0x84 */ virtual HRESULT __stdcall field33() = 0; // signature not recovered
    /* 0x88 */ virtual HRESULT __stdcall DrawPrimitiveVB(DWORD, void *, DWORD, DWORD, DWORD) = 0;
    /* 0x8C */ virtual HRESULT __stdcall DrawIndexedPrimitiveVB(DWORD, void *, WORD *, DWORD, DWORD) = 0;
    /* 0x90 */ virtual HRESULT __stdcall field36() = 0; // signature not recovered
    /* 0x94 */ virtual HRESULT __stdcall field37() = 0; // signature not recovered
    /* 0x98 */ virtual HRESULT __stdcall SetTexture(DWORD, void *) = 0;
    /* 0x9C */ virtual HRESULT __stdcall field39() = 0; // signature not recovered
    /* 0xA0 */ virtual HRESULT __stdcall SetTextureStageState(DWORD, DWORD, DWORD) = 0;
    /* 0xA4 */ virtual HRESULT __stdcall field41() = 0; // signature not recovered
    /* 0xA8 */ virtual HRESULT __stdcall field42() = 0; // signature not recovered
    /* 0xAC */ virtual HRESULT __stdcall field43() = 0; // signature not recovered
    /* 0xB0 */ virtual HRESULT __stdcall field44() = 0; // signature not recovered
    /* 0xB4 */ virtual HRESULT __stdcall field45() = 0; // signature not recovered
    /* 0xB8 */ virtual HRESULT __stdcall field46() = 0; // signature not recovered
    /* 0xBC */ virtual HRESULT __stdcall field47() = 0; // signature not recovered
    /* 0xC0 */ virtual HRESULT __stdcall field48() = 0; // signature not recovered
    /* 0xC4 */ virtual HRESULT __stdcall field49() = 0; // signature not recovered
};
#endif // D2_DEFINED_IDirect3DDevice

#ifndef D2_DEFINED_IDirect3DInterface7
#define D2_DEFINED_IDirect3DInterface7
#define D2_DEFINED_Direct3D7Vtable
struct IDirect3DInterface7 {
    /* 0x00 */ virtual HRESULT __stdcall QueryInterface(void *, void * *) = 0;
    /* 0x04 */ virtual ULONG __stdcall AddRef() = 0;
    /* 0x08 */ virtual ULONG __stdcall Release() = 0;
    /* 0x0C */ virtual HRESULT __stdcall EnumDevices(void *, LPVOID) = 0;
    /* 0x10 */ virtual HRESULT __stdcall CreateLight(void * *, struct IUnknown *) = 0;
    /* 0x14 */ virtual HRESULT __stdcall CreateMaterial(void * *, struct IUnknown *) = 0;
    /* 0x18 */ virtual HRESULT __stdcall CreateViewport(struct IDirect3DViewport3 * *, struct IUnknown *) = 0;
    /* 0x1C */ virtual HRESULT __stdcall FindDevice(void *, void *) = 0;
    /* 0x20 */ virtual HRESULT __stdcall CreateDevice(void *, struct IDirectDrawSurface7 *, struct IDirect3DDevice * *, struct IUnknown *) = 0;
    /* 0x24 */ virtual HRESULT __stdcall CreateVertexBuffer(void *, struct IDirect3DVertexBuffer * *, DWORD, struct IUnknown *) = 0;
    /* 0x28 */ virtual HRESULT __stdcall EnumZBufferFormats(void *, void *, LPVOID) = 0;
    /* 0x2C */ virtual HRESULT __stdcall EvictManagedTextures() = 0;
};
#endif // D2_DEFINED_IDirect3DInterface7
