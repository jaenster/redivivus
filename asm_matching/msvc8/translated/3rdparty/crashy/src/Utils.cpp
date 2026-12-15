// crashy src/Utils.cpp: the portable path and string helpers (crashy::internal).
// 1.14d 00403fa0-004041c1; the functions are in 1.14d address order.

#include "3rdparty/crashy/src/win/WinUtils.h"

namespace crashy { namespace internal {

bool __stdcall FileDirname(char * szDest, uint32_t nDestSize, char * szSrcPath) {
    char* pLastSep = 0;
    char* pSep = strrchr(szSrcPath, 0x2f);
    if (pSep > pLastSep) {
      pLastSep = pSep;
    }

    pSep = strrchr(szSrcPath, 0x5c);
    if (pSep && pSep > pLastSep) {
      pLastSep = pSep;
    }

    pSep = strrchr(szSrcPath, 0x3a);
    if (pSep && pSep > pLastSep) {
      pLastSep = pSep;
    }
    if (!pLastSep) {
      *szDest = '\0';
    } else {
      if (strlcpy(szDest, szSrcPath, nDestSize) >= nDestSize) {
        return false;
      }
    }

    return true;
}

// Copy the name after the last separator.
bool __stdcall FileBasename(char * szDest, char * szSrcPath, uint32_t nDestSize) {
    char* pLastSep = 0;
    char* pSep = strrchr(szSrcPath, '/');
    if ((uintptr_t)pSep > 0) {
      pLastSep = pSep;
    }

    pSep = strrchr(szSrcPath, '\\');
    if (pSep && pSep > pLastSep) {
      pLastSep = pSep;
    }

    pSep = strrchr(szSrcPath, ':');
    if (pSep && pSep > pLastSep) {
      pLastSep = pSep;
    }
    if (pLastSep) {
      szSrcPath = pLastSep + 1;
    }

    if (strlcpy(szDest, szSrcPath, nDestSize) >= nDestSize) {
      return false;
    }
    return true;
}

// 004040b0 checks for a trailing separator but passes the start of the buffer
// to strlcpy. The caller supplies the buffer size and "BlizzardError".
bool PathAppend(char * szPath, size_t nDestSize, const char * szComponent) {
    char* pEnd = szPath + strlen(szPath);
    if (pEnd == szPath + nDestSize) {
      return false;
    }
    if (pEnd != szPath && pEnd[-1] != '/' && pEnd[-1] != '\\') {
      *pEnd = '\\';
    }

    return strlcpy(szPath, szComponent, nDestSize) < nDestSize;
}

}} // namespace crashy::internal

// 00404100 is not a crashy function: it is the copy of <wchar.h>'s inline C++ overload
// wcsrchr(wchar_t *, wchar_t) that the code generator keeps. MakeDirRecursive expands it.

namespace crashy { namespace internal {

// OpenBSD strlcat: appends szSrc to szDest within nDestSize bytes; returns the length it tried to make.
size_t __stdcall strlcat(char * szDest, int32_t nDestSize, char * szSrc) {
    char* pDestCur = szDest;
    char* pSrcCur = szSrc;
    int32_t nRemaining = nDestSize;
    size_t nDestLen;

    while (*pDestCur != '\0' && nRemaining-- != 0) {
      pDestCur++;
    }
    nDestLen = pDestCur - szDest;
    nRemaining = nDestSize - nDestLen;
    if (nRemaining == 0) {
      return nDestLen + strlen(pSrcCur);
    }
    while (*pSrcCur != '\0') {
      if (nRemaining != 1) {
        *pDestCur++ = *pSrcCur;
        nRemaining--;
      }
      pSrcCur++;
    }
    *pDestCur = '\0';
    return nDestLen + (pSrcCur - szSrc);
}

}} // namespace crashy::internal
