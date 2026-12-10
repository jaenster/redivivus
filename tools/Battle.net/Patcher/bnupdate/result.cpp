// BNUpdate result.cpp (ours): the result dialog (templates 0x76 failed, 0x77 succeeded) that shows
// the log at the end of a run, with "Show Details >>" / "Hide Details <<" folding the log box away,
// and the SysDesc checkbox. 2003 BNUpdate 0x407b30-0x407ed0.
//
// Not attested: the unit has no __FILE__ use. It is an object of its own by its static-init table
// entry (0x407eb0) and its own .rdata +inf constant (0x426450), followed by its "Optimize" and
// "SysDesc" arrays; its text "(truncated)" sits between ptc.cpp's and srcfile.cpp's strings. The
// name is ours. Doubt (units.tsv): PtcGetInfo 0x407a80 could open this unit; it is kept in ptc.cpp.
//
// The Prepatch stub's Prepatch/resultdlg.cpp is the same dialog family. LayoutResultDialog is the
// same code in both programs (2003 BNUpdate 0x407c50 = 2003 Prepatch 0x402770, masked
// byte-identical); the two programs keep their own unit each, so it is written in both.
//
// The checkbox (control 0x426) is shown, and ticked, only when the system's default language is US
// English and the time zone's bias is 300 to 480 minutes (UTC-5 to UTC-8: the continental United
// States). Closing the dialog saves its state as Software\Battle.net\Optimize\SysDesc whether it was
// shown or not.
//
// The unit's `dynamic initializer for inf' (2003 BNUpdate: 0x407eb0, body 0x407ec0) is the
// compiler's, from common/common.h's s_inf.
#include "bnupdate/bnupdate.h"

// Controls of dialogs 0x76 and 0x77 besides IDC_RESULT_SYSDESC (the ids are the resource's, the
// names ours).
#define IDC_RESULT_TEXT         1001    // the log
#define IDC_RESULT_SHOWDETAILS  1002    // "&Show Details >>"
#define IDC_RESULT_HIDEDETAILS  1003    // "&Hide Details <<"
#define IDC_RESULT_SUMMARY      1004    // the group box around the log

// Above this many characters the text is cut on Windows 9x, whose edit controls hold 32 KiB.
#define RESULT_TEXT_MAX         0x7fff

// Constant arrays in .rdata, not literals.
static const char s_optimizeKey[] = "Optimize";             // 2003 BNUpdate: 0x426454
static const char s_sysDescValue[] = "SysDesc";             // 2003 BNUpdate: 0x426460

// The dialog's height folded (down to the top of the Summary box) and unfolded (as designed).
static int s_foldedHeight;                                  // 2003 BNUpdate: 0x430ed0
static int s_fullHeight;                                    // 2003 BNUpdate: 0x430ed4

static void ShowResultDialogEx(HWND owner, WORD templateid, const char *text);
static BOOL CALLBACK ResultDlgProc(HWND dlg, UINT msg, WPARAM wparam, LPARAM lparam);
static void LayoutResultDialog(HWND dlg, BOOL details);
static BOOL InitResultDialog(HWND dlg, char *text);

// Over the main window. 2003 BNUpdate: 0x407b30
void ShowResultDialog(WORD templateid, const char *text) {
    ShowResultDialogEx(GetMainWnd(), templateid, text);
}

// Nothing when quiet. 2003 BNUpdate: 0x407b50
static void ShowResultDialogEx(HWND owner, WORD templateid, const char *text) {
    if (!IsQuiet())
        DialogBoxParamA(GetModuleHandleA(NULL), MAKEINTRESOURCE(templateid), owner, ResultDlgProc, (LPARAM)text);
}

// OK and Cancel save the checkbox and close the dialog; the two buttons fold and unfold it.
// WM_NCCALCSIZE has a case of its own that returns FALSE like the default.
// 2003 BNUpdate: 0x407b80
static BOOL CALLBACK ResultDlgProc(HWND dlg, UINT msg, WPARAM wparam, LPARAM lparam) {
    switch (msg) {
    case WM_NCCALCSIZE:
        return FALSE;
    case WM_INITDIALOG:
        return InitResultDialog(dlg, (char *)lparam);
    case WM_COMMAND:
        switch (LOWORD(wparam)) {
        case IDOK:
        case IDCANCEL:
            SRegSaveValue(s_optimizeKey, s_sysDescValue, SREG_FLAG_BATTLENET,
                          IsDlgButtonChecked(dlg, IDC_RESULT_SYSDESC) != 0);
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
// 2003 BNUpdate: 0x407c50; the same code as 2003 Prepatch: 0x402770 (Prepatch/resultdlg.cpp)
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

// The log into the text box, the two heights measured, the class icon set and the dialog folded,
// then the SysDesc checkbox. On Windows 9x a text of RESULT_TEXT_MAX characters or more is cut in
// place at the last CR before 0x7fef - strlen(tail) and the tail appended, so the text the dialog
// was given is changed (it is the caller's copy of the log). Returns FALSE: the focus is set by
// LayoutResultDialog. 2003 BNUpdate: 0x407d50
static BOOL InitResultDialog(HWND dlg, char *text) {
    RECT dlgrect;
    RECT boxrect;
    OSVERSIONINFOA version;
    TIME_ZONE_INFORMATION timezone;

    if (text) {
        version.dwOSVersionInfoSize = sizeof(version);
        GetVersionExA(&version);
        if (version.dwPlatformId != VER_PLATFORM_WIN32_NT && SStrLen(text) >= RESULT_TEXT_MAX) {
            char *cut = text + 0x7fef - SStrLen("\r\n\r\n(truncated)\r\n\r\n"
                                                "Complete patch information can be found in a file called Patch.txt.");
            while (cut > text && *cut != '\r')
                --cut;
            SStrCopy(cut, "\r\n\r\n(truncated)\r\n\r\n"
                          "Complete patch information can be found in a file called Patch.txt.", 0x7fffffff);
        }
        HWND edit = GetDlgItem(dlg, IDC_RESULT_TEXT);
        if (edit)
            SetWindowTextA(edit, text);
    }
    GetWindowRect(dlg, &dlgrect);
    s_fullHeight = dlgrect.bottom - dlgrect.top;
    GetWindowRect(GetDlgItem(dlg, IDC_RESULT_SUMMARY), &boxrect);
    s_foldedHeight = boxrect.top - dlgrect.top;
    SetClassLongA(dlg, GCL_HICON, (LONG)LoadIconA(GetModuleHandleA(NULL), MAKEINTRESOURCE(IDI_BNUPDATE)));
    LayoutResultDialog(dlg, FALSE);
    DWORD zone = GetTimeZoneInformation(&timezone);
    if ((zone == TIME_ZONE_ID_STANDARD || zone == TIME_ZONE_ID_DAYLIGHT) && GetSystemDefaultLangID() == 0x409 &&
        timezone.Bias <= 480 && timezone.Bias >= 300) {
        HWND sysdesc = GetDlgItem(dlg, IDC_RESULT_SYSDESC);
        ShowWindow(sysdesc, SW_SHOWNOACTIVATE);
        EnableWindow(sysdesc, TRUE);
        CheckDlgButton(dlg, IDC_RESULT_SYSDESC, BST_CHECKED);
    }
    else {
        CheckDlgButton(dlg, IDC_RESULT_SYSDESC, BST_UNCHECKED);
    }
    return FALSE;
}

// Open questions
// - Why WM_NCCALCSIZE (0x83) has its own case: its body is the default's. Perhaps a case whose code
//   was compiled out.
// - Nothing in BNUpdate reads Optimize\SysDesc back; what read it (a Battle.net client's system
//   survey, by its name) is not in these binaries.
