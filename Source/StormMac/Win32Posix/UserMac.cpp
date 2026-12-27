// Win32Posix: the game window's macOS manners. Ours: the Carbon build's Win32Mac has a menu bar
// but none of the rest.
//
// - The Command-key shortcuts of the menu bar (MacMenu.mm): Cmd-Q quits the way the Dock's
//   Quit does (the main window is asked to close, and the game leaves through its own exit,
//   saving the character as Save and Exit does), Cmd-H hides the application, Cmd-M minimises
//   the window, Cmd-F and Ctrl-Cmd-F switch between the window and full screen. A shortcut's
//   key never reaches the game: neither its press, its repeats nor its release.
// - Command as Ctrl: while it is on (the default; [Mac] CmdAsCtrl in Win32Posix.ini, and the
//   application menu's "Command Key as Control"), a Command key is the game's Ctrl key - VK_CONTROL
//   for GetKeyState and GetAsyncKeyState, MK_CONTROL on the mouse messages - so a Cmd-click is
//   the game's Ctrl-click. Off, it is VK_LWIN/VK_RWIN, as in Win32Mac's key table. Either way it
//   types no characters, and Cmd-X, Cmd-C, Cmd-V and Cmd-A edit as on the 1.14d Mac
//   (UserKeys.cpp).
// - Full screen at run time: 1.14d has no switch for it on Windows (ActivateWindow has
//   no caller and no window procedure handles Alt-Enter; windowed is -w at launch), so it is
//   the layer's: the game keeps the window and the client size it made, and the layer shows
//   that window full screen (borderless, over the desktop, the client scaled with its aspect
//   kept) or as a window of the client's size. The player's choice holds for the rest of the
//   run whatever the game's window asks for, and for later runs ([Window] Fullscreen).
// - The game window's place: where it was last as a window, and on which display ([Window]
//   Display, X, Y, relative to that display), is where the next run opens it, when that display
//   is still there and the place is still on it.
#include "Source/StormMac/Win32Posix/UserInternal.h"

#if !defined(_WIN32) && D2_BACKEND_POSIX

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if D2_OS_MAC && !D2_OS_IOS
#include "Source/StormMac/Win32Posix/Win32PosixMac.h"
#endif

namespace Win32Posix {

namespace {

constexpr const char* kMacSection = "Mac";
constexpr const char* kWindowSection = "Window";

int ReadSetting(const char* szSection, const char* szKey, int nDefault) {
    char szValue[32];
    if (!GetPrivateProfileStringA(szSection, szKey, "", szValue, sizeof(szValue), POSIX_SettingsFile()) || !*szValue) {
        return nDefault;
    }
    return atoi(szValue);
}

void WriteSetting(const char* szSection, const char* szKey, int nValue) {
    char szValue[32];
    snprintf(szValue, sizeof(szValue), "%d", nValue);
    if (!WritePrivateProfileStringA(szSection, szKey, szValue, POSIX_SettingsFile())) {
        fprintf(stderr, "Win32Posix: could not keep %s in Win32Posix.ini\n", szKey);
    }
}

// The game's window: the first top-level window it made (D2gfx makes one).
bool IsGameWindow(const Wnd* pWnd) {
    for (uint32_t i = kDesktopSlot + 1; i < kMaxWindows; i++) {
        const Wnd& w = G().aWindows[i];
        if (w.bUsed && !(w.dwStyle & kWsChild)) {
            return &w == pWnd;
        }
    }
    return false;
}

// The place kept from an earlier run, in SDL's screen coordinates (points): false when there
// is none, its display is gone, or the window's title bar would not be on that display now.
bool KeptPlace(const Wnd* pWnd, int* pnX, int* pnY) {
    char szDisplay[128];
    if (!GetPrivateProfileStringA(kWindowSection, "Display", "", szDisplay, sizeof(szDisplay), POSIX_SettingsFile()) ||
        !*szDisplay) {
        return false;
    }
    int nCount = 0;
    SDL_DisplayID* pDisplays = SDL_GetDisplays(&nCount);
    SDL_DisplayID nDisplay = 0;
    for (int i = 0; pDisplays && i < nCount; i++) {
        const char* szName = SDL_GetDisplayName(pDisplays[i]);
        if (szName && strcmp(szName, szDisplay) == 0) {
            nDisplay = pDisplays[i];
            break;
        }
    }
    SDL_free(pDisplays);
    SDL_Rect tBounds, tUsable;
    if (!nDisplay || !SDL_GetDisplayBounds(nDisplay, &tBounds) || !SDL_GetDisplayUsableBounds(nDisplay, &tUsable)) {
        return false;
    }
    int nX = tBounds.x + ReadSetting(kWindowSection, "X", 0);
    int nY = tBounds.y + ReadSetting(kWindowSection, "Y", 0);
    const int nGrip = 64;  // enough of the title bar to take hold of
    if (nX + pWnd->nClientWidth < tUsable.x + nGrip || nX > tUsable.x + tUsable.w - nGrip || nY < tUsable.y ||
        nY > tUsable.y + tUsable.h - nGrip) {
        return false;
    }
    *pnX = nX;
    *pnY = nY;
    return true;
}

// A window of the client's size: at the kept place, else centred on the display it is on.
void PlaceWindowed(Wnd* pWnd) {
    int nX, nY;
    if (KeptPlace(pWnd, &nX, &nY)) {
        SDL_SetWindowPosition(pWnd->pSdlWindow, nX, nY);
    } else {
        SDL_DisplayID nDisplay = SDL_GetDisplayForWindow(pWnd->pSdlWindow);
        SDL_SetWindowPosition(pWnd->pSdlWindow, (int)SDL_WINDOWPOS_CENTERED_DISPLAY(nDisplay),
                              (int)SDL_WINDOWPOS_CENTERED_DISPLAY(nDisplay));
    }
}

void ToggleFullscreen(HWND hWnd) {
    State& g = G();
    Wnd* pWnd = WndFromHandle(hWnd);
    if (!pWnd || !pWnd->pSdlWindow || !IsGameWindow(pWnd)) {
        return;
    }
    g.nFullscreenChoice = pWnd->bFullscreen ? 0 : 1;
    WriteSetting(kWindowSection, "Fullscreen", g.nFullscreenChoice);
    UpdateFullscreen(pWnd);
    if (!pWnd->bFullscreen) {
        PlaceWindowed(pWnd);
    }
    SDL_SyncWindow(pWnd->pSdlWindow);
    int nWidth = 0, nHeight = 0, nX = 0, nY = 0;
    SDL_GetWindowSize(pWnd->pSdlWindow, &nWidth, &nHeight);
    SDL_GetWindowPosition(pWnd->pSdlWindow, &nX, &nY);
    bool bSdlFullscreen = (SDL_GetWindowFlags(pWnd->pSdlWindow) & SDL_WINDOW_FULLSCREEN) != 0;
    fprintf(stderr, "Win32Posix: full screen %s: the window is %dx%d at %d,%d (SDL full screen %d), the client %dx%d\n",
            pWnd->bFullscreen ? "on" : "off", nWidth, nHeight, nX, nY, bSdlFullscreen, pWnd->nClientWidth,
            pWnd->nClientHeight);
    InvalidateRect(hWnd, nullptr, TRUE);
}

void RunMacCommand(int nCommand) {
    State& g = G();
    HWND hMain = MainWindow();
    Wnd* pWnd = WndFromHandle(hMain);
    switch (nCommand) {
#if D2_OS_MAC && !D2_OS_IOS
    case kMacCommandQuit: {
        // The way the Dock's Quit and a logout come (UserMessages.cpp).
        fprintf(stderr, "Win32Posix: Quit: the main window is asked to close\n");
        SDL_Event tEvent;
        SDL_zero(tEvent);
        tEvent.type = SDL_EVENT_QUIT;
        SDL_PushEvent(&tEvent);
        break;
    }
    case kMacCommandHide:
        fprintf(stderr, "Win32Posix: Hide\n");
        Win32Posix_MacHideApp();
        break;
    case kMacCommandMinimise:
        fprintf(stderr, "Win32Posix: Minimise\n");
        if (pWnd && pWnd->pSdlWindow) {
            SDL_MinimizeWindow(pWnd->pSdlWindow);
        }
        break;
    case kMacCommandFullscreen:
        ToggleFullscreen(hMain);
        break;
    case kMacCommandCmdAsCtrl:
        g.bCmdAsCtrl = !g.bCmdAsCtrl;
        WriteSetting(kMacSection, "CmdAsCtrl", g.bCmdAsCtrl);
        fprintf(stderr, "Win32Posix: Command acts as %s\n", g.bCmdAsCtrl ? "Ctrl" : "itself");
        ShowSettings();
        break;
#endif
    default:
        (void)g;
        (void)pWnd;
        break;
    }
}

}  // namespace

void ShowSettings() {
#if D2_OS_MAC && !D2_OS_IOS
    State& g = G();
    if (!g.bMacSettingsRead) {
        return;
    }
    const Wnd* pWnd = nullptr;
    for (uint32_t i = kDesktopSlot + 1; i < kMaxWindows && !pWnd; i++) {
        if (g.aWindows[i].bUsed && !(g.aWindows[i].dwStyle & kWsChild)) {
            pWnd = &g.aWindows[i];
        }
    }
    Win32Posix_MacShowSettings(g.bCmdAsCtrl, pWnd && pWnd->bFullscreen);
#endif
}

void ReadMacSettings() {
    State& g = G();
    if (g.bMacSettingsRead) {
        return;
    }
    g.bMacSettingsRead = true;
    // Written out on the first run, so the player finds it in the file.
    int nCmdAsCtrl = ReadSetting(kMacSection, "CmdAsCtrl", -1);
    if (nCmdAsCtrl < 0) {
        nCmdAsCtrl = 1;
        WriteSetting(kMacSection, "CmdAsCtrl", nCmdAsCtrl);
    }
    g.bCmdAsCtrl = nCmdAsCtrl != 0;
    // Off by default, as 1.14d on Windows lets the pointer leave its window. On, the pointer is
    // confined to the game window while it has the focus (a compositor's pointer constraint on
    // Wayland), and freed when the focus goes elsewhere.
    g.bConfineMouse = ReadSetting(kWindowSection, "ConfineMouse", 0) != 0;
    int nFullscreen = ReadSetting(kWindowSection, "Fullscreen", -1);
    g.nFullscreenChoice = nFullscreen < 0 ? -1 : nFullscreen != 0;
    if (g.nFullscreenChoice >= 0) {
        fprintf(stderr, "Win32Posix: the game window opens %s, as the player left it\n",
                g.nFullscreenChoice ? "full screen" : "as a window");
    }
    g.nCommandEvent = SDL_RegisterEvents(1);
#if D2_OS_MAC && !D2_OS_IOS
    Win32Posix_MacInstallMenus();
#endif
    ShowSettings();
}

bool CommandHeld() {
    return G().abCmdDown[0] || G().abCmdDown[1];
}

bool FilterMacKey(SDL_KeyboardEvent* pKey) {
#if D2_OS_MAC && !D2_OS_IOS
    State& g = G();
    SDL_Scancode nScancode = pKey->scancode;
    if (nScancode == SDL_SCANCODE_LGUI || nScancode == SDL_SCANCODE_RGUI) {
        bool bRight = nScancode == SDL_SCANCODE_RGUI;
        g.abCmdDown[bRight] = pKey->down;
        if (g.bCmdAsCtrl) {
            pKey->scancode = bRight ? SDL_SCANCODE_RCTRL : SDL_SCANCODE_LCTRL;
            pKey->key = bRight ? SDLK_RCTRL : SDLK_LCTRL;
        }
        return false;
    }
    if (nScancode <= SDL_SCANCODE_UNKNOWN || nScancode >= SDL_SCANCODE_COUNT) {
        return false;
    }
    if (g.abShortcutKeys[nScancode]) {  // the key of a shortcut: its repeats and its release
        if (!pKey->down || pKey->repeat) {
            g.abShortcutKeys[nScancode] = pKey->down;
            return true;
        }
        g.abShortcutKeys[nScancode] = false;  // a new press: the release went elsewhere
    }
    if (!pKey->down || !CommandHeld()) {
        return false;
    }
    int nCommand = 0;
    switch (pKey->key) {
    case SDLK_Q:
        nCommand = kMacCommandQuit;
        break;
    case SDLK_H:
        nCommand = kMacCommandHide;
        break;
    case SDLK_M:
        nCommand = kMacCommandMinimise;
        break;
    case SDLK_F:
        nCommand = kMacCommandFullscreen;
        break;
    default:
        return false;
    }
    g.abShortcutKeys[nScancode] = true;
    fprintf(stderr, "Win32Posix: Cmd-%c is the menu bar's, kept from the game\n", (char)(pKey->key - 'a' + 'A'));
    RunMacCommand(nCommand);
    return true;
#else
    (void)pKey;
    return false;
#endif
}

// The focus went: the Command keys' releases go elsewhere. A shortcut's key stays marked, so
// its release is still kept from the game if it comes back here.
void ResetMacKeys() {
    State& g = G();
    g.abCmdDown[0] = g.abCmdDown[1] = false;
}

bool OnMacCommandEvent(const SDL_Event& tEvent) {
    State& g = G();
    if (!g.nCommandEvent || tEvent.type != g.nCommandEvent) {
        return false;
    }
    RunMacCommand(tEvent.user.code);
    return true;
}

int FullscreenChoice(const Wnd* pWnd) {
    return IsGameWindow(pWnd) ? G().nFullscreenChoice : -1;
}

void PlaceNewWindow(Wnd* pWnd) {
    int nX, nY;
    if (!pWnd->pSdlWindow || !IsGameWindow(pWnd) || !KeptPlace(pWnd, &nX, &nY)) {
        return;
    }
    SDL_SetWindowPosition(pWnd->pSdlWindow, nX, nY);
    fprintf(stderr, "Win32Posix: the game window opens where it was last, at %d,%d\n", nX, nY);
    // A window the game placed itself (-w) is where the player left it; the full-screen popup
    // keeps its rectangle and is shown on that display.
    if (!(pWnd->dwStyle & kWsPopup)) {
        pWnd->rcWindow = {nX, nY, nX + pWnd->nClientWidth, nY + pWnd->nClientHeight};
    }
}

void KeepWindowPlace(const Wnd* pWnd) {
    if (!pWnd->pSdlWindow || pWnd->bFullscreen || !IsGameWindow(pWnd)) {
        return;
    }
    SDL_WindowFlags nFlags = SDL_GetWindowFlags(pWnd->pSdlWindow);
    if (nFlags & (SDL_WINDOW_MINIMIZED | SDL_WINDOW_HIDDEN | SDL_WINDOW_FULLSCREEN)) {
        return;
    }
    int nX, nY;
    SDL_Rect tBounds;
    SDL_DisplayID nDisplay = SDL_GetDisplayForWindow(pWnd->pSdlWindow);
    const char* szName = nDisplay ? SDL_GetDisplayName(nDisplay) : nullptr;
    if (!szName || !SDL_GetWindowPosition(pWnd->pSdlWindow, &nX, &nY) || !SDL_GetDisplayBounds(nDisplay, &tBounds)) {
        return;
    }
    static char s_szLast[192];
    char szPlace[192];
    snprintf(szPlace, sizeof(szPlace), "%s|%d|%d", szName, nX - tBounds.x, nY - tBounds.y);
    if (strcmp(szPlace, s_szLast) == 0) {
        return;
    }
    snprintf(s_szLast, sizeof(s_szLast), "%s", szPlace);
    WritePrivateProfileStringA(kWindowSection, "Display", szName, POSIX_SettingsFile());
    WriteSetting(kWindowSection, "X", nX - tBounds.x);
    WriteSetting(kWindowSection, "Y", nY - tBounds.y);
}

}  // namespace Win32Posix

#if D2_OS_MAC && !D2_OS_IOS
void Win32Posix_MacMenuCommand(int nCommand) {
    using namespace Win32Posix;
    SDL_Event tEvent;
    SDL_zero(tEvent);
    tEvent.type = G().nCommandEvent;
    tEvent.user.code = nCommand;
    if (tEvent.type) {
        SDL_PushEvent(&tEvent);
    }
}
#endif

#endif  // !defined(_WIN32) && D2_BACKEND_POSIX
