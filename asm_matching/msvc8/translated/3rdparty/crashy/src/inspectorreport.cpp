// crashy src/inspectorreport.cpp: the crash report file (Report) and the CRT time wrappers it uses.
// 1.14d 00401000-0040139b; the functions are in 1.14d address order.

#include "3rdparty/crashy/src/win/WinUtils.h"

char gszCrashLogTempDir[1024] = {0}; D2_GLOBAL_GUARD(gszCrashLogTempDir, "gszCrashLogTempDir");

// crashy's own report file and process calls: the modern builds take them from 3rdparty/modernstubs.

#if defined(_WIN32)
namespace Fog { namespace _3rdparty { namespace crashy {

void __fastcall localtime_s(uint8_t * pLocalTime, uint32_t * pTime) {
    _localtime64_s((tm*)pLocalTime, (__time64_t*)pTime);
}

// The current time, as the CRT's inline time() expands. Unreferenced in 1.14d.
__time64_t __cdecl time() {
    return _time64(nullptr);
}

bool __stdcall Report::set_errors_directory(char * pSrc) {
    char cCh;
    char* pDst = gszCrashLogTempDir;
    char* pSrcCur = pSrc;
    int nRemaining = 0x3ff;
    do {
      cCh = *pSrcCur;
      *pDst = cCh;
      ++pDst;
      ++pSrcCur;
      if (cCh == '\0') {
        if (nRemaining) {
          goto test_source_length;
        }
        break;
      }
      --nRemaining;
    } while (nRemaining);
    *pDst = '\0';
    while (*pSrcCur++) {
    }
    test_source_length:
    return (size_t)(pSrcCur - pSrc - 1) < 0x400 ? true : false;
}

Report::Report() {
    pFile = 0;
    nAttachmentCount = 0;
    szReportDir[0] = '\0';
    szFilePath[0] = '\0';
}

// Inline here, where it is defined: the scalar deleting destructor (00401090) expands it, while Fog
// sees only crashy.h's declaration and calls the out-of-line copy (004010d0).
inline Report::~Report() {
    if (!pFile) {
      return;
    }

    fclose(pFile);
    pFile = 0;
}

bool Report::open(char * szFileName) {
    tm localTime;
    __time64_t tTime = _time64(nullptr);
    _localtime64_s(&localTime, &tTime);
    if (gszCrashLogTempDir[0] == '\0') {
      if (!internal::GetTempDir(gszCrashLogTempDir)) {
        return false;
      }
      if (!internal::PathAppend(gszCrashLogTempDir)) {
        return false;
      }
    }

    int nLen = internal::snprintf(szReportDir, sizeof(szReportDir), "%s/%04d-%02d-%02d %02d.%02d.%02d", gszCrashLogTempDir, localTime.tm_year + 0x76c, localTime.tm_mon + 1, localTime.tm_mday, localTime.tm_hour, localTime.tm_min, localTime.tm_sec);
    // codegen-chosen: compared against the buffer size itself, which the original keeps in ESI for both calls
    if (nLen + 1U > 0x400) {
      return false;
    }
    if (!internal::MakeDir(szReportDir)) {
      return false;
    }

    nLen = internal::snprintf(szFilePath, sizeof(szFilePath), "%s/%s", szReportDir, szFileName);
    if (nLen + 1U > 0x400) {
      return false;
    }

    pFile = internal::FileOpen(szFilePath);
    return pFile != 0;
}

int8_t Report::close() {
    if (pFile) {
      fclose(pFile);
      pFile = 0;
    }

    return '\x01';
}

bool Report::is_open() {
    return pFile != 0;
}

// Bounded copies as the attachment code inlines them; each returns the end of the source string.
// codegen-chosen: forceinline copy helpers with a separate fixed-size form for the directory prefix
static __forceinline const char * ReportCopyFixed(char * szDest, const char * szSrc) {
    const char* pSrc = szSrc;
    uint32_t nLeft = 0x3ff;
    do {
      const char c = *pSrc;
      *szDest++ = c;
      pSrc++;
      if (!c) {
        break;
      }
    } while (--nLeft);
    if (nLeft) {
      return pSrc;
    }

    *szDest = '\0';
    while (*pSrc++) {
    }
    return pSrc;
}

static __forceinline void ReportCopyBounded(char * szDest, const char * szSrc, uint32_t nSize) {
    const char* pSrc = szSrc;
    if (nSize) {
      if (--nSize) {
        do {
          const char c = *pSrc;
          *szDest++ = c;
          pSrc++;
          if (!c) {
            break;
          }
        } while (--nSize);
      }
      if (nSize) {
        return;
      }

      *szDest = '\0';
    }
    while (*pSrc++) {
    }
}

int8_t Report::add_attachment(char * szPath, int8_t bCopyToReportDir) {
    if (nAttachmentCount >= 16) {
      return false;
    }

    char szPathCopy[1024];
    const char* szSource;
    if (bCopyToReportDir) {
      if (!szReportDir[0]) {
        return false;
      }

      const char* szDir = szReportDir;
      const uint32_t nDirLen = ReportCopyFixed(szPathCopy, szDir) - szDir - 1;
      if (nDirLen >= sizeof(szPathCopy)) {
        return false;
      }

      char* szName = szPathCopy + nDirLen;
      *szName++ = '/';
      if (!internal::FileBasename(szName, szPath, szPathCopy + sizeof(szPathCopy) - szName)) {
        return false;
      }

      internal::FileCopy(szPath, szPathCopy);
      szSource = szPathCopy;
    } else {
      if (strlen(szPath) >= sizeof(szPathCopy)) {
        return false;
      }

      szSource = szPath;
    }

    ReportCopyBounded(aszAttachmentPaths[nAttachmentCount], szSource, sizeof(aszAttachmentPaths[0]));
    nAttachmentCount++;
    return true;
}

int32_t Report::printf(char * szFormat, ...) {
    va_list __va;
    va_start(__va, szFormat);
    int nWritten = vfprintf(pFile, szFormat, __va);
    return nWritten;
}

static void * keep_00401020 = (0 ? (Report::set_errors_directory(*(char * *)0), (void *)0) : (void *)0);

}}} // namespace Fog::_3rdparty::crashy

#endif
