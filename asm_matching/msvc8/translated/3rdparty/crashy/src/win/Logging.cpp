// Crash log writers (00402b60-00403ab6) and module enumeration
// (00404c60, 00404dc0, 00404f20). The module dump shares this unit.

#include "3rdparty/crashy/src/win/WinUtils.h"

// GUID's constructor and Zero, which the tree builds as free functions in a namespace named after
// the class (the original's GUID class is not reconstructed). The two are told apart by order only.

namespace crashy { namespace GUID {

void __stdcall GUID(void * pStruct) {
    *(uint32_t*)pStruct = 0;
    *(uint16_t*)((char*)pStruct + 4) = 0;
    *(uint16_t*)((char*)pStruct + 6) = 0;
    *(uint32_t*)((char*)pStruct + 8) = 0;
    *(uint32_t*)((char*)pStruct + 0xc) = 0;
}

void __stdcall Zero(void * pStruct) {
    *(uint32_t*)pStruct = 0;
    *(uint16_t*)((char*)pStruct + 4) = 0;
    *(uint16_t*)((char*)pStruct + 6) = 0;
    *(uint32_t*)((char*)pStruct + 8) = 0;
    *(uint32_t*)((char*)pStruct + 0xc) = 0;
}

}} // namespace crashy::GUID

namespace crashy {

int sModuleCompareProc(LPCVOID pLeft, LPCVOID pRight) {
    if (*(uint32_t*)pLeft > *(uint32_t*)pRight) {
      return 1;
    }

    return (*(uint32_t*)pLeft < *(uint32_t*)pRight) ? -1 : 0;
}

} // namespace crashy

namespace Fog { namespace File {

void __stdcall CONTAINER_InitializeBuffer(void * pBuffer, int32_t nTypeSize, int32_t nBufferSize, CONTAINER_TypeInitialValue fpInitValueCallback) {
    while (--nBufferSize >= 0) {
      (*fpInitValueCallback)(pBuffer);
      pBuffer = (void*)((char*)pBuffer + nTypeSize);
    }
}

}} // namespace Fog::File

#if defined(_WIN32)
namespace crashy {

void __fastcall LogStackTrace(DWORD dwThreadId, void * pContext, fnCrashOutputLine pOutputCallback, ::crashy::Report * pReport, char bIncludeThreadName, char bIncludeStackInfo, uint32_t nMaxFrames) {
    D2CrashFrameStrc aFrames[128];
    int nFrameCountClamped = 0x7f;
    D2CrashFrameStrc* pFrame = aFrames;
    do {
      pFrame->dwReturnAddr = 0;
      pFrame->dw04 = 0;
      pFrame->dw08 = 0;
      pFrame->dw0C = 0;
      pFrame->b10 = 0;
      memset(pFrame->a14, 0, sizeof(pFrame->a14));
      pFrame++;
      nFrameCountClamped--;
    } while (nFrameCountClamped >= 0);

    int32_t nFrameCount = StackTrace((CONTEXT*)pContext, dwThreadId, aFrames, nMaxFrames);
    if (nFrameCount <= 0) {
      return;
    }
    if (nFrameCount > 0x80) {
      nFrameCount = 0x80;
    }

    LogStackFrames(dwThreadId, aFrames, nFrameCount, pOutputCallback, pReport, bIncludeThreadName, bIncludeStackInfo);
}

} // namespace crashy

#endif

namespace crashy {

// The crash-handler entry points, thread enumeration and wide-character path functions are Windows-only: the 1.14d Mac binary hands UTF-8 paths straight to the C library and has a Mach exception server for crashes. That code is under `#if defined(_WIN32)`.

} // namespace crashy

#if defined(_WIN32)
namespace crashy {

void __fastcall LogThreadRegisters(DWORD dwThreadId, fnCrashOutputLine pOutputCallback, ::crashy::Report * pReport) {
    CONTEXT sContext;
    char szLine[0x400];
    if (!GetThreadContext(dwThreadId, &sContext)) {
      return;
    }
    if (sContext.ContextFlags & 0x10002) {
      int n = __snprintf_s(szLine, 0x400, -1, CRASH_REGISTER_FORMAT, "EAX", D2_CONTEXT_FIELD(sContext, Eax));
      n += __snprintf_s(szLine + n, 0x400 - n, -1, CRASH_REGISTER_FORMAT, "EBX", D2_CONTEXT_FIELD(sContext, Ebx));
      n += __snprintf_s(szLine + n, 0x400 - n, -1, CRASH_REGISTER_FORMAT, "ECX", D2_CONTEXT_FIELD(sContext, Ecx));
      n += __snprintf_s(szLine + n, 0x400 - n, -1, CRASH_REGISTER_FORMAT, "EDX", D2_CONTEXT_FIELD(sContext, Edx));
      n += __snprintf_s(szLine + n, 0x400 - n, -1, "\n");
      n += __snprintf_s(szLine + n, 0x400 - n, -1, CRASH_REGISTER_FORMAT, "ESI", D2_CONTEXT_FIELD(sContext, Esi));
      n += __snprintf_s(szLine + n, 0x400 - n, -1, CRASH_REGISTER_FORMAT, "EDI", D2_CONTEXT_FIELD(sContext, Edi));
      __snprintf_s(szLine + n, 0x400 - n, -1, "\n\n");
      (*pOutputCallback)(pReport, szLine);
    }
    if (sContext.ContextFlags & 0x10001) {
      int n = __snprintf_s(szLine, 0x400, -1, CRASH_REGISTER_FORMAT, "EBP", D2_CONTEXT_FIELD(sContext, Ebp));
      n += __snprintf_s(szLine + n, 0x400 - n, -1, CRASH_REGISTER_FORMAT, "ESP", D2_CONTEXT_FIELD(sContext, Esp));
      n += __snprintf_s(szLine + n, 0x400 - n, -1, CRASH_REGISTER_FORMAT, "EIP", D2_CONTEXT_FIELD(sContext, Eip));
      n += __snprintf_s(szLine + n, 0x400 - n, -1, "%6s:0x%08x", "FLG", sContext.EFlags);
      n += __snprintf_s(szLine + n, 0x400 - n, -1, "\n");
      n += __snprintf_s(szLine + n, 0x400 - n, -1, "%6s:0x%08x", "CS", sContext.SegCs);
      n += __snprintf_s(szLine + n, 0x400 - n, -1, "%6s:0x%08x", "SS", sContext.SegSs);
      __snprintf_s(szLine + n, 0x400 - n, -1, "\n\n");
      (*pOutputCallback)(pReport, szLine);
    }
    if (sContext.ContextFlags & 0x10004) {
      int n = __snprintf_s(szLine, 0x400, -1, "%6s:0x%08x", "DS", sContext.SegDs);
      n += __snprintf_s(szLine + n, 0x400 - n, -1, "%6s:0x%08x", "ES", sContext.SegEs);
      n += __snprintf_s(szLine + n, 0x400 - n, -1, "%6s:0x%08x", "FS", sContext.SegFs);
      n += __snprintf_s(szLine + n, 0x400 - n, -1, "%6s:0x%08x", "GS", sContext.SegGs);
      __snprintf_s(szLine + n, 0x400 - n, -1, "\n\n");
      (*pOutputCallback)(pReport, szLine);
    }
    if (sContext.ContextFlags & 0x10008) {
      int n = __snprintf_s(szLine, 0x400, -1, "%6s:0x%08x", "CTRL", D2_CONTEXT_FIELD(sContext, FloatSave).ControlWord);
      n += __snprintf_s(szLine + n, 0x400 - n, -1, "%6s:0x%08x", "STAT", D2_CONTEXT_FIELD(sContext, FloatSave).StatusWord);
      __snprintf_s(szLine + n, 0x400 - n, -1, "\n");
      (*pOutputCallback)(pReport, szLine);
      for (uint32_t i = 0; i < 8; i++) {
        // ST(i) is 10 bytes: the 64-bit mantissa, then the 16-bit sign and exponent.
        uint32_t dwLow = *(uint32_t*)&D2_CONTEXT_X87_AREA(sContext)[i * 10];
        uint32_t dwHigh = *(uint32_t*)&D2_CONTEXT_X87_AREA(sContext)[i * 10 + 4];
        union {
          uint32_t dwValue;
          uint16_t wValue;
        } uExponent;
        uExponent.dwValue = 0;
        uExponent.wValue = *(uint16_t*)&D2_CONTEXT_X87_AREA(sContext)[i * 10 + 8];
        int n = __snprintf_s(szLine, 0x400, -1, "%5s%d:0x%08x 0x%08x 0x%08x", "ST", i, dwLow, dwHigh, uExponent.dwValue);
        i++;
        uint32_t dwLow2 = *(uint32_t*)&D2_CONTEXT_X87_AREA(sContext)[i * 10];
        uint32_t dwHigh2 = *(uint32_t*)&D2_CONTEXT_X87_AREA(sContext)[i * 10 + 4];
        uExponent.wValue = *(uint16_t*)&D2_CONTEXT_X87_AREA(sContext)[i * 10 + 8];
        n += __snprintf_s(szLine + n, 0x400 - n, -1, "%5s%d:0x%08x 0x%08x 0x%08x", "ST", i, dwLow2, dwHigh2, uExponent.dwValue);
        __snprintf_s(szLine + n, 0x400 - n, -1, "\n");
        (*pOutputCallback)(pReport, szLine);
      }
      __snprintf_s(szLine, 0x400, -1, "\n");
      (*pOutputCallback)(pReport, szLine);
    }
    if (sContext.ContextFlags & 0x10020) {
      for (uint32_t i = 0; i < 8; i++) {
        uint32_t dwWord0 = *(uint32_t*)&D2_CONTEXT_X87_AREA(sContext)[i * 16];
        uint32_t dwWord1 = *(uint32_t*)&D2_CONTEXT_X87_AREA(sContext)[i * 16 + 4];
        uint32_t dwWord2 = *(uint32_t*)&D2_CONTEXT_X87_AREA(sContext)[i * 16 + 8];
        uint32_t dwWord3 = *(uint32_t*)&D2_CONTEXT_X87_AREA(sContext)[i * 16 + 12];
        int n = __snprintf_s(szLine, 0x400, -1, "%5s%d:0x%08x 0x%08x 0x%08x 0x%08x", "XMM", i, dwWord0, dwWord1, dwWord2, dwWord3);
        i++;
        uint32_t dwWord0b = *(uint32_t*)&D2_CONTEXT_X87_AREA(sContext)[i * 16];
        uint32_t dwWord1b = *(uint32_t*)&D2_CONTEXT_X87_AREA(sContext)[i * 16 + 4];
        uint32_t dwWord2b = *(uint32_t*)&D2_CONTEXT_X87_AREA(sContext)[i * 16 + 8];
        uint32_t dwWord3b = *(uint32_t*)&D2_CONTEXT_X87_AREA(sContext)[i * 16 + 12];
        n += __snprintf_s(szLine + n, 0x400 - n, -1, "%5s%d:0x%08x 0x%08x 0x%08x 0x%08x", "XMM", i, dwWord0b, dwWord1b, dwWord2b, dwWord3b);
        __snprintf_s(szLine + n, 0x400 - n, -1, "\n");
        (*pOutputCallback)(pReport, szLine);
      }
      __snprintf_s(szLine, 0x400, -1, "\n");
      (*pOutputCallback)(pReport, szLine);
    }
}

void __fastcall LogAllThreads(fnCrashOutputLine pOutputCallback, ::crashy::Report * pReport, DWORD dwSkipThreadId) {
    uint32_t dwCurrentPid;
    THREADENTRY32 threadEntry;
    memset(&threadEntry, 0, sizeof(threadEntry));
    threadEntry.dwSize = 0x1c;
    HANDLE hObject = (HANDLE)CreateToolhelp32Snapshot(4, 0);
    if (hObject == (HANDLE)-1) {
      return;
    }

    DWORD DVar1 = GetCurrentProcessId();
    int bThreadValid = Thread32First(hObject, &threadEntry);
    while (bThreadValid) {
      if (threadEntry.th32OwnerProcessID == DVar1 && threadEntry.th32ThreadID != dwSkipThreadId) {
        LogStackTrace(threadEntry.th32ThreadID, nullptr, pOutputCallback, pReport, '\x01', '\x01', 0);
        (*pOutputCallback)(pReport, "\n");
      }

      bThreadValid = Thread32Next(hObject, &threadEntry);
    }

    /* HANDLE hObject for CloseHandle */ CloseHandle(hObject);
}

} // namespace crashy

#endif

#if defined(_WIN32)
namespace crashy {
bool EnumModuleDebugInfo_TH32(int * pModuleList);

struct EnumModuleData : D2FogDebugModuleTableStrc {
  EnumModuleData() {
    D2FogDebugModuleEntryStrc* pEntry = aEntries;
    for (int i = _countof(aEntries) - 1; i >= 0; i--) {
      pEntry->pImageBase = nullptr;
      pEntry->nImageSize = 0;
      pEntry->dwPdbSignature = 0;
      // codegen-chosen: the GUID cleared through its own pointer, which gives the loop the original's second cursor
      ::GUID* const pGuid = &pEntry->guidPdb;
      pGuid->Data1 = 0;
      pGuid->Data2 = 0;
      pGuid->Data3 = 0;
      memset(pGuid->Data4, 0, sizeof(pGuid->Data4));
      pEntry->dwPdbAge = 0;
      pEntry->dwImageTimeDateStamp = 0;
      pEntry->dwTimestamp = 0;
      pEntry->szModuleName[0] = '\0';
      pEntry->szImagePath[0] = '\0';
      pEntry++;
    }
  }
};

void FormatModuleDebugInfo(char * szText, D2FogDebugModuleEntryStrc * pModule) {
    char szGuidStr[40];
    char szTimeStampSuffix[16];
    *szText = '\0';
    szTimeStampSuffix[0] = '\0';
    if (pModule->dwTimestamp > 0) {
      __snprintf_s(szTimeStampSuffix, 0x10, -1, " %8x", pModule->dwTimestamp);
    }

    __snprintf_s(szGuidStr, 0x28, -1, "{%08x-%04x-%04x-%02x%02x%02x%02x%02x%02x%02x%02x}", pModule->guidPdb.Data1, (uint32_t)pModule->guidPdb.Data2, (uint32_t)pModule->guidPdb.Data3, (uint32_t)pModule->guidPdb.Data4[0], (uint32_t)pModule->guidPdb.Data4[1], (uint32_t)pModule->guidPdb.Data4[2], (uint32_t)pModule->guidPdb.Data4[3], (uint32_t)pModule->guidPdb.Data4[4], (uint32_t)pModule->guidPdb.Data4[5], (uint32_t)pModule->guidPdb.Data4[6], (uint32_t)pModule->guidPdb.Data4[7]);
    __snprintf_s(szText, 0x400, -1, "DBG-MODULE<%p %08x \"%s\" \"%s\" %u %s %u %u%s>", pModule->pImageBase, pModule->nImageSize, pModule->szModuleName, pModule->szImagePath, pModule->dwPdbSignature, szGuidStr, pModule->dwPdbAge, pModule->dwImageTimeDateStamp, szTimeStampSuffix);
}

void __fastcall LogModules(fnCrashOutputLine pOutputCallback, ::crashy::Report * pReport) {
    EnumModuleData sModuleTable;
    char szLine[1024];
    sModuleTable.nCount = 0;
    int* pModuleList = (int*)&sModuleTable;
    if (!EnumModuleDebugInfo_PSAPI(pModuleList) && !EnumModuleDebugInfo_TH32(pModuleList)) {
      EnumModuleDebugInfo_Undocumented(pModuleList);
    }

    qsort(sModuleTable.aEntries, sModuleTable.nCount, sizeof(D2FogDebugModuleEntryStrc), sModuleCompareProc);
    for (uint32_t i = 0; i < sModuleTable.nCount; i++) {
      FormatModuleDebugInfo(szLine, &sModuleTable.aEntries[i]);
      size_t nLength = strlen(szLine);
      if (nLength >= sizeof(szLine) - 1) {
        szLine[sizeof(szLine) - 2] = '\n';
        szLine[sizeof(szLine) - 1] = '\0';
      } else {
        szLine[nLength] = '\n';
        szLine[nLength + 1] = '\0';
      }

      pOutputCallback(pReport, szLine);
    }
}

// The psapi walk: every module handle EnumProcessModules lists, with its base and base name.
bool __stdcall EnumModuleDebugInfo_PSAPI(int * pModuleList) {
    struct ModuleInfo {
      short * pBase;
      DWORD nSize;
      void * pEntry;
    };
    HANDLE hProcess = GetCurrentProcess();
    HMODULE hPsapi = LoadLibraryW(L"psapi.dll");
    if (!hPsapi) {
      return false;
    }

    pfnEnumProcessModules pEnumProcessModules = (pfnEnumProcessModules)GetProcAddress(hPsapi, "EnumProcessModules");
    pfnGetModuleInformation pGetModuleInformation = (pfnGetModuleInformation)GetProcAddress(hPsapi, "GetModuleInformation");
    pfnGetModuleBaseNameW pGetModuleBaseNameW = (pfnGetModuleBaseNameW)GetProcAddress(hPsapi, "GetModuleBaseNameW");
    if (pEnumProcessModules && pGetModuleInformation && pGetModuleBaseNameW) {
      DWORD nBytesNeeded;
      if ((*pEnumProcessModules)(hProcess, gaEnumProcessModuleHandles, sizeof(gaEnumProcessModuleHandles), &nBytesNeeded)) {
        const uint32_t nModuleCount = nBytesNeeded / sizeof(HMODULE);
        for (uint32_t nIndex = 0; nIndex < nModuleCount; nIndex++) {
          ModuleInfo tInfo;
          if ((*pGetModuleInformation)(hProcess, gaEnumProcessModuleHandles[nIndex], &tInfo, sizeof(tInfo))) {
            wchar_t wszName[0x104];
            if (!(*pGetModuleBaseNameW)(hProcess, gaEnumProcessModuleHandles[nIndex], (LPWSTR)wszName, 0x104)) {
              wszName[0] = L'\0';
            }
            if (!ExecuteEnumCallback(pModuleList, tInfo.pBase, (LPCWSTR)wszName, -1)) {
              break;
            }
          }
        }

        FreeLibrary(hPsapi);
        return true;
      }
    }

    FreeLibrary(hPsapi);
    return false;
}

bool EnumModuleDebugInfo_TH32(int * pModuleList) {
    int bHasModule;
    MODULEENTRY32W moduleEntry;
    HANDLE hSnapshot = (HANDLE)CreateToolhelp32Snapshot(8, 0);
    if (hSnapshot == (HANDLE)-1) {
      return false;
    }

    bool bAddOk;
    moduleEntry.dwSize = sizeof(moduleEntry);
    bHasModule = Module32FirstW(hSnapshot, &moduleEntry);
    while (true) {
      if (!bHasModule) {
        break;
      }

      bAddOk = ExecuteEnumCallback(pModuleList, (short *)moduleEntry.modBaseAddr, (LPCWSTR)moduleEntry.szModule, -1);
      if (!bAddOk) {
        break;
      }

      moduleEntry.dwSize = sizeof(moduleEntry);
      bHasModule = Module32NextW(hSnapshot, &moduleEntry);
    }

    /* HANDLE hObject for CloseHandle */ CloseHandle(hSnapshot);
    return true;
}

// Enumerates loaded modules into pModuleList: tries EnumModuleDebugInfo_PSAPI, then ...ViaToolhelp32, then tail-jumps to ...ViaPEB; returns the first success in AL.
// Provenance: asm 00404f20..00404f3f; unreferenced in 1.14d (LogModules inlines the same chain at 00402f1f).
bool __stdcall EnumerateModules(int * pModuleList) {
    bool bVar1 = EnumModuleDebugInfo_PSAPI(pModuleList);
    if (bVar1) {
      return bVar1;
    }

    bVar1 = EnumModuleDebugInfo_TH32(pModuleList);
    if (!bVar1) {
      bVar1 = EnumModuleDebugInfo_Undocumented(pModuleList);
      return bVar1;
    }

    return bVar1;
}
} // namespace crashy
#endif
