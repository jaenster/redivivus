// The module walk shared by crashyRoot.cpp and crashyRoot_ModuleDump.cpp.
#pragma once

#include "Source/D2Headers/d2_platform.h"

namespace Fog::Engine::Application {
// A loaded module's image, as the walkers hand it to AddModuleToList: the image base travels in
// ECX and the rest on the stack, the original's convention for 00404ab0.
// codegen-chosen: a member function, the declared convention that puts the image base in ECX
struct DEBUG_ModuleImage {
  bool AddModuleToList(int * pModuleList, LPCWSTR szModulePath, int32_t nPathLength);
};
} // namespace Fog::Engine::Application
