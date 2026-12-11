// The module walk shared by crashyRoot.cpp and crashyRoot_ModuleDump.cpp.
#pragma once

#include "Source/D2Headers/d2_platform.h"

#ifndef RECON_FPTD_pfnEnumProcessModules
#define RECON_FPTD_pfnEnumProcessModules
typedef BOOL (__stdcall *pfnEnumProcessModules)(HANDLE hProcess, void * lphModule, DWORD cb, LPDWORD lpcbNeeded);
#endif
#ifndef RECON_FPTD_pfnGetModuleInformation
#define RECON_FPTD_pfnGetModuleInformation
typedef BOOL (__stdcall *pfnGetModuleInformation)(HANDLE hProcess, void * hModule, void * lpmodinfo, DWORD cb);
#endif
#ifndef RECON_FPTD_pfnGetModuleBaseNameW
#define RECON_FPTD_pfnGetModuleBaseNameW
typedef DWORD (__stdcall *pfnGetModuleBaseNameW)(HANDLE hProcess, void * hModule, LPWSTR lpBaseName, DWORD nSize);
#endif

#if defined(_WIN32)
extern HMODULE gaEnumProcessModuleHandles[1024];
#endif

namespace Fog { namespace _3rdparty { namespace crashy {
// A loaded module's image, as the walkers hand it to ExecuteEnumCallback: the image base travels in
// ECX and the rest on the stack, the original's convention for 00404ab0.
// codegen-chosen: a member function, the declared convention that puts the image base in ECX
struct DEBUG_ModuleImage {
  bool ExecuteEnumCallback(int * pModuleList, LPCWSTR szModulePath, int32_t nPathLength);
};
}}} // namespace Fog::_3rdparty::crashy
