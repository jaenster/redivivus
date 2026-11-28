// Win32Posix: a test of the DirectSound layer (DirectSound.cpp) through the COM vtables, as
// D2Sound calls them: the primary buffer and its format, secondary buffers, Lock/Unlock with a
// wrap, volume and pan in hundredths of a decibel, frequency, cursors, looping and one-shot
// ends. The mixed samples are checked with the device paused (DirectSoundMixer.h), then a
// generated tone plays through the real device stream for the cursor to move in real time.
//
// The d2_directsound_test target (cmake/mac-modern.cmake). Run with SDL's dummy audio driver:
// SDL_AUDIO_DRIVER=dummy ./d2_directsound_test (it sets it when the variable is unset). Exits 0
// when every check passes.
#if !defined(_WIN32) && D2_BACKEND_POSIX

#include "Source/StormMac/Win32Posix/DirectSoundMixer.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

namespace {

// The COM records as the shared headers declare them (D2Sound.h, Storm.h, Sound.h).
struct DSVtbl {
    HRESULT (*QueryInterface)(void*, GUID*, void**);
    ULONG (*AddRef)(void*);
    ULONG (*Release)(void*);
    HRESULT (*CreateSoundBuffer)(void*, void*, void**, void*);
    HRESULT (*GetCaps)(void*, void*);
    void* DuplicateSoundBuffer;
    HRESULT (*SetCooperativeLevel)(void*, HWND, DWORD);
    void* Compact;
    void* GetSpeakerConfig;
    void* SetSpeakerConfig;
    void* Initialize;
};
struct DS {
    DSVtbl* lpVtbl;
};
struct DSBVtbl {
    HRESULT (*QueryInterface)(void*, GUID*, void**);
    ULONG (*AddRef)(void*);
    ULONG (*Release)(void*);
    HRESULT (*GetCaps)(void*, void*);
    HRESULT (*GetCurrentPosition)(void*, DWORD*, DWORD*);
    void* GetFormat;
    HRESULT (*GetVolume)(void*, LONG*);
    HRESULT (*GetPan)(void*, LONG*);
    void* GetFrequency;
    HRESULT (*GetStatus)(void*, DWORD*);
    void* Initialize;
    HRESULT (*Lock)(void*, DWORD, DWORD, void**, DWORD*, void**, DWORD*, DWORD);
    HRESULT (*Play)(void*, DWORD, DWORD, DWORD);
    HRESULT (*SetCurrentPosition)(void*, DWORD);
    HRESULT (*SetFormat)(void*, void*);
    HRESULT (*SetVolume)(void*, LONG);
    HRESULT (*SetPan)(void*, LONG);
    // Not in the shared header's typed slots (void* there); the layer implements it.
    HRESULT (*SetFrequency)(void*, DWORD);
    HRESULT (*Stop)(void*);
    HRESULT (*Unlock)(void*, void*, DWORD, void*, DWORD);
    HRESULT (*Restore)(void*);
};
struct DSB {
    DSBVtbl* lpVtbl;
};
struct DS3DVtbl {
    HRESULT (*QueryInterface)(void*, GUID*, void**);
    ULONG (*AddRef)(void*);
    ULONG (*Release)(void*);
    void* aGet[7];
    HRESULT (*GetPosition)(void*, float*);
    void* GetVelocity;
    void* aSet[1];
    HRESULT (*SetConeAngles)(void*, DWORD, DWORD, DWORD);
    HRESULT (*SetConeOrientation)(void*, float, float, float, DWORD);
    HRESULT (*SetConeOutsideVolume)(void*, LONG, DWORD);
    HRESULT (*SetMaxDistance)(void*, float, DWORD);
    HRESULT (*SetMinDistance)(void*, float, DWORD);
    HRESULT (*SetMode)(void*, DWORD, DWORD);
    HRESULT (*SetPosition)(void*, float, float, float, DWORD);
    void* SetVelocity;
};
// IDirectSound3DListener, 18 slots.
struct DS3DLVtbl {
    HRESULT (*QueryInterface)(void*, GUID*, void**);
    ULONG (*AddRef)(void*);
    ULONG (*Release)(void*);
    void* aGet[7];
    void* aSet[3];
    HRESULT (*SetOrientation)(void*, float, float, float, float, float, float, DWORD);
    HRESULT (*SetPosition)(void*, float, float, float, DWORD);
    HRESULT (*SetRolloffFactor)(void*, float, DWORD);
    void* SetVelocity;
    HRESULT (*CommitDeferredSettings)(void*);
};
struct DS3DL {
    DS3DLVtbl* lpVtbl;
};
struct DS3D {
    DS3DVtbl* lpVtbl;
};
struct BufferDesc {
    DWORD dwSize;
    DWORD dwFlags;
    DWORD dwBufferBytes;
    DWORD dwReserved;
    WAVEFORMATEX* lpwfxFormat;
};
struct BufferCaps {
    DWORD dwSize;
    DWORD dwFlags;
    DWORD dwBufferBytes;
    DWORD dwUnlockTransferRate;
    DWORD dwPlayCpuOverhead;
};
struct DeviceCaps {
    DWORD dwSize;
    DWORD dwFlags;
    DWORD dwMinSecondarySampleRate;
    DWORD dwMaxSecondarySampleRate;
    DWORD dwPrimaryBuffers;
    DWORD aRest[19];
};

constexpr HRESULT kInvalidParam = (HRESULT)0x80070057;
constexpr HRESULT kControlUnavail = (HRESULT)0x8878001E;
constexpr HRESULT kNoInterface = (HRESULT)0x80004002;
GUID gIID_Listener = {0x279AFA84, 0x4981, 0x11CE, {0xA5, 0x21, 0x00, 0x20, 0xAF, 0x0B, 0xE5, 0x60}};
GUID gIID_3D = {0x279AFA86, 0x4981, 0x11CE, {0xA5, 0x21, 0x00, 0x20, 0xAF, 0x0B, 0xE5, 0x60}};
GUID gIID_KsPropertySet = {0x31EFAC30, 0x515C, 0x11D0, {0xA9, 0xAA, 0x00, 0xAA, 0x00, 0x61, 0xBE, 0x93}};

int gnChecks = 0;
int gnFailures = 0;

void Check(bool bOk, const char* szWhat, double fGot = 0, double fWant = 0) {
    gnChecks++;
    if (!bOk) {
        gnFailures++;
        printf("FAIL %s (got %g, want %g)\n", szWhat, fGot, fWant);
    }
}
void CheckEq(long nGot, long nWant, const char* szWhat) {
    Check(nGot == nWant, szWhat, (double)nGot, (double)nWant);
}
void CheckNear(double fGot, double fWant, double fTolerance, const char* szWhat) {
    Check(fabs(fGot - fWant) <= fTolerance, szWhat, fGot, fWant);
}

double NowSeconds() {
    struct timespec tNow;
    clock_gettime(CLOCK_MONOTONIC, &tNow);
    return (double)tNow.tv_sec + (double)tNow.tv_nsec * 1e-9;
}

void SleepMs(int nMs) {
    struct timespec tSleep = {nMs / 1000, (long)(nMs % 1000) * 1000000};
    nanosleep(&tSleep, nullptr);
}

WAVEFORMATEX Format(WORD nChannels, WORD nBits, DWORD nRate) {
    WAVEFORMATEX tFormat;
    memset(&tFormat, 0, sizeof(tFormat));
    tFormat.wFormatTag = 1;
    tFormat.nChannels = nChannels;
    tFormat.nSamplesPerSec = nRate;
    tFormat.wBitsPerSample = nBits;
    tFormat.nBlockAlign = (WORD)(nChannels * nBits / 8);
    tFormat.nAvgBytesPerSec = nRate * tFormat.nBlockAlign;
    return tFormat;
}

DSB* CreateBuffer(DS* pDS, DWORD dwFlags, WAVEFORMATEX* pFormat, DWORD dwBytes, HRESULT* phResult = nullptr) {
    BufferDesc tDesc;
    memset(&tDesc, 0, sizeof(tDesc));
    tDesc.dwSize = sizeof(tDesc);
    tDesc.dwFlags = dwFlags;
    tDesc.dwBufferBytes = dwBytes;
    tDesc.lpwfxFormat = pFormat;
    DSB* pBuffer = nullptr;
    HRESULT hResult = pDS->lpVtbl->CreateSoundBuffer(pDS, &tDesc, (void**)&pBuffer, nullptr);
    if (phResult) {
        *phResult = hResult;
    }
    return hResult >= 0 ? pBuffer : nullptr;
}

// Fills a 16-bit mono buffer with one value through Lock/Unlock.
void Fill16(DSB* pBuffer, DWORD dwBytes, int16_t nValue) {
    void* p1;
    DWORD n1;
    CheckEq(pBuffer->lpVtbl->Lock(pBuffer, 0, dwBytes, &p1, &n1, nullptr, nullptr, 0), 0, "lock to fill");
    for (DWORD i = 0; i < n1 / 2; i++) {
        ((int16_t*)p1)[i] = nValue;
    }
    pBuffer->lpVtbl->Unlock(pBuffer, p1, n1, nullptr, 0);
}

DWORD PlayCursor(DSB* pBuffer) {
    DWORD dwPlay = 0xdeadbeef, dwWrite = 0xdeadbeef;
    pBuffer->lpVtbl->GetCurrentPosition(pBuffer, &dwPlay, &dwWrite);
    return dwPlay;
}

DWORD Status(DSB* pBuffer) {
    DWORD dwStatus = 0xdeadbeef;
    pBuffer->lpVtbl->GetStatus(pBuffer, &dwStatus);
    return dwStatus;
}

float gaMix[2 * 4096];

void TestMixer(DS* pDS, IDirectSound* pDevice) {
    Win32PosixDirectSound::PauseDevice(pDevice, true);
    // Let a callback that was running finish before the buffers are touched.
    SleepMs(50);

    // A DC buffer of 0.5: the mixer at the buffer's own rate copies it to both sides.
    WAVEFORMATEX tMono16 = Format(1, 16, 22050);
    DSB* pBuffer = CreateBuffer(pDS, 0xe0, &tMono16, 200);
    Check(pBuffer != nullptr, "create a 16-bit mono buffer");
    Fill16(pBuffer, 200, 16384);
    CheckEq(pBuffer->lpVtbl->Play(pBuffer, 0, 0, 0), 0, "play one-shot");
    CheckEq(Status(pBuffer), 1, "status playing");
    Win32PosixDirectSound::Mix(pDevice, gaMix, 40);
    CheckNear(gaMix[0], 0.5, 1e-6, "left of a DC buffer");
    CheckNear(gaMix[79], 0.5, 1e-6, "right of a DC buffer");
    CheckEq(PlayCursor(pBuffer), 80, "cursor after 40 frames");

    // -6 dB: 10^(-600/2000).
    CheckEq(pBuffer->lpVtbl->SetVolume(pBuffer, -600), 0, "SetVolume -600");
    LONG lVolume = 0;
    pBuffer->lpVtbl->GetVolume(pBuffer, &lVolume);
    CheckEq(lVolume, -600, "GetVolume");
    Win32PosixDirectSound::Mix(pDevice, gaMix, 10);
    CheckNear(gaMix[0], 0.5 * pow(10.0, -0.3), 1e-5, "volume -600 level");
    CheckEq(pBuffer->lpVtbl->SetVolume(pBuffer, -10001), kInvalidParam, "SetVolume below the minimum");
    CheckEq(pBuffer->lpVtbl->SetVolume(pBuffer, 1), kInvalidParam, "SetVolume above 0");

    // Pan: right attenuates the left side, left the right side; full is silence.
    pBuffer->lpVtbl->SetVolume(pBuffer, 0);
    CheckEq(pBuffer->lpVtbl->SetPan(pBuffer, 2000), 0, "SetPan 2000");
    Win32PosixDirectSound::Mix(pDevice, gaMix, 10);
    CheckNear(gaMix[0], 0.5 * 0.1, 1e-5, "pan right: left level");
    CheckNear(gaMix[1], 0.5, 1e-6, "pan right: right level");
    pBuffer->lpVtbl->SetPan(pBuffer, -10000);
    Win32PosixDirectSound::Mix(pDevice, gaMix, 10);
    CheckNear(gaMix[0], 0.5, 1e-6, "full left: left level");
    CheckNear(gaMix[1], 0.0, 1e-9, "full left: right silent");
    CheckEq(pBuffer->lpVtbl->SetPan(pBuffer, 10001), kInvalidParam, "SetPan out of range");
    LONG lPan = 0;
    pBuffer->lpVtbl->GetPan(pBuffer, &lPan);
    CheckEq(lPan, -10000, "GetPan");
    pBuffer->lpVtbl->SetPan(pBuffer, 0);

    // The one-shot end: 100 frames, 70 consumed; 30 more play, the rest is silence, the
    // buffer stops and its cursor goes back to 0.
    CheckEq(PlayCursor(pBuffer), 140, "cursor after 70 frames");
    Win32PosixDirectSound::Mix(pDevice, gaMix, 100);
    CheckNear(gaMix[2 * 29], 0.5, 1e-6, "last frame of a one-shot");
    CheckNear(gaMix[2 * 30], 0.0, 1e-9, "silence after a one-shot");
    CheckEq(Status(pBuffer), 0, "one-shot stopped at its end");
    CheckEq(PlayCursor(pBuffer), 0, "one-shot cursor back at 0");

    // Looping: 250 frames of a 100-frame buffer wrap twice and end at frame 50.
    CheckEq(pBuffer->lpVtbl->Play(pBuffer, 0, 0, 1), 0, "play looping");
    CheckEq(Status(pBuffer), 5, "status playing and looping");
    Win32PosixDirectSound::Mix(pDevice, gaMix, 250);
    CheckEq(PlayCursor(pBuffer), 100, "looping cursor wraps");
    CheckNear(gaMix[2 * 249], 0.5, 1e-6, "looping keeps playing");
    CheckEq(Status(pBuffer), 5, "still looping");

    // Stop pauses; SetCurrentPosition moves the cursor (frame-aligned).
    CheckEq(pBuffer->lpVtbl->Stop(pBuffer), 0, "Stop");
    CheckEq(Status(pBuffer), 0, "stopped");
    CheckEq(PlayCursor(pBuffer), 100, "Stop keeps the cursor");
    Win32PosixDirectSound::Mix(pDevice, gaMix, 10);
    CheckNear(gaMix[0], 0.0, 1e-9, "a stopped buffer is silent");
    CheckEq(pBuffer->lpVtbl->SetCurrentPosition(pBuffer, 31), 0, "SetCurrentPosition");
    CheckEq(PlayCursor(pBuffer), 30, "cursor aligned to a frame");
    CheckEq(pBuffer->lpVtbl->SetCurrentPosition(pBuffer, 200), kInvalidParam, "SetCurrentPosition past the end");

    // Frequency: twice the rate moves twice as fast.
    pBuffer->lpVtbl->SetCurrentPosition(pBuffer, 0);
    CheckEq(pBuffer->lpVtbl->SetFrequency(pBuffer, 44100), 0, "SetFrequency");
    pBuffer->lpVtbl->Play(pBuffer, 0, 0, 1);
    Win32PosixDirectSound::Mix(pDevice, gaMix, 25);
    CheckEq(PlayCursor(pBuffer), 100, "cursor at twice the rate");
    CheckEq(pBuffer->lpVtbl->SetFrequency(pBuffer, 50), kInvalidParam, "SetFrequency below the minimum");
    pBuffer->lpVtbl->Stop(pBuffer);

    // Lock across the end: the first part to the end, the second from the start.
    void *p1, *p2;
    DWORD n1, n2;
    CheckEq(pBuffer->lpVtbl->Lock(pBuffer, 150, 100, &p1, &n1, &p2, &n2, 0), 0, "Lock across the end");
    CheckEq(n1, 50, "first part to the end");
    CheckEq(n2, 50, "second part from the start");
    Check(p2 != nullptr && (uint8_t*)p1 - (uint8_t*)p2 == 150, "the parts are the buffer's own memory");
    pBuffer->lpVtbl->Unlock(pBuffer, p1, n1, p2, n2);
    CheckEq(pBuffer->lpVtbl->Lock(pBuffer, 150, 100, &p1, &n1, nullptr, nullptr, 0), 0, "Lock without a second part");
    CheckEq(n1, 50, "only the first part");
    CheckEq(pBuffer->lpVtbl->Lock(pBuffer, 0, 201, &p1, &n1, nullptr, nullptr, 0), kInvalidParam, "Lock more than the buffer");
    CheckEq(pBuffer->lpVtbl->Lock(pBuffer, 0, 0, &p1, &n1, nullptr, nullptr, 2), 0, "Lock the entire buffer");
    CheckEq(n1, 200, "entire buffer size");

    // No 3D interface on a buffer made without DSBCAPS_CTRL3D.
    void* p3D = nullptr;
    CheckEq(pBuffer->lpVtbl->QueryInterface(pBuffer, &gIID_3D, &p3D), kNoInterface, "no 3D without CTRL3D");
    BufferCaps tCaps;
    memset(&tCaps, 0, sizeof(tCaps));
    tCaps.dwSize = sizeof(tCaps);
    CheckEq(pBuffer->lpVtbl->GetCaps(pBuffer, &tCaps), 0, "buffer GetCaps");
    CheckEq(tCaps.dwBufferBytes, 200, "buffer caps size");
    CheckEq(tCaps.dwFlags & 0xe0, 0xe0, "buffer caps flags");
    CheckEq(pBuffer->lpVtbl->Release(pBuffer), 0, "release the buffer");

    // 8-bit stereo: 0xC0 is +0.5, 0x40 is -0.5.
    WAVEFORMATEX tStereo8 = Format(2, 8, 22050);
    DSB* pStereo = CreateBuffer(pDS, 0x80, &tStereo8, 64);
    Check(pStereo != nullptr, "create an 8-bit stereo buffer");
    CheckEq(pStereo->lpVtbl->Lock(pStereo, 0, 64, &p1, &n1, nullptr, nullptr, 0), 0, "lock 8-bit");
    for (DWORD i = 0; i < n1; i += 2) {
        ((uint8_t*)p1)[i] = 0xC0;
        ((uint8_t*)p1)[i + 1] = 0x40;
    }
    pStereo->lpVtbl->Unlock(pStereo, p1, n1, nullptr, 0);
    CheckEq(pStereo->lpVtbl->SetPan(pStereo, 0), kControlUnavail, "SetPan without CTRLPAN");
    pStereo->lpVtbl->Play(pStereo, 0, 0, 1);
    Win32PosixDirectSound::Mix(pDevice, gaMix, 4);
    CheckNear(gaMix[0], 0.5, 1e-6, "8-bit left");
    CheckNear(gaMix[1], -0.5, 1e-6, "8-bit right");
    pStereo->lpVtbl->Release(pStereo);

    // A 3D buffer (mono, no pan): its 3D interface takes the game's calls.
    DSB* p3DBuffer = CreateBuffer(pDS, 0x80b4 & ~0x40u, &tMono16, 0x400);
    Check(p3DBuffer != nullptr, "create a 3D buffer");
    if (p3DBuffer) {
        DS3D* pInterface = nullptr;
        CheckEq(p3DBuffer->lpVtbl->QueryInterface(p3DBuffer, &gIID_3D, (void**)&pInterface), 0, "QueryInterface 3D");
        if (pInterface) {
            CheckEq(pInterface->lpVtbl->SetMaxDistance(pInterface, 100.0f, 0), 0, "SetMaxDistance");
            CheckEq(pInterface->lpVtbl->SetMinDistance(pInterface, 2.0f, 0), 0, "SetMinDistance");
            CheckEq(pInterface->lpVtbl->SetPosition(pInterface, 1.0f, 2.0f, 3.0f, 0), 0, "SetPosition");
            void* pEax = nullptr;
            CheckEq(pInterface->lpVtbl->QueryInterface(pInterface, &gIID_KsPropertySet, &pEax), kNoInterface,
                    "no EAX property set");
            CheckEq(pInterface->lpVtbl->Release(pInterface), 1, "release the 3D interface");
        }
        p3DBuffer->lpVtbl->Release(p3DBuffer);
    }
    HRESULT hResult;
    WAVEFORMATEX tStereo16 = Format(2, 16, 22050);
    Check(CreateBuffer(pDS, 0x10, &tStereo16, 0x400, &hResult) == nullptr, "a stereo 3D buffer is refused");
    CheckEq(hResult, kInvalidParam, "stereo 3D buffer error");
    WAVEFORMATEX tBad = Format(1, 12, 22050);
    Check(CreateBuffer(pDS, 0x80, &tBad, 0x400, &hResult) == nullptr, "a 12-bit buffer is refused");

    Win32PosixDirectSound::PauseDevice(pDevice, false);
}

// The 3D math alone: the distance model and the pan (DirectSound.cpp's header).
void TestSpatialise() {
    float fLeft, fRight;
    auto Run = [&](float x, float y, float z, float fMin, float fMax, float fRolloff, bool bMute) {
        float a[3] = {x, y, z};
        Win32PosixDirectSound::Spatialise(a, fMin, fMax, fRolloff, bMute, &fLeft, &fRight);
    };
    Run(0, 0, 1, 2, 100, 1, false);
    CheckNear(fLeft, 1.0, 1e-6, "inside the minimum distance: left");
    CheckNear(fRight, 1.0, 1e-6, "inside the minimum distance: right");
    Run(0, 0, 4, 2, 100, 1, false);
    CheckNear(fLeft, 0.5, 1e-6, "twice the minimum distance: -6 dB");
    Run(0, 0, 4, 2, 100, 2, false);
    CheckNear(fRight, 0.25, 1e-6, "rolloff 2: -12 dB");
    Run(0, 0, 400, 2, 100, 1, false);
    CheckNear(fLeft, 0.02, 1e-6, "held at the maximum distance");
    Run(0, 0, 400, 2, 100, 1, true);
    CheckNear(fLeft + fRight, 0.0, 1e-9, "muted past the maximum distance");
    Run(-3, 0, 0, 2, 100, 1, false);
    CheckNear(fLeft, 2.0 / 3.0, 1e-6, "90 degrees left: the left side");
    CheckNear(fRight, 0.0, 1e-9, "90 degrees left: right silent");
    Run(1, 0, 1, 2, 100, 1, false);
    CheckNear(fLeft, 1.0 - sqrt(0.5), 1e-6, "45 degrees right: left at 1 - sin 45");
    CheckNear(fRight, 1.0, 1e-6, "45 degrees right: right full");
    Run(1, 0, -1, 2, 100, 1, false);
    CheckNear(fLeft, 1.0 - sqrt(0.5), 1e-6, "135 degrees right pans as 45");
    Run(0, 5, 1, 2, 100, 1, false);
    CheckNear(fLeft, 2.0 / sqrt(26.0), 1e-6, "above: the height counts for the distance");
    CheckNear(fLeft, fRight, 1e-9, "above: centred, the vertical axis ignored");
    Run(0, 0, 0, 2, 100, 1, false);
    CheckNear(fLeft, 1.0, 1e-6, "at the listener: centred, full");
    CheckNear(fRight, 1.0, 1e-6, "at the listener: right");
    // The game's own numbers (SOUND_CalculateUnitDirection, D2Client Sound.cpp): a unit at the
    // right edge of an 800-wide screen is x = 400/320, z = 640/320, min 2, max 100.
    Run(1.25f, 0, 2, 2, 100, 1, false);
    double fDistance = sqrt(1.25 * 1.25 + 4.0);
    CheckNear(fRight, 2.0 / fDistance, 1e-6, "screen edge: right side");
    CheckNear(fLeft, 2.0 / fDistance * (1.0 - 1.25 / fDistance), 1e-6, "screen edge: left side");
}

// A 3D buffer through the COM interfaces, as D2Sound drives it: the hardware voices, the levels
// mixed, the listener, deferred settings, the modes and the cone.
void TestSpatial(DS* pDS, IDirectSound* pDevice, DSB* pPrimary) {
    Win32PosixDirectSound::PauseDevice(pDevice, true);
    SleepMs(50);
    DeviceCaps tCaps;
    memset(&tCaps, 0, sizeof(tCaps));
    tCaps.dwSize = 0x60;
    pDS->lpVtbl->GetCaps(pDS, &tCaps);
    DWORD nVoices = tCaps.aRest[(0x2c - 0x14) / 4];
    Check(nVoices >= 16, "at least the 16 hardware 3D buffers D2Sound needs", nVoices, 16);
    CheckEq(tCaps.aRest[(0x38 - 0x14) / 4], nVoices, "all of them free");

    // D2Sound's 3D sample: 0xa0 | 0x14 (volume, frequency, 3D, hardware), mono.
    WAVEFORMATEX tMono16 = Format(1, 16, 22050);
    DSB* pBuffer = CreateBuffer(pDS, 0xb4, &tMono16, 200);
    Check(pBuffer != nullptr, "create D2Sound's 3D sample buffer");
    if (!pBuffer) {
        return;
    }
    pDS->lpVtbl->GetCaps(pDS, &tCaps);
    CheckEq(tCaps.aRest[(0x38 - 0x14) / 4], nVoices - 1, "a hardware buffer takes a voice");
    BufferCaps tBufferCaps;
    memset(&tBufferCaps, 0, sizeof(tBufferCaps));
    tBufferCaps.dwSize = sizeof(tBufferCaps);
    pBuffer->lpVtbl->GetCaps(pBuffer, &tBufferCaps);
    CheckEq(tBufferCaps.dwFlags & 0xc, 0x4, "reported in hardware");
    Fill16(pBuffer, 200, 16384);
    DS3D* p3D = nullptr;
    CheckEq(pBuffer->lpVtbl->QueryInterface(pBuffer, &gIID_3D, (void**)&p3D), 0, "the 3D interface");
    DS3DL* pListener = nullptr;
    CheckEq(pPrimary->lpVtbl->QueryInterface(pPrimary, &gIID_Listener, (void**)&pListener), 0,
            "the listener from a 3D primary buffer");
    if (!p3D || !pListener) {
        return;
    }
    // SOUNDSMP_Reset's distances.
    p3D->lpVtbl->SetMaxDistance(p3D, 100.0f, 0);
    p3D->lpVtbl->SetMinDistance(p3D, 2.0f, 0);
    pBuffer->lpVtbl->Play(pBuffer, 0, 0, 1);

    // (2, 0, 2): distance 2.83, -3 dB; 45 degrees right.
    p3D->lpVtbl->SetPosition(p3D, 2.0f, 0.0f, 2.0f, 0);
    Win32PosixDirectSound::Mix(pDevice, gaMix, 4);
    double fGain = 2.0 / sqrt(8.0);
    CheckNear(gaMix[0], 0.5 * fGain * (1.0 - sqrt(0.5)), 1e-5, "3D mix: left");
    CheckNear(gaMix[1], 0.5 * fGain, 1e-5, "3D mix: right");
    // The volume still applies on top.
    pBuffer->lpVtbl->SetVolume(pBuffer, -600);
    Win32PosixDirectSound::Mix(pDevice, gaMix, 4);
    CheckNear(gaMix[1], 0.5 * fGain * pow(10.0, -0.3), 1e-5, "3D mix with volume -600");
    pBuffer->lpVtbl->SetVolume(pBuffer, 0);

    // Deferred: nothing moves until CommitDeferredSettings.
    p3D->lpVtbl->SetPosition(p3D, -4.0f, 0.0f, 0.0f, 1);
    Win32PosixDirectSound::Mix(pDevice, gaMix, 4);
    CheckNear(gaMix[1], 0.5 * fGain, 1e-5, "a deferred position waits");
    float aPosition[3] = {0, 0, 0};
    p3D->lpVtbl->GetPosition(p3D, aPosition);
    CheckNear(aPosition[0], 2.0, 1e-6, "GetPosition reads the current setting");
    CheckEq(pListener->lpVtbl->CommitDeferredSettings(pListener), 0, "CommitDeferredSettings");
    Win32PosixDirectSound::Mix(pDevice, gaMix, 4);
    CheckNear(gaMix[0], 0.25, 1e-5, "committed: 90 degrees left, -6 dB");
    CheckNear(gaMix[1], 0.0, 1e-9, "committed: right silent");

    // The listener turned to face +x: a source at (0, 0, 4) is now on its left.
    p3D->lpVtbl->SetPosition(p3D, 0.0f, 0.0f, 4.0f, 0);
    pListener->lpVtbl->SetOrientation(pListener, 1, 0, 0, 0, 1, 0, 0);
    Win32PosixDirectSound::Mix(pDevice, gaMix, 4);
    CheckNear(gaMix[0], 0.25, 1e-5, "turned listener: on the left");
    CheckNear(gaMix[1], 0.0, 1e-9, "turned listener: right silent");
    pListener->lpVtbl->SetOrientation(pListener, 0, 0, 1, 0, 1, 0, 0);
    // The listener moved next to the source.
    pListener->lpVtbl->SetPosition(pListener, 0.0f, 0.0f, 3.0f, 0);
    Win32PosixDirectSound::Mix(pDevice, gaMix, 4);
    CheckNear(gaMix[0], 0.5, 1e-5, "moved listener: inside the minimum distance");
    pListener->lpVtbl->SetPosition(pListener, 0.0f, 0.0f, 0.0f, 0);
    pListener->lpVtbl->SetRolloffFactor(pListener, 2.0f, 0);
    Win32PosixDirectSound::Mix(pDevice, gaMix, 4);
    CheckNear(gaMix[0], 0.125, 1e-5, "rolloff 2 at twice the minimum distance");
    pListener->lpVtbl->SetRolloffFactor(pListener, 1.0f, 0);

    // Head-relative: the position is the listener's own, wherever it stands.
    pListener->lpVtbl->SetPosition(pListener, 50.0f, 0.0f, 0.0f, 0);
    p3D->lpVtbl->SetMode(p3D, 1, 0);
    p3D->lpVtbl->SetPosition(p3D, 4.0f, 0.0f, 0.0f, 0);
    Win32PosixDirectSound::Mix(pDevice, gaMix, 4);
    CheckNear(gaMix[1], 0.25, 1e-5, "head-relative: right, -6 dB");
    CheckNear(gaMix[0], 0.0, 1e-9, "head-relative: left silent");
    // Disabled: no 3D processing.
    p3D->lpVtbl->SetMode(p3D, 2, 0);
    Win32PosixDirectSound::Mix(pDevice, gaMix, 4);
    CheckNear(gaMix[0], 0.5, 1e-5, "3D disabled: left");
    CheckNear(gaMix[1], 0.5, 1e-5, "3D disabled: right");
    p3D->lpVtbl->SetMode(p3D, 0, 0);
    pListener->lpVtbl->SetPosition(pListener, 0.0f, 0.0f, 0.0f, 0);

    // The cone: pointing away from the listener, outside the outside angle, -20 dB.
    p3D->lpVtbl->SetPosition(p3D, 0.0f, 0.0f, 1.0f, 0);
    p3D->lpVtbl->SetConeOrientation(p3D, 0.0f, 0.0f, 1.0f, 0);
    CheckEq(p3D->lpVtbl->SetConeAngles(p3D, 90, 180, 0), 0, "SetConeAngles");
    p3D->lpVtbl->SetConeOutsideVolume(p3D, -2000, 0);
    Win32PosixDirectSound::Mix(pDevice, gaMix, 4);
    CheckNear(gaMix[0], 0.05, 1e-5, "outside the cone: -20 dB");
    p3D->lpVtbl->SetConeOrientation(p3D, 0.0f, 0.0f, -1.0f, 0);
    Win32PosixDirectSound::Mix(pDevice, gaMix, 4);
    CheckNear(gaMix[0], 0.5, 1e-5, "inside the cone: full");
    CheckEq(p3D->lpVtbl->SetConeAngles(p3D, 200, 100, 0), kInvalidParam, "inside angle above outside");

    pListener->lpVtbl->Release(pListener);
    p3D->lpVtbl->Release(p3D);
    pBuffer->lpVtbl->Release(pBuffer);
    pDS->lpVtbl->GetCaps(pDS, &tCaps);
    CheckEq(tCaps.aRest[(0x38 - 0x14) / 4], nVoices, "the voice comes back with the buffer");

    // The voices run out as on a card: one more hardware buffer than there are is refused.
    DSB* apVoices[256] = {};
    DWORD nMade = 0;
    while (nMade < 256) {
        HRESULT hResult;
        apVoices[nMade] = CreateBuffer(pDS, 0xb4, &tMono16, 64, &hResult);
        if (!apVoices[nMade]) {
            CheckEq(hResult, (long)(HRESULT)0x8878000A, "DSERR_ALLOCATED when the voices are taken");
            break;
        }
        nMade++;
    }
    CheckEq(nMade, nVoices, "as many hardware buffers as voices");
    DSB* pSoftware = CreateBuffer(pDS, 0xe0, &tMono16, 64);
    Check(pSoftware != nullptr, "a software buffer still fits");
    if (pSoftware) {
        pSoftware->lpVtbl->Release(pSoftware);
    }
    for (DWORD i = 0; i < nMade; i++) {
        apVoices[i]->lpVtbl->Release(apVoices[i]);
    }
    Win32PosixDirectSound::PauseDevice(pDevice, false);
}

// A 441 Hz tone, looping, through the device stream in real time.
void TestTone(DS* pDS) {
    const DWORD nRate = 22050;
    const DWORD nFrames = nRate / 4;  // a quarter second
    WAVEFORMATEX tFormat = Format(1, 16, nRate);
    DSB* pTone = CreateBuffer(pDS, 0xe0, &tFormat, nFrames * 2);
    Check(pTone != nullptr, "create the tone buffer");
    if (!pTone) {
        return;
    }
    void* p1;
    DWORD n1;
    pTone->lpVtbl->Lock(pTone, 0, nFrames * 2, &p1, &n1, nullptr, nullptr, 0);
    for (DWORD i = 0; i < n1 / 2; i++) {
        ((int16_t*)p1)[i] = (int16_t)(12000.0 * sin(2.0 * M_PI * 441.0 * i / nRate));
    }
    pTone->lpVtbl->Unlock(pTone, p1, n1, nullptr, 0);
    pTone->lpVtbl->SetVolume(pTone, -1200);
    CheckEq(pTone->lpVtbl->Play(pTone, 0, 0, 1), 0, "play the tone");
    // The cursor against a monotonic clock: a sleep on a loaded machine (a shared CI runner)
    // overruns, so the audio played is compared with the time that actually went by. An
    // interval longer than half the buffer can hide a whole wrap, so it is left out of both
    // sums rather than counted short.
    DWORD dwLast = PlayCursor(pTone);
    double fLast = NowSeconds();
    double fStart = fLast;
    int nWraps = 0;
    DWORD dwAdvanced = 0;
    double fMeasured = 0.0;
    while (fMeasured < 1.0 && NowSeconds() - fStart < 10.0) {
        SleepMs(25);
        DWORD dwNow = PlayCursor(pTone);
        double fNow = NowSeconds();
        Check(dwNow < nFrames * 2, "cursor inside the buffer", dwNow, nFrames * 2);
        Check(dwNow % 2 == 0, "cursor on a frame", dwNow, 0);
        DWORD dwStep = dwNow < dwLast ? nFrames * 2 - dwLast + dwNow : dwNow - dwLast;
        if (fNow - fLast < 0.125) {
            nWraps += dwNow < dwLast;
            dwAdvanced += dwStep;
            fMeasured += fNow - fLast;
        }
        dwLast = dwNow;
        fLast = fNow;
    }
    // A second of measured play (ten at most of wall time): the quarter-second buffer wrapped
    // about four times, and the audio
    // played matches the time measured, give or take the device's buffering (it pulls in
    // blocks, so a short window runs ahead or behind by a block or two).
    Check(nWraps >= 2, "the looping tone wrapped", nWraps, 4);
    Check(fMeasured >= 0.5, "enough short intervals to measure", fMeasured, 1.0);
    double fPlayed = (double)dwAdvanced / (nRate * 2);
    CheckNear(fPlayed, fMeasured, 0.25 + 0.25 * fMeasured, "seconds played against seconds elapsed");
    CheckEq(Status(pTone), 5, "tone still looping");
    pTone->lpVtbl->Stop(pTone);
    DWORD dwStopped = PlayCursor(pTone);
    SleepMs(100);
    CheckEq(PlayCursor(pTone), dwStopped, "a stopped cursor stays");
    pTone->lpVtbl->Release(pTone);
}

}  // namespace

int main() {
    setvbuf(stdout, nullptr, _IONBF, 0);
    setenv("SDL_AUDIO_DRIVER", "dummy", 0);

    DS* pDS = nullptr;
    HRESULT hResult = DirectSoundCreate(nullptr, (IDirectSound**)&pDS, nullptr);
    CheckEq(hResult, 0, "DirectSoundCreate");
    if (!pDS) {
        printf("FAIL: no device\n");
        return 1;
    }
    CheckEq(pDS->lpVtbl->SetCooperativeLevel(pDS, nullptr, 2), 0, "SetCooperativeLevel");

    // The primary buffer: no memory, takes the format, locks fail (as ClearBuffer expects).
    BufferDesc tPrimaryDesc;
    memset(&tPrimaryDesc, 0, sizeof(tPrimaryDesc));
    tPrimaryDesc.dwSize = sizeof(tPrimaryDesc);
    tPrimaryDesc.dwFlags = 0x11;  // D2Sound's 3D primary buffer: DSBCAPS_PRIMARYBUFFER | DSBCAPS_CTRL3D
    DSB* pPrimary = nullptr;
    CheckEq(pDS->lpVtbl->CreateSoundBuffer(pDS, &tPrimaryDesc, (void**)&pPrimary, nullptr), 0, "create the primary");
    DeviceCaps tCaps;
    memset(&tCaps, 0, sizeof(tCaps));
    tCaps.dwSize = 0x60;
    CheckEq(pDS->lpVtbl->GetCaps(pDS, &tCaps), 0, "device GetCaps");
    Check(tCaps.aRest[(0x2c - 0x14) / 4] >= 16, "the 16 hardware 3D buffers D2Sound's 3D mixer needs");
    CheckEq(tCaps.dwPrimaryBuffers, 1, "one primary buffer");
    WAVEFORMATEX tPrimaryFormat = Format(2, 16, 0x5622);
    CheckEq(pPrimary->lpVtbl->SetFormat(pPrimary, &tPrimaryFormat), 0, "primary SetFormat");
    CheckEq(Win32PosixDirectSound::MixRate((IDirectSound*)pDS), 22050, "mix rate from the primary");
    void* p1;
    DWORD n1 = 0;
    Check(pPrimary->lpVtbl->Lock(pPrimary, 0, 0, &p1, &n1, nullptr, nullptr, 0) < 0, "primary Lock fails");
    CheckEq(pPrimary->lpVtbl->Play(pPrimary, 0, 0, 1), 0, "primary Play");

    TestMixer(pDS, (IDirectSound*)pDS);
    TestSpatialise();
    TestSpatial(pDS, (IDirectSound*)pDS, pPrimary);
    TestTone(pDS);

    CheckEq(pPrimary->lpVtbl->Release(pPrimary), 0, "release the primary");
    CheckEq(pDS->lpVtbl->Release(pDS), 0, "release the device");
    printf("%s: %d checks, %d failed\n", gnFailures ? "FAIL" : "OK", gnChecks, gnFailures);
    return gnFailures ? 1 : 0;
}

#endif  // !defined(_WIN32) && D2_BACKEND_POSIX
