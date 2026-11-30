// The DirectSound COM interfaces D2Sound and Storm's SFile streams call, as C++ classes: pure
// virtual __stdcall methods in the SDK's slot order, so a call reads p->Play(...) as the
// original's C++ calls through dsound.h's interfaces did. Included only by the TUs that call
// them, first, so the module headers' C records of the same types (their D2_DEFINED_ guards)
// stay out of those TUs and every other TU sees exactly the declarations it saw before.
// The macOS DirectSound layer (Source/StormMac/Win32Posix/DirectSound.cpp) implements these
// tables in C; Carbon's Win32MacDirectSound.h gives its own records first.
#pragma once

#include "Source/D2Headers/d2_platform.h"

// dsound.h's buffer description, for the callers outside D2Sound (Storm's SFileDdaBeginEx).
#ifndef D2_DEFINED_DSBUFFERDESC
#define D2_DEFINED_DSBUFFERDESC
struct DSBUFFERDESC {
    /* 0x00 */ DWORD dwSize;
    /* 0x04 */ DWORD dwFlags;
    /* 0x08 */ DWORD dwBufferBytes;
    /* 0x0C */ DWORD dwReserved;
    /* 0x10 */ WAVEFORMATEX * lpwfxFormat;
};
#endif // D2_DEFINED_DSBUFFERDESC

#ifndef D2_DEFINED_IDirectSound
#define D2_DEFINED_IDirectSound
#define D2_DEFINED_IDirectSoundVtbl
struct IDirectSound {
    /* 0x00 */ virtual HRESULT __stdcall QueryInterface(GUID *, void * *) = 0;
    /* 0x04 */ virtual ULONG __stdcall AddRef() = 0;
    /* 0x08 */ virtual ULONG __stdcall Release() = 0;
    /* 0x0C */ virtual HRESULT __stdcall CreateSoundBuffer(void *, void * *, void *) = 0;
    /* 0x10 */ virtual HRESULT __stdcall GetCaps(void *) = 0;
    /* 0x14 */ virtual HRESULT __stdcall DuplicateSoundBuffer() = 0; // signature not recovered
    /* 0x18 */ virtual HRESULT __stdcall SetCooperativeLevel(HWND, DWORD) = 0;
    /* 0x1C */ virtual HRESULT __stdcall Compact() = 0; // signature not recovered
    /* 0x20 */ virtual HRESULT __stdcall GetSpeakerConfig() = 0; // signature not recovered
    /* 0x24 */ virtual HRESULT __stdcall SetSpeakerConfig() = 0; // signature not recovered
    /* 0x28 */ virtual HRESULT __stdcall Initialize() = 0; // signature not recovered
};
#endif // D2_DEFINED_IDirectSound

#ifndef D2_DEFINED_IDirectSoundBuffer
#define D2_DEFINED_IDirectSoundBuffer
#define D2_DEFINED_IDirectSoundBufferVtbl
struct IDirectSoundBuffer {
    /* 0x00 */ virtual HRESULT __stdcall QueryInterface(GUID *, void * *) = 0;
    /* 0x04 */ virtual ULONG __stdcall AddRef() = 0;
    /* 0x08 */ virtual ULONG __stdcall Release() = 0;
    /* 0x0C */ virtual HRESULT __stdcall GetCaps(void *) = 0;
    /* 0x10 */ virtual HRESULT __stdcall GetCurrentPosition(DWORD *, DWORD *) = 0;
    /* 0x14 */ virtual HRESULT __stdcall GetFormat() = 0; // signature not recovered
    /* 0x18 */ virtual HRESULT __stdcall GetVolume(LONG *) = 0;
    /* 0x1C */ virtual HRESULT __stdcall GetPan(LONG *) = 0;
    /* 0x20 */ virtual HRESULT __stdcall GetFrequency() = 0; // signature not recovered
    /* 0x24 */ virtual HRESULT __stdcall GetStatus(DWORD *) = 0;
    /* 0x28 */ virtual HRESULT __stdcall Initialize() = 0; // signature not recovered
    /* 0x2C */ virtual HRESULT __stdcall Lock(DWORD, DWORD, void * *, DWORD *, void * *, DWORD *, DWORD) = 0;
    /* 0x30 */ virtual HRESULT __stdcall Play(DWORD, DWORD, DWORD) = 0;
    /* 0x34 */ virtual HRESULT __stdcall SetCurrentPosition(DWORD) = 0;
    /* 0x38 */ virtual HRESULT __stdcall SetFormat(void *) = 0;
    /* 0x3C */ virtual HRESULT __stdcall SetVolume(LONG) = 0;
    /* 0x40 */ virtual HRESULT __stdcall SetPan(LONG) = 0;
    /* 0x44 */ virtual HRESULT __stdcall SetFrequency() = 0; // signature not recovered
    /* 0x48 */ virtual HRESULT __stdcall Stop() = 0;
    /* 0x4C */ virtual HRESULT __stdcall Unlock(void *, DWORD, void *, DWORD) = 0;
    /* 0x50 */ virtual HRESULT __stdcall Restore() = 0;
};
#endif // D2_DEFINED_IDirectSoundBuffer

#ifndef D2_DEFINED_IDirectSound3DBuffer
#define D2_DEFINED_IDirectSound3DBuffer
#define D2_DEFINED_IDirectSound3DBufferVtbl
struct IDirectSound3DBuffer {
    /* 0x00 */ virtual HRESULT __stdcall QueryInterface(GUID *, void * *) = 0;
    /* 0x04 */ virtual ULONG __stdcall AddRef() = 0;
    /* 0x08 */ virtual ULONG __stdcall Release() = 0;
    /* 0x0C */ virtual HRESULT __stdcall GetAllParameters() = 0; // signature not recovered
    /* 0x10 */ virtual HRESULT __stdcall GetConeAngles() = 0; // signature not recovered
    /* 0x14 */ virtual HRESULT __stdcall GetConeOrientation() = 0; // signature not recovered
    /* 0x18 */ virtual HRESULT __stdcall GetConeOutsideVolume() = 0; // signature not recovered
    /* 0x1C */ virtual HRESULT __stdcall GetMaxDistance() = 0; // signature not recovered
    /* 0x20 */ virtual HRESULT __stdcall GetMinDistance() = 0; // signature not recovered
    /* 0x24 */ virtual HRESULT __stdcall GetMode() = 0; // signature not recovered
    /* 0x28 */ virtual HRESULT __stdcall GetPosition() = 0; // signature not recovered
    /* 0x2C */ virtual HRESULT __stdcall GetVelocity() = 0; // signature not recovered
    /* 0x30 */ virtual HRESULT __stdcall SetAllParameters() = 0; // signature not recovered
    /* 0x34 */ virtual HRESULT __stdcall SetConeAngles() = 0; // signature not recovered
    /* 0x38 */ virtual HRESULT __stdcall SetConeOrientation() = 0; // signature not recovered
    /* 0x3C */ virtual HRESULT __stdcall SetConeOutsideVolume() = 0; // signature not recovered
    /* 0x40 */ virtual HRESULT __stdcall SetMaxDistance(float, DWORD) = 0;
    /* 0x44 */ virtual HRESULT __stdcall SetMinDistance(float, DWORD) = 0;
    /* 0x48 */ virtual HRESULT __stdcall SetMode() = 0; // signature not recovered
    /* 0x4C */ virtual HRESULT __stdcall SetPosition(float, float, float, DWORD) = 0;
    /* 0x50 */ virtual HRESULT __stdcall SetVelocity() = 0; // signature not recovered
};
#endif // D2_DEFINED_IDirectSound3DBuffer

#ifndef D2_DEFINED_IKsPropertySet
#define D2_DEFINED_IKsPropertySet
#define D2_DEFINED_IKsPropertySetVtbl
struct IKsPropertySet {
    /* 0x00 */ virtual HRESULT __stdcall QueryInterface(GUID *, void * *) = 0;
    /* 0x04 */ virtual ULONG __stdcall AddRef() = 0;
    /* 0x08 */ virtual ULONG __stdcall Release() = 0;
    /* 0x0C */ virtual HRESULT __stdcall Get() = 0; // signature not recovered
    /* 0x10 */ virtual HRESULT __stdcall Set(void *, ULONG, void *, ULONG, void *, ULONG) = 0;
    /* 0x14 */ virtual HRESULT __stdcall QuerySupport(void *, ULONG, ULONG *) = 0;
};
#endif // D2_DEFINED_IKsPropertySet
