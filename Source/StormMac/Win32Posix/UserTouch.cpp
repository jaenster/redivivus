// Win32Posix: the touch controls - fingers to the mouse and the keys the game reads, and the
// buttons drawn over its picture. Ours: 1.14d knows a mouse and a keyboard only, and nothing of
// the game changes; every touch becomes the SDL mouse or key event the pump already translates.
//
// On the picture one finger is the mouse. It moves the pointer at once and presses the button
// kPressDelayMs later, so the game has drawn a frame with the pointer there and knows what is
// under it (it picks its target from the last drawn frame); a finger lifted sooner still clicks.
// While it stays down the button is held and follows it: walking, a drag. A second finger that
// lands before the press makes it the right button.
//
// The buttons stand in columns at the two sides, on the bars beside the 4:3 picture as far as
// those are wide enough. Four of them are held or tapped: held, they act while the finger is on
// them; a short tap keeps them on until the next.
//   RMB    the finger on the picture is the right button (the right skill)
//   STAND  Shift: attack without walking
//   ITEMS  Alt: the names of the items on the ground
//   LOOK   the finger only moves the pointer: an item's description, a key bound to a skill
// The rest press their key, but for KEYS, which shows or hides the on-screen keyboard.
//
// On by default on iOS, off elsewhere: Controls in [Touch] of Win32Posix.ini, or D2_TOUCH in the
// environment for a run. The buttons are hidden while a real mouse is used, until the next touch.
#include "Source/StormMac/Win32Posix/UserInternal.h"

#if !defined(_WIN32) && D2_BACKEND_POSIX

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace Win32Posix {

namespace {

constexpr uint64_t kPressDelayMs = 80;  // two frames of the game's 25 a second
constexpr uint64_t kMinPressMs = 60;    // a press no shorter than a frame
constexpr uint64_t kLatchTapMs = 250;   // a tap no longer than this keeps a held button on
constexpr uint64_t kDoubleTapMs = 400;
constexpr float kDoubleTapPoints = 24.0f;

enum Action {
    kActionKey,      // its key, down while the finger is
    kActionHoldKey,  // its key, held or kept on
    kActionRight,    // held or kept on
    kActionLook,     // held or kept on
    kActionKeyboard,
};

struct Button {
    const char* szLabel;
    Action nAction;
    SDL_Scancode nScancode;
    SDL_Keycode nKeycode;
};

constexpr int kColumns = 4;  // left outer, left inner, right inner, right outer
constexpr int kRows = 5;
constexpr int kButtons = kColumns * kRows;

const Button s_aButtons[kButtons] = {
    {"RMB", kActionRight, SDL_SCANCODE_UNKNOWN, SDLK_UNKNOWN},
    {"STAND", kActionHoldKey, SDL_SCANCODE_LSHIFT, SDLK_LSHIFT},
    {"ITEMS", kActionHoldKey, SDL_SCANCODE_LALT, SDLK_LALT},
    {"LOOK", kActionLook, SDL_SCANCODE_UNKNOWN, SDLK_UNKNOWN},
    {"KEYS", kActionKeyboard, SDL_SCANCODE_UNKNOWN, SDLK_UNKNOWN},

    {"F1", kActionKey, SDL_SCANCODE_F1, SDLK_F1},
    {"F2", kActionKey, SDL_SCANCODE_F2, SDLK_F2},
    {"F3", kActionKey, SDL_SCANCODE_F3, SDLK_F3},
    {"F4", kActionKey, SDL_SCANCODE_F4, SDLK_F4},
    {"SKILL", kActionKey, SDL_SCANCODE_T, SDLK_T},

    {"1", kActionKey, SDL_SCANCODE_1, SDLK_1},
    {"2", kActionKey, SDL_SCANCODE_2, SDLK_2},
    {"3", kActionKey, SDL_SCANCODE_3, SDLK_3},
    {"4", kActionKey, SDL_SCANCODE_4, SDLK_4},
    {"RUN", kActionKey, SDL_SCANCODE_R, SDLK_R},

    {"ESC", kActionKey, SDL_SCANCODE_ESCAPE, SDLK_ESCAPE},
    {"MAP", kActionKey, SDL_SCANCODE_TAB, SDLK_TAB},
    {"INV", kActionKey, SDL_SCANCODE_I, SDLK_I},
    {"CHAR", kActionKey, SDL_SCANCODE_C, SDLK_C},
    {"SWAP", kActionKey, SDL_SCANCODE_W, SDLK_W},
};

struct ButtonState {
    bool bFinger;  // a finger is on it
    SDL_FingerID nFinger;
    uint64_t nDownMs;
    bool bLatched;     // kept on by a tap
    bool bUnlatching;  // this touch turned it off
    bool bActive;
};

enum PointerPhase {
    kPointerIdle,
    kPointerWaiting,    // moved there, the press due at nDueMs
    kPointerHeld,       // pressed, the finger still down
    kPointerTapWaiting, // the finger gone before the press, which is due at nDueMs
    kPointerTapPressed, // that press made, its release due at nDueMs
};

struct Touch {
    bool bRead;
    bool bOn;
    bool bHidden;  // a real mouse is in use
    ButtonState aButtons[kButtons];

    PointerPhase nPhase;
    SDL_FingerID nPointer;
    SDL_WindowID nWindow;
    bool bPointerLook;
    bool bPointerRight;
    float fX, fY;
    uint64_t nDueMs;
    Uint8 nClicks;

    uint64_t nLastTapMs;
    float fLastX, fLastY;
};

Touch& T() {
    static Touch t;
    return t;
}

bool Active(Action nAction) {
    for (int i = 0; i < kButtons; i++) {
        if (s_aButtons[i].nAction == nAction && T().aButtons[i].bActive) {
            return true;
        }
    }
    return false;
}

// ---- the events the touches become ----

void SendMotion() {
    const Touch& t = T();
    SDL_MouseMotionEvent tMotion;
    SDL_zero(tMotion);
    tMotion.type = SDL_EVENT_MOUSE_MOTION;
    tMotion.windowID = t.nWindow;
    tMotion.x = t.fX;
    tMotion.y = t.fY;
    OnSdlMouseMotion(tMotion);
}

void SendPress(bool bDown) {
    const Touch& t = T();
    SDL_MouseButtonEvent tButton;
    SDL_zero(tButton);
    tButton.type = bDown ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
    tButton.windowID = t.nWindow;
    tButton.button = t.bPointerRight ? SDL_BUTTON_RIGHT : SDL_BUTTON_LEFT;
    tButton.down = bDown;
    tButton.clicks = t.nClicks;
    tButton.x = t.fX;
    tButton.y = t.fY;
    OnSdlMouseButton(tButton);
}

void SendKey(const Button& b, bool bDown) {
    SDL_KeyboardEvent tEvent;
    SDL_zero(tEvent);
    tEvent.type = bDown ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
    tEvent.scancode = b.nScancode;
    tEvent.key = b.nKeycode;
    tEvent.down = bDown;
    OnSdlKey(tEvent);
}

void SetActive(int nButton, bool bActive) {
    ButtonState& s = T().aButtons[nButton];
    if (s.bActive == bActive) {
        return;
    }
    s.bActive = bActive;
    const Button& b = s_aButtons[nButton];
    if (b.nAction == kActionKey || b.nAction == kActionHoldKey) {
        SendKey(b, bActive);
    }
}

// ---- the on-screen keyboard ----

void ToggleKeyboard(SDL_Window* pWindow) {
    if (SDL_TextInputActive(pWindow)) {
        SDL_StopTextInput(pWindow);
        return;
    }
    // The game's text fields stand low in the picture: the whole window is given as the text's
    // place, so the system moves the picture up by the keyboard's height.
    int nWidth = 0, nHeight = 0;
    SDL_GetWindowSize(pWindow, &nWidth, &nHeight);
    SDL_Rect tArea = {0, 0, nWidth, nHeight};
    SDL_SetTextInputArea(pWindow, &tArea, 0);
    SDL_PropertiesID hProps = SDL_CreateProperties();
    SDL_SetNumberProperty(hProps, SDL_PROP_TEXTINPUT_CAPITALIZATION_NUMBER, SDL_CAPITALIZE_NONE);
    SDL_SetBooleanProperty(hProps, SDL_PROP_TEXTINPUT_AUTOCORRECT_BOOLEAN, false);
    SDL_SetBooleanProperty(hProps, SDL_PROP_TEXTINPUT_MULTILINE_BOOLEAN, false);
    if (!SDL_StartTextInputWithProperties(pWindow, hProps)) {
        fprintf(stderr, "Win32Posix: no on-screen keyboard: %s\n", SDL_GetError());
    }
    SDL_DestroyProperties(hProps);
}

// ---- the places of the buttons, in the window's points ----

SDL_FRect ButtonRect(SDL_Window* pWindow, int nButton) {
    int nWidth = 0, nHeight = 0;
    SDL_GetWindowSize(pWindow, &nWidth, &nHeight);
    SDL_Rect tSafe = {0, 0, nWidth, nHeight};
    SDL_GetWindowSafeArea(pWindow, &tSafe);
    const float fGap = 6.0f;
    float fSize = (float)nHeight * 0.125f;
    fSize = fSize < 44.0f ? 44.0f : fSize > 64.0f ? 64.0f : fSize;
    const float fTallest = ((float)tSafe.h - fGap * (float)(kRows + 1)) / (float)kRows;
    fSize = fSize > fTallest ? fTallest : fSize;
    const int nColumn = nButton / kRows;
    const int nRow = nButton % kRows;
    const float fStep = fSize + fGap;
    const float fTop = (float)tSafe.y + ((float)tSafe.h - (fStep * (float)kRows - fGap)) * 0.5f;
    const float fLeft = (float)tSafe.x + fGap;
    const float fRight = (float)(tSafe.x + tSafe.w) - fGap - fSize;
    const float fX = nColumn < 2 ? fLeft + fStep * (float)nColumn : fRight - fStep * (float)(kColumns - 1 - nColumn);
    return {fX, fTop + fStep * (float)nRow, fSize, fSize};
}

int ButtonAt(SDL_Window* pWindow, float fX, float fY) {
    for (int i = 0; i < kButtons; i++) {
        const SDL_FRect r = ButtonRect(pWindow, i);
        if (fX >= r.x && fX < r.x + r.w && fY >= r.y && fY < r.y + r.h) {
            return i;
        }
    }
    return -1;
}

// ---- the fingers ----

void ButtonDown(int nButton, SDL_FingerID nFinger, SDL_Window* pWindow, uint64_t nNow) {
    ButtonState& s = T().aButtons[nButton];
    if (s.bFinger) {
        return;
    }
    s.bFinger = true;
    s.nFinger = nFinger;
    s.nDownMs = nNow;
    s.bUnlatching = s.bLatched;
    s.bLatched = false;
    if (s_aButtons[nButton].nAction == kActionKeyboard) {
        ToggleKeyboard(pWindow);
        return;
    }
    SetActive(nButton, !s.bUnlatching);
}

void ButtonUp(int nButton, uint64_t nNow) {
    ButtonState& s = T().aButtons[nButton];
    s.bFinger = false;
    const Action nAction = s_aButtons[nButton].nAction;
    const bool bHolds = nAction == kActionHoldKey || nAction == kActionRight || nAction == kActionLook;
    if (bHolds && s.bActive && nNow - s.nDownMs <= kLatchTapMs) {
        s.bLatched = true;
        return;
    }
    SetActive(nButton, false);
}

void PointerDown(SDL_FingerID nFinger, SDL_WindowID nWindow, float fX, float fY, uint64_t nNow) {
    Touch& t = T();
    if (t.nPhase == kPointerWaiting) {
        t.bPointerRight = true;  // the second finger of a right click
        return;
    }
    if (t.nPhase == kPointerHeld) {
        return;
    }
    // The last tap is cut short by this one, but whole: its press and its release.
    if (t.nPhase == kPointerTapWaiting) {
        SendPress(true);
    }
    if (t.nPhase == kPointerTapWaiting || t.nPhase == kPointerTapPressed) {
        SendPress(false);
    }
    const float fDx = fX - t.fLastX, fDy = fY - t.fLastY;
    const bool bSecondTap = t.nClicks == 1 && nNow - t.nLastTapMs <= kDoubleTapMs &&
                            fDx * fDx + fDy * fDy <= kDoubleTapPoints * kDoubleTapPoints;
    t.nClicks = bSecondTap ? 2 : 1;
    t.nLastTapMs = nNow;
    t.fLastX = fX;
    t.fLastY = fY;
    t.nPointer = nFinger;
    t.nWindow = nWindow;
    t.fX = fX;
    t.fY = fY;
    t.bPointerLook = Active(kActionLook);
    t.bPointerRight = Active(kActionRight);
    t.nPhase = kPointerWaiting;
    t.nDueMs = nNow + kPressDelayMs;
    SendMotion();
}

void PointerUp() {
    Touch& t = T();
    if (t.bPointerLook) {
        t.nPhase = kPointerIdle;
    } else if (t.nPhase == kPointerHeld) {
        SendPress(false);
        t.nPhase = kPointerIdle;
    } else {
        t.nPhase = kPointerTapWaiting;
    }
}

}  // namespace

bool TouchOn() {
    Touch& t = T();
    if (!t.bRead) {
        t.bRead = true;
        char szValue[16] = "";
        const char* szEnv = getenv("D2_TOUCH");
        if (szEnv && *szEnv) {
            snprintf(szValue, sizeof(szValue), "%s", szEnv);
        } else {
            GetPrivateProfileStringA("Touch", "Controls", "", szValue, sizeof(szValue), POSIX_SettingsFile());
        }
#if D2_OS_IOS
        t.bOn = !*szValue || atoi(szValue) != 0;
#else
        t.bOn = atoi(szValue) != 0;
#endif
    }
    return t.bOn;
}

void SetTouchHints() {
    if (!TouchOn()) {
        return;
    }
    // Fingers and the pencil come as touches only, not as SDL's stand-in mouse as well.
    SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");
    SDL_SetHint(SDL_HINT_PEN_MOUSE_EVENTS, "0");
    SDL_SetHint(SDL_HINT_RETURN_KEY_HIDES_IME, "1");
}

void StartTextInput(SDL_Window* pWindow) {
    if (!TouchOn()) {
        SDL_StartTextInput(pWindow);
    }
}

// Under the touch controls text is off, or the on-screen keyboard would cover the game, until
// KEYS or the first key of a real keyboard. That there is one is not asked: iOS can name one
// that is not there. The on-screen keyboard's own keys carry no device.
void TextFromRealKeyboard(const SDL_KeyboardEvent& tKeyEvent) {
    if (!TouchOn() || !tKeyEvent.down || !tKeyEvent.which) {
        return;
    }
    SDL_Window* pWindow = SDL_GetWindowFromID(tKeyEvent.windowID);
    if (pWindow && !SDL_TextInputActive(pWindow)) {
        SDL_StartTextInput(pWindow);
    }
}

void OnSdlFinger(const SDL_TouchFingerEvent& tFinger, uint64_t nNow) {
    if (!TouchOn()) {
        return;
    }
    Touch& t = T();
    Wnd* pWnd = WndFromHandle(MainWindow());
    if (!pWnd || !pWnd->pSdlWindow) {
        return;
    }
    TouchTick(nNow);  // what was due before this finger came first
    int nWidth = 0, nHeight = 0;
    SDL_GetWindowSize(pWnd->pSdlWindow, &nWidth, &nHeight);
    const float fX = tFinger.x * (float)nWidth, fY = tFinger.y * (float)nHeight;
    if (tFinger.type == SDL_EVENT_FINGER_DOWN) {
        const int nButton = t.bHidden ? -1 : ButtonAt(pWnd->pSdlWindow, fX, fY);
        t.bHidden = false;
        if (nButton >= 0) {
            ButtonDown(nButton, tFinger.fingerID, pWnd->pSdlWindow, nNow);
        } else {
            PointerDown(tFinger.fingerID, pWnd->nSdlId, fX, fY, nNow);
        }
        return;
    }
    const bool bPointer =
        (t.nPhase == kPointerWaiting || t.nPhase == kPointerHeld) && t.nPointer == tFinger.fingerID;
    if (tFinger.type == SDL_EVENT_FINGER_MOTION) {
        if (bPointer) {
            t.fX = fX;
            t.fY = fY;
            SendMotion();
        }
        return;
    }
    // Lifted, or taken away by the system.
    for (int i = 0; i < kButtons; i++) {
        if (t.aButtons[i].bFinger && t.aButtons[i].nFinger == tFinger.fingerID) {
            ButtonUp(i, nNow);
        }
    }
    if (bPointer) {
        PointerUp();
    }
}

void TouchTick(uint64_t nNow) {
    Touch& t = T();
    if (nNow < t.nDueMs) {
        return;
    }
    switch (t.nPhase) {
    case kPointerWaiting:
        if (!t.bPointerLook) {
            SendPress(true);
        }
        t.nPhase = kPointerHeld;
        break;
    case kPointerTapWaiting:
        SendPress(true);
        t.nPhase = kPointerTapPressed;
        t.nDueMs = nNow + kMinPressMs;
        break;
    case kPointerTapPressed:
        SendPress(false);
        t.nPhase = kPointerIdle;
        break;
    default:
        break;
    }
}

void ResetTouch() {
    Touch& t = T();
    for (int i = 0; i < kButtons; i++) {
        SetActive(i, false);
        t.aButtons[i] = ButtonState();
    }
    if ((t.nPhase == kPointerHeld && !t.bPointerLook) || t.nPhase == kPointerTapPressed) {
        SendPress(false);
    }
    t.nPhase = kPointerIdle;
}

void HideTouchButtons() {
    T().bHidden = true;
}

}  // namespace Win32Posix

using namespace Win32Posix;

bool Win32Posix_GetTouchButton(HWND hWnd, const char* szLabel, float* pfX, float* pfY) {
    Wnd* pWnd = WndFromHandle(hWnd);
    if (!pWnd || !pWnd->pSdlWindow) {
        return false;
    }
    for (int i = 0; i < kButtons; i++) {
        if (SDL_strcasecmp(s_aButtons[i].szLabel, szLabel) == 0) {
            const SDL_FRect r = ButtonRect(pWnd->pSdlWindow, i);
            *pfX = r.x + r.w * 0.5f;
            *pfY = r.y + r.h * 0.5f;
            return true;
        }
    }
    return false;
}

void Win32Posix_DrawTouchButtons(HWND hWnd, SDL_Renderer* pRenderer) {
    Wnd* pWnd = WndFromHandle(hWnd);
    if (!TouchOn() || T().bHidden || !pWnd || !pWnd->pSdlWindow) {
        return;
    }
    int nWidth = 0, nHeight = 0, nPixelWidth = 0, nPixelHeight = 0;
    SDL_GetWindowSize(pWnd->pSdlWindow, &nWidth, &nHeight);
    SDL_GetRenderOutputSize(pRenderer, &nPixelWidth, &nPixelHeight);
    if (nWidth <= 0 || nPixelWidth <= 0) {
        return;
    }
    const float fDensity = (float)nPixelWidth / (float)nWidth;
    SDL_BlendMode nOldBlend = SDL_BLENDMODE_NONE;
    SDL_GetRenderDrawBlendMode(pRenderer, &nOldBlend);
    SDL_SetRenderDrawBlendMode(pRenderer, SDL_BLENDMODE_BLEND);
    for (int i = 0; i < kButtons; i++) {
        const SDL_FRect r = ButtonRect(pWnd->pSdlWindow, i);
        const SDL_FRect tPixels = {r.x * fDensity, r.y * fDensity, r.w * fDensity, r.h * fDensity};
        const bool bLit = T().aButtons[i].bActive ||
                          (s_aButtons[i].nAction == kActionKeyboard && SDL_TextInputActive(pWnd->pSdlWindow));
        if (bLit) {
            SDL_SetRenderDrawColor(pRenderer, 150, 110, 40, 170);
        } else {
            SDL_SetRenderDrawColor(pRenderer, 20, 18, 16, 110);
        }
        SDL_RenderFillRect(pRenderer, &tPixels);
        SDL_SetRenderDrawColor(pRenderer, 200, 170, 110, bLit ? 255 : 130);
        SDL_RenderRect(pRenderer, &tPixels);
        // SDL's 8x8 font, as large as the button takes, in whole pixels.
        const float fChars = (float)strlen(s_aButtons[i].szLabel);
        float fText = SDL_floorf(tPixels.w * 0.85f / (8.0f * (fChars < 4.0f ? 4.0f : fChars)));
        fText = fText < 1.0f ? 1.0f : fText;
        const float fTextX = tPixels.x + (tPixels.w - fChars * 8.0f * fText) * 0.5f;
        const float fTextY = tPixels.y + (tPixels.h - 8.0f * fText) * 0.5f;
        SDL_SetRenderScale(pRenderer, fText, fText);
        SDL_SetRenderDrawColor(pRenderer, 235, 215, 170, bLit ? 255 : 200);
        SDL_RenderDebugText(pRenderer, fTextX / fText, fTextY / fText, s_aButtons[i].szLabel);
        SDL_SetRenderScale(pRenderer, 1.0f, 1.0f);
    }
    SDL_SetRenderDrawBlendMode(pRenderer, nOldBlend);
}

#endif  // !defined(_WIN32) && D2_BACKEND_POSIX
