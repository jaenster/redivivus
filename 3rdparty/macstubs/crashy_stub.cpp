// LINK STUB, not Blizzard's crashy.
//
// The 1.14d Mac binary carries crashy, Blizzard's crash reporter (3rdParty/crashy in Blizzard's
// tree, with contrib/mach_star/mach_override inside; no public copy exists). Reconstructing it
// is a separate task. Fog's ErrorManager references the symbols below; this file defines them
// with the signatures the references mangle to, so the Mac objects link. None of them reports
// anything: no report is opened, no backtrace is written, no crash callback is installed, and
// a debugger is never detected.
//
// Mac-only: compiled by cmake/mac.cmake (d2_mac_link_deps), never by the Windows build.
// The guard keeps these plain-call declarations out of the VC8 translation, which would
// otherwise read Report.cpp's __thiscall open, close, is_open and add_attachment as __cdecl.
#if !defined(_WIN32)

#include "3rdparty/crashy/include/crashy/crashy.h"

typedef void (*CrashyWriteLine)(Fog::_3rdparty::crashy::Report*, char*);

extern "C" void D2CRASH_ReportHalt(int nLine, void * nAddress) {
    (void)nLine; (void)nAddress;
}

namespace Fog { namespace Src { namespace ErrorManager {
void CRASH_InitCrashReporter() {}
void CRASHY_Exit(int nExitCode) { (void)nExitCode; }
void CRASHY_WriteModules(CrashyWriteLine pfnWrite, Fog::_3rdparty::crashy::Report* pReport) { (void)pfnWrite; (void)pReport; }
unsigned CRASHY_GetCurrentThread() { return 0; }
void CRASHY_SetCrashCallback(void* pCallback, void* pUserData) { (void)pCallback; (void)pUserData; }
void CRASHY_WriteFrameBacktrace(unsigned nFrames, void** ppFrames, unsigned nSkip, CrashyWriteLine pfnWrite,
                                Fog::_3rdparty::crashy::Report* pReport) {
    (void)nFrames; (void)ppFrames; (void)nSkip; (void)pfnWrite; (void)pReport;
}
void CRASHY_WriteThreadBacktrace(unsigned nThreadId, void* pContext, CrashyWriteLine pfnWrite, Fog::_3rdparty::crashy::Report* pReport,
                                 char bFlagA, char bFlagB, int nSkip) {
    (void)nThreadId; (void)pContext; (void)pfnWrite; (void)pReport; (void)bFlagA; (void)bFlagB; (void)nSkip;
}
void CRASHY_WriteThreadRegisters(unsigned nThreadId, CrashyWriteLine pfnWrite, Fog::_3rdparty::crashy::Report* pReport) {
    (void)nThreadId; (void)pfnWrite; (void)pReport;
}
void CRASHY_WriteOtherThreadBacktraces(CrashyWriteLine pfnWrite, Fog::_3rdparty::crashy::Report* pReport, unsigned nSkipThreadId) {
    (void)pfnWrite; (void)pReport; (void)nSkipThreadId;
}
void ErrorReportingSetSupportPath(const char* szPath) { (void)szPath; }
} } } // namespace Fog::Src::ErrorManager

namespace Fog { namespace _3rdparty { namespace crashy {
uint32_t __stdcall IsDebuggerPresent() { return 0; }
bool __fastcall SubmitReport(char* szText, D2BlizzardErrorArgument* pArg) { (void)szText; (void)pArg; return false; }
void __fastcall SetSearchPath(char* szText) { (void)szText; }
void __stdcall Initialize() {}
} } } // namespace Fog::_3rdparty::crashy

namespace Fog { namespace _3rdparty { namespace crashy {
Report::Report() : pFile(0), nAttachmentCount(0) { szFilePath[0] = '\0'; szReportDir[0] = '\0'; }
Report::~Report() {}
bool Report::open(char* szPath) { (void)szPath; return 0; }
int8_t Report::close() { return 1; }
bool Report::is_open() { return false; }
int8_t Report::add_attachment(char* szPath, int8_t bFlag) { (void)szPath; (void)bFlag; return 0; }
int32_t Report::printf(char* szFormat, ...) { (void)szFormat; return 0; }
} } } // namespace Fog::_3rdparty::crashy

#endif  // !defined(_WIN32)
