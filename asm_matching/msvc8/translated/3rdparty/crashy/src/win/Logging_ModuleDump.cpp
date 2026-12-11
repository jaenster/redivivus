// The module dump (00402c60, 00402ee0, 00402fe0) with the Toolhelp walker it calls (00404dc0):
// crashy code built as an ordinary object, outside crashy's /LTCG link (asm_matching/msvc8/flags.tsv).
// The Toolhelp walker takes the module table in EDI, a convention VC8 gives a static function
// of the caller's own unit. So the unit holds functions of src/win/Logging.cpp (the dump) and of
// src/win/Module.cpp (the walkers 00404c60, 00404dc0, 00404f20).

#include "3rdparty/crashy/src/Utils.h"
#include "3rdparty/crashy/src/win/WinUtils.h"
#include "Source/Fog/Fog.h"
#include "Source/D2Headers/d2_platform.h"
#include "3rdparty/crashy/include/crashy/crashy.h"
#include "Source/Fog/Debug.h"
#include "Source/Fog/Engine/Application.h"
#include "Source/Fog/File.h"
#include "Source/D2Common/D2Common.h"

#if defined(_WIN32)
namespace Fog { namespace _3rdparty { namespace crashy { namespace EnumModuleData {
static D2FogDebugModuleTableStrc * EnumModuleData(D2FogDebugModuleTableStrc * pTable);
}}}} // namespace Fog::_3rdparty::crashy::EnumModuleData

namespace Fog { namespace _3rdparty { namespace crashy {
static bool EnumModuleDebugInfo_TH32(int * pModuleList);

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
    D2FogDebugModuleTableStrc sModuleTable;
    char szLine[1024];
    EnumModuleData::EnumModuleData(&sModuleTable);
    sModuleTable.nCount = 0;
    if (!EnumModuleDebugInfo_PSAPI((int*)&sModuleTable)) {
      if (!EnumModuleDebugInfo_TH32((int*)&sModuleTable)) {
        EnumModuleDebugInfo_Undocumented((int*)&sModuleTable);
      }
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

}}} // namespace Fog::_3rdparty::crashy

// EnumModuleData's constructor, built as a free function in a namespace named after the class.
namespace Fog { namespace _3rdparty { namespace crashy { namespace EnumModuleData {

// codegen-chosen: the table handed back, as the original leaves it in eax
static D2FogDebugModuleTableStrc * EnumModuleData(D2FogDebugModuleTableStrc * pTable) {
    D2FogDebugModuleEntryStrc* pEntryBase = pTable->aEntries;
    int nRemaining = 0xff;
    do {
      pEntryBase->pImageBase = 0;
      pEntryBase->nImageSize = 0;
      pEntryBase->dwPdbSignature = 0;
      // codegen-chosen: the GUID cleared through its own pointer, which gives the loop the original's second cursor
      ::GUID* const pGuid = &pEntryBase->guidPdb;
      pGuid->Data1 = 0;
      pGuid->Data2 = 0;
      pGuid->Data3 = 0;
      *(uint32_t*)&pGuid->Data4[0] = 0;
      *(uint32_t*)&pGuid->Data4[4] = 0;
      pEntryBase->dwPdbAge = 0;
      pEntryBase->dwImageTimeDateStamp = 0;
      pEntryBase->dwTimestamp = 0;
      pEntryBase->szModuleName[0] = 0;
      pEntryBase->szImagePath[0] = 0;
      pEntryBase++;
      nRemaining--;
    } while (nRemaining >= 0);
    return pTable;
}
}}}} // namespace Fog::_3rdparty::crashy::EnumModuleData

namespace Fog { namespace _3rdparty { namespace crashy {
// The psapi walk: every module handle EnumProcessModules lists, with its base and base name.
// codegen-chosen: no frame pointer, as the original's psapi walker
D2_VC8_OPTIMIZE("y", on)
bool __stdcall EnumModuleDebugInfo_PSAPI(int * pModuleList) {
    struct ModuleInfo {
      DEBUG_ModuleImage * pBase;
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
            D2_ALIGN8 wchar_t wszName[0x104]; // codegen-chosen: the original realigns this frame to 8
            if (!(*pGetModuleBaseNameW)(hProcess, gaEnumProcessModuleHandles[nIndex], (LPWSTR)wszName, 0x104)) {
              wszName[0] = L'\0';
            }
            if (!tInfo.pBase->ExecuteEnumCallback(pModuleList, (LPCWSTR)wszName, -1)) {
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
D2_VC8_OPTIMIZE_END

D2_VC8_OPTIMIZE("y", on) // codegen-chosen: no frame pointer, as the original's Toolhelp walker
static bool EnumModuleDebugInfo_TH32(int * pModuleList) {
    int bHasModule;
    D2_ALIGN8 MODULEENTRY32W moduleEntry; // codegen-chosen: the original realigns this frame to 8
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

      bAddOk = ((DEBUG_ModuleImage *)moduleEntry.modBaseAddr)->ExecuteEnumCallback(pModuleList, (LPCWSTR)moduleEntry.szModule, -1);
      if (!bAddOk) {
        break;
      }

      moduleEntry.dwSize = sizeof(moduleEntry);
      bHasModule = Module32NextW(hSnapshot, &moduleEntry);
    }

    /* HANDLE hObject for CloseHandle */ CloseHandle(hSnapshot);
    return true;
}
D2_VC8_OPTIMIZE_END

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
