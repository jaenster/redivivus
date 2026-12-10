// Prepatch resultdlg.cpp (ours): the result dialog (template 0x71, IDD_PREPATCH_FAILED) that shows
// the log when the stub fails, with "Show Details >>" / "Hide Details <<" folding the log box away.
// 2003 Prepatch 0x4026a0-0x402930.
//
// Not attested: no __FILE__ and no strings. It is an object of its own by its static-init table
// entry (0x402910) and its own .rdata +inf constant (0x41c28c). The name is ours.
//
// BNUpdate's bnupdate/result.cpp is the same dialog family. LayoutResultDialog is the same code in
// both programs (2003 Prepatch 0x402770 = 2003 BNUpdate 0x407c50, masked byte-identical); the two
// programs keep their own unit each, so it is written in both. The Prepatch's dialog has no quiet
// mode, no SysDesc checkbox and no truncation of long text, and uses icon 1.
//
// The unit's `dynamic initializer for inf' (2003 Prepatch: 0x402910, body 0x402920) is the
// compiler's, from common/common.h's s_inf.
#include "Prepatch/prepatch.h"

// Controls of dialog 0x71 (prepatch.rc; the ids are the resource's, the names ours).
#define IDC_RESULT_TEXT         1001    // the log
#define IDC_RESULT_SHOWDETAILS  1002    // "&Show Details >>"
#define IDC_RESULT_HIDEDETAILS  1003    // "&Hide Details <<"
#define IDC_RESULT_SUMMARY      1004    // the "Summary" group box around the log
#define IDI_PREPATCH            1       // not in prepatch.rc: the icon is Blizzard artwork

// The dialog's height folded (down to the top of the Summary box) and unfolded (as designed).
static int s_foldedHeight;                                  // 2003 Prepatch: 0x423548
static int s_fullHeight;                                    // 2003 Prepatch: 0x42354c

static BOOL CALLBACK ResultDlgProc(HWND dlg, UINT msg, WPARAM wparam, LPARAM lparam);
static void LayoutResultDialog(HWND dlg, BOOL details);
static BOOL InitResultDialog(HWND dlg, const char *text);

// 2003 Prepatch: 0x4026a0
void ShowResultDialogEx(HWND owner, WORD templateid, const char *text) {
    DialogBoxParamA(GetModuleHandleA(NULL), MAKEINTRESOURCE(templateid), owner, ResultDlgProc, (LPARAM)text);
}

// OK and Cancel close the dialog; the two buttons fold and unfold it. WM_NCCALCSIZE has a case of
// its own that returns FALSE like the default. 2003 Prepatch: 0x4026d0
static BOOL CALLBACK ResultDlgProc(HWND dlg, UINT msg, WPARAM wparam, LPARAM lparam) {
    switch (msg) {
    case WM_NCCALCSIZE:
        return FALSE;
    case WM_INITDIALOG:
        return InitResultDialog(dlg, (const char *)lparam);
    case WM_COMMAND:
        switch (LOWORD(wparam)) {
        case IDOK:
        case IDCANCEL:
            EndDialog(dlg, 0);
            return TRUE;
        case IDC_RESULT_SHOWDETAILS:
            LayoutResultDialog(dlg, TRUE);
            return TRUE;
        case IDC_RESULT_HIDEDETAILS:
            LayoutResultDialog(dlg, FALSE);
            return TRUE;
        }
        break;
    }
    return FALSE;
}

// Shows one of the two detail buttons, sizes the dialog to the folded or full height and puts the
// focus on the log when unfolded, else on OK, else on Cancel.
// 2003 Prepatch: 0x402770; the same code as 2003 BNUpdate: 0x407c50 (bnupdate/result.cpp)
static void LayoutResultDialog(HWND dlg, BOOL details) {
    RECT rect;

    HWND show = GetDlgItem(dlg, IDC_RESULT_SHOWDETAILS);
    HWND hide = GetDlgItem(dlg, IDC_RESULT_HIDEDETAILS);
    if (!show || !hide)
        return;
    GetWindowRect(dlg, &rect);
    if (details) {
        EnableWindow(show, FALSE);
        ShowWindow(show, SW_HIDE);
        EnableWindow(hide, TRUE);
        ShowWindow(hide, SW_SHOW);
        rect.bottom = rect.top + s_fullHeight;
    }
    else {
        EnableWindow(hide, FALSE);
        ShowWindow(hide, SW_HIDE);
        EnableWindow(show, TRUE);
        ShowWindow(show, SW_SHOW);
        rect.bottom = rect.top + s_foldedHeight;
    }
    MoveWindow(dlg, rect.left, rect.top, rect.right - rect.left, rect.bottom - rect.top, TRUE);
    HWND focus;
    if ((details && (focus = GetDlgItem(dlg, IDC_RESULT_TEXT)) != NULL) || (focus = GetDlgItem(dlg, IDOK)) != NULL ||
        (focus = GetDlgItem(dlg, IDCANCEL)) != NULL)
        SetFocus(focus);
}

// The log into the text box, the two heights measured, the class icon set (icon 1 of the exe) and
// the dialog folded. Returns FALSE: the focus is set by LayoutResultDialog. 2003 Prepatch: 0x402870
static BOOL InitResultDialog(HWND dlg, const char *text) {
    RECT dlgrect;
    RECT boxrect;

    if (text) {
        HWND edit = GetDlgItem(dlg, IDC_RESULT_TEXT);
        if (edit)
            SetWindowTextA(edit, text);
    }
    GetWindowRect(dlg, &dlgrect);
    s_fullHeight = dlgrect.bottom - dlgrect.top;
    GetWindowRect(GetDlgItem(dlg, IDC_RESULT_SUMMARY), &boxrect);
    s_foldedHeight = boxrect.top - dlgrect.top;
    SetClassLongA(dlg, GCL_HICON, (LONG)LoadIconA(GetModuleHandleA(NULL), MAKEINTRESOURCE(IDI_PREPATCH)));
    LayoutResultDialog(dlg, FALSE);
    return FALSE;
}

// Open questions
// - Why WM_NCCALCSIZE (0x83) has its own case: its body is the default's. Perhaps a case whose code
//   was compiled out.
