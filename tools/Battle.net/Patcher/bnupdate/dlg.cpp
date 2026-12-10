// BNUpdate dlg.cpp (ours): the version dialogs patch.cmd's version checks show (templates 0x7a and
// 0x7b) and the dialog for a missing Patch registry key (0x7c). 2003 BNUpdate 0x402440-0x402630.
//
// Not attested: the unit has no __FILE__ use and no strings. It is a unit of its own by its
// static-init table entry (0x402610) and its own .rdata +inf constant (0x42637c), both between
// disk.cpp's and file.cpp's. The name is ours. Doubt (units.tsv): the disk-space dialog
// 0x402180-0x402440 could open this unit instead of closing disk.cpp; it is kept in disk.cpp.
//
// The unit's `dynamic initializer for inf' (2003 BNUpdate: 0x402610, body 0x402620) is the
// compiler's, from common/common.h's s_inf.
#include "bnupdate/bnupdate.h"

// Controls of the version dialogs (ours).
#define IDC_VERSION_FILE        0x411
#define IDC_VERSION_FOUND       0x412
#define IDC_VERSION_WANTED      0x413

// What the version dialogs show (ours).
struct VERSIONDLGPARAMS {
    const char *filename;
    const char *found;
    const char *wanted;
};

static BOOL CALLBACK VersionTooNewDlgProc(HWND dlg, UINT msg, WPARAM wparam, LPARAM lparam);
static void InitVersionDlg(HWND dlg, const VERSIONDLGPARAMS *params);
static BOOL CALLBACK RegistryDlgProc(HWND dlg, UINT msg, WPARAM wparam, LPARAM lparam);

// The installed file is newer than the patch is for. Nothing when quiet. 2003 BNUpdate: 0x402440
void ShowVersionTooNewDialog(const char *filename, const char *found, const char *wanted) {
    VERSIONDLGPARAMS params;

    if (IsQuiet())
        return;
    params.filename = filename;
    params.found = found;
    params.wanted = wanted;
    DialogBoxParamA(GetModuleHandleA(NULL), MAKEINTRESOURCE(IDD_VERSION_TOONEW), GetMainWnd(),
                    VersionTooNewDlgProc, (LPARAM)&params);
}

// Both version dialogs run on this procedure. 2003 BNUpdate: 0x402490
static BOOL CALLBACK VersionTooNewDlgProc(HWND dlg, UINT msg, WPARAM wparam, LPARAM lparam) {
    switch (msg) {
    case WM_INITDIALOG:
        InitVersionDlg(dlg, (const VERSIONDLGPARAMS *)lparam);
        return TRUE;
    case WM_COMMAND:
        switch (LOWORD(wparam)) {
        case IDOK:
            EndDialog(dlg, 1);
            return TRUE;
        case IDCANCEL:
            EndDialog(dlg, 0);
            return TRUE;
        }
        return TRUE;
    }
    return FALSE;
}

// 2003 BNUpdate: 0x402500
static void InitVersionDlg(HWND dlg, const VERSIONDLGPARAMS *params) {
    SetDlgItemTextA(dlg, IDC_VERSION_FILE, params->filename);
    SetDlgItemTextA(dlg, IDC_VERSION_FOUND, params->found);
    SetDlgItemTextA(dlg, IDC_VERSION_WANTED, params->wanted);
}

// The installed file is not the version the patch is for. Nothing when quiet. 2003 BNUpdate: 0x402540
void ShowVersionMismatchDialog(const char *filename, const char *found, const char *wanted) {
    VERSIONDLGPARAMS params;

    if (IsQuiet())
        return;
    params.filename = filename;
    params.found = found;
    params.wanted = wanted;
    DialogBoxParamA(GetModuleHandleA(NULL), MAKEINTRESOURCE(IDD_VERSION_MISMATCH), GetMainWnd(),
                    VersionTooNewDlgProc, (LPARAM)&params);
}

// The Patch key has no Patches value: the patcher was started on its own. Nothing when quiet.
// 2003 BNUpdate: 0x402590
void ShowRegistryDialog() {
    if (IsQuiet())
        return;
    DialogBoxParamA(GetModuleHandleA(NULL), MAKEINTRESOURCE(IDD_NO_REGISTRY), GetMainWnd(), RegistryDlgProc, 0);
}

// 2003 BNUpdate: 0x4025c0
static BOOL CALLBACK RegistryDlgProc(HWND dlg, UINT msg, WPARAM wparam, LPARAM) {
    switch (msg) {
    case WM_INITDIALOG:
        return TRUE;
    case WM_COMMAND:
        switch (LOWORD(wparam)) {
        case IDOK:
            EndDialog(dlg, 1);
            return TRUE;
        case IDCANCEL:
            EndDialog(dlg, 0);
            return TRUE;
        }
        return TRUE;
    }
    return FALSE;
}

// Open questions
// - The three control ids 0x411-0x413 and the parameter block are ours; bnupdate.rc names the dialog's
//   controls the same way.
