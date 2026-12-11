// crashy src/win/Exception.cpp: the exception filter and its installation.
// 1.14d 00403ac0-00403f9f; the functions are in 1.14d address order.

#include "3rdparty/crashy/src/win/WinUtils.h"

pfnFogExceptionFilter gpCurrentExceptionFilter = (pfnFogExceptionFilter)0; D2_GLOBAL_GUARD(gpCurrentExceptionFilter, "gpCurrentExceptionFilter");

void * gpCurrentExceptionContext = 0; D2_GLOBAL_GUARD(gpCurrentExceptionContext, "gpCurrentExceptionContext");

#if defined(_WIN32)
namespace Fog { namespace _3rdparty { namespace crashy {

static void GetExceptionNameWin32(char * szText, DWORD dwExceptionCode) {
    DWORD nMsgLen;
    const char* pszName;
    HMODULE hNtdll;
    if (dwExceptionCode <= 0xc0000005) {
      switch (dwExceptionCode) {
        case 0x80000002:
          pszName = "DATATYPE_MISALIGNMENT";
        break;
        case 0x80000003:
          pszName = "BREAKPOINT";
        break;
        case 0x80000004:
          pszName = "SINGLE_STEP";
        break;
        case 0x80000001:
          pszName = "GUARD_PAGE";
        break;
        case 0xc0000005:
          pszName = "ACCESS_VIOLATION";
        break;
        default:
          goto format_message;
      }
    } else {
      switch (dwExceptionCode) {
        case 0xc000008c:
          pszName = "ARRAY_BOUNDS_EXCEEDED";
        break;
        case 0xc000008d:
          pszName = "FLT_DENORMAL_OPERAND";
        break;
        case 0xc000008e:
          pszName = "FLT_DIVIDE_BY_ZERO";
        break;
        case 0xc000008f:
          pszName = "FLT_INEXACT_RESULT";
        break;
        case 0xc0000090:
          pszName = "FLT_INVALID_OPERATION";
        break;
        case 0xc0000091:
          pszName = "FLT_OVERFLOW";
        break;
        case 0xc0000092:
          pszName = "FLT_STACK_CHECK";
        break;
        case 0xc0000093:
          pszName = "FLT_UNDERFLOW";
        break;
        case 0xc0000094:
          pszName = "INT_DIVIDE_BY_ZERO";
        break;
        case 0xc0000095:
          pszName = "INT_OVERFLOW";
        break;
        case 0xc0000096:
          pszName = "PRIV_INSTRUCTION";
        break;
        case 0xc0000006:
          pszName = "IN_PAGE_ERROR";
        break;
        case 0xc000001d:
          pszName = "ILLEGAL_INSTRUCTION";
        break;
        case 0xc0000025:
          pszName = "NONCONTINUABLE_EXCEPTION";
        break;
        case 0xc00000fd:
          pszName = "STACK_OVERFLOW";
        break;
        case 0xc0000026:
          pszName = "INVALID_DISPOSITION";
        break;
        case 0xc0000008:
          pszName = "INVALID_HANDLE";
        break;
        default:
          goto format_message;
      }
    }

    strncpy_s(szText, 0x100, pszName, -1);
    return;

format_message:

    hNtdll = GetModuleHandleA("ntdll.dll");
    if (!(!hNtdll || (nMsgLen = FormatMessageA(0xa00, (LPCVOID)hNtdll, dwExceptionCode, 0x400, szText, 0x100, nullptr) , nMsgLen <= 0))) {
      return;
    }

    strncpy_s(szText, 0x100, "unknown exception", -1);
}

// FOG top-level unhandled-exception filter (SetUnhandledExceptionFilter target) — shows the Blizzard "application encountered an unexpected error" crash dialog.
// It returns LONG: 00403eb0 XOR EAX,EAX reaches the RET 0x4 at
// 00403ec0 and 00403f3a MOV EAX,ECX reaches the one at 00403f49, so EAX carries the filter disposition
// on both paths. A filter declared void leaves that disposition unspecified at run time, not only in the
// reconstruction. The parameter is _EXCEPTION_POINTERS *, which 00403ec3 MOV EAX,[EBX] / MOV ESI,[EAX]
// walks as ExceptionRecord -> ExceptionCode.
LONG __stdcall CrashyExceptionFilter(_EXCEPTION_POINTERS * pExceptionPointers) {
    int nFilterResult;
    D2CrashReportStrc sCrashReport;
    char aMessageBuffer[512];
    char szExceptionName[256];
    if (!gpCurrentExceptionFilter) {
      return 0;
    }

    GetExceptionNameWin32(szExceptionName, pExceptionPointers->ExceptionRecord->ExceptionCode);
    aMessageBuffer[0] = '\0';
    sCrashReport.pszExceptionName = szExceptionName;
    sCrashReport.pszMessage = aMessageBuffer;
    sCrashReport.dwThreadId = ::GetCurrentThreadId();
    sCrashReport.pExceptionPointers = pExceptionPointers;
    sCrashReport.apFrameAddrs = 0;
    sCrashReport.nNumFrames = 0;
    sCrashReport.nSkipFrames = 0;
    nFilterResult = (*gpCurrentExceptionFilter)(&sCrashReport, gpCurrentExceptionContext);
    if (!nFilterResult) {
      return 0;
    }

    return nFilterResult != 1 ? 0x1U : 0xffffffff;
}

}}} // namespace Fog::_3rdparty::crashy

#endif

namespace Fog { namespace _3rdparty { namespace crashy {

// Empty in 1.14d (a bare RET); the signature is the one the tree had for it. Inside crashy the Win32
// RaiseException is ::RaiseException.
void __fastcall RaiseException(uint32_t dwThreadId, HANDLE hThread) {

}

}}} // namespace Fog::_3rdparty::crashy

#if defined(_WIN32)
namespace Fog { namespace _3rdparty { namespace crashy {

void __fastcall SetExceptionHandler(pfnFogExceptionFilter pfnFilter, void * pContext, uint32_t nUnused) {
    // Static local variables (originally global data)
    static LPTOP_LEVEL_EXCEPTION_FILTER gpPreviousExceptionFilter = nullptr; D2_STATIC_GUARD(gpPreviousExceptionFilter, "Fog::File::SetExceptionHandler::gpPreviousExceptionFilter");

    gpCurrentExceptionFilter = pfnFilter;
    gpCurrentExceptionContext = pContext;
    if (!pfnFilter) {
      if (gpPreviousExceptionFilter) {
        /* LPTOP_LEVEL_EXCEPTION_FILTER lpTopLevelExceptionFilter for
                         SetUnhandledExceptionFilter */ SetUnhandledExceptionFilter(gpPreviousExceptionFilter);
        gpPreviousExceptionFilter = (LPTOP_LEVEL_EXCEPTION_FILTER)0x0;
        return;
      }
    } else {
      /* LPTOP_LEVEL_EXCEPTION_FILTER lpTopLevelExceptionFilter for
                         SetUnhandledExceptionFilter */ gpPreviousExceptionFilter = SetUnhandledExceptionFilter(CrashyExceptionFilter);
    }
}

}}} // namespace Fog::_3rdparty::crashy

#endif
