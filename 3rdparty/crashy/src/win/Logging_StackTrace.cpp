// Stack trace printer (00403100), address description (00405250) and line
// formatter (00402d60). LogStackFrames and the unwinder share GetThreadStackInfo.

#include "3rdparty/crashy/src/win/WinUtils.h"

#if defined(_WIN32)
namespace crashy {
bool __stdcall GetSymbol(uintptr_t nAddress, D2FogAddressInfoStrc * pOutput) {
    char szPath[0x100];
    uintptr_t nModuleBase;
    pOutput->dwSymbolDisplacement = 0;
    pOutput->szSourceFile[0] = '\0';
    pOutput->nSourceLine = 0;
    pOutput->szSymbol[0] = '\0';
    pOutput->szModule[0] = '\0';
    nModuleBase = 0;
    if (NDebugHelp::GetAddressModule(nAddress, szPath, &nModuleBase)) {
      strncpy_s(pOutput->szModule, sizeof(pOutput->szModule), internal::GetPathLeaf(szPath), -1);
    } else {
      pOutput->szModule[0] = '\0';
    }

    NDebugHelp::GetAddressSymbol(pOutput->szSymbol, nAddress, &pOutput->dwSymbolDisplacement);
    NDebugHelp::GetAddressFileAndLine(nAddress, szPath, &pOutput->nSourceLine);
    strncpy_s(pOutput->szSourceFile, sizeof(pOutput->szSourceFile), internal::GetPathLeaf(szPath), -1);
    return true;
}

void __fastcall FormatFunctionInfo(D2CrashFrameStrc * pAddrInfo, D2FogAddressInfoStrc * pSymInfo, char * szOutput) {
    char szParamDetail[80];
    szOutput[0] = '\0';
    szParamDetail[0] = '\0';
    if (pAddrInfo->b10) {
      __snprintf_s(szParamDetail, 0x50, -1, " (%p,%p,%p,%p)", (void*)pAddrInfo->a14[0], (void*)pAddrInfo->a14[1], (void*)pAddrInfo->a14[2], (void*)pAddrInfo->a14[3]);
    }
    if (!pSymInfo->szSymbol[0]) {
      __snprintf_s(szOutput, 0x400, -1, "DBG-ADDR<%p>(\"%s\")%s", (void*)pAddrInfo->dwReturnAddr, pSymInfo->szModule, szParamDetail);
      return;
    }

    int nOffset = __snprintf_s(szOutput, 0x400, -1, "%p %s", (void*)pAddrInfo->dwReturnAddr, pSymInfo->szModule);
    int nPadding = 0x15 - nOffset;
    if (nPadding > 0) {
      nOffset += __snprintf_s(szOutput + nOffset, 0x400 - nOffset, -1, "%*s", nPadding, " ");
    }
    if (pSymInfo->szSymbol[0] || pSymInfo->dwSymbolDisplacement > 0) {
      nOffset += __snprintf_s(szOutput + nOffset, 0x400 - nOffset, -1, " %s+%llu", pSymInfo->szSymbol, (unsigned long long)pSymInfo->dwSymbolDisplacement);
    }
    nOffset += __snprintf_s(szOutput + nOffset, 0x400 - nOffset, -1, "%s", szParamDetail);
    if (pSymInfo->szSourceFile[0] || pSymInfo->nSourceLine > 0) {
      __snprintf_s(szOutput + nOffset, 0x400 - nOffset, -1, " (%s,%u)", pSymInfo->szSourceFile, pSymInfo->nSourceLine);
    }
}

void __fastcall LogStackFrames(DWORD dwThreadId, D2CrashFrameStrc * aFrameAddrs, int32_t nNumFrames, fnCrashOutputLine pOutputCallback, ::crashy::Report * pReport, char bIncludeThreadName, char bIncludeStackInfo) {
    char szThreadName[0x80];
    char szLine[0x400];
    if (bIncludeStackInfo) {
      if (dwCurrentThreadId == dwThreadId) {
        strncpy_s(szThreadName, 0x80, "Main Thread", -1);
      } else {
        szThreadName[0] = '\0';
      }

      int nStackSize;
      LPCVOID pStackTop;
      LPCVOID pStackEsp;
      const char bStack = GetThreadStackInfo(&nStackSize, dwThreadId, &pStackTop, &pStackEsp);
      int nWritten = __snprintf_s(szLine, 0x400, -1, "Thread 0x%08x", dwThreadId);
      if (szThreadName[0]) {
        nWritten += __snprintf_s(szLine + nWritten, 0x400 - nWritten, -1, " \"%s\"", szThreadName);
      }
      if (bStack) {
        nWritten += __snprintf_s(szLine + nWritten, 0x400 - nWritten, -1, " [Stack Base: 0x%p Used Space: %llu/%llu bytes]", pStackTop, (unsigned long long)(uintptr_t)((intptr_t)pStackTop - (intptr_t)pStackEsp), (unsigned long long)(uint32_t)nStackSize);
      }
      __snprintf_s(szLine + nWritten, 0x400 - nWritten, -1, "\n");
      (*pOutputCallback)(pReport, szLine);
    }

    for (uint32_t i = 0; i < (uint32_t)nNumFrames; ++i) {
      D2FogAddressInfoStrc sAddressInfo;
      GetSymbol(aFrameAddrs[i].dwReturnAddr, &sAddressInfo);
      if (!bIncludeThreadName) {
        sAddressInfo.szSymbol[0] = '\0';
      }
      FormatFunctionInfo(&aFrameAddrs[i], &sAddressInfo, szLine);
      const uint32_t nLineLen = strlen(szLine);
      if (nLineLen >= 0x3ff) {
        szLine[0x3fe] = '\n';
        szLine[0x3ff] = '\0';
      } else {
        szLine[nLineLen] = '\n';
        szLine[nLineLen + 1] = '\0';
      }
      (*pOutputCallback)(pReport, szLine);
    }
}
} // namespace crashy
#endif
