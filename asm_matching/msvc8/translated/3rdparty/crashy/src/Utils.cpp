// crashy src/Utils.cpp: the portable path and string helpers (crashy::internal).
// 1.14d 00403fa0-004041c1; the functions are in 1.14d address order.

#include "3rdparty/crashy/src/win/WinUtils.h"

namespace Fog { namespace _3rdparty { namespace crashy { namespace internal {

static size_t strlcpy(char * szDest, char * szSrc, int32_t nDestSize);

static bool __stdcall FileDirname(char * szDest, uint32_t nDestSize, char * szSrcPath) {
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
      size_t sVar1;
      sVar1 = strlcpy(szDest, szSrcPath, nDestSize);
      if (sVar1 >= nDestSize) {
        return false;
      }
    }

    return true;
}

// The name after the last separator, copied with strlcpy expanded in place (00404010 has no call to 00404110).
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

    char* pDestCur = szDest;
    char* pSrcCur = szSrcPath;
    uint32_t nRemaining = nDestSize;
    if (nRemaining != 0) {
      while (--nRemaining != 0) {
        if ((*pDestCur++ = *pSrcCur++) == '\0') {
          break;
        }
      }
    }
    if (nRemaining == 0) {
      if (nDestSize != 0) {
        *pDestCur = '\0';
      }
      while (*pSrcCur++) {
      }
    }
    if ((uint32_t)(pSrcCur - szSrcPath - 1) >= nDestSize) {
      return false;
    }

    return true;
}

// Ends szPath with a separator and puts the BlizzardError folder name in it.
bool PathAppend(char * szPath) {
    char* pEnd = szPath + strlen(szPath);
    if (pEnd == szPath + 0x400) {
      return false;
    }
    if (pEnd != szPath && pEnd[-1] != '/' && pEnd[-1] != '\\') {
      *pEnd = '\\';
    }

    return strlcpy(szPath, "BlizzardError", 0x400) < 0x400;
}

}}}} // namespace Fog::_3rdparty::crashy::internal

#if defined(_WIN32)
namespace Fog { namespace File {

static LPWSTR Unknown1(LPWSTR szString, uint16_t wChar) {
    LPWSTR pszLastChar = wcsrchr(szString, wChar);
    return pszLastChar;
}

}} // namespace Fog::File

#endif

namespace Fog { namespace _3rdparty { namespace crashy { namespace internal {

static size_t strlcpy(char * szDest, char * szSrc, int32_t nDestSize) {
    char* pSrcScan = szSrc;
    if (nDestSize != 0) {
      uint32_t nRemaining = static_cast<uint32_t>(nDestSize) - 1;
      for (; nRemaining != 0; --nRemaining) {
        const char cByte = *pSrcScan;
        *szDest++ = cByte;
        ++pSrcScan;
        if (cByte == '\0') {
          break;
        }
      }
      if (nRemaining != 0) {
        return pSrcScan - szSrc - 1;
      }
      *szDest = '\0';
    }
    while (*pSrcScan++ != '\0') {
    }
    return pSrcScan - szSrc - 1;
}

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

}}}} // namespace Fog::_3rdparty::crashy::internal

namespace Fog { namespace _3rdparty { namespace crashy {

static void * keep_00403fa0 = (0 ? (internal::FileDirname(*(char * *)0, *(uint32_t *)0, *(char * *)0), (void *)0) : (void *)0);

}}} // namespace Fog::_3rdparty::crashy

#if defined(_WIN32)
namespace Fog { namespace File {

static void * keep_00404100 = (0 ? (Unknown1(*(LPWSTR *)0, *(uint16_t *)0), (void *)0) : (void *)0);

}} // namespace Fog::File

#endif
