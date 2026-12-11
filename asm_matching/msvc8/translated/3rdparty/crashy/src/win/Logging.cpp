// crashy src/win/Logging.cpp: the crash log writers: stack traces, registers, threads.
// 1.14d 00402b60-00403ab6; the functions are in 1.14d address order.

#include "3rdparty/crashy/src/win/WinUtils.h"

// GUID's constructor and Zero, which the tree builds as free functions in a namespace named after
// the class (the original's GUID class is not reconstructed). The two are told apart by order only.

namespace Fog { namespace _3rdparty { namespace crashy { namespace GUID {

void __stdcall GUID(void * pStruct) {
    *(uint32_t*)pStruct = 0;
    *(uint16_t*)((char*)pStruct + 4) = 0;
    *(uint16_t*)((char*)pStruct + 6) = 0;
    *(uint32_t*)((char*)pStruct + 8) = 0;
    *(uint32_t*)((char*)pStruct + 0xc) = 0;
}

void __stdcall Zero(void * pStruct) {
    *(uint32_t*)pStruct = 0;
    *(uint16_t*)((char*)pStruct + 4) = 0;
    *(uint16_t*)((char*)pStruct + 6) = 0;
    *(uint32_t*)((char*)pStruct + 8) = 0;
    *(uint32_t*)((char*)pStruct + 0xc) = 0;
}

}}}} // namespace Fog::_3rdparty::crashy::GUID

namespace Fog { namespace _3rdparty { namespace crashy {

int sModuleCompareProc(LPCVOID pLeft, LPCVOID pRight) {
    if (*(uint32_t*)pLeft > *(uint32_t*)pRight) {
      return 1;
    }

    return (*(uint32_t*)pLeft < *(uint32_t*)pRight) ? -1 : 0;
}

}}} // namespace Fog::_3rdparty::crashy

namespace Fog { namespace File {

void __stdcall CONTAINER_InitializeBuffer(void * pBuffer, int32_t nTypeSize, int32_t nBufferSize, CONTAINER_TypeInitialValue fpInitValueCallback) {
    while (--nBufferSize >= 0) {
      (*fpInitValueCallback)(pBuffer);
      pBuffer = (void*)((char*)pBuffer + nTypeSize);
    }
}

}} // namespace Fog::File

#if defined(_WIN32)
namespace Fog { namespace _3rdparty { namespace crashy {

void __fastcall LogStackTrace(DWORD dwThreadId, void * pContext, fnCrashOutputLine pOutputCallback, ::Fog::_3rdparty::crashy::Report * pReport, char bIncludeThreadName, char bIncludeStackInfo, uint32_t nMaxFrames) {
    D2CrashFrameStrc aFrames[128];
    int nFrameCountClamped = 0x7f;
    D2CrashFrameStrc* pFrame = aFrames;
    do {
      pFrame->dwReturnAddr = 0;
      pFrame->dw04 = 0;
      pFrame->dw08 = 0;
      pFrame->dw0C = 0;
      pFrame->b10 = 0;
      memset(pFrame->a14, 0, sizeof(pFrame->a14));
      pFrame++;
      nFrameCountClamped--;
    } while (nFrameCountClamped >= 0);

    int32_t nFrameCount = StackTrace((CONTEXT*)pContext, dwThreadId, aFrames, nMaxFrames);
    if (nFrameCount <= 0) {
      return;
    }
    if (nFrameCount > 0x80) {
      nFrameCount = 0x80;
    }

    LogStackFrames(dwThreadId, aFrames, nFrameCount, pOutputCallback, pReport, bIncludeThreadName, bIncludeStackInfo);
}

}}} // namespace Fog::_3rdparty::crashy

#endif

namespace Fog { namespace _3rdparty { namespace crashy {

// The crash-handler entry points, thread enumeration and wide-character path functions are Windows-only: the 1.14d Mac binary hands UTF-8 paths straight to the C library and has a Mach exception server for crashes. That code is under `#if defined(_WIN32)`.

}}} // namespace Fog::_3rdparty::crashy

#if defined(_WIN32)
namespace Fog { namespace _3rdparty { namespace crashy {

void __fastcall LogThreadRegisters(DWORD dwThreadId, fnCrashOutputLine pOutputCallback, ::Fog::_3rdparty::crashy::Report * pReport) {
    CONTEXT sContext;
    char szLine[0x400];
    if (!GetThreadContext(dwThreadId, &sContext)) {
      return;
    }
    if (sContext.ContextFlags & 0x10002) {
      int n = __snprintf_s(szLine, 0x400, -1, CRASH_REGISTER_FORMAT, "EAX", D2_CONTEXT_FIELD(sContext, Eax));
      n += __snprintf_s(szLine + n, 0x400 - n, -1, CRASH_REGISTER_FORMAT, "EBX", D2_CONTEXT_FIELD(sContext, Ebx));
      n += __snprintf_s(szLine + n, 0x400 - n, -1, CRASH_REGISTER_FORMAT, "ECX", D2_CONTEXT_FIELD(sContext, Ecx));
      n += __snprintf_s(szLine + n, 0x400 - n, -1, CRASH_REGISTER_FORMAT, "EDX", D2_CONTEXT_FIELD(sContext, Edx));
      n += __snprintf_s(szLine + n, 0x400 - n, -1, "\n");
      n += __snprintf_s(szLine + n, 0x400 - n, -1, CRASH_REGISTER_FORMAT, "ESI", D2_CONTEXT_FIELD(sContext, Esi));
      n += __snprintf_s(szLine + n, 0x400 - n, -1, CRASH_REGISTER_FORMAT, "EDI", D2_CONTEXT_FIELD(sContext, Edi));
      __snprintf_s(szLine + n, 0x400 - n, -1, "\n\n");
      (*pOutputCallback)(pReport, szLine);
    }
    if (sContext.ContextFlags & 0x10001) {
      int n = __snprintf_s(szLine, 0x400, -1, CRASH_REGISTER_FORMAT, "EBP", D2_CONTEXT_FIELD(sContext, Ebp));
      n += __snprintf_s(szLine + n, 0x400 - n, -1, CRASH_REGISTER_FORMAT, "ESP", D2_CONTEXT_FIELD(sContext, Esp));
      n += __snprintf_s(szLine + n, 0x400 - n, -1, CRASH_REGISTER_FORMAT, "EIP", D2_CONTEXT_FIELD(sContext, Eip));
      n += __snprintf_s(szLine + n, 0x400 - n, -1, "%6s:0x%08x", "FLG", sContext.EFlags);
      n += __snprintf_s(szLine + n, 0x400 - n, -1, "\n");
      n += __snprintf_s(szLine + n, 0x400 - n, -1, "%6s:0x%08x", "CS", sContext.SegCs);
      n += __snprintf_s(szLine + n, 0x400 - n, -1, "%6s:0x%08x", "SS", sContext.SegSs);
      __snprintf_s(szLine + n, 0x400 - n, -1, "\n\n");
      (*pOutputCallback)(pReport, szLine);
    }
    if (sContext.ContextFlags & 0x10004) {
      int n = __snprintf_s(szLine, 0x400, -1, "%6s:0x%08x", "DS", sContext.SegDs);
      n += __snprintf_s(szLine + n, 0x400 - n, -1, "%6s:0x%08x", "ES", sContext.SegEs);
      n += __snprintf_s(szLine + n, 0x400 - n, -1, "%6s:0x%08x", "FS", sContext.SegFs);
      n += __snprintf_s(szLine + n, 0x400 - n, -1, "%6s:0x%08x", "GS", sContext.SegGs);
      __snprintf_s(szLine + n, 0x400 - n, -1, "\n\n");
      (*pOutputCallback)(pReport, szLine);
    }
    if (sContext.ContextFlags & 0x10008) {
      int n = __snprintf_s(szLine, 0x400, -1, "%6s:0x%08x", "CTRL", D2_CONTEXT_FIELD(sContext, FloatSave).ControlWord);
      n += __snprintf_s(szLine + n, 0x400 - n, -1, "%6s:0x%08x", "STAT", D2_CONTEXT_FIELD(sContext, FloatSave).StatusWord);
      __snprintf_s(szLine + n, 0x400 - n, -1, "\n");
      (*pOutputCallback)(pReport, szLine);
      for (uint32_t i = 0; i < 8; i++) {
        // ST(i) is 10 bytes: the 64-bit mantissa, then the 16-bit sign and exponent.
        uint32_t dwLow = *(uint32_t*)&D2_CONTEXT_X87_AREA(sContext)[i * 10];
        uint32_t dwHigh = *(uint32_t*)&D2_CONTEXT_X87_AREA(sContext)[i * 10 + 4];
        union {
          uint32_t dwValue;
          uint16_t wValue;
        } uExponent;
        uExponent.dwValue = 0;
        uExponent.wValue = *(uint16_t*)&D2_CONTEXT_X87_AREA(sContext)[i * 10 + 8];
        int n = __snprintf_s(szLine, 0x400, -1, "%5s%d:0x%08x 0x%08x 0x%08x", "ST", i, dwLow, dwHigh, uExponent.dwValue);
        i++;
        uint32_t dwLow2 = *(uint32_t*)&D2_CONTEXT_X87_AREA(sContext)[i * 10];
        uint32_t dwHigh2 = *(uint32_t*)&D2_CONTEXT_X87_AREA(sContext)[i * 10 + 4];
        uExponent.wValue = *(uint16_t*)&D2_CONTEXT_X87_AREA(sContext)[i * 10 + 8];
        n += __snprintf_s(szLine + n, 0x400 - n, -1, "%5s%d:0x%08x 0x%08x 0x%08x", "ST", i, dwLow2, dwHigh2, uExponent.dwValue);
        __snprintf_s(szLine + n, 0x400 - n, -1, "\n");
        (*pOutputCallback)(pReport, szLine);
      }
      __snprintf_s(szLine, 0x400, -1, "\n");
      (*pOutputCallback)(pReport, szLine);
    }
    if (sContext.ContextFlags & 0x10020) {
      for (uint32_t i = 0; i < 8; i++) {
        uint32_t dwWord0 = *(uint32_t*)&D2_CONTEXT_X87_AREA(sContext)[i * 16];
        uint32_t dwWord1 = *(uint32_t*)&D2_CONTEXT_X87_AREA(sContext)[i * 16 + 4];
        uint32_t dwWord2 = *(uint32_t*)&D2_CONTEXT_X87_AREA(sContext)[i * 16 + 8];
        uint32_t dwWord3 = *(uint32_t*)&D2_CONTEXT_X87_AREA(sContext)[i * 16 + 12];
        int n = __snprintf_s(szLine, 0x400, -1, "%5s%d:0x%08x 0x%08x 0x%08x 0x%08x", "XMM", i, dwWord0, dwWord1, dwWord2, dwWord3);
        i++;
        uint32_t dwWord0b = *(uint32_t*)&D2_CONTEXT_X87_AREA(sContext)[i * 16];
        uint32_t dwWord1b = *(uint32_t*)&D2_CONTEXT_X87_AREA(sContext)[i * 16 + 4];
        uint32_t dwWord2b = *(uint32_t*)&D2_CONTEXT_X87_AREA(sContext)[i * 16 + 8];
        uint32_t dwWord3b = *(uint32_t*)&D2_CONTEXT_X87_AREA(sContext)[i * 16 + 12];
        n += __snprintf_s(szLine + n, 0x400 - n, -1, "%5s%d:0x%08x 0x%08x 0x%08x 0x%08x", "XMM", i, dwWord0b, dwWord1b, dwWord2b, dwWord3b);
        __snprintf_s(szLine + n, 0x400 - n, -1, "\n");
        (*pOutputCallback)(pReport, szLine);
      }
      __snprintf_s(szLine, 0x400, -1, "\n");
      (*pOutputCallback)(pReport, szLine);
    }
}

void __fastcall LogAllThreads(fnCrashOutputLine pOutputCallback, ::Fog::_3rdparty::crashy::Report * pReport, DWORD dwSkipThreadId) {
    uint32_t dwCurrentPid;
    THREADENTRY32 threadEntry;
    memset(&threadEntry, 0, sizeof(threadEntry));
    threadEntry.dwSize = 0x1c;
    HANDLE hObject = (HANDLE)CreateToolhelp32Snapshot(4, 0);
    if (hObject == (HANDLE)-1) {
      return;
    }

    DWORD DVar1 = GetCurrentProcessId();
    int bThreadValid = Thread32First(hObject, &threadEntry);
    while (bThreadValid) {
      if (threadEntry.th32OwnerProcessID == DVar1 && threadEntry.th32ThreadID != dwSkipThreadId) {
        LogStackTrace(threadEntry.th32ThreadID, nullptr, pOutputCallback, pReport, '\x01', '\x01', 0);
        (*pOutputCallback)(pReport, "\n");
      }

      bThreadValid = Thread32Next(hObject, &threadEntry);
    }

    /* HANDLE hObject for CloseHandle */ CloseHandle(hObject);
}

}}} // namespace Fog::_3rdparty::crashy

#endif

namespace Fog { namespace _3rdparty { namespace crashy {

static void * keep_00402b80 = (0 ? (GUID::GUID(*(void * *)0), (void *)0) : (void *)0);

static void * keep_00402ba0 = (0 ? (GUID::Zero(*(void * *)0), (void *)0) : (void *)0);

}}} // namespace Fog::_3rdparty::crashy
