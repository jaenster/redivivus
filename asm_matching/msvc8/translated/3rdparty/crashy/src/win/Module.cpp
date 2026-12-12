// crashy src/win/Module.cpp: the module walk: PE headers, debug directories, the loader lists.
// 1.14d 004046d0-0040505a; the functions are in 1.14d address order.

#include "3rdparty/crashy/src/win/WinUtils.h"

HMODULE gaEnumProcessModuleHandles[1024] = {0}; D2_GLOBAL_GUARD(gaEnumProcessModuleHandles, "gaEnumProcessModuleHandles");

namespace Fog { namespace _3rdparty { namespace crashy {

static uint8_t ExtractDebugInfo(CV_INFO_PDB20 * pDebugRecord, D2FogDebugModuleEntryStrc * pModuleInfo);

static uint8_t ExtractDebugInfo(CV_INFO_PDB70 * pDebugRecord, D2FogDebugModuleEntryStrc * pModuleInfo);

}}} // namespace Fog::_3rdparty::crashy

namespace Fog { namespace Engine { namespace Application {

// The PE image, PEB loader list and ToolHelp walks are Windows-only: the Mac binary reads its images through dyld. That code is under `#if defined(_WIN32)`.

}}} // namespace Fog::Engine::Application

#if defined(_WIN32)
namespace Fog { namespace Engine { namespace Application {

struct _TEB * Unknown1() {
    return NtCurrentTeb();
}

}}} // namespace Fog::Engine::Application

#endif

namespace Fog { namespace _3rdparty { namespace crashy { namespace internal {

// The file-name part of szPath (EDI): what follows the last '/', '\' or ':'. Nothing in 1.14d calls it.
static char * GetPathLeaf(char * szPath) {
    char* pSeparator = 0;
    char* pFound = strrchr(szPath, '/');
    if (pFound && pFound > pSeparator) {
      pSeparator = pFound;
    }

    pFound = strrchr(szPath, '\\');
    if (pFound && pFound > pSeparator) {
      pSeparator = pFound;
    }

    pFound = strrchr(szPath, ':');
    if (pFound && pFound > pSeparator) {
      pSeparator = pFound;
    }

    return pSeparator ? pSeparator + 1 : szPath;
}

}}}} // namespace Fog::_3rdparty::crashy::internal

namespace Fog { namespace _3rdparty { namespace crashy {

static uint32_t CheckPE32(short * nMagic) {
    if (*nMagic == 0x10b) {
      return 1;
    }

    return *nMagic == 0x20b ? 0x2 : 0;
}

}}} // namespace Fog::_3rdparty::crashy

#if defined(_WIN32)
namespace Fog { namespace _3rdparty { namespace crashy {

// Whether pDosHeader (ESI) is readable and carries the MZ signature. Nothing in 1.14d calls it.
static bool CheckDosHeader(IMAGE_DOS_HEADER * pDosHeader) {
    if (IsBadReadPtr(pDosHeader, sizeof(IMAGE_DOS_HEADER))) {
      return false;
    }
    if (pDosHeader->e_magic != IMAGE_DOS_SIGNATURE) {
      return false;
    }

    return true;
}

// Whether pNtHeader (ESI) is readable, carries the PE signature and has a known optional header. Nothing in 1.14d calls it.
static bool CheckNtHeaders(IMAGE_NT_HEADERS32 * pNtHeader) {
    if (IsBadReadPtr(pNtHeader, sizeof(pNtHeader->Signature))) {
      return false;
    }
    if (pNtHeader->Signature != IMAGE_NT_SIGNATURE) {
      return false;
    }
    if (IsBadReadPtr(&pNtHeader->FileHeader, sizeof(pNtHeader->FileHeader))) {
      return false;
    }
    if (IsBadReadPtr(&pNtHeader->OptionalHeader, pNtHeader->FileHeader.SizeOfOptionalHeader)) {
      return false;
    }
    if (!CheckPE32((short*)&pNtHeader->OptionalHeader)) {
      return false;
    }

    return true;
}

// codegen-chosen: a forced-inline twin of DEBUG_IsValidDebugDirectorySize, which the original expands here
static __forceinline bool __stdcall DEBUG_IsValidDebugDirectorySizeInline(uint32_t nDirSize) {
    return nDirSize >= 0x1c ? true : false;
}

// codegen-chosen: the entry copied whole, both stores volatile so the size is stored first and read back
// through its pointer, as the original does without knowing the caller's two slots apart
static __forceinline bool DEBUG_ReadDebugDirectoryEntry(IMAGE_DATA_DIRECTORY * pDir, uint32_t * pnRVA, uint32_t * pnSize) {
    IMAGE_DATA_DIRECTORY tDir = *pDir;
    *(volatile uint32_t*)pnSize = tDir.Size;
    *(volatile uint32_t*)pnRVA = tDir.VirtualAddress;
    return (!tDir.VirtualAddress && !tDir.Size) || (tDir.VirtualAddress && *pnSize >= 0x1c);
}

// codegen-chosen: the header first and the size last, the order /LTCG gives EAX, ESI and EDX as the original
static bool GetDebugDirectoryRVA(short * pOptHeader, int * pnRVA, uint32_t * pnSize) {
    int nDirRVA;
    // codegen-chosen: the image kind as one value, 1 or 2 or 0, tested apart, as the original's ECX holds it
    int nKind;
    if (*pOptHeader == 0x10b) {
      nKind = 1;
    } else if (*pOptHeader == 0x20b) {
      nKind = 2;
    } else {
      nKind = 0;
    }
    if (!nKind) {
      return false;
    }
    nDirRVA = nKind;

    *pnRVA = 0;
    *pnSize = -1;
    if (nDirRVA == 2) {
      IMAGE_OPTIONAL_HEADER64* pHeader64 = (IMAGE_OPTIONAL_HEADER64*)pOptHeader;
      return pHeader64->NumberOfRvaAndSizes > 6 && DEBUG_ReadDebugDirectoryEntry(&pHeader64->DataDirectory[IMAGE_DIRECTORY_ENTRY_DEBUG], (uint32_t*)pnRVA, pnSize);
    }
    IMAGE_OPTIONAL_HEADER32* pHeader32 = (IMAGE_OPTIONAL_HEADER32*)pOptHeader;
    return pHeader32->NumberOfRvaAndSizes > 6 && DEBUG_ReadDebugDirectoryEntry(&pHeader32->DataDirectory[IMAGE_DIRECTORY_ENTRY_DEBUG], (uint32_t*)pnRVA, pnSize);
}

}}} // namespace Fog::_3rdparty::crashy

#endif

namespace Fog { namespace Engine { namespace Application {

bool __stdcall DEBUG_IsValidDebugDirectorySize(uint32_t nDirSize) {
    return nDirSize >= 0x1c ? true : false;
}

}}} // namespace Fog::Engine::Application

#if defined(_WIN32)
namespace Fog { namespace _3rdparty { namespace crashy {

// An NB10 record's signature into pModuleInfo (EAX), with no GUID. Nothing in 1.14d calls it.
static void CopySignature(D2FogDebugModuleEntryStrc * pModuleInfo, CV_INFO_PDB20 * pDebugRecord) {
    pModuleInfo->dwPdbSignature = pDebugRecord->Signature;
    memset(&pModuleInfo->guidPdb, 0, sizeof(pModuleInfo->guidPdb));
}

// An RSDS record's GUID (EAX) into pModuleInfo. Nothing in 1.14d calls it.
static void CopySignature(D2FogDebugModuleEntryStrc * pModuleInfo, CV_INFO_PDB70 * pDebugRecord) {
    pModuleInfo->guidPdb = pDebugRecord->Signature;
}

}}} // namespace Fog::_3rdparty::crashy

#endif

namespace Fog { namespace _3rdparty { namespace crashy {

static uint8_t __fastcall GetDebugInfo(uint32_t nDataSize, uint32_t * pDebugData, D2FogDebugModuleEntryStrc * pModuleInfoOut) {
    uint8_t bVar1;
    if (nDataSize < 4) {
      return 0;
    }

    BOOL BVar2 = IsBadReadPtr(pDebugData, nDataSize);
    if (BVar2) {
      return 0;
    }
    if (*pDebugData == 0x3031424e) {
      bVar1 = ExtractDebugInfo((CV_INFO_PDB20*)pDebugData, pModuleInfoOut);
      return bVar1;
    }
    if (*pDebugData == 0x53445352) {
      bVar1 = ExtractDebugInfo((CV_INFO_PDB70*)pDebugData, pModuleInfoOut);
      return bVar1;
    }

    return 0;
}

static uint8_t __stdcall GetFirstDebugInfo(uint32_t nCount, uint8_t * nBaseAddress, uint8_t * pDirEntries, D2FogDebugModuleEntryStrc * pOutput) {
    uint32_t nEntries = nCount / 0x1c;
    uint32_t nIter = 0;
    if (nEntries) {
      int* pEntry = (int*)(pDirEntries + 0xc);
      do {
        CV_INFO_PDB70* pDebugData = (CV_INFO_PDB70*)(nBaseAddress + pEntry[2]);
        if (*pEntry == 2 && (uint32_t)pEntry[1] >= 4 && !IsBadReadPtr(pDebugData, pEntry[1])) {
          uint8_t bFound;
          if (pDebugData->CvSignature == 0x3031424e) {
            bFound = ExtractDebugInfo((CV_INFO_PDB20*)pDebugData, pOutput);
          } else if (pDebugData->CvSignature == 0x53445352) {
            bFound = ExtractDebugInfo(pDebugData, pOutput);
          } else {
            bFound = 0;
          }
          if (bFound) {
            return 1;
          }
        }

        nIter++;
        pEntry += 7;
      } while (nIter < nEntries);
    }

    return 0;
}

}}} // namespace Fog::_3rdparty::crashy

#if defined(_WIN32)
namespace Fog { namespace _3rdparty { namespace crashy {

// codegen-chosen: forced-inline twins of CheckDosHeader and CheckNtHeaders, which the
// original expands into GetModuleDebugInfo with a return block of its own after each
static __forceinline bool DEBUG_IsValidDosHeaderInline(IMAGE_DOS_HEADER * pDosHeader) {
    if (IsBadReadPtr(pDosHeader, sizeof(IMAGE_DOS_HEADER))) {
      return false;
    }
    if (pDosHeader->e_magic != IMAGE_DOS_SIGNATURE) {
      return false;
    }
    return true;
}

static __forceinline bool DEBUG_IsValidNtHeadersInline(IMAGE_NT_HEADERS32 * pNtHeader) {
    if (IsBadReadPtr(pNtHeader, sizeof(pNtHeader->Signature))) {
      return false;
    }
    if (pNtHeader->Signature != IMAGE_NT_SIGNATURE) {
      return false;
    }
    if (IsBadReadPtr(&pNtHeader->FileHeader, sizeof(pNtHeader->FileHeader))) {
      return false;
    }
    if (IsBadReadPtr(&pNtHeader->OptionalHeader, pNtHeader->FileHeader.SizeOfOptionalHeader)) {
      return false;
    }
    if (!CheckPE32((short*)&pNtHeader->OptionalHeader)) {
      return false;
    }
    return true;
}

static uint8_t __stdcall GetModuleDebugInfo(D2FogDebugModuleEntryStrc * ppModuleBase, short * pModuleBase) {
    ppModuleBase->pImageBase = pModuleBase;
    if (!DEBUG_IsValidDosHeaderInline((IMAGE_DOS_HEADER*)pModuleBase)) {
      return 0;
    }
    IMAGE_NT_HEADERS32* pNtHeader = (IMAGE_NT_HEADERS32*)((char*)pModuleBase + ((IMAGE_DOS_HEADER*)pModuleBase)->e_lfanew);
    if (!DEBUG_IsValidNtHeadersInline(pNtHeader)) {
      return 0;
    }

    ppModuleBase->nImageSize = pNtHeader->OptionalHeader.SizeOfImage;
    ppModuleBase->dwImageTimeDateStamp = pNtHeader->FileHeader.TimeDateStamp;
    if (pModuleBase[0x1c] == -0x48b1 && pModuleBase[0x1d] == 0x2d98) {
      // codegen-chosen: the two 16-bit halves read apart and joined, as the original loads them
      ppModuleBase->dwTimestamp = ((uint32_t)(uint16_t)pModuleBase[0x1b] << 16) + (uint16_t)pModuleBase[0x1a];
      if (ppModuleBase->dwTimestamp) {
        ppModuleBase->dwTimestamp *= -0x2358a45;
      }
    }

    int nDirRVA = 0;
    uint32_t nDirSize = 0;
    bool bVar1 = GetDebugDirectoryRVA((short int*)&pNtHeader->OptionalHeader, &nDirRVA, &nDirSize);
    uint32_t nCount = nDirSize;
    if (bVar1 && nDirRVA && nDirSize) {
      uint8_t* pDebugDir;
      pDebugDir = (uint8_t*)(nDirRVA + (char*)pModuleBase);
      BOOL bIsBadPtr = IsBadReadPtr(pDebugDir, nDirSize);
      if (!bIsBadPtr && nCount >= 0x1c) {
        GetFirstDebugInfo(nCount, (uint8_t*)pModuleBase, pDebugDir, ppModuleBase);
      }
    }

    return 1;
}

// Adds a loaded module to the crash dump module list by parsing PE headers
bool DEBUG_ModuleImage::ExecuteEnumCallback(int * pModuleList, LPCWSTR szModulePath, int32_t nPathLength) {
    short * pModuleBase = (short *)this;
    D2FogDebugModuleEntryStrc aModuleInfo;
    aModuleInfo.pImageBase = 0;
    aModuleInfo.nImageSize = 0;
    aModuleInfo.dwPdbSignature = 0;
    aModuleInfo.guidPdb.Data1 = 0;
    aModuleInfo.guidPdb.Data2 = 0;
    aModuleInfo.guidPdb.Data3 = 0;
    *(uint32_t*)&aModuleInfo.guidPdb.Data4[0] = 0;
    *(uint32_t*)&aModuleInfo.guidPdb.Data4[4] = 0;
    aModuleInfo.dwPdbAge = 0;
    aModuleInfo.dwImageTimeDateStamp = 0;
    aModuleInfo.dwTimestamp = 0;
    aModuleInfo.szModuleName[0] = '\0';
    aModuleInfo.szImagePath[0] = '\0';
    nPathLength = WideCharToMultiByte(0xfde9, 0, szModulePath, nPathLength, aModuleInfo.szModuleName, 0x100, (LPCSTR)0x0, (LPBOOL)0x0);
    if (nPathLength < 0) {
      aModuleInfo.szModuleName[0] = '\0';
    } else if ((uint32_t)nPathLength > 0xff) {
      aModuleInfo.szModuleName[0xff] = '\0';
    } else {
      aModuleInfo.szModuleName[nPathLength] = '\0';
    }

    char* pBasename = 0;
    char* pDst = strrchr(aModuleInfo.szModuleName, 0x2f);
    if ((uintptr_t)pDst > 0) {
      pBasename = pDst;
    }

    pDst = strrchr(aModuleInfo.szModuleName, 0x5c);
    if (pDst && pDst > pBasename) {
      pBasename = pDst;
    }

    pDst = strrchr(aModuleInfo.szModuleName, 0x3a);
    if (pDst && pDst > pBasename) {
      pBasename = pDst;
    }
    if (pBasename) {
      pBasename++;
    } else {
      pBasename = aModuleInfo.szModuleName;
    }

    // The whole 0x100-byte name moves down to the basename, as the original's rep movsd does. The
    // basename lies at or after the start of the same buffer, so the two ranges overlap and the
    // copy has to run forward: each dword is read before it is overwritten.
#if defined(_MSC_VER) && _MSC_VER < 1800
    // codegen-chosen: VC8 expands this memcpy in place as the forward rep movsd
    memcpy(aModuleInfo.szModuleName, pBasename, sizeof(aModuleInfo.szModuleName));
#else
    // memcpy between overlapping ranges is undefined, so other compilers get the forward loop.
    pDst = aModuleInfo.szModuleName;
    for (int nCopyCount = sizeof(aModuleInfo.szModuleName) / sizeof(uint32_t); nCopyCount; nCopyCount--) {
      *(uint32_t*)pDst = *(uint32_t*)pBasename;
      pBasename += sizeof(uint32_t);
      pDst += sizeof(uint32_t);
    }
#endif

    uint8_t bVar1 = GetModuleDebugInfo(&aModuleInfo, pModuleBase);
    if (!bVar1) {
      return true;
    }
    if (!pModuleList) {
      return false;
    }

    D2FogDebugModuleTableStrc* pTable = (D2FogDebugModuleTableStrc*)pModuleList;
    memcpy(&pTable->aEntries[pTable->nCount], &aModuleInfo, sizeof(aModuleInfo));
    pTable->nCount++;
    if (pTable->nCount >= 0x100) {
      return false;
    }

    return true;
}

}}} // namespace Fog::_3rdparty::crashy

#endif

namespace Fog { namespace _3rdparty { namespace crashy {

// The loader structures EnumModuleDebugInfo_Undocumented walks, declared up to the last field it reads.
// The VC8 Platform SDK's winternl.h hides every one of these fields behind Reserved arrays.
struct D2LdrUnicodeStringStrc {
    uint16_t nLength;
    uint16_t nMaximumLength;
    LPCWSTR wszBuffer;
};

}}} // namespace Fog::_3rdparty::crashy

#if defined(_WIN32)
namespace Fog { namespace _3rdparty { namespace crashy {

// LDR_DATA_TABLE_ENTRY seen from its InMemoryOrderLinks member, which is what the list links point at.
struct D2LdrMemOrderEntryStrc {
    LIST_ENTRY tInMemoryOrderLinks;
    LIST_ENTRY tInInitializationOrderLinks;
    void* pDllBase;
    void* pEntryPoint;
    uint32_t nSizeOfImage;
    D2LdrUnicodeStringStrc tFullDllName;
};

struct D2PebLdrDataStrc {
    uint32_t nLength;
    uint32_t bInitialized;
    void* hSsHandle;
    LIST_ENTRY tInLoadOrderModuleList;
    LIST_ENTRY tInMemoryOrderModuleList;
};

struct D2PebStrc {
    uint8_t aReserved1[2];
    uint8_t bBeingDebugged;
    uint8_t aReserved2[1];
    void* aReserved3[2];
    D2PebLdrDataStrc* pLdr;
};

struct D2TebStrc {
    void* aReserved1[12];
    D2PebStrc* pProcessEnvironmentBlock;
};

static_assert(sizeof(void*) != 4 || offsetof(D2TebStrc, pProcessEnvironmentBlock) == 0x30, "TEB.ProcessEnvironmentBlock");

static_assert(sizeof(void*) != 4 || offsetof(D2PebStrc, pLdr) == 0x0c, "PEB.Ldr");

static_assert(sizeof(void*) != 4 || offsetof(D2PebLdrDataStrc, tInMemoryOrderModuleList) == 0x14, "PEB_LDR_DATA.InMemoryOrderModuleList");

static_assert(sizeof(void*) != 4 || offsetof(D2LdrMemOrderEntryStrc, pDllBase) == 0x10, "LDR_DATA_TABLE_ENTRY.DllBase");

static_assert(sizeof(void*) != 4 || offsetof(D2LdrMemOrderEntryStrc, tFullDllName) == 0x1c, "LDR_DATA_TABLE_ENTRY.FullDllName");

static_assert(sizeof(void*) != 8 || (offsetof(D2TebStrc, pProcessEnvironmentBlock) == 0x60 && offsetof(D2PebStrc, pLdr) == 0x18 && offsetof(D2PebLdrDataStrc, tInMemoryOrderModuleList) == 0x20 && offsetof(D2LdrMemOrderEntryStrc, pDllBase) == 0x20 && offsetof(D2LdrMemOrderEntryStrc, tFullDllName) == 0x38), "64-bit loader layout");

bool __fastcall EnumModuleDebugInfo_Undocumented(int * pModuleList) {
    HMODULE hNtdll = GetModuleHandleW(L"ntdll.dll");
    if (!hNtdll) {
      return false;
    }

    // __try / __except (EXCEPTION_EXECUTE_HANDLER): scope table 00702430; a fault in the loader list ends the walk
    D2_SEH_TRY
      D2PebLdrDataStrc* pLdr = ((D2TebStrc*)NtCurrentTeb())->pProcessEnvironmentBlock->pLdr;
      LIST_ENTRY* pListHead = &pLdr->tInMemoryOrderModuleList;
      for (LIST_ENTRY* pLink = pListHead->Flink; pLink != pListHead; pLink = pLink->Flink) {
        D2LdrMemOrderEntryStrc* pEntry = (D2LdrMemOrderEntryStrc*)pLink;
        if (!((DEBUG_ModuleImage *)pEntry->pDllBase)->ExecuteEnumCallback(pModuleList, pEntry->tFullDllName.wszBuffer, (uint32_t)pEntry->tFullDllName.nLength)) {
          break;
        }
      }
    D2_SEH_EXCEPT(EXCEPTION_EXECUTE_HANDLER)
    D2_SEH_END

    return true;
}

static void __stdcall GetDebugDirectoryDetails(uint32_t dwParam, uint32_t * pnRVA, uint32_t * pnSize, uint8_t * pOptHeader) {
    IMAGE_OPTIONAL_HEADER64* pOptHeader64 = (IMAGE_OPTIONAL_HEADER64*)pOptHeader; // steer-ok: winnt.h IMAGE_OPTIONAL_HEADER64
    if (pOptHeader64->NumberOfRvaAndSizes > 6) {
      IMAGE_DATA_DIRECTORY dir = pOptHeader64->DataDirectory[6];
      *pnRVA = dir.VirtualAddress;
      *pnSize = dir.Size;
    }
}

}}} // namespace Fog::_3rdparty::crashy

#endif

namespace Fog { namespace _3rdparty { namespace crashy {

static void __stdcall GetDebugDirectoryDetails(uint32_t dwUnused, uint32_t * pnRVA, uint32_t * pnSize, IMAGE_OPTIONAL_HEADER32 * pOptHeader) {
    if (pOptHeader->NumberOfRvaAndSizes > 6) {
      IMAGE_DATA_DIRECTORY dir = pOptHeader->DataDirectory[6];
      *pnRVA = dir.VirtualAddress;
      *pnSize = dir.Size;
    }
}

}}} // namespace Fog::_3rdparty::crashy

#if defined(_WIN32)
namespace Fog { namespace _3rdparty { namespace crashy {

static uint8_t ExtractDebugInfo(CV_INFO_PDB20 * pDebugRecord, D2FogDebugModuleEntryStrc * pModuleInfo) {
    BOOL bIsBadPtr = IsBadReadPtr(pDebugRecord, 0x14);
    if (bIsBadPtr) {
      return 0;
    }

    /* UINT_PTR ucchMax for IsBadStringPtrA */ /* LPCSTR lpsz for IsBadStringPtrA */ bIsBadPtr = IsBadStringPtrA((LPCSTR)(pDebugRecord + 1), 0x104);
    if (bIsBadPtr) {
      return 0;
    }

    strncpy_s(pModuleInfo->szImagePath, 0x100, (char*)(pDebugRecord + 1), -1);
    pModuleInfo->dwPdbAge = pDebugRecord->Age;
    pModuleInfo->dwPdbSignature = pDebugRecord->Signature;
    memset(&pModuleInfo->guidPdb, 0, sizeof(pModuleInfo->guidPdb));
    return 1;
}

static uint8_t ExtractDebugInfo(CV_INFO_PDB70 * pDebugRecord, D2FogDebugModuleEntryStrc * pModuleInfo) {
    if (IsBadReadPtr(pDebugRecord, 0x1c)) {
      return 0;
    }
    if (IsBadStringPtrA((LPCSTR)(pDebugRecord + 1), 0x104)) {
      return 0;
    }

    strncpy_s(pModuleInfo->szImagePath, 0x100, (char*)(pDebugRecord + 1), -1);
    pModuleInfo->dwPdbAge = pDebugRecord->Age;
    pModuleInfo->guidPdb = pDebugRecord->Signature;
    return 1;
}

}}} // namespace Fog::_3rdparty::crashy

#endif

namespace Fog { namespace _3rdparty { namespace crashy {

static void * keep_004048c0 = (0 ? (GetDebugInfo(*(uint32_t *)0, *(uint32_t * *)0, *(D2FogDebugModuleEntryStrc * *)0), (void *)0) : (void *)0);

}}} // namespace Fog::_3rdparty::crashy

#if defined(_WIN32)
namespace Fog { namespace _3rdparty { namespace crashy {

static void * keep_00404f40 = (0 ? (GetDebugDirectoryDetails(*(uint32_t *)0, *(uint32_t * *)0, *(uint32_t * *)0, *(uint8_t * *)0), (void *)0) : (void *)0);

}}} // namespace Fog::_3rdparty::crashy

#endif

namespace Fog { namespace _3rdparty { namespace crashy {

static void * keep_00404f60 = (0 ? (GetDebugDirectoryDetails(*(uint32_t *)0, *(uint32_t * *)0, *(uint32_t * *)0, *(IMAGE_OPTIONAL_HEADER32 * *)0), (void *)0) : (void *)0);

static void * keep_004046e0 = (0 ? (internal::GetPathLeaf(*(char * *)0), (void *)0) : (void *)0);

}}} // namespace Fog::_3rdparty::crashy

#if defined(_WIN32)
namespace Fog { namespace _3rdparty { namespace crashy {

static void * keep_00404760 = (0 ? (CheckDosHeader(*(IMAGE_DOS_HEADER * *)0), (void *)0) : (void *)0);

static void * keep_00404780 = (0 ? (CheckNtHeaders(*(IMAGE_NT_HEADERS32 * *)0), (void *)0) : (void *)0);

static void * keep_00404860 = (0 ? (CopySignature(*(D2FogDebugModuleEntryStrc * *)0, *(CV_INFO_PDB20 * *)0), (void *)0) : (void *)0);

static void * keep_00404890 = (0 ? (CopySignature(*(D2FogDebugModuleEntryStrc * *)0, *(CV_INFO_PDB70 * *)0), (void *)0) : (void *)0);

}}} // namespace Fog::_3rdparty::crashy

#endif
