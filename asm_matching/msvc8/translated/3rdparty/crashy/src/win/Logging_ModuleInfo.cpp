// ModuleInfo (00402bc0): a thiscall-shaped constructor of the 0x228-byte
// D2FogDebugModuleEntryStrc. An ordinary object's COMDAT that the link kept
// among crashy's /LTCG code (evidence/flags.md "/GL for crashy"), so built without /GL.

#include "3rdparty/crashy/src/win/WinUtils.h"

// ModuleInfo's constructor, built as a free function in a namespace named after the class.
namespace Fog { namespace _3rdparty { namespace crashy { namespace ModuleInfo {
D2SkillsTxt * __fastcall ModuleInfo(D2SkillsTxt * pSkillsTxt) {
    *(uint32_t*)pSkillsTxt = 0;
    *(uint32_t*)pSkillsTxt->aFlagBytes = 0;
    pSkillsTxt->EMaxLev[3] = 0;
    pSkillsTxt->EMaxLev[4] = 0;
    *(uint16_t*)&pSkillsTxt->EDmgSymPerCalc = 0;
    *(uint16_t*)((intptr_t)&pSkillsTxt->EDmgSymPerCalc + 2) = 0;
    pSkillsTxt->ELen = 0;
    pSkillsTxt->ELevLen[0] = 0;
    pSkillsTxt->ELevLen[1] = 0;
    pSkillsTxt->ELevLen[2] = 0;
    pSkillsTxt->ELenSymPerCalc = 0;
    pSkillsTxt->aFlagBytes[4] = 0;
    *(uint8_t*)&pSkillsTxt->tgtoverlay = 0;
    return pSkillsTxt;
}
}}}} // namespace Fog::_3rdparty::crashy::ModuleInfo

#if defined(_WIN32)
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
}}} // namespace Fog::_3rdparty::crashy
#endif
