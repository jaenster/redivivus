// The Bink shim's movie-after-movie path on the modern macOS build, as the main menu drives it
// at startup (MainMenus.cpp: New_BLIZ640x480.bik, then BlizNorth640x480.bik): the first movie
// opens with sound, is closed early while its audio is still queued - a key press skips it at
// frame 78 - and the second opens and decodes to its end. Each round runs with and without the
// game's own sound device (Win32Posix's DirectSound) holding SDL's audio subsystem, since the
// intro plays before D2Sound opens it.
//
// The d2_bink_test target (cmake/mac-modern.cmake), only where the FFmpeg headers were found.
// Run under AddressSanitizer for the heap checks:
//
//   d2_bink_test [--bik first.bik] [--bik2 second.bik] [--skip-at n] [--rounds n]
//
// Without --bik the files are looked for in $REDIVIVUS_TEST_BIK_DIR under the names above.
// The movies are the player's (d2video.mpq), never in the tree: with none, or without FFmpeg's
// libraries, the test prints SKIP and exits 0. SDL_AUDIO_DRIVER defaults to dummy; set it to
// coreaudio to run the real device. Exit 0 when every check passes.
#if !defined(_WIN32) && D2_BACKEND_POSIX

#include "Redivivus/x64/d2_media.h"  // D2FFmpeg_Get, and the file constants Win32Posix leaves out
#include "Redivivus/x64/d2_x64deps.h"

#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

extern "C" int32_t DirectSoundCreate(const GUID* pcGuidDevice, struct IDirectSound** ppDS, struct IUnknown* pUnkOuter);

namespace {

int g_nFailures = 0;

void Fail(const char* pszWhat, const char* pszArg = "") {
    printf("FAIL %s%s\n", pszWhat, pszArg);
    ++g_nFailures;
}

bool Exists(const char* pszPath) {
    struct stat st;
    return stat(pszPath, &st) == 0 && S_ISREG(st.st_mode);
}

// IUnknown's Release, the third slot, as D2Sound calls it.
struct Unknown {
    virtual HRESULT QueryInterface(GUID*, void**) = 0;
    virtual ULONG AddRef() = 0;
    virtual ULONG Release() = 0;
};

// Plays frames 1..nStopAt (0: to the end) through the game's loop without pacing, so audio
// piles up in the stream faster than the device drains it. bByHandle opens through a file
// HANDLE (BINKFILEHANDLE, as Storm hands it over), otherwise by path.
bool PlayMovie(const char* pszFile, uint32_t nStopAt, bool bByHandle) {
    HANDLE hFile = nullptr;
    BINK* pBink;
    if (bByHandle) {
        hFile = CreateFileA(pszFile, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
        if (!hFile || hFile == INVALID_HANDLE_VALUE) {
            Fail("open ", pszFile);
            return false;
        }
        pBink = (BINK*)BinkOpen(hFile, BINKFILEHANDLE);
    } else {
        pBink = (BINK*)BinkOpen((void*)pszFile, 0);
    }
    if (!pBink) {
        if (hFile) CloseHandle(hFile);
        Fail("BinkOpen returned NULL for ", pszFile);
        return false;
    }
    if (!SDL_WasInit(SDL_INIT_AUDIO)) Fail("no audio stream for ", pszFile);
    int nPitch = (int)pBink->Width * 4;
    uint8_t* pSurface = (uint8_t*)calloc((size_t)nPitch * pBink->Height, 1);
    uint32_t nDecoded = 0;
    for (;;) {
        BinkDoFrame(pBink);
        BinkCopyToBuffer(pBink, pSurface, nPitch, pBink->Height, 0, 0, BINKSURFACE32);
        ++nDecoded;
        if (pBink->FrameNum == pBink->Frames || (nStopAt && pBink->FrameNum == nStopAt)) break;
        BinkNextFrame(pBink);
    }
    uint8_t nFirst = pSurface[0];
    bool bVaries = false;
    for (size_t i = 0; i < (size_t)nPitch * pBink->Height && !bVaries; ++i) bVaries = pSurface[i] != nFirst;
    if (!bVaries) Fail("flat last frame in ", pszFile);
    printf("  %s: %ux%u, %u of %u frames, closed at %u\n", pszFile, pBink->Width, pBink->Height, nDecoded,
           pBink->Frames, pBink->FrameNum);
    BinkClose(pBink);
    if (hFile) CloseHandle(hFile);
    free(pSurface);
    return true;
}

}  // namespace

int main(int argc, char** argv) {
    setvbuf(stdout, nullptr, _IONBF, 0);
    setenv("SDL_AUDIO_DRIVER", "dummy", 0);
    const char* pszFirst = nullptr;
    const char* pszSecond = nullptr;
    uint32_t nSkipAt = 78;
    int nRounds = 3;
    for (int i = 1; i < argc; ++i) {
        if (!strcmp(argv[i], "--bik") && i + 1 < argc) pszFirst = argv[++i];
        else if (!strcmp(argv[i], "--bik2") && i + 1 < argc) pszSecond = argv[++i];
        else if (!strcmp(argv[i], "--skip-at") && i + 1 < argc) nSkipAt = (uint32_t)atoi(argv[++i]);
        else if (!strcmp(argv[i], "--rounds") && i + 1 < argc) nRounds = atoi(argv[++i]);
    }
    static char szFirst[1024], szSecond[1024];
    const char* pszDir = getenv("REDIVIVUS_TEST_BIK_DIR");
    if (pszDir && *pszDir) {
        snprintf(szFirst, sizeof szFirst, "%s/New_BLIZ640x480.bik", pszDir);
        snprintf(szSecond, sizeof szSecond, "%s/BlizNorth640x480.bik", pszDir);
        if (!pszFirst) pszFirst = szFirst;
        if (!pszSecond) pszSecond = szSecond;
    }
    if (!pszSecond) pszSecond = pszFirst;
    if (!pszFirst || !Exists(pszFirst) || !Exists(pszSecond)) {
        printf("SKIP: no .bik movies (--bik/--bik2 or REDIVIVUS_TEST_BIK_DIR)\n");
        return 0;
    }
    if (!D2FFmpeg_Get()) {
        printf("SKIP: FFmpeg's libraries did not load\n");
        return 0;
    }
    printf("audio driver: %s\n", getenv("SDL_AUDIO_DRIVER"));
    if (!BinkSetSoundSystem(BinkOpenDirectSound, 0)) Fail("BinkSetSoundSystem");

    for (int nRound = 0; nRound < nRounds; ++nRound) {
        // Odd rounds: the game's sound device is up, as for every movie after D2Sound's init.
        Unknown* pDs = nullptr;
        if (nRound & 1) {
            if (DirectSoundCreate(nullptr, (struct IDirectSound**)&pDs, nullptr) != 0 || !pDs) {
                Fail("DirectSoundCreate");
                pDs = nullptr;
            }
        }
        printf("round %d (%s):\n", nRound + 1, pDs ? "game sound device open" : "no game sound device");
        PlayMovie(pszFirst, nSkipAt, false);
        PlayMovie(pszSecond, 0, true);
        if (pDs) pDs->Release();
    }
    // The hold the movies took stays for the process; the game's device came and went.
    if (!SDL_WasInit(SDL_INIT_AUDIO)) Fail("SDL audio was shut down between movies");

    printf("%s: %d failure(s)\n", g_nFailures ? "FAILED" : "OK", g_nFailures);
    return g_nFailures ? 1 : 0;
}

#else
int main() {
    return 0;
}
#endif
