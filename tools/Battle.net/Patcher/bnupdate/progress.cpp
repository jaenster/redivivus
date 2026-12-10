// progress.cpp (ours): the progress window of pass 3, one step per patch.lst line. 2003 BNUpdate
// 0x406fc0-0x4072c0, between process.cpp and ptc.cpp; strings "BNUpdateProgWndClass" and
// "CreateProgressDialog failed" (units.tsv). The +inf initialiser 0x4072a0/0x4072b0 comes from
// common.h. The window is dialog template 0x74, whose class is the one registered here.
#include "bnupdate/bnupdate.h"
#include <commctrl.h>

static const char *s_progWndClass = "BNUpdateProgWndClass";    // 2003 BNUpdate: 0x42b4a0
static HWND s_progressWnd;                                      // 2003 BNUpdate: 0x430e88

static void CenterWindow(HWND wnd);
static LRESULT CALLBACK ProgressDlgProc(HWND wnd, UINT msg, WPARAM wparam, LPARAM lparam);

// Register the class (unless it exists), create the dialog, centre and show it. A failure is
// reported through SErrDisplayError, which ends the program.
// 2003 BNUpdate: 0x406fc0
BOOL CreateProgressWnd() {
    HINSTANCE instance = GetModuleHandleA(NULL);
    WNDCLASSEXA wc;
    memset(&wc, 0, sizeof(wc));
    wc.cbSize = sizeof(wc);
    if (!GetClassInfoExA(instance, s_progWndClass, &wc)) {
        wc.style = CS_HREDRAW | CS_VREDRAW;
        wc.lpfnWndProc = ProgressDlgProc;
        wc.cbWndExtra = DLGWINDOWEXTRA;
        wc.hInstance = instance;
        wc.hIcon = LoadIconA(instance, MAKEINTRESOURCEA(0x72));
        wc.hCursor = LoadCursorA(NULL, IDC_ARROW);
        wc.hbrBackground = (HBRUSH)(COLOR_SCROLLBAR + 1);
        wc.lpszClassName = s_progWndClass;
        wc.hIconSm = (HICON)LoadImageA(instance, MAKEINTRESOURCEA(0x72), IMAGE_ICON, 16, 16, 0);
        if (!RegisterClassExA(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
            char text[0x80];
            SErrSetLastError(GetLastError());
            SStrPrintf(text, sizeof(text), "RegisterClassEx(progWnd) failed (%d)", GetLastError());
            SErrDisplayError(SErrGetLastError(), text, -1, NULL, FALSE, 1);
        }
    }

    s_progressWnd = CreateDialogParamA(GetModuleHandleA(NULL), MAKEINTRESOURCEA(IDD_PROGRESS), GetMainWnd(), NULL, 0);
    if (!s_progressWnd) {
        SErrSetLastError(GetLastError());
        SErrDisplayError(SErrGetLastError(), "CreateProgressDialog failed", -1, NULL, FALSE, 1);
    }
    CenterWindow(s_progressWnd);
    ShowWindow(s_progressWnd, SW_SHOWNORMAL);
    return UpdateWindow(s_progressWnd);
}

// Centre `wnd` on the screen (HORZRES/VERTRES of its DC).
// 2003 BNUpdate: 0x407140
static void CenterWindow(HWND wnd) {
    RECT rect;
    GetWindowRect(wnd, &rect);
    int width = rect.right - rect.left;
    int height = rect.bottom - rect.top;
    HDC dc = GetDC(wnd);
    int screenwidth = GetDeviceCaps(dc, HORZRES);
    int screenheight = GetDeviceCaps(dc, VERTRES);
    ReleaseDC(wnd, dc);
    SetWindowPos(wnd, NULL, (screenwidth - width) / 2, (screenheight - height) / 2, 0, 0, SWP_NOSIZE);
}

// The class's window procedure (the dialog has no dialog procedure).
// 2003 BNUpdate: 0x4071d0
static LRESULT CALLBACK ProgressDlgProc(HWND wnd, UINT msg, WPARAM wparam, LPARAM lparam) {
    switch (msg) {
    case WM_DESTROY:
        s_progressWnd = NULL;
        return 0;
    case WM_DISPLAYCHANGE:
        CenterWindow(wnd);
        return 0;
    default:
        return DefWindowProcA(wnd, msg, wparam, lparam);
    }
}

// 2003 BNUpdate: 0x407210
void DestroyProgressWnd() {
    if (s_progressWnd) {
        DestroyWindow(s_progressWnd);
        s_progressWnd = NULL;
    }
}

// 2003 BNUpdate: 0x407230
void SetProgressRange(WORD count) {
    if (s_progressWnd) {
        SendDlgItemMessageA(s_progressWnd, IDC_PROGRESS_BAR, PBM_SETRANGE, 0, MAKELPARAM(0, count));
        SendDlgItemMessageA(s_progressWnd, IDC_PROGRESS_BAR, PBM_SETSTEP, 1, 0);
    }
}

// 2003 BNUpdate: 0x407280
void StepProgress() {
    if (s_progressWnd)
        SendDlgItemMessageA(s_progressWnd, IDC_PROGRESS_BAR, PBM_STEPIT, 0, 0);
}

// Open questions:
// - CreateProgressWnd returns whatever UpdateWindow left in eax; no caller reads it, so the
//   original may be void (bnupdate.h has BOOL).
