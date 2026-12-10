// DiabInst UserDlg.cpp (name ours; no __FILE__ or string in .data attests it): the CD-key dialog
// with its key check, and the end-of-install prompts (register, license, read me). The CD-key
// alphabet table at 0x43f750 is this unit's only .rdata.
#include <ctype.h>
#include <stdlib.h>
#include <string.h>
#include "DiabInst.h"
#include "UserDlg.h"


// Dialog 1303 "Diablo II - CD-key." and its edit controls: the owner's name and the four groups of
// four key characters.
#define IDD_CDKEY           1303
#define IDC_CDKEY_NAME      2010
#define IDC_CDKEY_1         2006
#define IDC_CDKEY_2         2007
#define IDC_CDKEY_3         2009
#define IDC_CDKEY_4         2012
#define IDD_LICENSE         1314
#define IDC_LICENSE_TEXT    2008
#define IDD_README          1318
#define IDC_README_TEXT     2104

#define IDS_INVALID_KEY         600
#define IDS_KEY_INVALID_CHARS   601
#define IDS_KEY_TOO_SHORT       602
#define IDS_INVALID_NAME        603
#define IDS_NAME_EMPTY          604
#define IDS_NAME_TOO_LONG       605
#define IDS_NAME_QUOTES         606
#define IDS_KEY_WRONG_PRODUCT   607
#define IDS_REGISTER_TEXT       1003
#define IDS_REGISTER_TITLE      1004
#define IDS_README_TEXT         1006
#define IDS_README_TITLE        1007

#define CDKEY_NAME_MAX      31      // EM_LIMITTEXT on the name field
#define CDKEY_GROUP_LEN     4
#define CDKEY_LEN           16

char g_szCDKey[0x14];               // 0x1451d34
char g_szCDKeyName[0x20];           // 0x1451d48
HWND g_hCDKeyDlg;                   // 0x1451d68
WNDPROC g_pfnNameEditProc;          // 0x1451d6c
WNDPROC g_pfnKeyEditProc1;          // 0x1451d70
WNDPROC g_pfnKeyEditProc2;          // 0x1451d74
WNDPROC g_pfnKeyEditProc3;          // 0x1451d78
WNDPROC g_pfnKeyEditProc4;          // 0x1451d7c
char g_szNameText[0x1000];          // 0x1451d80: the fields' text, kept for the next time
char g_szKeyText1[0x1000];          // 0x1452d80
char g_szKeyText2[0x1000];          // 0x1453d80
char g_szKeyText3[0x1000];          // 0x1454d80
char g_szKeyText4[0x1000];          // 0x1455d80

// The CD-key alphabet: each of "246789BCDEFGHJKMNPRTVWXZ" (either case) maps to 0-23, everything
// else to -1. 1.00 INSTALL: 0043f750
static const signed char s_KeyMap[256] = {
    -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
    -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
    -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
    -1, -1, 0x00, -1, 0x01, -1, 0x02, 0x03, 0x04, 0x05, -1, -1, -1, -1, -1, -1,
    -1, -1, 0x06, 0x07, 0x08, 0x09, 0x0a, 0x0b, 0x0c, -1, 0x0d, 0x0e, -1, 0x0f, 0x10, -1,
    0x11, -1, 0x12, -1, 0x13, -1, 0x14, 0x15, 0x16, -1, 0x17, -1, -1, -1, -1, -1,
    -1, -1, 0x06, 0x07, 0x08, 0x09, 0x0a, 0x0b, 0x0c, -1, 0x0d, 0x0e, -1, 0x0f, 0x10, -1,
    0x11, -1, 0x12, -1, 0x13, -1, 0x14, 0x15, 0x16, -1, 0x17, -1, -1, -1, -1, -1,
    -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
    -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
    -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
    -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
    -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
    -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
    -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
    -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
};

static BOOL IsKeyAlphabet(LPCSTR key);
static int KeyCharValue(int c);
static void DecodeKey(LPSTR key, DWORD *check);
static char HexChar(int value);

// The name field's subclass: refuses the '"' character with a beep. 1.00 INSTALL: 00413bc0
static LRESULT CALLBACK NameEditProc(HWND window, UINT message, WPARAM wparam, LPARAM lparam) {
    if (message == WM_CHAR && wparam == '"') {
        MessageBeep(0);
        return 0;
    }
    return CallWindowProcA(g_pfnNameEditProc, window, message, wparam, lparam);
}

// The key fields' subclass. Backspace at the start of a field moves to the end of the previous one
// and deletes there; a letter or digit is upper-cased, and typing past the third character moves
// on to the next field (the fourth character typed is forwarded to it).
// Bug kept: EM_GETSEL is posted with pointers to locals, so its answer is never seen.
// 1.00 INSTALL: 00413c00
static LRESULT CALLBACK KeyEditProc(HWND window, UINT message, WPARAM wparam, LPARAM lparam) {
    if (message == WM_CHAR) {
        int id = GetEditId(window);
        if (wparam == VK_BACK) {
            if ((id == IDC_CDKEY_2 || id == IDC_CDKEY_3 || id == IDC_CDKEY_4) && !GetEditCaret(g_hCDKeyDlg, id)) {
                int previous;
                switch (id) {
                case IDC_CDKEY_2:
                    previous = IDC_CDKEY_1;
                    break;
                case IDC_CDKEY_3:
                    previous = IDC_CDKEY_2;
                    break;
                default:
                    previous = IDC_CDKEY_3;
                    break;
                }
                int end = GetFieldLimit(previous);
                SetFocus(GetDlgItem(g_hCDKeyDlg, previous));
                PostMessageA(GetDlgItem(g_hCDKeyDlg, previous), EM_SETSEL, end, end);
                PostMessageA(GetDlgItem(g_hCDKeyDlg, previous), WM_CHAR, VK_BACK, lparam);
                return 0;
            }
        }
        else if ((wparam >= '0' && wparam <= '9') || (wparam >= 'A' && wparam <= 'Z') || (wparam >= 'a' && wparam <= 'z')) {
            wparam = toupper((int)wparam);
            // A switch with no body: the binary keeps its compare chain (00413d14) and nothing else.
            switch (id) {
            case IDC_CDKEY_1:
            case IDC_CDKEY_2:
            case IDC_CDKEY_3:
                break;
            }
            int length = GetEditTextLength(g_hCDKeyDlg, id);
            int caret = GetEditCaret(g_hCDKeyDlg, id);
            if ((id == IDC_CDKEY_1 || id == IDC_CDKEY_2 || id == IDC_CDKEY_3) && length >= 3 && caret >= 3) {
                int next;
                switch (id) {
                case IDC_CDKEY_1:
                    next = IDC_CDKEY_2;
                    break;
                case IDC_CDKEY_2:
                    next = IDC_CDKEY_3;
                    break;
                default:
                    next = IDC_CDKEY_4;
                    break;
                }
                DWORD start = 0;
                DWORD end = 0;
                PostMessageA(GetDlgItem(g_hCDKeyDlg, id), EM_GETSEL, (WPARAM)&start, (LPARAM)&end);
                SetFocus(GetDlgItem(g_hCDKeyDlg, next));
                PostMessageA(GetDlgItem(g_hCDKeyDlg, next), EM_SETSEL, 0, 0);
                if (length == CDKEY_GROUP_LEN) {
                    PostMessageA(GetDlgItem(g_hCDKeyDlg, next), WM_CHAR, wparam, lparam);
                    return 0;
                }
            }
        }
    }
    return CallWindowProcA(GetOldEditProc(window), window, message, wparam, lparam);
}

// Which of the dialog's edit controls `window` is, or 0. 1.00 INSTALL: 00413e50
int GetEditId(HWND window) {
    if (window == GetDlgItem(g_hCDKeyDlg, IDC_CDKEY_NAME))
        return IDC_CDKEY_NAME;
    if (window == GetDlgItem(g_hCDKeyDlg, IDC_CDKEY_1))
        return IDC_CDKEY_1;
    if (window == GetDlgItem(g_hCDKeyDlg, IDC_CDKEY_2))
        return IDC_CDKEY_2;
    if (window == GetDlgItem(g_hCDKeyDlg, IDC_CDKEY_3))
        return IDC_CDKEY_3;
    return (window == GetDlgItem(g_hCDKeyDlg, IDC_CDKEY_4)) ? IDC_CDKEY_4 : 0;
}

// 1.00 INSTALL: 00413ef0
int GetFieldLimit(int id) {
    switch (id) {
    case IDC_CDKEY_1:
    case IDC_CDKEY_2:
    case IDC_CDKEY_3:
    case IDC_CDKEY_4:
        return CDKEY_GROUP_LEN;
    case IDC_CDKEY_NAME:
        return CDKEY_NAME_MAX;
    }
    return 0;
}

// 1.00 INSTALL: 00413f30
WNDPROC GetOldEditProc(HWND window) {
    switch (GetEditId(window)) {
    case IDC_CDKEY_NAME:
        return g_pfnNameEditProc;
    case IDC_CDKEY_1:
        return g_pfnKeyEditProc1;
    case IDC_CDKEY_2:
        return g_pfnKeyEditProc2;
    case IDC_CDKEY_3:
        return g_pfnKeyEditProc3;
    case IDC_CDKEY_4:
        return g_pfnKeyEditProc4;
    }
    return NULL;
}

// 1.00 INSTALL: 00413f90
int GetEditTextLength(HWND dialog, int id) {
    char text[0x1000];
    if (!GetDlgItemTextA(dialog, id, text, sizeof(text)))
        return 0;
    return lstrlenA(text);
}

// The caret position, or -1 when there is a selection. 1.00 INSTALL: 00413fe0
int GetEditCaret(HWND dialog, int id) {
    DWORD start = 0;
    DWORD end = 0;
    SendMessageA(GetDlgItem(dialog, id), EM_GETSEL, (WPARAM)&start, (LPARAM)&end);
    if (start != end)
        return -1;
    return start;
}

// 1.00 INSTALL: 00414030
void SubclassEdits(HWND dialog) {
    g_pfnNameEditProc = (WNDPROC)SetWindowLongA(GetDlgItem(dialog, IDC_CDKEY_NAME), GWL_WNDPROC, (LONG)NameEditProc);
    g_pfnKeyEditProc1 = (WNDPROC)SetWindowLongA(GetDlgItem(dialog, IDC_CDKEY_1), GWL_WNDPROC, (LONG)KeyEditProc);
    g_pfnKeyEditProc2 = (WNDPROC)SetWindowLongA(GetDlgItem(dialog, IDC_CDKEY_2), GWL_WNDPROC, (LONG)KeyEditProc);
    g_pfnKeyEditProc3 = (WNDPROC)SetWindowLongA(GetDlgItem(dialog, IDC_CDKEY_3), GWL_WNDPROC, (LONG)KeyEditProc);
    g_pfnKeyEditProc4 = (WNDPROC)SetWindowLongA(GetDlgItem(dialog, IDC_CDKEY_4), GWL_WNDPROC, (LONG)KeyEditProc);
}

// 1.00 INSTALL: 004140c0
void UnsubclassEdits(HWND dialog) {
    SetWindowLongA(GetDlgItem(dialog, IDC_CDKEY_NAME), GWL_WNDPROC, (LONG)g_pfnNameEditProc);
    SetWindowLongA(GetDlgItem(dialog, IDC_CDKEY_1), GWL_WNDPROC, (LONG)g_pfnKeyEditProc1);
    SetWindowLongA(GetDlgItem(dialog, IDC_CDKEY_2), GWL_WNDPROC, (LONG)g_pfnKeyEditProc2);
    SetWindowLongA(GetDlgItem(dialog, IDC_CDKEY_3), GWL_WNDPROC, (LONG)g_pfnKeyEditProc3);
    SetWindowLongA(GetDlgItem(dialog, IDC_CDKEY_4), GWL_WNDPROC, (LONG)g_pfnKeyEditProc4);
    g_pfnNameEditProc = NULL;
    g_pfnKeyEditProc1 = NULL;
    g_pfnKeyEditProc2 = NULL;
    g_pfnKeyEditProc3 = NULL;
    g_pfnKeyEditProc4 = NULL;
}

static INT_PTR CALLBACK CDKeyDlgProc(HWND dialog, UINT message, WPARAM wparam, LPARAM lparam);

// Asks for the owner's name and the CD key. Both buffers must hold what the dialog accepts (32
// and 17 bytes). FALSE when cancelled. 1.00 INSTALL: 00414160
BOOL CDKeyDialog(LPSTR name, LPSTR key) {
    VALIDATEBEGIN;
    VALIDATE(key);
    VALIDATE(name);
    VALIDATEEND;

    *key = 0;
    *name = 0;
    if (!DialogBoxParamA(g_hInstance, MAKEINTRESOURCEA(IDD_CDKEY), g_hWndSetup, CDKeyDlgProc, 0))
        return FALSE;
    lstrcpyA(key, g_szCDKey);
    lstrcpyA(name, g_szCDKeyName);
    return TRUE;
}

// OK keeps the dialog open until the name and the key pass; the fields' text is remembered for the
// next time the dialog opens. 1.00 INSTALL: 004141d0
static INT_PTR CALLBACK CDKeyDlgProc(HWND dialog, UINT message, WPARAM wparam, LPARAM) {
    char text[0x1000];

    if (message == WM_INITDIALOG) {
        CenterWindow(dialog, g_hWndSetup);
        g_hCDKeyDlg = dialog;
        HWND namefield = GetDlgItem(dialog, IDC_CDKEY_NAME);
        HWND field1 = GetDlgItem(dialog, IDC_CDKEY_1);
        HWND field2 = GetDlgItem(dialog, IDC_CDKEY_2);
        HWND field3 = GetDlgItem(dialog, IDC_CDKEY_3);
        HWND field4 = GetDlgItem(dialog, IDC_CDKEY_4);
        SendMessageA(namefield, EM_LIMITTEXT, CDKEY_NAME_MAX, 0);
        SendMessageA(field1, EM_LIMITTEXT, CDKEY_GROUP_LEN, 0);
        SendMessageA(field2, EM_LIMITTEXT, CDKEY_GROUP_LEN, 0);
        SendMessageA(field3, EM_LIMITTEXT, CDKEY_GROUP_LEN, 0);
        SendMessageA(field4, EM_LIMITTEXT, CDKEY_GROUP_LEN, 0);
        SetDlgItemTextA(dialog, IDC_CDKEY_NAME, g_szNameText);
        SetDlgItemTextA(dialog, IDC_CDKEY_1, g_szKeyText1);
        SetDlgItemTextA(dialog, IDC_CDKEY_2, g_szKeyText2);
        SetDlgItemTextA(dialog, IDC_CDKEY_3, g_szKeyText3);
        SetDlgItemTextA(dialog, IDC_CDKEY_4, g_szKeyText4);
        SubclassEdits(dialog);
        return TRUE;
    }
    if (message != WM_COMMAND)
        return FALSE;

    switch (LOWORD(wparam)) {
    case IDOK:
        if (!GetDlgItemTextA(dialog, IDC_CDKEY_NAME, text, sizeof(text)))
            text[0] = 0;
        if (!CheckName(text, dialog))
            return TRUE;
        lstrcpyA(g_szCDKeyName, text);
        GetKeyText(dialog, g_szCDKey, 0x11);
        if (!CheckCDKey(g_szCDKey, dialog))
            return TRUE;
        GetDlgItemTextA(dialog, IDC_CDKEY_NAME, g_szNameText, sizeof(g_szNameText));
        GetDlgItemTextA(dialog, IDC_CDKEY_1, g_szKeyText1, sizeof(g_szKeyText1));
        GetDlgItemTextA(dialog, IDC_CDKEY_2, g_szKeyText2, sizeof(g_szKeyText2));
        GetDlgItemTextA(dialog, IDC_CDKEY_3, g_szKeyText3, sizeof(g_szKeyText3));
        GetDlgItemTextA(dialog, IDC_CDKEY_4, g_szKeyText4, sizeof(g_szKeyText4));
        UnsubclassEdits(dialog);
        EndDialog(dialog, 1);
        return TRUE;

    case IDCANCEL:
        UnsubclassEdits(dialog);
        EndDialog(dialog, 0);
        return TRUE;
    }
    return FALSE;
}

// A name must be 1-31 characters without '"'; string 605 says 127. 1.00 INSTALL: 00414430
BOOL CheckName(LPCSTR name, HWND parent) {
    VALIDATEBEGIN;
    VALIDATE(name);
    VALIDATEEND;

    DWORD length = lstrlenA(name);
    if (!length) {
        MsgBoxIds(IDS_INVALID_NAME, IDS_NAME_EMPTY, parent);
        return FALSE;
    }
    if (length > CDKEY_NAME_MAX) {
        MsgBoxIds(IDS_INVALID_NAME, IDS_NAME_TOO_LONG, parent);
        return FALSE;
    }
    if (strchr(name, '"')) {
        MsgBoxIds(IDS_INVALID_NAME, IDS_NAME_QUOTES, parent);
        return FALSE;
    }
    return TRUE;
}

// A key is 16 characters of the alphabet whose decoded checksum matches and whose product code is
// 6 or 7. 1.00 INSTALL: 004144d0
BOOL CheckCDKey(LPCSTR key, HWND parent) {
    VALIDATEBEGIN;
    VALIDATE(key);
    VALIDATEEND;

    char decoded[0x14];
    DWORD check;
    DWORD product;
    DWORD value;

    if (lstrlenA(key) != CDKEY_LEN) {
        MsgBoxIds(IDS_INVALID_KEY, IDS_KEY_TOO_SHORT, parent);
        return FALSE;
    }
    strcpy(decoded, key);
    if (!IsKeyAlphabet(decoded)) {
        MsgBoxIds(IDS_INVALID_KEY, IDS_KEY_INVALID_CHARS, parent);
        return FALSE;
    }
    DecodeKey(decoded, &check);
    DWORD sum = 3;
    for (DWORD i = 0; i < CDKEY_LEN; i++) {
        char c = decoded[i];
        if (!((c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z'))) {
            MsgBoxIds(IDS_INVALID_KEY, IDS_KEY_INVALID_CHARS, parent);
            return FALSE;
        }
        sum += HexValue(c) ^ (sum * 2);
    }
    if ((sum & 0xff) != check) {
        MsgBoxIds(IDS_INVALID_KEY, IDS_KEY_INVALID_CHARS, parent);
        return FALSE;
    }
    if (!DecodeCDKey(key, 0, &product, &value)) {
        MsgBoxIds(IDS_INVALID_KEY, IDS_KEY_WRONG_PRODUCT, parent);
        return FALSE;
    }
    if (product != 6 && product != 7) {
        MsgBoxIds(IDS_INVALID_KEY, IDS_KEY_WRONG_PRODUCT, parent);
        return FALSE;
    }
    return TRUE;
}

// A hex digit's value; any other character gives a value outside 0-15. 1.00 INSTALL: 00414680
int HexValue(char c) {
    c = (char)tolower(c);
    if (c >= 'a')
        return c - ('a' - 10);
    return c - '0';
}

// 1.00 INSTALL: 004146a0
static BOOL IsKeyAlphabet(LPCSTR key) {
    while (*key) {
        if ((unsigned)KeyCharValue(*key++) > 23)
            return FALSE;
    }
    return TRUE;
}

// 1.00 INSTALL: 004146d0
static int KeyCharValue(int c) {
    return s_KeyMap[c & 0xff];
}

// Turns each pair of key characters (a base-24 number) into two hex digits in place; a pair worth
// 256 or more loses 256 and sets its bit (pair 0 = bit 0) in *check. 1.00 INSTALL: 004146f0
static void DecodeKey(LPSTR key, DWORD *check) {
    *check = 0;
    DWORD bit = 1;
    for (LPSTR pair = key; pair - key < CDKEY_LEN; pair += 2) {
        DWORD value = KeyCharValue(pair[0]) * 24 + KeyCharValue(pair[1]);
        if (value >= 0x100) {
            value -= 0x100;
            *check |= bit;
        }
        pair[0] = HexChar(value >> 4);
        pair[1] = HexChar(value & 0xf);
        bit <<= 1;
    }
}

// 1.00 INSTALL: 00414770
static char HexChar(int value) {
    value &= 0xf;
    if ((unsigned)value < 10)
        return (char)(value + '0');
    return (char)(value + ('A' - 10));
}

// The four key fields joined; NULL when they hold more than `buffersize` characters (the NUL is
// not counted). 1.00 INSTALL: 00414790
LPSTR GetKeyText(HWND dialog, LPSTR buffer, DWORD buffersize) {
    char group1[0x1000];
    char group2[0x1000];
    char group3[0x1000];
    char group4[0x1000];

    if (!GetDlgItemTextA(dialog, IDC_CDKEY_1, group1, sizeof(group1)))
        group1[0] = 0;
    if (!GetDlgItemTextA(dialog, IDC_CDKEY_2, group2, sizeof(group2)))
        group2[0] = 0;
    if (!GetDlgItemTextA(dialog, IDC_CDKEY_3, group3, sizeof(group3)))
        group3[0] = 0;
    if (!GetDlgItemTextA(dialog, IDC_CDKEY_4, group4, sizeof(group4)))
        group4[0] = 0;
    DWORD length = lstrlenA(group4);
    length += lstrlenA(group3);
    length += lstrlenA(group2);
    length += lstrlenA(group1);
    if (length > buffersize)
        return NULL;
    lstrcpyA(buffer, group1);
    lstrcatA(buffer, group2);
    lstrcatA(buffer, group3);
    lstrcatA(buffer, group4);
    return buffer;
}

// Decodes a key into its product code (the first two hex digits) and its value (the next six),
// after checking the checksum. The decoded digits are shuffled and the digits up to '7' are masked
// with 0x13ac9741, three bits at a time from the last digit. `unused` is never read.
// 1.00 INSTALL: 004148c0
BOOL DecodeCDKey(LPCSTR key, DWORD unused, DWORD *product, DWORD *value) {
    char decoded[0x14];
    char productdigits[3];
    char valuedigits[7];
    DWORD check;

    (void)unused;
    *product = 0;
    *value = 0;
    strcpy(decoded, key);
    if (!IsKeyAlphabet(decoded))
        return FALSE;
    DecodeKey(decoded, &check);
    DWORD sum = 3;
    for (DWORD i = 0; i < CDKEY_LEN; i++)
        sum += HexValue(decoded[i]) ^ (sum * 2);
    if ((sum & 0xff) != check)
        return FALSE;

    for (int i = CDKEY_LEN - 1; i >= 0; i--) {
        int other = (i + 7) & 0xf;
        char c = decoded[i];
        decoded[i] = decoded[other];
        decoded[other] = c;
    }
    DWORD mask = 0x13ac9741;
    for (int i = CDKEY_LEN - 1; i >= 0; i--) {
        char c = (char)toupper(decoded[i]);
        decoded[i] = c;
        if (c <= '7') {
            decoded[i] = (char)(c ^ (mask & 7));
            mask >>= 3;
        }
        else if (c < 'A')
            decoded[i] = (char)(c ^ (i & 1));
    }
    lstrcpynA(productdigits, decoded, 3);
    lstrcpynA(valuedigits, decoded + 2, 7);
    *product = strtoul(productdigits, NULL, 16);
    *value = strtoul(valuedigits, NULL, 16);
    return TRUE;
}

// "Register electronically?" (strings 1003/1004). TRUE for Yes. `unused` is never read.
// 1.00 INSTALL: 00414a40
BOOL AskRegister(LPCSTR unused, HWND parent) {
    char title[0x1000];
    char text[0x1000];

    (void)unused;
    if (!parent)
        parent = g_hWndSetup;
    LoadStr(IDS_REGISTER_TEXT, text, sizeof(text));
    LoadStr(IDS_REGISTER_TITLE, title, sizeof(title));
    return MessageBoxA(parent, text, title, MB_YESNO) == IDYES;
}

static INT_PTR CALLBACK LicenseDlgProc(HWND dialog, UINT message, WPARAM wparam, LPARAM lparam);

// Shows the license; the result is 1 for Agree, 0 for Disagree. 1.00 INSTALL: 00414ac0
INT_PTR LicenseDialog(LPCSTR text, HWND parent) {
    if (!parent)
        parent = g_hWndSetup;
    return DialogBoxParamA(g_hInstance, MAKEINTRESOURCEA(IDD_LICENSE), parent, LicenseDlgProc, (LPARAM)text);
}

// 1.00 INSTALL: 00414af0
static INT_PTR CALLBACK LicenseDlgProc(HWND dialog, UINT message, WPARAM wparam, LPARAM lparam) {
    switch (message) {
    case WM_INITDIALOG:
        SetDlgItemTextA(dialog, IDC_LICENSE_TEXT, (LPCSTR)lparam);
        CenterWindow(dialog, g_hWndSetup);
        return TRUE;

    case WM_COMMAND:
        switch (LOWORD(wparam)) {
        case IDOK:
            EndDialog(dialog, 1);
            return TRUE;
        case IDCANCEL:
            EndDialog(dialog, 0);
            return TRUE;
        }
        break;
    }
    return FALSE;
}

static INT_PTR CALLBACK ReadmeDlgProc(HWND dialog, UINT message, WPARAM wparam, LPARAM lparam);

// "View the read me text now?" (strings 1006/1007); Yes shows `text`. Always TRUE.
// 1.00 INSTALL: 00414b70
BOOL AskReadme(LPCSTR text, HWND parent) {
    char title[0x1000];
    char question[0x1000];

    if (!parent)
        parent = g_hWndSetup;
    LoadStr(IDS_README_TEXT, question, sizeof(question));
    LoadStr(IDS_README_TITLE, title, sizeof(title));
    if (MessageBoxA(parent, question, title, MB_YESNO) == IDYES)
        DialogBoxParamA(g_hInstance, MAKEINTRESOURCEA(IDD_README), parent, ReadmeDlgProc, (LPARAM)text);
    return TRUE;
}

// 1.00 INSTALL: 00414c10
static INT_PTR CALLBACK ReadmeDlgProc(HWND dialog, UINT message, WPARAM wparam, LPARAM lparam) {
    switch (message) {
    case WM_INITDIALOG:
        SetDlgItemTextA(dialog, IDC_README_TEXT, (LPCSTR)lparam);
        CenterWindow(dialog, g_hWndSetup);
        return TRUE;

    case WM_COMMAND:
        if (LOWORD(wparam) == IDOK) {
            EndDialog(dialog, 1);
            return TRUE;
        }
        break;
    }
    return FALSE;
}
