// DiabInst UserDlg.h: the CD-key dialog and the end-of-install prompts (unit name ours).
#pragma once
#include "DiabInst.h"

extern char g_szCDKey[0x14];
extern char g_szCDKeyName[0x20];
extern HWND g_hCDKeyDlg;
extern WNDPROC g_pfnNameEditProc;
extern WNDPROC g_pfnKeyEditProc1;
extern WNDPROC g_pfnKeyEditProc2;
extern WNDPROC g_pfnKeyEditProc3;
extern WNDPROC g_pfnKeyEditProc4;
extern char g_szNameText[0x1000];
extern char g_szKeyText1[0x1000];
extern char g_szKeyText2[0x1000];
extern char g_szKeyText3[0x1000];
extern char g_szKeyText4[0x1000];

int GetEditId(HWND window);
int GetFieldLimit(int id);
WNDPROC GetOldEditProc(HWND window);
int GetEditTextLength(HWND dialog, int id);
int GetEditCaret(HWND dialog, int id);
void SubclassEdits(HWND dialog);
void UnsubclassEdits(HWND dialog);
BOOL CDKeyDialog(LPSTR name, LPSTR key);
BOOL CheckName(LPCSTR name, HWND parent);
BOOL CheckCDKey(LPCSTR key, HWND parent);
int HexValue(char c);
LPSTR GetKeyText(HWND dialog, LPSTR buffer, DWORD buffersize);
BOOL DecodeCDKey(LPCSTR key, DWORD unused, DWORD *product, DWORD *value);
BOOL AskRegister(LPCSTR unused, HWND parent);
INT_PTR LicenseDialog(LPCSTR text, HWND parent);
BOOL AskReadme(LPCSTR text, HWND parent);
