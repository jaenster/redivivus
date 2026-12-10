// AppEvents.cpp (ours): the four required Apple event handlers, their installation, and the hook
// Storm's file layer calls when a read from the CD fails. 1.00 Mac 0x1000cd30-0x1000cfc3, 8
// functions.
//
// The file name is ours: the unit calls neither SMemAlloc nor SMemFree, so no __FILE__ string
// names it, and it has no literal pool. It is placed by contiguity: it follows MoreFiles'
// FSpGetFullPath (0x1000cb24) and precedes StarInstallerPage.cpp (0x1000cfc4), and its bss
// (g_IoErrorFile, g_IoErrorLock) follows StarInstaller.cpp's g_SourcePath and g_Quit.
//
// The four handlers are reached only through their transition vectors (0x1001b0a0 'odoc',
// 0x1001b0a8 'oapp', 0x1001b098 'quit', 0x1001b090 'pdoc'), as is IoErrorCallback (0x1001b0b0).
// The installer opens no documents and prints nothing: 'odoc' and 'pdoc' answer
// errAEEventNotHandled.
//
// The I/O-error hook runs on whatever thread Storm's read fails on (the install copy runs on a
// thin thread). It records the first failing file name under a critical section; the event loops
// poll it with CheckIoError and end the installer with STR# 1000 items 46/47.
#include "StarInstaller.h"

// STR# 1000 items.
#define kStrReadErrorTitle      46      // "Error reading from CD"
#define kStrReadErrorMessage    47      // "There was a non-recoverable error reading from "%s"."

// The name of the first file Storm could not read; empty while no error is pending. Never cleared.
// 1.00 Mac: 10020269
char g_IoErrorFile[260];

// Guards g_IoErrorFile.
// Note: it is never passed to InitializeCriticalSection (the installer does not import it); it is
// used in its zero-filled state. unsure: whether Mac Storm's critical sections need the call.
// 1.00 Mac: 10020370
CRITICAL_SECTION g_IoErrorLock;

// 1.00 Mac: 1000cd30
pascal OSErr HandleOpenDocuments(const AppleEvent * /*theAppleEvent*/, AppleEvent * /*reply*/,
                                 SInt32 /*handlerRefcon*/)
{
    return errAEEventNotHandled;
}

// 1.00 Mac: 1000cd38
pascal OSErr HandleOpenApplication(const AppleEvent * /*theAppleEvent*/, AppleEvent * /*reply*/,
                                   SInt32 /*handlerRefcon*/)
{
    return noErr;
}

// 1.00 Mac: 1000cd40
pascal OSErr HandleQuitApplication(const AppleEvent * /*theAppleEvent*/, AppleEvent * /*reply*/,
                                   SInt32 /*handlerRefcon*/)
{
    g_Quit = true;
    return noErr;
}

// 1.00 Mac: 1000cd54
pascal OSErr HandlePrintDocuments(const AppleEvent * /*theAppleEvent*/, AppleEvent * /*reply*/,
                                  SInt32 /*handlerRefcon*/)
{
    return errAEEventNotHandled;
}

// The routine descriptors are never disposed: the handlers stay installed for the whole run.
// 1.00 Mac: 1000cd5c
void InstallAppleEventHandlers(void)
{
    AEInstallEventHandler(kCoreEventClass, kAEOpenApplication,
                          NewRoutineDescriptor((ProcPtr)(void (*)(void))HandleOpenApplication,
                                               uppAEEventHandlerProcInfo, kPowerPCISA),
                          0, false);
    AEInstallEventHandler(kCoreEventClass, kAEOpenDocuments,
                          NewRoutineDescriptor((ProcPtr)(void (*)(void))HandleOpenDocuments,
                                               uppAEEventHandlerProcInfo, kPowerPCISA),
                          0, false);
    AEInstallEventHandler(kCoreEventClass, kAEQuitApplication,
                          NewRoutineDescriptor((ProcPtr)(void (*)(void))HandleQuitApplication,
                                               uppAEEventHandlerProcInfo, kPowerPCISA),
                          0, false);
    AEInstallEventHandler(kCoreEventClass, kAEPrintDocuments,
                          NewRoutineDescriptor((ProcPtr)(void (*)(void))HandlePrintDocuments,
                                               uppAEEventHandlerProcInfo, kPowerPCISA),
                          0, false);
}

// Storm's SFILEERRORPROC: TRUE asks Storm to retry the read. The first failure is retried at
// once, the next three after a 10 ms pause; after that the read fails and the file name is kept
// for CheckIoError (only the first one). errorcode is not looked at.
// 1.00 Mac: 1000ce54
BOOL IoErrorCallback(LPCSTR filename, DWORD /*errorcode*/, DWORD retrycount)
{
    if (retrycount == 0)
        return TRUE;
    if (retrycount <= 3) {
        Sleep(10);
        return TRUE;
    }
    if (g_IoErrorFile[0] == '\0') {
        EnterCriticalSection(&g_IoErrorLock);
        SStrCopy(g_IoErrorFile, filename, sizeof(g_IoErrorFile));
        LeaveCriticalSection(&g_IoErrorLock);
    }
    return FALSE;
}

// 1.00 Mac: 1000cefc
BOOL CheckIoError(Boolean silent)
{
    char filename[260];

    if (g_IoErrorFile[0] == '\0')
        return TRUE;
    if (silent)
        return FALSE;
    EnterCriticalSection(&g_IoErrorLock);
    SStrCopy(filename, g_IoErrorFile, sizeof(filename));
    LeaveCriticalSection(&g_IoErrorLock);
    ShowErrorAlert(-2, kStrReadErrorTitle, kStrReadErrorMessage, filename);
    return FALSE;
}

// 1.00 Mac: 1000cf98
void InstallIoErrorHandler(void)
{
    SFileSetIoErrorMode(1, IoErrorCallback);
}
