// Win32Posix: the touch controls' test (UserTouch.cpp), and leaving the screen (UserSuspend.cpp).
// Fingers go into the layer with the time given, and the WM_* messages that come out are checked:
// a tap, a drag, the right button both ways, a double tap, the held and the kept buttons, the
// keys, a real mouse, the loss of the focus, and the save asked for on the way out.
//
// Headless: SDL_VIDEODRIVER=dummy ./d2_touch_test
//
// Built as d2_touch_test (cmake/mac-modern.cmake), on the kernel and the rest of the layer.
#include "Source/StormMac/Win32Posix/UserInternal.h"

#if !defined(_WIN32) && D2_BACKEND_POSIX

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

using namespace Win32Posix;

static int s_nFailures;
static int s_nChecks;
static char s_szLog[2048];  // the messages since Begin, a word each
static uint64_t s_nNow = 100000;
static HWND s_hWnd;

static void Log(const char* szWord) {
    if (*s_szLog) {
        strlcat(s_szLog, " ", sizeof(s_szLog));
    }
    strlcat(s_szLog, szWord, sizeof(s_szLog));
}

static LRESULT TestWndProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    char sz[32];
    switch (uMsg) {
    case 0x0100: case 0x0104: snprintf(sz, sizeof(sz), "key+%02x", (unsigned)wParam); Log(sz); break;
    case 0x0101: case 0x0105: snprintf(sz, sizeof(sz), "key-%02x", (unsigned)wParam); Log(sz); break;
    case 0x0200: Log("move"); break;
    case 0x0201: Log("L+"); break;
    case 0x0202: Log("L-"); break;
    case 0x0203: Log("LL"); break;
    case 0x0204: Log("R+"); break;
    case 0x0205: Log("R-"); break;
    }
    return DefWindowProcA(hWnd, uMsg, wParam, lParam);
}

static void Drain() {
    MSG tMsg;
    while (PeekMessageA(&tMsg, nullptr, 0, 0, PM_REMOVE)) {
        if (tMsg.message == 0x000F) {
            ValidateRect(tMsg.hwnd, nullptr);
            continue;
        }
        DispatchMessageA(&tMsg);
    }
}

// The pump ticks the touch controls with the real clock, far behind the test's: what is due is
// due at the test's time only.
static void Pass(uint64_t nMs) {
    s_nNow += nMs;
    TouchTick(s_nNow);
    Drain();
}

static void Finger(SDL_EventType nType, SDL_FingerID nFinger, float fX, float fY) {
    Wnd* pWnd = WndFromHandle(s_hWnd);
    int nWidth = 0, nHeight = 0;
    SDL_GetWindowSize(pWnd->pSdlWindow, &nWidth, &nHeight);
    SDL_TouchFingerEvent e;
    SDL_zero(e);
    e.type = nType;
    e.fingerID = nFinger;
    e.x = fX / (float)nWidth;
    e.y = fY / (float)nHeight;
    OnSdlFinger(e, s_nNow);
    Drain();
}

static void Down(SDL_FingerID n, float fX, float fY) { Finger(SDL_EVENT_FINGER_DOWN, n, fX, fY); }
static void Up(SDL_FingerID n, float fX, float fY) { Finger(SDL_EVENT_FINGER_UP, n, fX, fY); }

static void Press(const char* szLabel, SDL_FingerID n, bool bDown) {
    float fX = 0, fY = 0;
    if (!Win32Posix_GetTouchButton(s_hWnd, szLabel, &fX, &fY)) {
        printf("FAIL no button %s\n", szLabel);
        s_nFailures++;
        return;
    }
    Finger(bDown ? SDL_EVENT_FINGER_DOWN : SDL_EVENT_FINGER_UP, n, fX, fY);
}

static void Begin() {
    Pass(1000);  // whatever was due, and no double tap with the last case
    s_szLog[0] = '\0';
}

static void Expect(const char* szWant, const char* szWhat) {
    s_nChecks++;
    const bool bOk = strcmp(s_szLog, szWant) == 0;
    s_nFailures += !bOk;
    printf("%s %s: \"%s\"", bOk ? "ok  " : "FAIL", szWhat, s_szLog);
    printf(bOk ? "\n" : ", want \"%s\"\n", szWant);
}

static void Check(bool bOk, const char* szWhat) {
    s_nChecks++;
    s_nFailures += !bOk;
    printf("%s %s\n", bOk ? "ok  " : "FAIL", szWhat);
}

static const float kX = 400, kY = 300;  // on the picture, clear of the buttons

static void TestPointer() {
    Begin();
    Down(1, kX, kY);
    Expect("move", "a finger moves the pointer before it presses");
    Pass(100);
    Expect("move L+", "the press follows");
    Finger(SDL_EVENT_FINGER_MOTION, 1, kX + 50, kY);
    Up(1, kX + 50, kY);
    Expect("move L+ move L-", "a held finger drags");

    Begin();
    Down(1, kX, kY);
    Pass(20);
    Up(1, kX, kY);
    Expect("move", "a quick tap waits for the frame");
    Pass(80);
    Pass(80);
    Expect("move L+ L-", "a quick tap still clicks");

    Begin();
    Down(1, kX, kY);
    Pass(20);
    Down(2, kX + 40, kY);
    Pass(80);
    Up(2, kX + 40, kY);
    Up(1, kX, kY);
    Expect("move R+ R-", "two fingers are the right button");

    Begin();
    Down(1, kX, kY);
    Pass(100);
    Down(2, kX + 40, kY);
    Up(2, kX + 40, kY);
    Up(1, kX, kY);
    Expect("move L+ L-", "a second finger after the press changes nothing");
}

static void TestButtons() {
    Begin();
    Press("RMB", 1, true);
    Pass(500);
    Down(2, kX, kY);
    Pass(100);
    Up(2, kX, kY);
    Press("RMB", 1, false);
    Down(2, kX, kY);
    Pass(500);
    Up(2, kX, kY);
    Expect("move R+ R- move L+ L-", "RMB held: right while held, left after");

    Begin();
    Press("RMB", 1, true);
    Pass(100);
    Press("RMB", 1, false);
    Down(2, kX, kY);
    Pass(100);
    Up(2, kX, kY);
    Press("RMB", 1, true);
    Pass(100);
    Press("RMB", 1, false);
    Pass(500);
    Down(2, kX, kY);
    Pass(100);
    Up(2, kX, kY);
    Expect("move R+ R- move L+ L-", "RMB tapped: right until it is tapped again");

    Begin();
    Press("LOOK", 1, true);
    Pass(500);
    Down(2, kX, kY);
    Pass(100);
    Up(2, kX, kY);
    Press("LOOK", 1, false);
    Pass(200);
    Expect("move", "LOOK: the pointer moves and nothing is pressed");

    Begin();
    Press("STAND", 1, true);
    Pass(500);
    Press("STAND", 1, false);
    Expect("key+10 key-10", "STAND is Shift while held");

    Begin();
    Press("1", 1, true);
    Pass(50);
    Press("1", 1, false);
    Expect("key+31 key-31", "a potion key is not kept by a tap");

    Begin();
    Press("ESC", 1, true);
    Press("ESC", 1, false);
    Expect("key+1b key-1b", "ESC");
}

static void TestFocusAndMouse() {
    Begin();
    Press("STAND", 1, true);
    Pass(100);
    Press("STAND", 1, false);
    Down(2, kX, kY);
    Pass(100);
    ResetTouch();
    Drain();
    Expect("key+10 move L+ key-10 L-", "the focus goes: a kept button and the pointer let go");
    Up(2, kX, kY);
    Expect("key+10 move L+ key-10 L-", "and the finger's lifting adds nothing");

    Begin();
    HideTouchButtons();
    float fX = 0, fY = 0;
    Win32Posix_GetTouchButton(s_hWnd, "INV", &fX, &fY);
    Down(1, fX, fY);
    Pass(100);
    Up(1, fX, fY);
    Expect("move L+ L-", "hidden buttons are not there to press");
    Begin();
    Press("INV", 1, true);
    Press("INV", 1, false);
    Check(strstr(s_szLog, "key+") != nullptr, "and the touch brought them back");
}

static void TestText() {
    SDL_Window* pWindow = WndFromHandle(s_hWnd)->pSdlWindow;
    SDL_StopTextInput(pWindow);
    StartTextInput(pWindow);
    Check(!SDL_TextInputActive(pWindow), "the focus alone brings up no on-screen keyboard");
    SDL_KeyboardEvent e;
    SDL_zero(e);
    e.type = SDL_EVENT_KEY_DOWN;
    e.windowID = SDL_GetWindowID(pWindow);
    e.down = true;
    TextFromRealKeyboard(e);
    Check(!SDL_TextInputActive(pWindow), "nor does a key of no keyboard");
    e.which = 7;
    TextFromRealKeyboard(e);
    Check(SDL_TextInputActive(pWindow), "a real keyboard's key turns text on");
    Begin();
    Press("KEYS", 1, true);
    Press("KEYS", 1, false);
    Check(!SDL_TextInputActive(pWindow), "KEYS turns it off");
    Press("KEYS", 1, true);
    Press("KEYS", 1, false);
    Check(SDL_TextInputActive(pWindow), "and on");
    Expect("", "KEYS is no key to the game");
}

// SDL hands these to its watchers and queues none; a pushed event reaches the watchers too.
static void AppEvent(SDL_EventType nType) {
    SDL_Event e;
    SDL_zero(e);
    e.type = nType;
    SDL_PushEvent(&e);
}

static int SDLCALL ComeBack(void*) {
    SDL_Delay(1500);
    AppEvent(SDL_EVENT_DID_ENTER_FOREGROUND);
    return 0;
}

static void TestSuspend() {
    Check(!Win32Posix_SaveRequested(), "no save is asked for on the screen");
    AppEvent(SDL_EVENT_WILL_ENTER_BACKGROUND);
    Drain();
    Check(Win32Posix_SaveRequested(), "leaving the screen asks for a save, and the pump runs on");
    Check(Win32Posix_TakeSaveRequest() && !Win32Posix_TakeSaveRequest(), "one save is taken once");
    SDL_Thread* pThread = SDL_CreateThread(ComeBack, "back", nullptr);
    const uint64_t nFrom = SDL_GetTicks();
    while (SDL_GetTicks() - nFrom < 1000) {  // held from 600 ms on, until the thread's event
        Drain();
        SDL_Delay(10);
    }
    Check(SDL_GetTicks() - nFrom >= 1400, "then the pump holds the game until it is back");
    SDL_WaitThread(pThread, nullptr);
    Drain();
}

int main() {
    setvbuf(stdout, nullptr, _IOLBF, 0);
    setenv("D2_TOUCH", "1", 1);
    WNDCLASSA tClass;
    memset(&tClass, 0, sizeof(tClass));
    tClass.lpfnWndProc = TestWndProc;
    tClass.lpszClassName = "TouchTest";
    RegisterClassA(&tClass);
    s_hWnd = CreateWindowExA(0, "TouchTest", "TouchTest", 0x10000000 /* WS_VISIBLE */, 0, 0, 800, 600, nullptr,
                             nullptr, nullptr, nullptr);
    if (!s_hWnd) {
        printf("FAIL no window: %s\n", SDL_GetError());
        return 1;
    }
    Drain();
    TestPointer();
    TestButtons();
    TestFocusAndMouse();
    TestText();
    TestSuspend();
    printf("%d checks, %d failures\n", s_nChecks, s_nFailures);
    return s_nFailures ? 1 : 0;
}

#endif  // !defined(_WIN32) && D2_BACKEND_POSIX
