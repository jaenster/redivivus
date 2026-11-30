// Storm's Win32-on-Mac layer: the DirectDraw and DirectSound shim (Win32_DirectSound.cpp).
//
// The Mac build has no COM: IDirectSound, IDirectSoundBuffer and IKsPropertySet are the
// layer's own records, with no vtable, and each method is a function the caller calls
// directly with the object as its first argument. D2Sound's SOUNDSMP_Play calls
// IDirectSoundBuffer_Play at 002e92c2 (call 00033344), SOUNDSMP_SetVolume calls
// IDirectSoundBuffer_SetVolume at 002e9156, SOUNDSMP_ClearBuffer IDirectSoundBuffer_Unlock at
// 002e8bfb; no caller loads a method from the object. The callers pass the full Win32 argument
// lists (Unlock five, CreateSoundBuffer four), which the methods declare here whether or not
// they read them.
//
// The shared code spells each call as the Windows build makes it, `p->Play(...)` through the
// COM interface classes of the shared headers. On the Mac the records below stand in for those
// classes (D2_DEFINED_I*): each method is a plain inline member forwarding to the layer's
// function, so the call compiles to the direct call the 1.14d Mac build makes. The shared code's
// IDirectSound3DBuffer has no Mac counterpart: the layer's QueryInterface answers
// E_NOINTERFACE, and the Mac D2Sound has no 3D buffer.
#pragma once

#include "Win32Mac.h"

#if !defined(_WIN32) && D2_MAC_CARBON

struct IDirectSound;
struct IDirectSoundBuffer;

// 1.14d mac: 00032b50
int DirectDrawCreate(void* lpGuid, int** ppObject, void* pUnkOuter);
// 1.14d mac: 00032b83
int32_t DirectSoundCreate(void* lpGuid, IDirectSound** ppDS, void* pUnkOuter);

// ---- IDirectSound ----
int32_t IDirectSound_Release(IDirectSound* pDirectSound);
int32_t IDirectSound_CreateSoundBuffer(IDirectSound* pDirectSound, const uint32_t* pBufferDesc,
                                       IDirectSoundBuffer** ppBuffer, void* pUnkOuter);
int32_t IDirectSound_GetCaps(IDirectSound* pDirectSound, uint32_t* pCaps);
int32_t IDirectSound_SetCooperativeLevel(void* pDirectSound, void* pWindow, uint32_t dwLevel);

// ---- IDirectSoundBuffer ----
int32_t IDirectSoundBuffer_QueryInterface(void* pBuffer, void* pIid, void** ppInterface);
int32_t IDirectSoundBuffer_Release(IDirectSoundBuffer* pBuffer);
int32_t IDirectSoundBuffer_GetCaps(IDirectSoundBuffer* pBuffer, uint32_t* pCaps);
int32_t IDirectSoundBuffer_GetCurrentPosition(IDirectSoundBuffer* pBuffer, DWORD* pdwPlayCursor,
                                              DWORD* pdwWriteCursor);
int32_t IDirectSoundBuffer_GetStatus(IDirectSoundBuffer* pBuffer, DWORD* pdwStatus);
int32_t IDirectSoundBuffer_Lock(IDirectSoundBuffer* pBuffer, int dwOffset, int dwBytes, int* ppvAudioPtr1,
                                int* pdwAudioBytes1, int* ppvAudioPtr2, int* pdwAudioBytes2, uint32_t dwFlags);
int32_t IDirectSoundBuffer_Play(IDirectSoundBuffer* pBuffer, DWORD dwReserved1, DWORD dwReserved2, uint32_t dwFlags);
int32_t IDirectSoundBuffer_SetCurrentPosition(IDirectSoundBuffer* pBuffer, DWORD dwNewPosition);
int32_t IDirectSoundBuffer_SetFormat(IDirectSoundBuffer* pBuffer, const void* pFormat);
int32_t IDirectSoundBuffer_SetVolume(IDirectSoundBuffer* pBuffer, int nVolume);
int32_t IDirectSoundBuffer_SetPan(IDirectSoundBuffer* pBuffer, int nPan);
int32_t IDirectSoundBuffer_Stop(IDirectSoundBuffer* pBuffer);
int32_t IDirectSoundBuffer_Unlock(IDirectSoundBuffer* pBuffer, void* pvAudioPtr1, DWORD dwAudioBytes1,
                                  void* pvAudioPtr2, DWORD dwAudioBytes2);
int32_t IDirectSoundBuffer_Restore(void* pBuffer);

// ---- IKsPropertySet ----
int32_t IKsPropertySet_Release(void* pObject);
int32_t IKsPropertySet_Set(void* pPropSet, void* pGuid, uint32_t dwPropId, void* pInstanceData,
                           uint32_t nInstanceLength, void* pPropertyData, uint32_t nDataLength);
int32_t IKsPropertySet_QuerySupport(void* pPropSet, void* pGuid, uint32_t dwPropId, uint32_t* pTypeSupport);

// ---- the interfaces the shared code calls ----
// The layer's own file (Win32_DirectSound.cpp) defines these records with their data instead.
#ifndef D2_WIN32MAC_DIRECTSOUND_LAYER
#define D2_DEFINED_IDirectSound
struct IDirectSound {
    int32_t Release() { return IDirectSound_Release(this); }
    int32_t CreateSoundBuffer(void* pDesc, void** ppBuffer, void* pUnkOuter) {
        return IDirectSound_CreateSoundBuffer(this, (const uint32_t*)pDesc, (IDirectSoundBuffer**)ppBuffer, pUnkOuter);
    }
    int32_t GetCaps(void* pCaps) { return IDirectSound_GetCaps(this, (uint32_t*)pCaps); }
    int32_t SetCooperativeLevel(void* pWindow, DWORD dwLevel) {
        return IDirectSound_SetCooperativeLevel(this, pWindow, dwLevel);
    }
};

#define D2_DEFINED_IDirectSoundBuffer
struct IDirectSoundBuffer {
    int32_t QueryInterface(void* pIid, void** ppInterface) {
        return IDirectSoundBuffer_QueryInterface(this, pIid, ppInterface);
    }
    int32_t Release() { return IDirectSoundBuffer_Release(this); }
    int32_t GetCaps(void* pCaps) { return IDirectSoundBuffer_GetCaps(this, (uint32_t*)pCaps); }
    int32_t GetCurrentPosition(void* pdwPlayCursor, void* pdwWriteCursor) {
        return IDirectSoundBuffer_GetCurrentPosition(this, (DWORD*)pdwPlayCursor, (DWORD*)pdwWriteCursor);
    }
    int32_t GetStatus(void* pdwStatus) { return IDirectSoundBuffer_GetStatus(this, (DWORD*)pdwStatus); }
    int32_t Lock(DWORD dwOffset, DWORD dwBytes, void* ppvAudioPtr1, void* pdwAudioBytes1, void* ppvAudioPtr2,
                 void* pdwAudioBytes2, DWORD dwFlags) {
        return IDirectSoundBuffer_Lock(this, dwOffset, dwBytes, (int*)ppvAudioPtr1, (int*)pdwAudioBytes1,
                                       (int*)ppvAudioPtr2, (int*)pdwAudioBytes2, dwFlags);
    }
    int32_t Play(DWORD dwReserved1, DWORD dwReserved2, DWORD dwFlags) {
        return IDirectSoundBuffer_Play(this, dwReserved1, dwReserved2, dwFlags);
    }
    int32_t SetCurrentPosition(DWORD dwNewPosition) { return IDirectSoundBuffer_SetCurrentPosition(this, dwNewPosition); }
    int32_t SetFormat(void* pFormat) { return IDirectSoundBuffer_SetFormat(this, pFormat); }
    int32_t SetVolume(LONG nVolume) { return IDirectSoundBuffer_SetVolume(this, nVolume); }
    int32_t SetPan(LONG nPan) { return IDirectSoundBuffer_SetPan(this, nPan); }
    int32_t Stop() { return IDirectSoundBuffer_Stop(this); }
    int32_t Unlock(void* pvAudioPtr1, DWORD dwAudioBytes1, void* pvAudioPtr2, DWORD dwAudioBytes2) {
        return IDirectSoundBuffer_Unlock(this, pvAudioPtr1, dwAudioBytes1, pvAudioPtr2, dwAudioBytes2);
    }
    int32_t Restore() { return IDirectSoundBuffer_Restore(this); }
};

#define D2_DEFINED_IKsPropertySet
struct IKsPropertySet {
    int32_t Release() { return IKsPropertySet_Release(this); }
    int32_t Set(void* pGuid, uint32_t dwPropId, void* pInstanceData, uint32_t nInstanceLength, void* pPropertyData,
                uint32_t nDataLength) {
        return IKsPropertySet_Set(this, pGuid, dwPropId, pInstanceData, nInstanceLength, pPropertyData, nDataLength);
    }
    int32_t QuerySupport(void* pGuid, uint32_t dwPropId, void* pTypeSupport) {
        return IKsPropertySet_QuerySupport(this, pGuid, dwPropId, (uint32_t*)pTypeSupport);
    }
};
#endif  // D2_WIN32MAC_DIRECTSOUND_LAYER

#endif  // D2_OS_MAC
