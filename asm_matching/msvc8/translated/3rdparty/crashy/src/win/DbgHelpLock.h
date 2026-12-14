// crashy src/win/DbgHelpLock.h: the lock around crashy's calls into dbghelp, which is not
// thread-safe. src/win/DebugHelp.cpp and the stack trace lookups (src/win/Logging_StackTrace.cpp)
// hold it.
// 1.14d 00401a40 (the constructor) and 00401a60 (the destructor).
//
// The binary shows one class, not two free functions: 00401a40 returns its stack argument
// (mov eax,[ebp+8]; ret 4), a constructor returning this, and 00401a60 is the target of the bare
// jmp in every lock holder's unwind funclet (006ca570-006ca6c0), DebugHelp.cpp's wrappers and the
// three lookups of Logging_StackTrace.cpp alike: one destructor for both files. Nothing calls
// 00401a40; it is the out-of-line copy the /LTCG code generator keeps, with a convention of its own.
// codegen-chosen: included where each file defined the class before, not at the top: the /GL
// object of each file changes with the position of the definition.

#pragma once

#include "3rdparty/crashy/src/win/WinUtils.h"

namespace Fog { namespace _3rdparty { namespace crashy { namespace NDebugHelp {

// Holds the dbghelp critical section for its scope. Every dbghelp wrapper takes it on entry and
// releases it on each return; the C++ EH frame and unwind entry of each holder are its destructor.
class CDbgHelpLock {
  public:
    CDbgHelpLock() { EnterCriticalSection(&gDbgHelpCritSect); }
    // codegen-chosen: the symbol-name lookup (00401f10) enters the section through its second
    // name, lpStackTraceLockEnter (src/win/Logging_StackTrace.cpp), which gives the original's registers
    explicit CDbgHelpLock(LPCRITICAL_SECTION pLock) { EnterCriticalSection(pLock); }
    ~CDbgHelpLock() { LeaveCriticalSection(&gDbgHelpCritSect); }
};

}}}} // namespace Fog::_3rdparty::crashy::NDebugHelp
