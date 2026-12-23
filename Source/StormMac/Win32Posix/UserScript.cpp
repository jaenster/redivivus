// Win32Posix: the scripted run - input and screenshots from a file, for a run with nobody at the
// keyboard (a test, a bounded run on a desktop the harness cannot capture or drive). Ours: no
// Windows or Mac build has it, and it does nothing unless D2_POSIX_SCRIPT names a file.
//
// One step a line, at a time in milliseconds since the first message pump; '#' starts a comment.
//   <ms> move <x> <y>           the mouse to a point of the main window's client area
//   <ms> click <x> <y> [right]  move there, then press and release the button
//   <ms> down <x> <y> [right]   move there and press the button (held: walking, a drag)
//   <ms> up <x> <y> [right]     move there and release it
//   <ms> type <text>            the text as typed, through SDL text input (WM_CHAR)
//   <ms> key <name>             press and release a key, by its SDL name ("Return", "Escape", "A")
//   <ms> keydown <name>         press a key and keep it down ("Left Shift" to attack in place)
//   <ms> keyup <name>           release it
//   <ms> shot <path>            save the next presented frame as a BMP (the renderer's side:
//                               Win32Posix_TakeShotRequest)
//   <ms> wshot <path>           the same for the whole window's drawable, with any bars
//                               (Win32Posix_TakeWindowShotRequest)
//   <ms> focus lost|gained      the window loses or regains the keyboard focus, as switching
//                               to another application and back does
//   <ms> size <w> <h>           resize the window to w x h points, as dragging its edge does
//   <ms> wclick <x> <y> [right] click at a point of the window in points, as the OS reports a
//                               real click: it goes through the window-to-client mapping
//   <ms> quit                   ask the main window to close, as Cmd-Q does
//   <ms> cocoa <keys>           post a key with its modifiers ("cmd+f", "ctrl+cmd+f", "cmd+q")
//                               to the application's event queue (macOS): it takes the path of a
//                               key from the keyboard, the menu bar's key equivalents included
//   <ms> menu <title>           choose the menu bar's item with this title, as a click does
//   <ms> place <x> <y>          move the window to x,y of the screen in points, as dragging its
//                               title bar does
//   <ms> touch <down|move|up> <finger> <x> <y>
//                               a finger, by its number, at a point of the window in points
//   <ms> button <down|up> <label>  a finger on the touch button with this label ("RMB")
//   <ms> exit <code>            call exit(code) on the main thread, as the game's fatal paths do
// The file is read again while the game runs: a line appended later as `+<ms> <verb> ...` runs
// that long after it is read, so a run can be driven step by step (append, wait for the shot,
// look, append). At most kMaxSteps steps are kept. The input goes through the same translation
// as SDL's own events, so it reaches the game as the window messages a person's would.
#if !defined(_WIN32) && D2_BACKEND_POSIX

#include "Source/StormMac/Win32Posix/UserInternal.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if D2_OS_MAC && !D2_OS_IOS
#include "Source/StormMac/Win32Posix/Win32PosixMac.h"
#endif

namespace Win32Posix {

namespace {

// The C++ library's containers are not used here: they read <sys/types.h>, whose u_long and
// fd_set are not the Win32 surface's (UserInternal.h).
constexpr size_t kMaxSteps = 2048;
constexpr uint64_t kRereadMs = 200;

struct Step {
    uint64_t nAtMs;
    char szVerb[16];
    char szArg[512];  // the path or key name
    int nX, nY;
    bool bRight;
};

struct Script {
    bool bLoaded;
    Step aSteps[kMaxSteps];
    size_t nSteps;
    size_t nNext;
    uint64_t nStartMs;
    char szShotPath[512];  // asked for, not yet taken
    char szWindowShotPath[512];
    char szPath[1024];     // the script, read again for appended steps
    long nReadOffset;      // the file offset read up to (whole lines only)
    uint64_t nLastReadMs;
};

Script& S() {
    static Script tScript;
    return tScript;
}

// Reads the whole lines from the read offset on; `+<ms>` times are taken from nNowMs.
void ReadSteps(Script& s, uint64_t nNowMs) {
    FILE* pFile = fopen(s.szPath, "r");
    if (!pFile) {
        return;
    }
    if (fseek(pFile, s.nReadOffset, SEEK_SET) != 0) {
        fclose(pFile);
        return;
    }
    char szLine[1024];
    while (fgets(szLine, sizeof(szLine), pFile)) {
        size_t nLineLen = strlen(szLine);
        if (nLineLen == 0 || szLine[nLineLen - 1] != '\n') {
            break;  // a line still being written: read it next time
        }
        s.nReadOffset += (long)nLineLen;
        char* pHash = strchr(szLine, '#');
        if (pHash) {
            *pHash = '\0';
        }
        const char* pText = szLine;
        while (*pText == ' ' || *pText == '\t') {
            pText++;
        }
        bool bRelative = *pText == '+';
        if (bRelative) {
            pText++;
        }
        unsigned long long nAt;
        char szVerb[32], szRest[960] = "";
        int nRead = sscanf(pText, "%llu %15s %959[^\n]", &nAt, szVerb, szRest);
        if (nRead < 2 || s.nSteps == kMaxSteps) {
            continue;
        }
        Step& t = s.aSteps[s.nSteps++];
        memset(&t, 0, sizeof(t));
        t.nAtMs = bRelative ? nNowMs + nAt : nAt;
        snprintf(t.szVerb, sizeof(t.szVerb), "%s", szVerb);
        if (!strcmp(t.szVerb, "move") || !strcmp(t.szVerb, "click") || !strcmp(t.szVerb, "down") ||
            !strcmp(t.szVerb, "up") || !strcmp(t.szVerb, "place") || !strcmp(t.szVerb, "size") ||
            !strcmp(t.szVerb, "wclick")) {
            char szButton[16] = "";
            sscanf(szRest, "%d %d %15s", &t.nX, &t.nY, szButton);
            t.bRight = strcmp(szButton, "right") == 0;
        } else {
            snprintf(t.szArg, sizeof(t.szArg), "%s", szRest);
            size_t nLen = strlen(t.szArg);
            while (nLen && (t.szArg[nLen - 1] == ' ' || t.szArg[nLen - 1] == '\r')) {
                t.szArg[--nLen] = '\0';
            }
        }
    }
    fclose(pFile);
}

void Load(Script& s) {
    s.bLoaded = true;
    const char* szPath = getenv("D2_POSIX_SCRIPT");
    if (!szPath || !*szPath) {
        return;
    }
    snprintf(s.szPath, sizeof(s.szPath), "%s", szPath);
    FILE* pFile = fopen(szPath, "r");
    if (!pFile) {
        fprintf(stderr, "Win32Posix: script %s: cannot open\n", szPath);
        s.szPath[0] = '\0';
        return;
    }
    fclose(pFile);
    s.nStartMs = SDL_GetTicks();
    ReadSteps(s, 0);
    fprintf(stderr, "Win32Posix: script %s: %zu steps\n", szPath, s.nSteps);
}

void Mouse(Wnd* pWnd, const Step& t, bool bButton, bool bDown, bool bWindowPoints = false) {
    float fX = (float)t.nX, fY = (float)t.nY;
    if (!bWindowPoints) {
        ClientToSdl(pWnd, t.nX, t.nY, &fX, &fY);
    }
    SDL_Event tEvent;
    SDL_zero(tEvent);
    if (!bButton) {
        tEvent.type = SDL_EVENT_MOUSE_MOTION;
        tEvent.motion.windowID = pWnd->nSdlId;
        tEvent.motion.x = fX;
        tEvent.motion.y = fY;
    } else {
        tEvent.type = bDown ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
        tEvent.button.windowID = pWnd->nSdlId;
        tEvent.button.button = t.bRight ? SDL_BUTTON_RIGHT : SDL_BUTTON_LEFT;
        tEvent.button.down = bDown;
        tEvent.button.clicks = 1;
        tEvent.button.x = fX;
        tEvent.button.y = fY;
    }
    TranslateSdlEvent(tEvent);
}

void Text(Wnd* pWnd, const Step& t) {
    SDL_Event tEvent;
    SDL_zero(tEvent);
    tEvent.type = SDL_EVENT_TEXT_INPUT;
    tEvent.text.windowID = pWnd->nSdlId;
    tEvent.text.text = t.szArg;
    TranslateSdlEvent(tEvent);
}

void Key(Wnd* pWnd, const Step& t, bool bPress, bool bRelease) {
    SDL_Keycode nKey = SDL_GetKeyFromName(t.szArg);
    SDL_Scancode nScan = SDL_GetScancodeFromName(t.szArg);
    if (nKey == SDLK_UNKNOWN && nScan == SDL_SCANCODE_UNKNOWN) {
        fprintf(stderr, "Win32Posix: script: no key named \"%s\"\n", t.szArg);
        return;
    }
    for (int nPass = 0; nPass < 2; nPass++) {
        bool bDown = nPass == 0;
        if ((bDown && !bPress) || (!bDown && !bRelease)) {
            continue;
        }
        SDL_Event tEvent;
        SDL_zero(tEvent);
        tEvent.type = bDown ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
        tEvent.key.windowID = pWnd->nSdlId;
        tEvent.key.key = nKey;
        tEvent.key.scancode = nScan;
        tEvent.key.down = bDown;
        TranslateSdlEvent(tEvent);
    }
}

// A finger at a point of the window, as SDL reports one: in fractions of the window.
void Finger(Wnd* pWnd, const char* szKind, SDL_FingerID nFinger, float fX, float fY) {
    int nWidth = 1, nHeight = 1;
    if (pWnd->pSdlWindow) {
        SDL_GetWindowSize(pWnd->pSdlWindow, &nWidth, &nHeight);
    }
    SDL_Event tEvent;
    SDL_zero(tEvent);
    tEvent.type = !strcmp(szKind, "down") ? SDL_EVENT_FINGER_DOWN
                : !strcmp(szKind, "move") ? SDL_EVENT_FINGER_MOTION
                                          : SDL_EVENT_FINGER_UP;
    tEvent.tfinger.windowID = pWnd->nSdlId;
    tEvent.tfinger.fingerID = nFinger;
    tEvent.tfinger.x = fX / (float)nWidth;
    tEvent.tfinger.y = fY / (float)nHeight;
    TranslateSdlEvent(tEvent);
}

void TouchStep(Wnd* pWnd, const Step& t) {
    char szKind[8] = "", szLabel[16] = "";
    float fX = 0, fY = 0;
    if (!strcmp(t.szVerb, "touch")) {
        int nFinger = 1;
        if (sscanf(t.szArg, "%7s %d %f %f", szKind, &nFinger, &fX, &fY) == 4) {
            Finger(pWnd, szKind, (SDL_FingerID)nFinger, fX, fY);
        }
    } else if (sscanf(t.szArg, "%7s %15s", szKind, szLabel) == 2 &&
               Win32Posix_GetTouchButton(MainWindow(), szLabel, &fX, &fY)) {
        Finger(pWnd, szKind, 100, fX, fY);
    } else {
        fprintf(stderr, "Win32Posix: script: no touch button \"%s\"\n", t.szArg);
    }
}

}  // namespace

void RunScript() {
    Script& s = S();
    if (!s.bLoaded) {
        Load(s);
    }
    uint64_t nNow = SDL_GetTicks() - s.nStartMs;
    if (s.szPath[0] && nNow - s.nLastReadMs >= kRereadMs) {
        s.nLastReadMs = nNow;
        ReadSteps(s, nNow);
    }
    while (s.nNext < s.nSteps && s.aSteps[s.nNext].nAtMs <= nNow) {
        const Step& t = s.aSteps[s.nNext++];
        Wnd* pWnd = WndFromHandle(MainWindow());
        fprintf(stderr, "Win32Posix: script %llu ms: %s %s\n", (unsigned long long)nNow, t.szVerb, t.szArg);
        if (!strcmp(t.szVerb, "shot")) {
            snprintf(s.szShotPath, sizeof(s.szShotPath), "%s", t.szArg);
        } else if (!strcmp(t.szVerb, "wshot")) {
            snprintf(s.szWindowShotPath, sizeof(s.szWindowShotPath), "%s", t.szArg);
        } else if (!strcmp(t.szVerb, "quit")) {
            SDL_Event tEvent;
            SDL_zero(tEvent);
            tEvent.type = SDL_EVENT_QUIT;
            TranslateSdlEvent(tEvent);
#if D2_OS_MAC && !D2_OS_IOS
        } else if (!strcmp(t.szVerb, "cocoa")) {
            if (!Win32Posix_MacPostKey(t.szArg)) {
                fprintf(stderr, "Win32Posix: script: no key \"%s\"\n", t.szArg);
            }
        } else if (!strcmp(t.szVerb, "menu")) {
            if (!Win32Posix_MacChooseMenuItem(t.szArg)) {
                fprintf(stderr, "Win32Posix: script: no menu item \"%s\"\n", t.szArg);
            }
#endif
        } else if (!strcmp(t.szVerb, "exit")) {
            // The game's fatal path: exit() from the main thread while its other threads run.
            exit(atoi(t.szArg));
        } else if (!pWnd) {
            fprintf(stderr, "Win32Posix: script: no main window yet\n");
        } else if (!strcmp(t.szVerb, "move")) {
            Mouse(pWnd, t, false, false);
        } else if (!strcmp(t.szVerb, "click")) {
            Mouse(pWnd, t, false, false);
            Mouse(pWnd, t, true, true);
            Mouse(pWnd, t, true, false);
        } else if (!strcmp(t.szVerb, "wclick")) {
            int nCx, nCy, nW = 0, nH = 0;
            SdlToClient(pWnd, (float)t.nX, (float)t.nY, &nCx, &nCy);
            if (pWnd->pSdlWindow) {
                SDL_GetWindowSize(pWnd->pSdlWindow, &nW, &nH);
            }
            fprintf(stderr, "Win32Posix: script: wclick %d,%d of %dx%d lands at client %d,%d\n", t.nX, t.nY, nW, nH,
                    nCx, nCy);
            Mouse(pWnd, t, false, false, true);
            Mouse(pWnd, t, true, true, true);
            Mouse(pWnd, t, true, false, true);
        } else if (!strcmp(t.szVerb, "size")) {
            // SDL reports the new size as SDL_EVENT_WINDOW_RESIZED, as after a drag.
            if (pWnd->pSdlWindow) {
                SDL_SetWindowSize(pWnd->pSdlWindow, t.nX, t.nY);
                SDL_SyncWindow(pWnd->pSdlWindow);
            }
        } else if (!strcmp(t.szVerb, "down") || !strcmp(t.szVerb, "up")) {
            Mouse(pWnd, t, false, false);
            Mouse(pWnd, t, true, t.szVerb[0] == 'd');
        } else if (!strcmp(t.szVerb, "touch") || !strcmp(t.szVerb, "button")) {
            TouchStep(pWnd, t);
        } else if (!strcmp(t.szVerb, "type")) {
            Text(pWnd, t);
        } else if (!strcmp(t.szVerb, "key")) {
            Key(pWnd, t, true, true);
        } else if (!strcmp(t.szVerb, "keydown")) {
            Key(pWnd, t, true, false);
        } else if (!strcmp(t.szVerb, "keyup")) {
            Key(pWnd, t, false, true);
        } else if (!strcmp(t.szVerb, "place")) {
            if (pWnd->pSdlWindow) {
                SDL_SetWindowPosition(pWnd->pSdlWindow, t.nX, t.nY);
                SDL_SyncWindow(pWnd->pSdlWindow);
            }
        } else if (!strcmp(t.szVerb, "focus")) {
            SDL_Event tEvent;
            SDL_zero(tEvent);
            tEvent.type = strcmp(t.szArg, "lost") ? SDL_EVENT_WINDOW_FOCUS_GAINED : SDL_EVENT_WINDOW_FOCUS_LOST;
            tEvent.window.windowID = pWnd->nSdlId;
            TranslateSdlEvent(tEvent);
        }
    }
}

}  // namespace Win32Posix

using namespace Win32Posix;

bool Win32Posix_TakeShotRequest(char* szPath, size_t nSize) {
    Script& s = S();
    if (!s.szShotPath[0] || nSize == 0) {
        return false;
    }
    snprintf(szPath, nSize, "%s", s.szShotPath);
    s.szShotPath[0] = '\0';
    return true;
}

bool Win32Posix_TakeWindowShotRequest(char* szPath, size_t nSize) {
    Script& s = S();
    if (!s.szWindowShotPath[0] || nSize == 0) {
        return false;
    }
    snprintf(szPath, nSize, "%s", s.szWindowShotPath);
    s.szWindowShotPath[0] = '\0';
    return true;
}

#endif  // !defined(_WIN32) && D2_BACKEND_POSIX
