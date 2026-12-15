// crashy src/win/DbgHelpLock.h: the scoped lock around calls into dbghelp.
// The constructor returns its argument (00401a40). All eleven unwind
// funclets of DebugHelp.cpp end in a jump to the destructor (00401a60).

#pragma once

#include "3rdparty/crashy/src/win/WinUtils.h"

namespace crashy { namespace NDebugHelp {

// Holds the dbghelp critical section for its scope. Every dbghelp wrapper takes it on entry and
// releases it on each return; the C++ EH frame and unwind entry of each holder are its destructor.
class CDbgHelpLock {
  public:
    CDbgHelpLock();
    ~CDbgHelpLock();

    // codegen-chosen: the symbol-name lookup (00401f10) enters the section through its second
    // name, lpStackTraceLockEnter (src/win/DebugHelp.cpp), which gives the original's registers
    explicit CDbgHelpLock(LPCRITICAL_SECTION pLock) { EnterCriticalSection(pLock); }
};

inline CDbgHelpLock::CDbgHelpLock() { EnterCriticalSection(&gDbgHelpCritSect); }

inline CDbgHelpLock::~CDbgHelpLock() { LeaveCriticalSection(&gDbgHelpCritSect); }

}} // namespace crashy::NDebugHelp
