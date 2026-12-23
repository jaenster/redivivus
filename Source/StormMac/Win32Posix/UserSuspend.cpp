// Win32Posix: going to the background on a system that stops the application there (iOS). Ours:
// a desktop game keeps running behind another window, and 1.14d saves the character once in
// 8192 frames (five and a half minutes) and on Save and Exit only. iOS stops the process a few
// seconds after it leaves the screen and may end it without a word, so:
//
// - on the way out the game's server is asked for a save (Win32PosixKernel.h,
//   Win32Posix_RequestSave) and the pump runs on for kSaveMs, in which the game writes it;
// - then the pump holds the game where it is until the application is back on the screen, so
//   nothing happens to a character nobody is looking at.
//
// Nothing here runs on macOS or Linux: SDL sends these events on mobile systems only.
#include "Source/StormMac/Win32Posix/UserInternal.h"

#if !defined(_WIN32) && D2_BACKEND_POSIX

#include <stdio.h>

#if D2_OS_IOS
#include "Source/StormMac/Win32Posix/Win32PosixIos.h"
#endif

namespace Win32Posix {

namespace {

constexpr uint64_t kSaveMs = 600;  // fifteen frames; the save takes one or two

bool s_bAway;
uint64_t s_nHoldMs;  // when the pump holds the game

// SDL does not queue these events: the system wants its answer before the call returns, so only
// a watcher sees them. They come on the thread that pumps.
bool SDLCALL OnSdlAppEvent(void*, SDL_Event* pEvent) {
    switch (pEvent->type) {
    case SDL_EVENT_WILL_ENTER_BACKGROUND:
        if (!s_bAway) {
            s_bAway = true;
            s_nHoldMs = SDL_GetTicks() + kSaveMs;
#if D2_OS_IOS
            Win32Posix_IosBeginBackgroundTask();
#endif
            Win32Posix_RequestSave();
            fprintf(stderr, "Win32Posix: leaving the screen, a save is asked for\n");
        }
        break;
    case SDL_EVENT_DID_ENTER_FOREGROUND:
        if (s_bAway) {
            s_bAway = false;
            fprintf(stderr, "Win32Posix: back on the screen\n");
        }
#if D2_OS_IOS
        Win32Posix_IosEndBackgroundTask();
#endif
        break;
    default:
        break;
    }
    return true;
}

}  // namespace

void WatchAppEvents() {
    if (!SDL_AddEventWatch(OnSdlAppEvent, nullptr)) {
        fprintf(stderr, "Win32Posix: SDL_AddEventWatch: %s\n", SDL_GetError());
    }
}

void HoldWhileAway() {
    if (!s_bAway || SDL_GetTicks() < s_nHoldMs) {
        return;
    }
    if (Win32Posix_TakeSaveRequest()) {
        fprintf(stderr, "Win32Posix: no game to save\n");
    }
#if D2_OS_IOS
    Win32Posix_IosEndBackgroundTask();
#endif
    while (s_bAway) {
        SDL_Event tEvent;
        if (SDL_WaitEventTimeout(&tEvent, 100)) {
            TranslateSdlEvent(tEvent);
        }
    }
}

}  // namespace Win32Posix

#endif  // !defined(_WIN32) && D2_BACKEND_POSIX
