// D2VideoTest RegKey.h: the registry key wrapper the video test uses.
// Reconstructed from the 1.13d D2VidTst.exe (Blizzard's D2VideoTest project); not part
// of the 1.14d byte match; not linked into Game.exe.
//
// Library code, not the program's own: the original links ATL 7.1's CRegKey (the
// Visual Studio .NET 2003 headers), inlined into the callers apart from the four
// out-of-line members listed below. mingw has no ATL, so this is a stand-in that does
// what those members are seen to do in 1.13d, and nothing more. It is kept apart from
// the reconstructed functions so that it is never counted as one of them.
//
// Open questions:
// - The string QueryValue is ATL's deprecated three-argument form; its type check is
//   reproduced from the 1.13d body (00401150), including the REG_SZ/REG_EXPAND_SZ
//   terminator test that reads the byte before the returned length.

#pragma once

#include <cstdint>
#include "Source/D2Headers/d2_platform.h"

namespace D2VideoTest::Atl {

class CRegKey {
public:
    HKEY m_hKey = nullptr;

    CRegKey() = default;
    CRegKey(const CRegKey &) = delete;
    CRegKey & operator=(const CRegKey &) = delete;

    // ~CRegKey and the cancel path in WinMain. 1.13d D2VidTst: 004010c0
    ~CRegKey() {
        Close();
    }

    // 1.13d D2VidTst: 004010e0
    LONG Close() {
        LONG lRes = ERROR_SUCCESS;
        if (m_hKey != nullptr) {
            lRes = RegCloseKey(m_hKey);
            m_hKey = nullptr;
        }
        return lRes;
    }

    // Inlined at every call site: RegCreateKeyExA, then the old key is closed and the
    // new one kept only if that close succeeds.
    LONG Create(HKEY hKeyParent, LPCSTR lpszKeyName, REGSAM samDesired = KEY_READ | KEY_WRITE) {
        HKEY hKey = nullptr;
        DWORD dwDisposition = 0;
        LONG lRes = RegCreateKeyExA(hKeyParent, lpszKeyName, 0, nullptr, REG_OPTION_NON_VOLATILE,
                                    samDesired, nullptr, &hKey, &dwDisposition);
        if (lRes == ERROR_SUCCESS) {
            lRes = Close();
            m_hKey = hKey;
        }
        return lRes;
    }

    // ERROR_INVALID_DATA whenever the value is not a REG_DWORD, even when the query
    // itself failed. 1.13d D2VidTst: 00401100
    LONG QueryValue(DWORD & dwValue, LPCSTR lpszValueName) {
        DWORD dwType = 0;
        DWORD dwCount = sizeof(DWORD);
        LONG lRes = RegQueryValueExA(m_hKey, lpszValueName, nullptr, &dwType, (LPBYTE)&dwValue, &dwCount);
        if (dwType != REG_DWORD) {
            return ERROR_INVALID_DATA;
        }
        return lRes;
    }

    // 1.13d D2VidTst: 00401150
    LONG QueryValue(LPSTR szValue, LPCSTR lpszValueName, DWORD * pdwCount) {
        DWORD dwType = 0;
        LONG lRes = RegQueryValueExA(m_hKey, lpszValueName, nullptr, &dwType, (LPBYTE)szValue, pdwCount);
        if (szValue == nullptr) {
            return lRes;
        }
        if (dwType == REG_NONE) {
            return ERROR_INVALID_DATA;
        }
        char cLast;
        if (dwType < REG_BINARY) {
            cLast = szValue[*pdwCount - 1];
        } else {
            if (dwType != REG_MULTI_SZ || *pdwCount < 2 || szValue[*pdwCount - 1] != '\0') {
                return ERROR_INVALID_DATA;
            }
            cLast = szValue[*pdwCount - 2];
        }
        if (cLast != '\0') {
            return ERROR_INVALID_DATA;
        }
        return lRes;
    }

    // 1.13d D2VidTst: 004011b0
    LONG SetValue(DWORD dwValue, LPCSTR lpszValueName) {
        return RegSetValueExA(m_hKey, lpszValueName, 0, REG_DWORD, (const BYTE *)&dwValue, sizeof(DWORD));
    }

    // Inlined: a REG_SZ of strlen + 1 bytes.
    LONG SetValue(LPCSTR lpszValue, LPCSTR lpszValueName) {
        return RegSetValueExA(m_hKey, lpszValueName, 0, REG_SZ, (const BYTE *)lpszValue, lstrlenA(lpszValue) + 1);
    }

    // Inlined.
    LONG SetBinaryValue(LPCSTR lpszValueName, const void * pValue, ULONG nBytes) {
        return RegSetValueExA(m_hKey, lpszValueName, 0, REG_BINARY, (const BYTE *)pValue, nBytes);
    }

    // Inlined.
    LONG DeleteValue(LPCSTR lpszValue) {
        return RegDeleteValueA(m_hKey, lpszValue);
    }
};

} // namespace D2VideoTest::Atl
