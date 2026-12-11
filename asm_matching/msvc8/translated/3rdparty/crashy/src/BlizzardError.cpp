// crashy src/BlizzardError.cpp: the error entry points: initialize, terminate, the symbol search path and SubmitReport.
// 1.14d 004016a0-00401a25; the functions are in 1.14d address order.

#include "3rdparty/crashy/src/win/WinUtils.h"

#if defined(_WIN32)

static char gszSystemGlobalString[1024] = {0}; D2_STATIC_GUARD(gszSystemGlobalString, "gszSystemGlobalString");

namespace Fog { namespace _3rdparty { namespace crashy {

// JMP thunk
void __stdcall Initialize() {
    NDebugHelp::Initialize();
}

// Empty in 1.14d (a bare RET); the signature is the one the tree had for it.
void __fastcall Terminate(uint32_t dwThreadId, HANDLE hThread) {

}

bool __stdcall IsHostOnBlizzardInternalNetwork() {
    WSADATA wsaData;
    int nWsaStartupResult = WSAStartup(0x202, &wsaData);
    if (nWsaStartupResult) {
      return false;
    }

    bool bIsBlizzardHost = false;
    hostent* phHostEnt = gethostbyname("internalcheck.corp.blizzard.net");
    if (phHostEnt && phHostEnt->h_addrtype == 2 && *(int*)*phHostEnt->h_addr_list == 0x100007f) {
      bIsBlizzardHost = true;
    }

    WSACleanup();
    return bIsBlizzardHost;
}

void __fastcall SetSearchPath(char * szText) {
    char cCh;
    char* pDst = gszSystemGlobalString;
    char* pSrcCur = szText;
    int nRemaining = 0x3ff;
    do {
      cCh = *pSrcCur;
      *pDst = cCh;
      pDst++;
      pSrcCur++;
      if (cCh == '\0') {
        if (nRemaining) {
          goto clear_if_too_long;
        }

        break;
      }

      nRemaining--;
    } while (nRemaining);

    *pDst = '\0';
    while (*pSrcCur++) {
    }
    clear_if_too_long:
    if ((size_t)(pSrcCur - szText - 1) >= 0x400) {
      gszSystemGlobalString[0] = '\0';
    }
}

bool __fastcall SubmitReport(char * szText, D2BlizzardErrorArgument * pArg) {
    // codegen-chosen: the bounded copy of the error directory written out, with its length taken from the source cursor
    char szExePath[1024];
    char* pDst = szExePath;
    const char* pSrc = gszSystemGlobalString;
    size_t nLeft = 0x400;
    if (nLeft != 0 && --nLeft != 0) {
      do {
        if ((*pDst++ = *pSrc++) == '\0') {
          break;
        }
      } while (--nLeft != 0);
    }
    if (nLeft == 0) {
      *pDst = '\0';
      while (*pSrc++) {
      }
    }
    const size_t nLength = pSrc - gszSystemGlobalString - 1;
    if (nLength >= 0x400) {
      return false;
    }
    if (szExePath[nLength - 1] != '/' && szExePath[nLength - 1] != '\\') {
      internal::strlcat(szExePath, 0x400, "\\");
    }
    internal::strlcat(szExePath, 0x400, "BlizzardError.exe");
    if (!internal::FileExists(szExePath)) {
      return false;
    }

    char szCmdLine[4096] = "";
    if (pArg->nFlags & FLAGS_auto) {
      internal::strlcat(szCmdLine, 0x1000, " -auto");
    }
    if (pArg->nFlags & FLAGS_nocancel) {
      internal::strlcat(szCmdLine, 0x1000, " -nocancel");
    }
    if (pArg->nFlags & FLAGS_simple) {
      internal::strlcat(szCmdLine, 0x1000, " -simple");
    }
    if (pArg->szFrom) {
      internal::strlcat(szCmdLine, 0x1000, " -from ");
      internal::strlcat(szCmdLine, 0x1000, pArg->szFrom);
    }
    if (pArg->szLocale) {
      internal::strlcat(szCmdLine, 0x1000, " -locale ");
      internal::strlcat(szCmdLine, 0x1000, pArg->szLocale);
    }
    if (pArg->szProduct) {
      internal::strlcat(szCmdLine, 0x1000, " -product \"");
      internal::strlcat(szCmdLine, 0x1000, pArg->szProduct);
      internal::strlcat(szCmdLine, 0x1000, "\"");
    }
    for (uint32_t i = 0; i < (uint32_t)pArg->nAttachmentCount; i++) {
      if (pArg->szAttachment[i] && *pArg->szAttachment[i] != '\0') {
        internal::strlcat(szCmdLine, 0x1000, " -attachment \"");
        internal::strlcat(szCmdLine, 0x1000, pArg->szAttachment[i]);
        internal::strlcat(szCmdLine, 0x1000, "\"");
      }
    }
    internal::strlcat(szCmdLine, 0x1000, " \"");
    internal::strlcat(szCmdLine, 0x1000, szText);
    internal::strlcat(szCmdLine, 0x1000, "\"");
    return internal::LaunchApplication(szExePath, szCmdLine);
}

}}} // namespace Fog::_3rdparty::crashy

#endif
