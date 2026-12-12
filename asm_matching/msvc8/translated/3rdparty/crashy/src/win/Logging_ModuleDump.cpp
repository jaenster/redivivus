// The module dump of src/win/Logging.cpp (00402c60, 00402ee0, 00402fe0) with the module enumeration
// code of src/win/Module.cpp (00404c60, 00404dc0, 00404f20).

#include "3rdparty/crashy/src/win/WinUtils.h"

#if defined(_WIN32)
namespace Fog { namespace _3rdparty { namespace crashy {
static bool EnumModuleDebugInfo_TH32(int * pModuleList);

namespace {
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
} // namespace

static void FormatModuleDebugInfo(char * szText, D2FogDebugModuleEntryStrc * pModule) {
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

void __fastcall LogModules(fnCrashOutputLine pOutputCallback, ::Fog::_3rdparty::crashy::Report * pReport) {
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

static bool EnumModuleDebugInfo_TH32(int * pModuleList) {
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
static bool __stdcall EnumerateModules(int * pModuleList) {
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
// Keeps the unreferenced 00404f20 in the image, as the original has it.
static void * keep_00404f20 = (0 ? (EnumerateModules(*(int * *)0), (void *)0) : (void *)0);
}}} // namespace Fog::_3rdparty::crashy
#endif
