// TelnetD telnetd.cpp: the exports and the console thread. The thread owns a hidden window
// for TND_IO's socket messages, runs TND_IO with RealEventProc (Session.cpp) as every
// connection's event procedure, and starts the broadcast thread that sends TelnetSendString's
// buffer to every connection.
//
// Reconstructed from the LoD 1.07 beta TelnetD.dll (2001-04-14, debug build); not part of the
// 1.14d byte match and not linked into Game.exe. __FILE__ is d:\d2\source\telnetd\telnetd.cpp;
// the debug build's __LINE__ values are passed as the literals the binary computes.

#include "Source/TelnetD/TelnetD.h"
#include "Source/TelnetD/TND_IO.h"
#include <process.h>

namespace TelnetD {

static const char s_szTelnetdFile[] = "d:\\d2\\source\\telnetd\\telnetd.cpp";

void * g_TelnetCallbackContext = nullptr;                             // 1.07 beta TelnetD: 6fec96a0
static HANDLE g_TelnetWorkerThreadHandle = nullptr;                   // 1.07 beta TelnetD: 6fec96a4
static int g_TelnetShuttingDown = 0;                                  // 1.07 beta TelnetD: 6fec96a8
static char g_TelnetOutBuf[0x400];                                    // 1.07 beta TelnetD: 6fec96ac
TelnetCommandProc g_TelnetCommandProc = nullptr;                      // 1.07 beta TelnetD: 6fec9aac
// [0] the work event (auto-reset), [1] the shutdown event (manual-reset): the broadcast thread
// waits on both at once.
static HANDLE g_TelnetEvents[2];                                      // 1.07 beta TelnetD: 6fec9ab0
static CCritSect g_TelnetOutBufCrit;                                  // 1.07 beta TelnetD: 6fec9ab8
static HANDLE g_TelnetBroadcastThreadHandle = nullptr;                // 1.07 beta TelnetD: 6fec9ad0
static HWND g_TelnetHwnd = nullptr;                                   // 1.07 beta TelnetD: 6fec9ad4
static char * g_TelnetOutBufCursor = g_TelnetOutBuf;                  // 1.07 beta TelnetD: 6fec9530

// The critical section's constructor and destructor, the dynamic initialiser pair the compiler
// emits at the head of the unit (6feb1240-6feb1310). CCritSect's members are out-of-line
// copies in the DLL (6feb2710 constructor, 6feb2770 destructor, 6feb27d0 Enter, 6feb2830 Leave).
static struct TelnetOutBufCritInit {
    TelnetOutBufCritInit() { InitializeCriticalSection(&g_TelnetOutBufCrit.m_critsect); }
    ~TelnetOutBufCritInit() { DeleteCriticalSection(&g_TelnetOutBufCrit.m_critsect); }
} s_TelnetOutBufCritInit;

static unsigned __stdcall TelnetWorkerThread(void * pArg);
static LRESULT __stdcall TelnetWndProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam);
static void __cdecl TelnetLogInit();
static void __fastcall CreateDirectoryTree(const char * pszPath);
static unsigned __stdcall TelnetBroadcastThread(void * pArg);

} // namespace TelnetD

using namespace TelnetD;

// Keeps the context and the command handler, and starts the console thread with the port.
// 1.07 beta TelnetD: 6feb1400
extern "C" BOOL __fastcall TelnetStart(uint16_t nPort, void * pContext, TelnetCommandProc pfnCommand) {
    unsigned nThreadId = 0;
    g_TelnetCallbackContext = pContext;
    g_TelnetCommandProc = pfnCommand;
    g_TelnetWorkerThreadHandle = (HANDLE)_beginthreadex(nullptr, 0, TelnetWorkerThread, (void *)(uintptr_t)(nPort & 0xFFFF), 0, &nThreadId);
    return g_TelnetWorkerThreadHandle != nullptr;
}

namespace TelnetD {

// The console thread: the log, the window, TND_IO, the two events and the broadcast thread,
// then the listening socket and the message loop until WM_QUIT. Line 165 in the original.
// 1.07 beta TelnetD: 6feb14b0
static unsigned __stdcall TelnetWorkerThread(void * pArg) {
    unsigned nResult = 1;
    uint16_t nPort = (uint16_t)(uintptr_t)pArg;
    TelnetLogInit();

    WNDCLASSA wc;
    memset(&wc, 0, sizeof(wc));
    wc.lpfnWndProc = TelnetWndProc;
    wc.hInstance = GetModuleHandleA(nullptr);
    wc.hIcon = LoadIconA(nullptr, IDI_APPLICATION);
    wc.hCursor = LoadCursorA(nullptr, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)GetStockObject(LTGRAY_BRUSH);
    wc.lpszClassName = "TELNETDCLASS";
    RegisterClassA(&wc);

    g_TelnetHwnd = CreateWindowExA(0, "TELNETDCLASS", "TelnetD", 0, CW_USEDEFAULT, CW_USEDEFAULT,
                                   CW_USEDEFAULT, CW_USEDEFAULT, nullptr, nullptr, GetModuleHandleA(nullptr), nullptr);
    if (!g_TelnetHwnd) {
        TND_LogPrintf("%s, %s, %d, 0x%x", "CreateWindow", s_szTelnetdFile, 199, GetLastError());
        return 0;
    }
    if (!TND_IoInit(g_TelnetHwnd)) {
        return 0;
    }

    g_TelnetEvents[0] = CreateEventA(nullptr, FALSE, FALSE, nullptr);
    if (!g_TelnetEvents[0]) {
        TND_LogPrintf("%s, %s, %d, 0x%x", "Work event creation", s_szTelnetdFile, 216, GetLastError());
        return 0;
    }
    g_TelnetEvents[1] = CreateEventA(nullptr, TRUE, FALSE, nullptr);
    if (!g_TelnetEvents[1]) {
        TND_LogPrintf("%s, %s, %d, 0x%x", "Shutdown event creation", s_szTelnetdFile, 228, GetLastError());
        return 0;
    }

    unsigned nThreadId;
    g_TelnetBroadcastThreadHandle = (HANDLE)_beginthreadex(nullptr, 0, TelnetBroadcastThread, nullptr, 0, &nThreadId);
    if (!g_TelnetBroadcastThreadHandle) {
        TND_LogPrintf("%s, %s, %d, 0x%x", "Telnet worker thread startup", s_szTelnetdFile, 243, GetLastError());
        return 0;
    }

    TND_Listen(nPort, RealEventProc);

    MSG msg;
    while (GetMessageA(&msg, nullptr, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
    }

    TND_IoShutdown();
    TND_LogPrintf("SHUTDOWN");
    TND_LogClose();
    _endthreadex(nResult);
    return nResult;
}

// The hidden window: a one-second timer that drains pending accepts, quit on WM_DESTROY, and
// everything else offered to TND_IO first. Every message then goes to DefWindowProc.
// 1.07 beta TelnetD: 6feb18a0
static LRESULT __stdcall TelnetWndProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    switch (uMsg) {
        case WM_CREATE:
            SetTimer(hWnd, 1, 1000, nullptr);
            break;
        case WM_DESTROY:
            PostQuitMessage(0);
            break;
        case WM_CLOSE:
            KillTimer(hWnd, 1);
            break;
        case WM_TIMER:
            TND_DrainPendingAccepts();
            break;
        default:
            TND_HandleSocketMessage(uMsg, wParam, lParam);
            break;
    }
    return DefWindowProcA(hWnd, uMsg, wParam, lParam);
}

// Opens %TEMP%\telnetd.log (else %TMP%, else c:\temp), creating the folder.
// 1.07 beta TelnetD: 6feb19b0
static void __cdecl TelnetLogInit() {
    char szPath[MAX_PATH];
    char szDir[MAX_PATH] = "c:\\temp";
    const char * pszEnv = getenv("TEMP");
    if (!pszEnv) {
        pszEnv = getenv("TMP");
    }
    if (pszEnv) {
        lstrcpynA(szDir, pszEnv, MAX_PATH);
    }
    CreateDirectoryTree(szDir);
    Storm::Source::SSTR::SStrPrintf(szPath, MAX_PATH, (char *)"%s\\telnetd.log", szDir);
    szPath[MAX_PATH - 1] = '\0';
    TND_LogOpen(szPath);
    // "STARTUP version(" __DATE__ " " __TIME__ ")" in the original, built 2001-04-13.
    TND_LogPrintf("STARTUP version(Apr 13 2001 17:04:01)");
}

// Creates each folder of the path in turn; stops at the first that neither exists nor can be
// created.
// 1.07 beta TelnetD: 6feb1b00
static void __fastcall CreateDirectoryTree(const char * pszPath) {
    char szPath[MAX_PATH];
    lstrcpynA(szPath, pszPath, MAX_PATH);
    char cSaved = ' ';
    char * pCursor = szPath;
    while (cSaved) {
        while (*pCursor && *pCursor != '\\') {
            ++pCursor;
        }
        cSaved = *pCursor;
        *pCursor = '\0';
        if (!CreateDirectoryA(szPath, nullptr)) {
            DWORD dwError = GetLastError();
            if (dwError != ERROR_ALREADY_EXISTS && dwError != ERROR_ACCESS_DENIED) {
                break;
            }
            DWORD dwAttributes = GetFileAttributesA(szPath);
            if (dwAttributes == 0xFFFFFFFF || !(dwAttributes & FILE_ATTRIBUTE_DIRECTORY)) {
                break;
            }
        }
        *pCursor = cSaved;
        ++pCursor;
    }
}

// Sends the output buffer to every connection each time TelnetSendString signals it: the text
// and its terminating zero, to logged-on and not-yet-logged-on connections alike. Polls the
// shutdown flag every 500 ms.
// 1.07 beta TelnetD: 6feb1cd0
static unsigned __stdcall TelnetBroadcastThread(void * pArg) {
    unsigned nResult = 0;
    DWORD dwWait = 0;
    int nLength = 0;
    while (!g_TelnetShuttingDown) {
        dwWait = WaitForMultipleObjects(2, g_TelnetEvents, FALSE, 500);
        if (dwWait == WAIT_TIMEOUT) {
            continue;
        }
        if (dwWait == WAIT_OBJECT_0 + 1) {
            break;
        }
        EnterCriticalSection(&g_TelnetOutBufCrit.m_critsect);
        TND_RWLockEnter(&g_TND_ConnListLock, FALSE);
        nLength = Storm::Source::SSTR::SStrLen(g_TelnetOutBuf) + 1;
        g_TelnetOutBuf[sizeof(g_TelnetOutBuf) - 1] = '\0';
        // Storm's list walk, with its delete-current flag never set here.
        CONNREC * pConn = TSList_Head(&g_TND_ConnList);
        int bDeleteCurrent = 0;
        while ((intptr_t)pConn > 0 && !g_TelnetShuttingDown) {
            send(pConn->hSocket, g_TelnetOutBuf, nLength, 0);
            if (bDeleteCurrent) {
                CONNREC * pNext = g_TND_ConnList.DeleteNode(pConn);
                pConn = (CONNREC *)((bDeleteCurrent > 0 ? -1 : 0) & (intptr_t)pNext);
                bDeleteCurrent = 0;
            } else {
                pConn = g_TND_ConnList.RawNext(pConn);
            }
        }
        TND_RWLockLeave(&g_TND_ConnListLock, FALSE);
        if (g_TelnetShuttingDown) {
            // Leaves with the buffer's critical section still entered.
            break;
        }
        memset(g_TelnetOutBuf, 0, sizeof(g_TelnetOutBuf));
        g_TelnetOutBufCursor = g_TelnetOutBuf;
        LeaveCriticalSection(&g_TelnetOutBufCrit.m_critsect);
    }
    _endthreadex(nResult);
    return nResult;
}

} // namespace TelnetD

// Sets the shutdown flag and event, posts WM_QUIT to the calling thread's queue (not the
// console thread's), and terminates the console thread if it has not ended within 500 ms.
// 1.07 beta TelnetD: 6feb1ee0
extern "C" void __cdecl TelnetStop() {
    DWORD dwWait = 0;
    g_TelnetShuttingDown = 1;
    SetEvent(g_TelnetEvents[1]);
    PostQuitMessage(0);
    dwWait = WaitForSingleObject(g_TelnetWorkerThreadHandle, 500);
    if (dwWait != WAIT_OBJECT_0) {
        TerminateThread(g_TelnetWorkerThreadHandle, 0);
    }
    CloseHandle(g_TelnetWorkerThreadHandle);
}

// Appends the string and CR LF to the output buffer and wakes the broadcast thread; drops the
// string when it does not fit in what is left of the buffer's first 0x3FF bytes.
// 1.07 beta TelnetD: 6feb1fc0
extern "C" void __fastcall TelnetSendString(char * pszString) {
    int nLength = 0;
    int nSpace = 0;
    if (!pszString || !*pszString) {
        return;
    }
    EnterCriticalSection(&g_TelnetOutBufCrit.m_critsect);
    nSpace = (int)(&g_TelnetOutBuf[sizeof(g_TelnetOutBuf) - 1] - g_TelnetOutBufCursor);
    nLength = Storm::Source::SSTR::SStrLen(pszString);
    if (nSpace < nLength + 2) {
        LeaveCriticalSection(&g_TelnetOutBufCrit.m_critsect);
        return;
    }
    Storm::Source::SSTR::SStrCopy(g_TelnetOutBufCursor, pszString, nSpace);
    g_TelnetOutBufCursor += nLength;
    *g_TelnetOutBufCursor++ = '\r';
    *g_TelnetOutBufCursor++ = '\n';
    LeaveCriticalSection(&g_TelnetOutBufCrit.m_critsect);
    SetEvent(g_TelnetEvents[0]);
}
