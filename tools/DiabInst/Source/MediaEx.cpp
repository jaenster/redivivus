// DiabInst MediaEx.cpp: 8-bit bitmaps as DIB sections, wave sounds from memory, and the two video
// players: Storm SVid for .smk ("playflic") and Bink through DirectDraw ("playbink"). __FILE__
// lines 83, 118 (the Bink entry table) and 449 (CreateDib's BITMAPINFO) are attested.
//
// The static helpers come first. MSVC emits a static function after the first function that calls
// it, so in the binary they follow PlayFlic (0x40fbd0-0x40fec0) and PlayBink (0x410080-0x4107b0);
// the line numbers put the Bink table before CreateDib, so their source sits above the public
// functions. The public functions are in address order from GetBitmapInfo on. The wave parser
// whose strings ("RIFF", "WAVEfmt ", "fact", "data") precede this unit's in the data is not linked.
#include <string.h>
#include "MediaEx.h"
#include "PalWork.h"
#include "binkw32.h"

// The entry points LoadBinkDll looks up in binkw32.dll. 0x24 bytes.
struct BINKFUNCS {
/*0x00*/ FARPROC BinkOpen;
/*0x04*/ FARPROC BinkWait;
/*0x08*/ FARPROC BinkDoFrame;
/*0x0c*/ FARPROC BinkCopyToBuffer;
/*0x10*/ FARPROC BinkNextFrame;
/*0x14*/ FARPROC BinkClose;
/*0x18*/ FARPROC BinkSetSoundSystem;
/*0x1c*/ FARPROC BinkOpenDirectSound;
/*0x20*/ FARPROC BinkDDSurfaceType;
};

#define VIDEO_WIDTH   640
#define VIDEO_HEIGHT  480

// SVidPlayBegin's flags for the installer's movies.
#define SVID_INSTALLER_FLAGS  0x10280808

typedef HRESULT (WINAPI *DIRECTDRAWCREATE)(GUID *guid, LPDIRECTDRAW *directdraw, IUnknown *outer);
typedef HRESULT (WINAPI *DIRECTSOUNDCREATE)(LPGUID guid, LPDIRECTSOUND *directsound, LPUNKNOWN outer);

static DWORD s_dwBinkSurfaceType;                              // 1.00 INSTALL: 0145196c
static BOOL s_bVideoAbort;                                     // 1.00 INSTALL: 01451970
static BOOL s_bVideoSkip;                                      // 1.00 INSTALL: 01451974
static LPVOID s_pWave;                                         // 1.00 INSTALL: 01451978
static BOOL s_bWaveNoStop;                                     // 1.00 INSTALL: 0145197c
static HWND s_hWndVideo;                                       // 1.00 INSTALL: 01451980
static HMODULE s_hDDrawDll;                                    // 1.00 INSTALL: 01451984
static LPDIRECTDRAW s_lpDD;                                    // 1.00 INSTALL: 01451988
static LPDIRECTDRAWSURFACE s_lpPrimary;                        // 1.00 INSTALL: 0145198c
static LPDIRECTDRAWSURFACE s_lpBack;                           // 1.00 INSTALL: 01451990
static BOOL s_bSDrawInit;                                      // 1.00 INSTALL: 01451994
static BINKFUNCS *s_pBinkFuncs;                                // 1.00 INSTALL: 01451998
static HMODULE s_hBinkDll;                                     // 1.00 INSTALL: 0145199c


#define GETBINKPROC(member, name) \
    s_pBinkFuncs->member = GetProcAddress(s_hBinkDll, name); if (!s_pBinkFuncs->member) ok = FALSE




















// Loads binkw32.dll and its entry points, gives Bink the DirectSound object and asks it how to
// write to `surface`. 1.00 INSTALL: 00410080
static BOOL LoadBinkDll(LPDIRECTSOUND directsound, LPDIRECTDRAWSURFACE surface) {
    if (!s_hBinkDll) {
        s_hBinkDll = LoadLibraryA("binkw32.dll");
        if (!s_hBinkDll)
            return FALSE;
    }
    if (!s_pBinkFuncs)
        s_pBinkFuncs = (BINKFUNCS *)SMemAlloc(sizeof(BINKFUNCS), __FILE__, __LINE__, 0);

    BOOL ok = TRUE;
    GETBINKPROC(BinkOpen, "_BinkOpen@8");
    GETBINKPROC(BinkWait, "_BinkWait@4");
    GETBINKPROC(BinkDoFrame, "_BinkDoFrame@4");
    GETBINKPROC(BinkCopyToBuffer, "_BinkCopyToBuffer@28");
    GETBINKPROC(BinkNextFrame, "_BinkNextFrame@4");
    GETBINKPROC(BinkClose, "_BinkClose@4");
    GETBINKPROC(BinkSetSoundSystem, "_BinkSetSoundSystem@8");
    GETBINKPROC(BinkOpenDirectSound, "_BinkOpenDirectSound@4");
    GETBINKPROC(BinkDDSurfaceType, "_BinkDDSurfaceType@4");
    if (!ok)
        return FALSE;

    BinkSetSoundSystem((void *)s_pBinkFuncs->BinkOpenDirectSound, (UINT)(UINT_PTR)directsound);
    s_dwBinkSurfaceType = BinkDDSurfaceType(surface);
    return TRUE;
}













// 1.00 INSTALL: 00410250
static void FreeBinkDll() {
    if (s_pBinkFuncs) {
        SMemFree(s_pBinkFuncs, __FILE__, __LINE__, 0);
        s_pBinkFuncs = NULL;
    }
    if (s_hBinkDll) {
        FreeLibrary(s_hBinkDll);
        s_hBinkDll = NULL;
    }
}

// A key or click skips the movie; closing or switching away aborts. 1.00 INSTALL: 0040fd80
static void PumpMessages() {
    MSG msg;
    while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) {
        switch (msg.message) {
        case WM_DESTROY:
        case WM_CLOSE:
        case WM_QUIT:
        case WM_ACTIVATEAPP:
            s_bVideoAbort = TRUE;
            break;
        case WM_CHAR:
        case WM_LBUTTONDOWN:
        case WM_RBUTTONDOWN:
        case WM_MBUTTONDOWN:
            s_bVideoSkip = TRUE;
            return;
        default:
            TranslateMessage(&msg);
            DispatchMessageA(&msg);
            break;
        }
        if (s_bVideoSkip || s_bVideoAbort)
            break;
    }
}

// DirectSound with a 22 kHz 16-bit stereo primary buffer. 1.00 INSTALL: 0040fbd0
static BOOL InitDirectSound(LPDIRECTSOUND *result, HMODULE *module) {
    VALIDATEBEGIN;
    VALIDATE(result);
    VALIDATE(module);
    VALIDATEEND;

    LPDIRECTSOUND directsound = NULL;
    HMODULE dll = LoadLibraryA("dsound.dll");
    if (!dll)
        return FALSE;
    DIRECTSOUNDCREATE create = (DIRECTSOUNDCREATE)(void *)GetProcAddress(dll, "DirectSoundCreate");
    if (!create) {
        FreeLibrary(dll);
        return FALSE;
    }

    PlaySoundA(NULL, NULL, 0);
    if (create(NULL, &directsound, NULL) != DS_OK) {
        FreeLibrary(dll);
        return FALSE;
    }
    if (directsound->SetCooperativeLevel(SDrawGetFrameWindow(NULL), DSSCL_PRIORITY) != DS_OK &&
        directsound->SetCooperativeLevel(SDrawGetFrameWindow(NULL), DSSCL_NORMAL) != DS_OK) {
        directsound->Release();
        FreeLibrary(dll);
        return FALSE;
    }

    DSBUFFERDESC desc;
    LPDIRECTSOUNDBUFFER primary;
    memset(&desc, 0, sizeof(desc));
    desc.dwSize = sizeof(desc);
    desc.dwFlags = DSBCAPS_PRIMARYBUFFER | DSBCAPS_CTRLPAN | DSBCAPS_CTRLVOLUME;
    if (directsound->CreateSoundBuffer(&desc, &primary, NULL) != DS_OK) {
        directsound->Release();
        FreeLibrary(dll);
        return FALSE;
    }

    WAVEFORMATEX format;
    memset(&format, 0, sizeof(format));
    format.wFormatTag = WAVE_FORMAT_PCM;
    format.nChannels = 2;
    format.nSamplesPerSec = 22050;
    format.nAvgBytesPerSec = 88200;
    format.nBlockAlign = 4;
    format.wBitsPerSample = 16;
    format.cbSize = 0;
    // Bug kept: the primary buffer is never released.
    primary->SetFormat(&format);

    *module = dll;
    *result = directsound;
    return TRUE;
}

// One .smk; `video` is the handle's storage, the caller passes 0. 1.00 INSTALL: 0040fe60
static BOOL PlayFlicFile(HSVIDEO video, LPCSTR filename) {
    s_bVideoSkip = FALSE;
    SVidPlayBegin(filename, NULL, NULL, NULL, NULL, SVID_INSTALLER_FLAGS, &video);
    do
        PumpMessages();
    while (!s_bVideoSkip && !s_bVideoAbort && SVidPlayContinue());
    if (video)
        SVidPlayEnd(video);
    return TRUE;
}

// Opens the setup archive and asks for its disc; the name is unused. 1.00 INSTALL: 0040fec0
static BOOL CheckMedia(LPCSTR) {
    char archivename[MAX_PATH];
    FindSetupArchive();
    if (!g_hSetupArchive)
        return FALSE;
    SFileGetArchiveName(g_hSetupArchive, archivename, MAX_PATH);
    return WaitForDrive(archivename);
}

// 1.00 INSTALL: 00410290
static void ShutdownDirectDraw() {
    if (s_bSDrawInit) {
        SDrawDestroy();
        s_bSDrawInit = FALSE;
    }
    if (s_lpPrimary) {
        s_lpPrimary->Release();
        s_lpPrimary = NULL;
    }
    if (s_lpBack) {
        s_lpBack->Release();
        s_lpBack = NULL;
    }
    if (s_lpDD) {
        s_lpDD->Release();
        s_lpDD = NULL;
    }
    if (s_hDDrawDll) {
        FreeLibrary(s_hDDrawDll);
        s_hDDrawDll = NULL;
    }
    if (s_hWndVideo) {
        DestroyWindow(s_hWndVideo);
        s_hWndVideo = NULL;
    }
}

// WM_PALETTECHANGED on the video window. 1.00 INSTALL: 00410750
static void STORMAPI OnPaletteChanged(SMSGINFO *info) {
    if (s_bSDrawInit && SDrawGetFrameWindow(NULL) == GetForegroundWindow() &&
        (HWND)info->wparam != SDrawGetFrameWindow(NULL))
        SDrawRealizePalette();
}

// WM_QUERYNEWPALETTE on the video window. 1.00 INSTALL: 00410790
static void STORMAPI OnQueryNewPalette(SMSGINFO *info) {
    if (s_bSDrawInit)
        SDrawRealizePalette();
    info->useresult = TRUE;
    info->result = TRUE;
}

// Full-screen exclusive DirectDraw at 32/24/16 bits, handed to SDraw. 1.00 INSTALL: 00410320
static BOOL InitDirectDraw(HINSTANCE instance) {
    LPDIRECTDRAW directdraw = NULL;
    BOOL available = FALSE;
    HWND window = NULL;
    LPDIRECTDRAWSURFACE primary = NULL;
    LPDIRECTDRAWSURFACE back = NULL;
    HMODULE dll;
    DIRECTDRAWCREATE create;
    WNDCLASSA wc;
    DDSURFACEDESC ddsd;
    HRESULT result;
    DWORD start;

    DWORD screenwidth = GetSystemMetrics(SM_CXSCREEN);
    DWORD screenheight = GetSystemMetrics(SM_CYSCREEN);
    dll = LoadLibraryA("ddraw.dll");
    if (!dll)
        goto failed;
    create = (DIRECTDRAWCREATE)(void *)GetProcAddress(dll, "DirectDrawCreate");
    if (!create)
        goto failed;
    if (create(NULL, &directdraw, NULL) != DD_OK || !directdraw)
        goto failed;
    available = TRUE;

    memset(&wc, 0, sizeof(wc));
    wc.lpfnWndProc = MainWndProc;
    wc.hInstance = instance;
    wc.hIcon = LoadIconA(NULL, IDI_APPLICATION);
    wc.hCursor = NULL;
    wc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);
    wc.lpszClassName = "BINKVIDEOCLASS";
    RegisterClassA(&wc);
    window = CreateWindowExA(WS_EX_TOPMOST, "BINKVIDEOCLASS", "Video Player", WS_POPUP | WS_VISIBLE,
                             0, 0, screenwidth, screenheight, NULL, NULL, instance, NULL);
    if (!window)
        goto failed;
    SMsgRegisterMessage(window, WM_PALETTECHANGED, OnPaletteChanged);
    SMsgRegisterMessage(window, WM_QUERYNEWPALETTE, OnQueryNewPalette);
    SMsgPushRegisterState(window);

    if (directdraw->SetCooperativeLevel(window, DDSCL_EXCLUSIVE | DDSCL_FULLSCREEN | DDSCL_ALLOWREBOOT) != DD_OK)
        goto failed;
    result = directdraw->SetDisplayMode(VIDEO_WIDTH, VIDEO_HEIGHT, 32);
    if (result != DD_OK && screenwidth > VIDEO_WIDTH && screenheight > VIDEO_HEIGHT)
        result = directdraw->SetDisplayMode(screenwidth, screenheight, 32);
    if (result != DD_OK) {
        result = directdraw->SetDisplayMode(VIDEO_WIDTH, VIDEO_HEIGHT, 24);
        if (result != DD_OK && screenwidth > VIDEO_WIDTH && screenheight > VIDEO_HEIGHT)
            result = directdraw->SetDisplayMode(screenwidth, screenheight, 24);
        if (result != DD_OK) {
            result = directdraw->SetDisplayMode(VIDEO_WIDTH, VIDEO_HEIGHT, 16);
            if (result != DD_OK && screenwidth > VIDEO_WIDTH && screenheight > VIDEO_HEIGHT)
                result = directdraw->SetDisplayMode(screenwidth, screenheight, 16);
            if (result != DD_OK)
                goto failed;
        }
    }

    memset(&ddsd, 0, sizeof(ddsd));
    ddsd.dwSize = sizeof(ddsd);
    ddsd.dwFlags = DDSD_CAPS;
    ddsd.ddsCaps.dwCaps = DDSCAPS_PRIMARYSURFACE;
    if (directdraw->CreateSurface(&ddsd, &primary, NULL) != DD_OK || !primary)
        goto failed;

    start = GetTickCount();
    do {
        memset(&ddsd, 0, sizeof(ddsd));
        ddsd.dwSize = sizeof(ddsd);
        result = primary->Lock(NULL, &ddsd, DDLOCK_WAIT, NULL);
    } while (result == DDERR_WASSTILLDRAWING && GetTickCount() - start < 1000);
    if (result == DDERR_SURFACELOST)
        result = primary->Restore();
    if (result == DD_OK) {
        primary->Unlock(ddsd.lpSurface);
    } else {
        memset(&ddsd, 0, sizeof(ddsd));
        ddsd.dwSize = sizeof(ddsd);
        ddsd.dwFlags = DDSD_CAPS | DDSD_HEIGHT | DDSD_WIDTH;
        ddsd.ddsCaps.dwCaps = DDSCAPS_OFFSCREENPLAIN | DDSCAPS_SYSTEMMEMORY;
        ddsd.dwHeight = VIDEO_HEIGHT;
        ddsd.dwWidth = VIDEO_WIDTH;
        if (directdraw->CreateSurface(&ddsd, &back, NULL) != DD_OK || !back)
            goto failed;
    }

    // Bug kept: SDraw gets the previous system-memory surface (s_lpBack, 0 after a shutdown), not
    // the one just made.
    if (!SDrawManualInitialize(window, directdraw, primary, NULL, NULL, s_lpBack, NULL, NULL))
        goto failed;
    SDrawClearSurface(0);
    s_hWndVideo = window;
    s_hDDrawDll = dll;
    s_lpDD = directdraw;
    s_lpPrimary = primary;
    s_lpBack = back;
    s_bSDrawInit = TRUE;
    return TRUE;

failed:
    if (back)
        back->Release();
    if (primary)
        primary->Release();
    if (window)
        DestroyWindow(window);
    if (directdraw)
        directdraw->Release();
    if (dll)
        FreeLibrary(dll);
    if (!available)
        MessageBoxA(g_hWndSetup, "DirectDraw services are not available.  You must install Microsoft DirectX version 2.0 or higher.  If you have difficulty installing or using Microsoft DirectX on your computer, please contact Microsoft Product Support Services.", "Video Player", MB_ICONHAND | MB_SETFOREGROUND);
    else
        MessageBoxA(g_hWndSetup, "Could not configure DirectDraw to play movies on this computer.", "Video Player", MB_ICONHAND | MB_SETFOREGROUND);
    return FALSE;
}

// One Bink movie, centred on the SDraw surface. 1.00 INSTALL: 004107b0
static BOOL PlayBinkFile(LPCSTR filename) {
    LPBYTE bits;
    int pitch;
    char path[0x1000];

    s_bVideoSkip = FALSE;
    if (!FindSourceFile(filename, path))
        return FALSE;
    HBINK bink = BinkOpen(path, 0);
    if (!bink)
        return FALSE;
    // Bug kept: a movie larger than the screen is never closed.
    if (bink->Width > VIDEO_WIDTH || bink->Height > VIDEO_HEIGHT)
        return FALSE;

    for (;;) {
        PumpMessages();
        if (s_bVideoSkip || s_bVideoAbort)
            break;
        if (BinkWait(bink))
            continue;
        if (!SDrawLockSurface(0, NULL, &bits, &pitch, 0))
            continue;
        BinkDoFrame(bink);
        BinkCopyToBuffer(bink, bits, pitch, bink->Height, (VIDEO_WIDTH - bink->Width) / 2,
                         (VIDEO_HEIGHT - bink->Height) / 2, s_dwBinkSurfaceType);
        SDrawUnlockSurface(0, bits, 0, NULL);
        if (bink->FrameNum >= bink->Frames)
            break;
        BinkNextFrame(bink);
    }
    BinkClose(bink);
    return TRUE;
}

// The size and depth of a bitmap file. 1.00 INSTALL: 0040f710
BOOL GetBitmapInfo(LPCSTR filename, int *width, int *height, int *bitdepth) {
    DWORD bytes;
    PALETTEENTRY palette[256];

    VALIDATEBEGIN;
    VALIDATE(filename);
    VALIDATEEND;

    LPBYTE data = (LPBYTE)RCLoad(filename, &bytes);
    if (!data)
        return FALSE;
    return SBmpDecodeImage(0, data, bytes, palette, NULL, 0, width, height, bitdepth) != 0;
}

// An 8-bit top-down DIB section of `width` x `height` on the setup palette, selected into a
// memory DC. The colour table holds palette indices. 1.00 INSTALL: 0040f790
void CreateDib(DIBSURFACE *dib, int width, int height) {
    BITMAPINFO *info = (BITMAPINFO *)SMemAlloc(sizeof(BITMAPINFO) + 256 * sizeof(WORD), __FILE__, __LINE__, SMEM_FLAG_ZEROMEMORY);
    info->bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info->bmiHeader.biWidth = width;
    info->bmiHeader.biHeight = -height;
    info->bmiHeader.biPlanes = 1;
    info->bmiHeader.biBitCount = 8;
    info->bmiHeader.biCompression = BI_RGB;
    info->bmiHeader.biSizeImage = width * height;
    info->bmiHeader.biClrUsed = 256;
    WORD *colors = (WORD *)info->bmiColors;
    for (WORD i = 0; i < 256; i++)
        colors[i] = i;

    HDC dc = GetDC(g_hWndSetup);
    if (!dc)
        FatalError("GetDC");
    HPALETTE old = pal_select(dc);
    dib->m_nWidth = width;
    dib->m_nHeight = height;
    dib->m_hBitmap = CreateDIBSection(dc, info, DIB_PAL_COLORS, (void **)&dib->m_pBits, NULL, 0);
    if (!dib->m_hBitmap)
        FatalError("CreateDIBSection");
    SafeFree(info);
    dib->m_hDC = CreateCompatibleDC(dc);
    if (!dib->m_hDC)
        FatalError("CreateCompatibleDC");
    SelectObject(dib->m_hDC, dib->m_hBitmap);
    pal_unselect(dc, old);
    ReleaseDC(g_hWndSetup, dc);
}

// Loads an 8-bit bitmap file into a new DIB of its size; any other depth is fatal. With
// `setpalette` the file's colours become the setup palette. 1.00 INSTALL: 0040f8c0
BOOL LoadBitmapDib(DIBSURFACE *dib, LPCSTR filename, BOOL setpalette) {
    int width;
    int height;
    int bitdepth;
    DWORD bytes;
    PALETTEENTRY palette[256];
    char text[0x1000];

    VALIDATEBEGIN;
    VALIDATE(filename);
    VALIDATEEND;

    if (!GetBitmapInfo(filename, &width, &height, &bitdepth))
        return FALSE;
    if (bitdepth != 8) {
        wsprintfA(text, "Error:  %s is not an 8-bit color bitmap.", filename);
        // Bug kept: the finished text is FatalError's format string, so a '%' in the name is
        // formatted again.
        FatalError(text);
    }
    CreateDib(dib, width, height);
    LPBYTE data = (LPBYTE)RCLoad(filename, &bytes);
    if (!data)
        return FALSE;
    if (!SBmpDecodeImage(0, data, bytes, palette, dib->m_pBits, dib->m_nWidth * dib->m_nHeight, NULL, NULL, NULL))
        return FALSE;
    if (setpalette)
        pal_set_entries(palette);
    return TRUE;
}

// 1.00 INSTALL: 0040f9d0
void FreeDib(DIBSURFACE *dib) {
    // Bug kept: the bitmap is deleted while it is still selected into the DC, which fails and
    // leaks it.
    if (dib->m_hBitmap) {
        DeleteObject(dib->m_hBitmap);
        dib->m_hBitmap = NULL;
        dib->m_pBits = NULL;
    }
    if (dib->m_hDC) {
        DeleteDC(dib->m_hDC);
        dib->m_hDC = NULL;
    }
}

// WM_DESTROY on a video window aborts the movie list. 1.00 INSTALL: 0040fa10
void STORMAPI OnVideoDestroy(SMSGINFO *) {
    s_bVideoAbort = TRUE;
}

// "playflic": plays the .smk files of the string list `filenames` in an SDraw window, then holds
// the black screen for up to two seconds. FALSE only when SDraw or SVid cannot start; TRUE
// without playing when the setup disc cannot be found. 1.00 INSTALL: 0040fa20
BOOL PlayFlic(LPCSTR filenames) {
    if (!CheckMedia(filenames))
        return TRUE;
    ShowCursor(FALSE);
    if (!SDrawAutoInitialize(g_hInstance, "VIDEOCLASS", "Video Player", NULL, 1, VIDEO_WIDTH, VIDEO_HEIGHT, 8)) {
        ShowCursor(TRUE);
        return FALSE;
    }
    SMsgUnregisterMessage(SDrawGetFrameWindow(NULL), WM_DESTROY, NULL);
    SMsgRegisterMessage(SDrawGetFrameWindow(NULL), WM_DESTROY, OnVideoDestroy);

    LPDIRECTSOUND directsound = NULL;
    HMODULE dsounddll = NULL;
    InitDirectSound(&directsound, &dsounddll);
    if (!SVidInitialize(directsound)) {
        ShowCursor(TRUE);
        DestroyWindow(SDrawGetFrameWindow(NULL));
        SDrawDestroy();
        if (directsound)
            directsound->Release();
        if (dsounddll)
            FreeLibrary(dsounddll);
        return FALSE;
    }

    s_bVideoAbort = FALSE;
    LPCSTR filename = filenames;
    while (*filename && PlayFlicFile(NULL, filename)) {
        filename = NextStr(filename);
        if (s_bVideoAbort)
            break;
    }
    SDrawClearSurface(0);
    DWORD start = GetTickCount();
    while (!s_bVideoAbort && !s_bVideoSkip && GetTickCount() - start < 2000)
        PumpMessages();

    SMsgUnregisterMessage(SDrawGetFrameWindow(NULL), WM_DESTROY, NULL);
    DestroyWindow(SDrawGetFrameWindow(NULL));
    SDrawDestroy();
    if (directsound)
        directsound->Release();
    if (dsounddll)
        FreeLibrary(dsounddll);
    ShowCursor(TRUE);
    return TRUE;
}

// "playbink": plays the Bink files of the string list `filenames` full-screen through DirectDraw,
// then holds the black screen for up to two seconds. 1.00 INSTALL: 0040ff00
BOOL PlayBink(LPCSTR filenames) {
    if (!CheckMedia(filenames))
        return TRUE;
    ShowCursor(FALSE);
    if (!InitDirectDraw(g_hInstance)) {
        ShowCursor(TRUE);
        return FALSE;
    }
    SMsgUnregisterMessage(SDrawGetFrameWindow(NULL), WM_DESTROY, NULL);
    SMsgRegisterMessage(SDrawGetFrameWindow(NULL), WM_DESTROY, OnVideoDestroy);

    LPDIRECTSOUND directsound = NULL;
    HMODULE dsounddll = NULL;
    InitDirectSound(&directsound, &dsounddll);
    if (!LoadBinkDll(directsound, s_lpPrimary)) {
        ShowCursor(TRUE);
        ShutdownDirectDraw();
        if (directsound)
            directsound->Release();
        if (dsounddll)
            FreeLibrary(dsounddll);
        return FALSE;
    }

    s_bVideoAbort = FALSE;
    LPCSTR filename = filenames;
    while (*filename && PlayBinkFile(filename)) {
        filename = NextStr(filename);
        if (s_bVideoAbort)
            break;
    }
    SDrawClearSurface(0);
    DWORD start = GetTickCount();
    while (!s_bVideoAbort && !s_bVideoSkip && GetTickCount() - start < 2000)
        PumpMessages();

    FreeBinkDll();
    SMsgUnregisterMessage(SDrawGetFrameWindow(NULL), WM_DESTROY, NULL);
    ShutdownDirectDraw();
    if (directsound)
        directsound->Release();
    if (dsounddll)
        FreeLibrary(dsounddll);
    ShowCursor(TRUE);
    return TRUE;
}

// Plays a wave image from memory, asynchronously. A sound played with `interruptible` FALSE is not
// cut off by the next one. With `owned` the image is kept and released when the next sound
// replaces it; LoadFile's cached files go back to the cache, others are freed.
// 1.00 INSTALL: 004108e0
BOOL PlayWave(LPVOID wave, BOOL interruptible, BOOL owned) {
    if (!wave)
        return FALSE;
    UINT flags = s_bWaveNoStop ? SND_ASYNC | SND_NODEFAULT | SND_MEMORY | SND_NOSTOP
                               : SND_ASYNC | SND_NODEFAULT | SND_MEMORY;
    if (!PlaySoundA((LPCSTR)wave, NULL, flags))
        return FALSE;
    if (s_pWave) {
        if (!RCIsCached(s_pWave))
            SafeFree(s_pWave);
        s_pWave = NULL;
    }
    if (owned)
        s_pWave = wave;
    s_bWaveNoStop = !interruptible;
    return TRUE;
}

// 1.00 INSTALL: 00410980
void StopWave() {
    PlaySoundA(NULL, NULL, 0);
    if (s_pWave) {
        if (!RCIsCached(s_pWave))
            SafeFree(s_pWave);
        s_pWave = NULL;
    }
    s_bWaveNoStop = FALSE;
}
