// crashy src/win/Utils.cpp: the Windows file, directory and process helpers (crashy::internal).
// 1.14d 004041d0-00404652; the functions are in 1.14d address order.

#include "3rdparty/crashy/src/win/WinUtils.h"

namespace Fog { namespace _3rdparty { namespace crashy { namespace internal {

// snprintf on a va_list: formats into szDest (EDI) of nDestSize (ESI) bytes and always terminates. Nothing in 1.14d calls it.
static int vsnprintf(char * szDest, int32_t nDestSize, char * szFormat, va_list args) {
    int nWritten = ::_vsnprintf(szDest, nDestSize - 1, szFormat, args);
    szDest[nDestSize - 1] = '\0';
    return nWritten;
}

// Convention __cdecl_ediesi: the destination and its size arrive in EDI/ESI, the format and its arguments on the stack. A model, not custom storage, because the decompiler drops custom register parameters at a varargs call site.
int snprintf(char * szDest, int32_t nDestSize, char * szFormat, ...) {
    va_list __va;
    va_start(__va, szFormat);
    int nWritten = ::_vsnprintf(szDest, nDestSize - 1, szFormat, __va);
    szDest[nDestSize - 1] = '\0';
    return nWritten;
}

}}}} // namespace Fog::_3rdparty::crashy::internal

#if defined(_WIN32)
namespace Fog { namespace _3rdparty { namespace crashy { namespace internal {

bool __fastcall LaunchApplication(LPCSTR lpApplicationName, LPCSTR szCommandLine) {
    int nConverted;
    uint16_t wszCommandLine[32768];
    uint16_t wszAppName[1024];
    if (szCommandLine) {
      /* int cchWideChar for MultiByteToWideChar */ /* LPWSTR lpWideCharStr for MultiByteToWideChar */ /* int cbMultiByte for MultiByteToWideChar */ /* LPCSTR lpMultiByteStr for MultiByteToWideChar */ /* DWORD dwFlags for MultiByteToWideChar */ /* UINT CodePage for MultiByteToWideChar */ nConverted = MultiByteToWideChar(0xfde9, 0, szCommandLine, -1, (LPWSTR)wszCommandLine, 0x8000);
      if (!nConverted) {
        return false;
      }
    }
    if (lpApplicationName) {
      /* int cchWideChar for MultiByteToWideChar */ /* LPWSTR lpWideCharStr for MultiByteToWideChar */ /* int cbMultiByte for MultiByteToWideChar */ /* LPCSTR lpMultiByteStr for MultiByteToWideChar */ /* DWORD dwFlags for MultiByteToWideChar */ /* UINT CodePage for MultiByteToWideChar */ nConverted = MultiByteToWideChar(0xfde9, 0, lpApplicationName, -1, (LPWSTR)wszAppName, 0x400);
      if (!nConverted) {
        return false;
      }
    }

    _STARTUPINFOW startupInfo = { sizeof(startupInfo) };
    _PROCESS_INFORMATION processInfo;
    memset(&processInfo, 0, sizeof(processInfo));
    BOOL bCreated = CreateProcessW(lpApplicationName ? (LPCWSTR)wszAppName : nullptr, szCommandLine ? (LPWSTR)wszCommandLine : nullptr, (LPSECURITY_ATTRIBUTES)0x0, (LPSECURITY_ATTRIBUTES)0x0, 0, 0, (LPVOID)0x0, (LPCWSTR)0x0, &startupInfo, &processInfo);
    if (bCreated) {
      /* HANDLE hObject for CloseHandle */ CloseHandle(processInfo.hProcess);
      /* HANDLE hObject for CloseHandle */ CloseHandle(processInfo.hThread);
      return true;
    }

    return false;
}

}}}} // namespace Fog::_3rdparty::crashy::internal

#endif

#if !defined(_WIN32)
namespace Fog { namespace _3rdparty { namespace crashy { namespace internal {

// 1.14d mac: 00008850
// UTF-8 paths go straight to stat; there is no wide-character conversion.
bool __stdcall FileExists(LPCSTR lpMultiByteStr) {
    struct stat tStat;
    return stat(lpMultiByteStr, &tStat) != -1;
}

}}}} // namespace Fog::_3rdparty::crashy::internal

#endif

#if defined(_WIN32)
namespace Fog { namespace _3rdparty { namespace crashy { namespace internal {

bool __stdcall FileExists(LPCSTR lpMultiByteStr) {
    _WIN32_FIND_DATAW findData;
    uint16_t wszPath[MAX_PATH];
    int nConverted = MultiByteToWideChar(0xfde9, 0, lpMultiByteStr, -1, (LPWSTR)wszPath, MAX_PATH);
    if (!nConverted) {
      return false;
    }

    HANDLE hFindFile;
    /* LPWIN32_FIND_DATAW lpFindFileData for FindFirstFileW */ /* LPCWSTR lpFileName for FindFirstFileW */ hFindFile = FindFirstFileW((LPCWSTR)wszPath, &findData);
    if (hFindFile == (HANDLE)-1) {
      return false;
    }

    /* HANDLE hFindFile for FindClose */ FindClose(hFindFile);
    return true;
}

FILE * __stdcall FileOpen(LPCSTR lpMultiByteStr) {
    FILE* pFVar1;
    uint16_t wszPath[260];
    uint16_t wszMode[32];
    int nConverted = MultiByteToWideChar(0xfde9, 0, lpMultiByteStr, -1, (LPWSTR)wszPath, 0x104);
    if (!nConverted) {
      return nullptr;
    }

    /* int cchWideChar for MultiByteToWideChar */ /* LPWSTR lpWideCharStr for MultiByteToWideChar */ /* int cbMultiByte for MultiByteToWideChar */ /* LPCSTR lpMultiByteStr for MultiByteToWideChar */ /* DWORD dwFlags for MultiByteToWideChar */ /* UINT CodePage for MultiByteToWideChar */ nConverted = MultiByteToWideChar(0xfde9, 0, "w", -1, (LPWSTR)wszMode, 0x20);
    if (!nConverted) {
      return nullptr;
    }

    pFVar1 = _wfopen(wszPath, wszMode);
    return pFVar1;
}

bool __stdcall FileCopy(LPCSTR szSrcPath, LPCSTR szDestPath) {
    WCHAR wszSrc[MAX_PATH];
    WCHAR wszDest[MAX_PATH];
    if (!MultiByteToWideChar(CP_UTF8, 0, szSrcPath, -1, wszSrc, MAX_PATH)) {
      return false;
    }
    if (!MultiByteToWideChar(CP_UTF8, 0, szDestPath, -1, wszDest, MAX_PATH)) {
      return false;
    }

    return CopyFileW(wszSrc, wszDest, TRUE) != 0;
}

// Writes the process temp path into the caller's buffer and reports success. The result is a single byte in AL (XOR AL,AL / the sole caller does TEST AL,AL); EDX is never written, so declaring an 8-byte return invented a high dword out of nothing.
bool GetTempDir(LPSTR szDest) {
    uint16_t wszTempPath[260];
    DWORD nPathLen = GetTempPathW(0x104, (LPWSTR)wszTempPath);
    if (!nPathLen) {
      return false;
    }

    int nConverted = WideCharToMultiByte(0xfde9, 0, (LPCWSTR)wszTempPath, nPathLen + 1, szDest, 0x400, (LPCSTR)0x0, (LPBOOL)0x0);
    return nConverted != 0;
}

// Recursively creates a directory path (CreateDirectoryW, then split at the last separator and
// retry).
// @evidence lpPathName was LPCWSTR and is written through: the body stores L'\0' over the last
// separator, recurses, then restores L'\\'. A const pointer is wrong for that buffer, so the
// parameter and the two wcsrchr results are LPWSTR.
// The retype is also what lets the emitted tree type them: the generator rewrites every
// WCHAR/wchar_t/wchar16/unicode to uint16_t (D2's own wide strings are ushort in decompiled bodies),
// so a wcsrchr result inferred as wchar_t * came out as uint16_t * while the parameter stayed
// LPCWSTR - half of a designed rewrite. LPWSTR is outside that rewrite set, so both sides now agree.
bool __fastcall MakeDirRecursive(LPWSTR lpPathName) {
    BOOL bCreated = CreateDirectoryW(lpPathName, (LPSECURITY_ATTRIBUTES)0x0);
    if (bCreated) {
      return true;
    }

    DWORD dwAttribs = GetFileAttributesW(lpPathName);
    if (dwAttribs != -1) {
      return (bool)((uint8_t)(dwAttribs >> 4) & 1);
    }

    LPWSTR pLastSep = wcsrchr(lpPathName, L'\\');
    LPWSTR pSep = wcsrchr(lpPathName, L'/');
    if (pSep > pLastSep) {
      pLastSep = wcsrchr(lpPathName, L'/');
    }
    if (!pLastSep) {
      return false;
    }

    *pLastSep = L'\0';
    bool bParentCreated = MakeDirRecursive(lpPathName);
    if (!bParentCreated) {
      return false;
    }

    /* LPSECURITY_ATTRIBUTES lpSecurityAttributes for CreateDirectoryW */ /* LPCWSTR lpPathName for CreateDirectoryW */ *pLastSep = L'\\';
    bCreated = CreateDirectoryW(lpPathName, (LPSECURITY_ATTRIBUTES)0x0);
    return bCreated != 0;
}

bool __stdcall MakeDir(LPCSTR szPathName) {
    uint16_t wszPath[260];
    int nConverted = MultiByteToWideChar(0xfde9, 0, szPathName, -1, (LPWSTR)wszPath, 0x104);
    if (!nConverted) {
      return false;
    }

    bool bCreated = MakeDirRecursive((LPWSTR)wszPath);
    return bCreated;
}

}}}} // namespace Fog::_3rdparty::crashy::internal

#endif

namespace Fog { namespace _3rdparty { namespace crashy {

static void * keep_004041d0 = (0 ? (internal::vsnprintf(*(char * *)0, *(int32_t *)0, *(char * *)0, *(va_list *)0), (void *)0) : (void *)0);

}}} // namespace Fog::_3rdparty::crashy
