// D2VideoTest Localize.cpp: the language choice, and strings and dialogs loaded in it.
// Reconstructed from the 1.13d D2VidTst.exe (Blizzard's D2VideoTest project); not part
// of the 1.14d byte match; not linked into Game.exe.
//
// The executable carries its strings and dialogs in eight languages. WinMain picks one
// from data\local\use in d2data.mpq (or from the command line) through gaLanguages;
// every string and dialog is then looked up in that language first, falling back to
// the neutral language, and finally to the plain LoadStringA / DialogBoxParamA. Strings
// are converted from the resource's UTF-16 with the language's ANSI code page.
//
// Open questions:
// - LoadCursorWrapper, FindLocalizedResource and SetLanguage have no caller in 1.13d:
//   WinMain and the dialog helpers carry the same code inlined. They are reconstructed
//   because they are in the binary; their names are descriptive.

#include "Source/D2VideoTest/D2VideoTest.h"
#include "Source/D2VideoTest/D2VideoTestImports.h"

namespace D2VideoTest {

WORD gwLanguageId = 0;                                              // 1.13d D2VidTst: 0041ba78
UINT gnCodePage = 0;                                                // 1.13d D2VidTst: 0041ba74

// D2's language index (data\local\use) to Windows language and ANSI code page.
const D2VideoLanguageStrc gaLanguages[D2VT_LANGUAGE_COUNT] = {     // 1.13d D2VidTst: 00416c48
    { 0x409, 0, 1252 },             // 0 English
    { 0x40a, 0, 1252 },             // 1 Spanish
    { 0x407, 0, 1252 },             // 2 German
    { 0x40c, 0, 1252 },             // 3 French
    { 0x416, 0, 1252 },             // 4 Portuguese (Brazil)
    { 0x410, 0, 1252 },             // 5 Italian
    { 0x411, 0, 932 },              // 6 Japanese
    { 0x412, 0, 949 },              // 7 Korean
    { 0x804, 0, 936 },              // 8 Chinese (Simplified)
    { 0x404, 0, 950 },              // 9 Chinese (Traditional)
    { 0x415, 0, 1250 },             // 10 Polish
    { 0x419, 0, 1251 },             // 11 Russian
    { 0x409, 0, 1252 },             // 12 English
};

// 1.13d D2VidTst: 0040ace0
HCURSOR LoadCursorWrapper(HINSTANCE hInstance, LPCSTR lpCursorName) {
    return LoadCursorA(hInstance, lpCursorName);
}

// 1.13d D2VidTst: 0040acf0
void * FindLocalizedResource(HMODULE hModule, LPCSTR lpType, LPCSTR lpName) {
    HRSRC hResInfo = FindResourceExA(hModule, lpType, lpName, gwLanguageId);
    if (hResInfo == nullptr) {
        hResInfo = FindResourceExA(hModule, lpType, lpName, 0);
        if (hResInfo == nullptr) {
            return nullptr;
        }
    }
    HGLOBAL hResData = LoadResource(hModule, hResInfo);
    if (hResData == nullptr) {
        return nullptr;
    }
    return LockResource(hResData);
}

// Returns the language now in force (the new one, or the old one for an index out of
// range). 1.13d D2VidTst: 0040ad30
WORD SetLanguage(uint8_t nLanguage) {
    if (nLanguage >= D2VT_LANGUAGE_COUNT) {
        return gwLanguageId;
    }
    gwLanguageId = gaLanguages[nLanguage].wLanguageId;
    gnCodePage = gaLanguages[nLanguage].nCodePage;
    return gwLanguageId;
}

// String nId of the string table, in the chosen language when the table has it.
// 1.13d D2VidTst: 0040ad60
int LoadLocalizedString(HINSTANCE hInstance, UINT nId, LPSTR szBuffer, int nBufferMax) {
    LPCSTR lpBlock = MAKEINTRESOURCEA(((nId >> 4) + 1) & 0xFFFF);
    HRSRC hResInfo = FindResourceExA(hInstance, RT_STRING, lpBlock, gwLanguageId);
    if (hResInfo == nullptr) {
        hResInfo = FindResourceExA(hInstance, RT_STRING, lpBlock, 0);
    }
    const WORD * pString = nullptr;
    if (hResInfo != nullptr) {
        HGLOBAL hResData = LoadResource(hInstance, hResInfo);
        if (hResData != nullptr) {
            pString = (const WORD *)LockResource(hResData);
        }
    }
    if (pString == nullptr) {
        return LoadStringA(hInstance, nId, szBuffer, nBufferMax);
    }
    for (UINT i = nId & 0xF; i != 0; i--) {
        pString += *pString + 1;
    }
    int nLength = WideCharToMultiByte(gnCodePage, WC_COMPOSITECHECK, (LPCWSTR)(pString + 1), *pString,
                                      szBuffer, nBufferMax - 1, nullptr, nullptr);
    if (nLength != 0) {
        szBuffer[nLength] = '\0';
        return nLength;
    }
    return LoadStringA(hInstance, nId, szBuffer, nBufferMax);
}

// A modal dialog from the chosen language's template. 1.13d D2VidTst: 0040ae20
INT_PTR LocalizedDialogBox(HINSTANCE hInstance, UINT nId, HWND hParent, DLGPROC pfnDialogProc) {
    LPCSTR lpName = MAKEINTRESOURCEA(nId);
    HRSRC hResInfo = FindResourceExA(hInstance, RT_DIALOG, lpName, gwLanguageId);
    if (hResInfo == nullptr) {
        hResInfo = FindResourceExA(hInstance, RT_DIALOG, lpName, 0);
    }
    if (hResInfo != nullptr) {
        HGLOBAL hResData = LoadResource(hInstance, hResInfo);
        if (hResData != nullptr) {
            LPCDLGTEMPLATEA pTemplate = (LPCDLGTEMPLATEA)LockResource(hResData);
            if (pTemplate != nullptr) {
                return DialogBoxIndirectParamA(hInstance, pTemplate, hParent, pfnDialogProc, 0);
            }
        }
    }
    return DialogBoxParamA(hInstance, lpName, hParent, pfnDialogProc, 0);
}

// A modeless dialog from the chosen language's template. 1.13d D2VidTst: 0040ae90
HWND LocalizedCreateDialog(HINSTANCE hInstance, UINT nId, HWND hParent, DLGPROC pfnDialogProc) {
    LPCSTR lpName = MAKEINTRESOURCEA(nId);
    HRSRC hResInfo = FindResourceExA(hInstance, RT_DIALOG, lpName, gwLanguageId);
    if (hResInfo == nullptr) {
        hResInfo = FindResourceExA(hInstance, RT_DIALOG, lpName, 0);
    }
    if (hResInfo != nullptr) {
        HGLOBAL hResData = LoadResource(hInstance, hResInfo);
        if (hResData != nullptr) {
            LPCDLGTEMPLATEA pTemplate = (LPCDLGTEMPLATEA)LockResource(hResData);
            if (pTemplate != nullptr) {
                return CreateDialogIndirectParamA(hInstance, pTemplate, hParent, pfnDialogProc, 0);
            }
        }
    }
    return CreateDialogParamA(hInstance, lpName, hParent, pfnDialogProc, 0);
}

} // namespace D2VideoTest
