// TelnetD TND_IO.CPP: the socket server under the console. Listening sockets report accepts
// to the console thread's window (WSAAsyncSelect); each accepted socket becomes a CONNREC on an
// I/O completion port, with one overlapped read and a queue of overlapped writes completed by
// two worker threads per processor. Every connection is in g_TND_ConnList, under
// g_TND_ConnListLock.
//
// Reconstructed from the LoD 1.07 beta TelnetD.dll (2001-04-14, debug build); not part of the
// 1.14d byte match and not linked into Game.exe. __FILE__ is D:\D2\source\TelnetD\TND_IO.CPP;
// the debug build's __LINE__ values are passed as the literals the binary computes. The
// functions follow the binary's order, which is not the source's: the __LINE__ bases put
// TND_OnWriteComplete (line 194) before TND_DestroyConnection (line 220) in the file.

#include "Source/TelnetD/TND_IO.h"
#include <mswsock.h>
#include <process.h>
#include <new>

namespace TelnetD {

static char s_szTndIoFile[] = "D:\\D2\\source\\TelnetD\\TND_IO.CPP";

static HWND g_TND_Hwnd = nullptr;                                     // 1.07 beta TelnetD: 6fec9bb0
TND_RWLOCK g_TND_ConnListLock;                                        // 1.07 beta TelnetD: 6fec9bb8
static LISTENREC * g_TND_ListenList = nullptr;                        // 1.07 beta TelnetD: 6fec9bc4
static int g_TND_Shutdown = 0;                                        // 1.07 beta TelnetD: 6fec9bc8
static HANDLE * g_TND_IoWorkerThreads = nullptr;                      // 1.07 beta TelnetD: 6fec9bcc
TSList<CONNREC, TSGetLink<CONNREC>> g_TND_ConnList;                   // 1.07 beta TelnetD: 6fec9bd0
static HANDLE g_TND_IoCompletionPort = nullptr;                       // 1.07 beta TelnetD: 6fec9bdc
static uint32_t g_TND_IoWorkerThreadCount = 0;                        // 1.07 beta TelnetD: 6fec9be0

// The list's and the lock's constructors and destructors, the dynamic initialisers the compiler
// emits at the head of the unit (6feb2a30-6feb2c10).
static struct TndIoGlobalsInit {
    TndIoGlobalsInit() {
        g_TND_ConnList.Constructor();
        TND_RWLockInit(&g_TND_ConnListLock);
    }
    ~TndIoGlobalsInit() {
        TND_RWLockDestroy(&g_TND_ConnListLock);
        g_TND_ConnList.Destructor();
    }
} s_TndIoGlobalsInit;

static BOOL __fastcall TND_AcceptConnection(SOCKET hListenSocket);
static BOOL __fastcall TND_CreateConnection(SOCKET hSocket, TND_EVENTPROC pfnEvent);
static void __fastcall TND_ReleaseConnection(CONNREC * pConn);
static void __fastcall TND_DestroyConnection(CONNREC * pConn);
static void __fastcall TND_PostRead(CONNREC * pConn);
static unsigned __stdcall TND_IoWorkerThread(void * pArg);
static void __fastcall TND_OnReadComplete(CONNREC * pConn, uint32_t cbRead);
static void __fastcall TND_OnWriteComplete(CONNREC * pConn);
static void __fastcall TND_PostWrite(CONNREC * pConn);

// Hands an already connected socket to the window thread, which makes it a connection.
// Nothing in the DLL calls it.
// 1.07 beta TelnetD: 6feb2c50
BOOL __fastcall TND_PostConnection(SOCKET hSocket, TND_EVENTPROC pfnEvent) {
    if (!g_TND_Hwnd) {
        return FALSE;
    }
    PostMessageA(g_TND_Hwnd, TND_WM_ADDSOCKET, (WPARAM)hSocket, (LPARAM)pfnEvent);
    return TRUE;
}

// Accepts on every listening socket until each has nothing pending (the console's one-second
// timer).
// 1.07 beta TelnetD: 6feb2cd0
void __cdecl TND_DrainPendingAccepts() {
    for (LISTENREC * pListen = g_TND_ListenList; pListen; pListen = pListen->pNext) {
        while (TND_AcceptConnection(pListen->hSocket)) {
        }
    }
}

// Accepts one connection on a known listening socket and gives it that socket's event procedure.
// 1.07 beta TelnetD: 6feb2d40
static BOOL __fastcall TND_AcceptConnection(SOCKET hListenSocket) {
    TND_EVENTPROC pfnEvent = nullptr;
    LISTENREC * pListen = g_TND_ListenList;
    while (pListen && !pfnEvent) {
        if (pListen->hSocket == hListenSocket) {
            pfnEvent = pListen->pfnEvent;
        } else {
            pListen = pListen->pNext;
        }
    }
    if (!pfnEvent) {
        return FALSE;
    }
    int nAddrLen = sizeof(sockaddr_in);
    sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    SOCKET hSocket = accept(hListenSocket, (sockaddr *)&addr, &nAddrLen);
    if (hSocket == INVALID_SOCKET) {
        return FALSE;
    }
    return TND_CreateConnection(hSocket, pfnEvent);
}

// Makes the connection: keep-alive and non-blocking, the record, the completion port, CONNECT
// to the event procedure, the list, and the first read unless CONNECT said no. A socket the
// port refuses is destroyed with a DISCONNECT that no CONNECT preceded.
// 1.07 beta TelnetD: 6feb2e20
static BOOL __fastcall TND_CreateConnection(SOCKET hSocket, TND_EVENTPROC pfnEvent) {
    int bKeepAlive = 1;
    setsockopt(hSocket, SOL_SOCKET, SO_KEEPALIVE, (char *)&bKeepAlive, sizeof(bKeepAlive));
    u_long bNonBlocking = 1;
    ioctlsocket(hSocket, FIONBIO, &bNonBlocking);

    void * pMem = Storm::Source::SMem::SMemAlloc(sizeof(CONNREC), s_szTndIoFile, 87, 0);
    CONNREC * pConn = new (pMem) CONNREC;
    if (!pConn) {
        closesocket(hSocket);
        return FALSE;
    }
    memset(pConn, 0, sizeof(CONNREC));
    InitializeCriticalSection(&pConn->critsect);
    pConn->hSocket = hSocket;
    pConn->pfnEvent = pfnEvent;
    pConn->nRefCount = 1;
    int nAddrLen = sizeof(sockaddr_in);
    getpeername(pConn->hSocket, (sockaddr *)&pConn->addrPeer, &nAddrLen);
    if (!CreateIoCompletionPort((HANDLE)hSocket, g_TND_IoCompletionPort, (ULONG_PTR)pConn, 0)) {
        TND_DestroyConnection(pConn);
        return FALSE;
    }

    uint32_t cbConsumed = 0;
    BOOL bAccepted = pConn->pfnEvent(pConn, pConn->hSocket, TND_EVENT_CONNECT, &pConn->pUser, pConn->aBuffer, 0, &cbConsumed);
    TND_RWLockEnter(&g_TND_ConnListLock, TRUE);
    g_TND_ConnList.LinkNode(pConn, 2, nullptr);
    TND_RWLockLeave(&g_TND_ConnListLock, TRUE);
    if (bAccepted) {
        TND_PostRead(pConn);
    }
    TND_ReleaseConnection(pConn);
    return TRUE;
}

// Drops a reference; the last one closes the socket and destroys the connection.
// 1.07 beta TelnetD: 6feb3160
static void __fastcall TND_ReleaseConnection(CONNREC * pConn) {
    EnterCriticalSection(&pConn->critsect);
    if (InterlockedDecrement(&pConn->nRefCount) == 0) {
        closesocket(pConn->hSocket);
        pConn->hSocket = INVALID_SOCKET;
        LeaveCriticalSection(&pConn->critsect);
        TND_DestroyConnection(pConn);
        return;
    }
    LeaveCriticalSection(&pConn->critsect);
}

// DISCONNECT to the event procedure, then the send queue, the socket, the list link and the
// record. Line 220 in the original.
// 1.07 beta TelnetD: 6feb32a0
static void __fastcall TND_DestroyConnection(CONNREC * pConn) {
    uint32_t cbConsumed = 0;
    pConn->pfnEvent(pConn, pConn->hSocket, TND_EVENT_DISCONNECT, &pConn->pUser, pConn->aBuffer, pConn->cbBuffered, &cbConsumed);
    while (pConn->pSendQueue) {
        if (pConn->pSendQueue->hFile != INVALID_HANDLE_VALUE) {
            CloseHandle(pConn->pSendQueue->hFile);
        }
        SENDREC * pNext = pConn->pSendQueue->pNext;
        Storm::Source::SMem::SMemFree(pConn->pSendQueue, s_szTndIoFile, 237, 0);
        pConn->pSendQueue = pNext;
    }
    if (pConn->hSocket != INVALID_SOCKET) {
        closesocket(pConn->hSocket);
        pConn->hSocket = INVALID_SOCKET;
    }
    DeleteCriticalSection(&pConn->critsect);
    TND_RWLockEnter(&g_TND_ConnListLock, TRUE);
    g_TND_ConnList.UnlinkNode(pConn);
    TND_RWLockLeave(&g_TND_ConnListLock, TRUE);
    Storm::Source::SMem::SMemFree(pConn, s_szTndIoFile, 248, 0);
}

// Reads into the free end of the buffer; a read that fails outright gives its reference back.
// 1.07 beta TelnetD: 6feb3440
static void __fastcall TND_PostRead(CONNREC * pConn) {
    InterlockedIncrement(&pConn->nRefCount);
    if (!ReadFile((HANDLE)pConn->hSocket, &pConn->aBuffer[pConn->cbBuffered], sizeof(pConn->aBuffer) - pConn->cbBuffered,
                  &pConn->cbRead, &pConn->ovRead)) {
        if (GetLastError() != ERROR_IO_PENDING) {
            InterlockedDecrement(&pConn->nRefCount);
        }
    }
}

// Stops the workers (one empty completion each), closes the port and the listening sockets.
// Connections still open are left as they are. Line 355 in the original.
// 1.07 beta TelnetD: 6feb3520
void __cdecl TND_IoShutdown() {
    g_TND_Shutdown = 1;
    if (g_TND_IoWorkerThreads) {
        uint32_t i;
        for (i = 0; i < g_TND_IoWorkerThreadCount; ++i) {
            PostQueuedCompletionStatus(g_TND_IoCompletionPort, 0, 0, nullptr);
        }
        WaitForMultipleObjects(g_TND_IoWorkerThreadCount, g_TND_IoWorkerThreads, TRUE, INFINITE);
        for (i = 0; i < g_TND_IoWorkerThreadCount; ++i) {
            CloseHandle(g_TND_IoWorkerThreads[i]);
        }
        Storm::Source::SMem::SMemFree(g_TND_IoWorkerThreads, s_szTndIoFile, 364, 0);
        g_TND_IoWorkerThreads = nullptr;
        g_TND_IoWorkerThreadCount = 0;
    }
    if (g_TND_IoCompletionPort) {
        CloseHandle(g_TND_IoCompletionPort);
        g_TND_IoCompletionPort = nullptr;
    }
    while (g_TND_ListenList) {
        LISTENREC * pNext = g_TND_ListenList->pNext;
        closesocket(g_TND_ListenList->hSocket);
        Storm::Source::SMem::SMemFree(g_TND_ListenList, s_szTndIoFile, 377, 0);
        g_TND_ListenList = pNext;
    }
    WSACleanup();
}

// Winsock 1.1, the completion port and two worker threads per processor at highest priority.
// A failure part way leaves what was made. Line 385 in the original.
// 1.07 beta TelnetD: 6feb3710
BOOL __fastcall TND_IoInit(HWND hWnd) {
    g_TND_Shutdown = 0;
    g_TND_Hwnd = hWnd;
    WSADATA wsaData;
    if (WSAStartup(MAKEWORD(1, 1), &wsaData)) {
        TND_LogPrintf("%s, %s, %d, %u", "WSAStartup", s_szTndIoFile, 393, WSAGetLastError());
        return FALSE;
    }
    if (wsaData.wVersion != MAKEWORD(1, 1)) {
        TND_LogPrintf("%s, %s, %d, 0x%x", "WSA-version-error", s_szTndIoFile, 397, GetLastError());
        WSACleanup();
        return FALSE;
    }

    SYSTEM_INFO si;
    memset(&si, 0, sizeof(si));
    GetSystemInfo(&si);
    DWORD nProcessors = si.dwNumberOfProcessors ? si.dwNumberOfProcessors : 1;
    g_TND_IoWorkerThreadCount = nProcessors * 2;

    g_TND_IoCompletionPort = CreateIoCompletionPort(INVALID_HANDLE_VALUE, nullptr, 0, 0);
    if (!g_TND_IoCompletionPort) {
        TND_LogPrintf("%s, %s, %d, 0x%x", "CreateIoCompletionPort", s_szTndIoFile, 419, GetLastError());
        return FALSE;
    }
    g_TND_IoWorkerThreads = (HANDLE *)Storm::Source::SMem::SMemAlloc(g_TND_IoWorkerThreadCount * sizeof(HANDLE), s_szTndIoFile, 425, 0);
    if (!g_TND_IoWorkerThreads) {
        TND_LogPrintf("%s, %s, %d, 0x%x", "MEMORY-ALLOCATION", s_szTndIoFile, 426, GetLastError());
        return FALSE;
    }
    for (uint32_t i = 0; i < g_TND_IoWorkerThreadCount; ++i) {
        unsigned nThreadId;
        g_TND_IoWorkerThreads[i] = (HANDLE)_beginthreadex(nullptr, 0, TND_IoWorkerThread, nullptr, 0, &nThreadId);
        if (!g_TND_IoWorkerThreads[i]) {
            TND_LogPrintf("%s, %s, %d, 0x%x", "beginthreadex", s_szTndIoFile, 439, GetLastError());
            return FALSE;
        }
        SetThreadPriority(g_TND_IoWorkerThreads[i], THREAD_PRIORITY_HIGHEST);
    }
    return TRUE;
}

// A completion with data is a read or a write by its OVERLAPPED; every completion with a
// connection drops the reference its operation held. An empty completion ends the thread
// once TND_IoShutdown has set the flag.
// 1.07 beta TelnetD: 6feb3aa0
static unsigned __stdcall TND_IoWorkerThread(void * pArg) {
    for (;;) {
        DWORD cbTransferred = 0;
        ULONG_PTR nKey = 0;
        LPOVERLAPPED pOverlapped = nullptr;
        BOOL bOk = GetQueuedCompletionStatus(g_TND_IoCompletionPort, &cbTransferred, &nKey, &pOverlapped, INFINITE);
        CONNREC * pConn = (CONNREC *)nKey;
        if (!pConn) {
            if (g_TND_Shutdown) {
                break;
            }
            continue;
        }
        if (bOk && cbTransferred) {
            if (pOverlapped == &pConn->ovRead) {
                TND_OnReadComplete(pConn, cbTransferred);
            } else if (pOverlapped == &pConn->ovWrite) {
                TND_OnWriteComplete(pConn);
            }
        }
        TND_ReleaseConnection(pConn);
    }
    return 0;
}

// Terminates the buffered data and offers all of it to the event procedure. FALSE closes the
// socket; what it did not take stays for the next read; a full buffer closes the socket.
// The terminator is written one past the buffer when the read filled it.
// 1.07 beta TelnetD: 6feb3b90
static void __fastcall TND_OnReadComplete(CONNREC * pConn, uint32_t cbRead) {
    if (!pConn->pfnEvent) {
        return;
    }
    cbRead += pConn->cbBuffered;
    pConn->aBuffer[cbRead] = '\0';
    uint32_t cbConsumed = 0;
    if (!pConn->pfnEvent(pConn, pConn->hSocket, TND_EVENT_DATA, &pConn->pUser, pConn->aBuffer, cbRead, &cbConsumed)) {
        closesocket(pConn->hSocket);
        pConn->hSocket = INVALID_SOCKET;
        return;
    }
    if (cbConsumed >= cbRead) {
        pConn->cbBuffered = 0;
    } else if (cbConsumed == 0) {
        pConn->cbBuffered = cbRead;
    } else {
        memmove(pConn->aBuffer, &pConn->aBuffer[cbConsumed], cbRead - cbConsumed);
        pConn->cbBuffered = cbRead - cbConsumed;
    }
    if (pConn->cbBuffered >= sizeof(pConn->aBuffer)) {
        closesocket(pConn->hSocket);
        pConn->hSocket = INVALID_SOCKET;
        return;
    }
    TND_PostRead(pConn);
}

// Frees the write at the head of the queue (a partial write is not resumed) and starts the
// next. Line 194 in the original.
// 1.07 beta TelnetD: 6feb3d20
static void __fastcall TND_OnWriteComplete(CONNREC * pConn) {
    if (!pConn->pSendQueue) {
        return;
    }
    int bClosedFile = 0;
    int bMore = 0;
    EnterCriticalSection(&pConn->critsect);
    if (pConn->pSendQueue) {
        if (pConn->pSendQueue->hFile != INVALID_HANDLE_VALUE) {
            bClosedFile = 1;
            CloseHandle(pConn->pSendQueue->hFile);
        }
        SENDREC * pNext = pConn->pSendQueue->pNext;
        Storm::Source::SMem::SMemFree(pConn->pSendQueue, s_szTndIoFile, 208, 0);
        pConn->pSendQueue = pNext;
    }
    bMore = pConn->pSendQueue != nullptr;
    LeaveCriticalSection(&pConn->critsect);
    if (bMore) {
        TND_PostWrite(pConn);
    }
}

// Writes the head of the queue: a memory block with WriteFile, a file with TransmitFile. A
// write that fails outright gives its reference back.
// 1.07 beta TelnetD: 6feb3e60
static void __fastcall TND_PostWrite(CONNREC * pConn) {
    if (!pConn->pSendQueue) {
        return;
    }
    InterlockedIncrement(&pConn->nRefCount);
    if (pConn->pSendQueue->hFile == INVALID_HANDLE_VALUE) {
        if (!WriteFile((HANDLE)pConn->hSocket, pConn->pSendQueue->aData, pConn->pSendQueue->cbData, &pConn->cbWritten, &pConn->ovWrite)) {
            if (GetLastError() != ERROR_IO_PENDING) {
                InterlockedDecrement(&pConn->nRefCount);
            }
        }
    } else {
        if (!TransmitFile(pConn->hSocket, pConn->pSendQueue->hFile, 0, 0, &pConn->ovWrite, nullptr, 0)) {
            if (GetLastError() != ERROR_IO_PENDING) {
                InterlockedDecrement(&pConn->nRefCount);
            }
        }
    }
}

// A listening socket on every address at nPort, its accepts reported to the window. The record
// is listed before bind, so a socket that fails to bind or listen stays in the list.
// Line 451 in the original.
// 1.07 beta TelnetD: 6feb3fd0
BOOL __fastcall TND_Listen(uint16_t nPort, TND_EVENTPROC pfnEvent) {
    SOCKET hSocket = socket(AF_INET, SOCK_STREAM, 0);
    if (hSocket == INVALID_SOCKET) {
        TND_LogPrintf("%s, %s, %d, %u", "socket", s_szTndIoFile, 456, WSAGetLastError());
        return FALSE;
    }
    void * pMem = Storm::Source::SMem::SMemAlloc(sizeof(LISTENREC), s_szTndIoFile, 462, 0);
    LISTENREC * pListen = new (pMem) LISTENREC;
    if (!pListen) {
        TND_LogPrintf("%s, %s, %d, 0x%x", "MEMORY-ALLOCATION", s_szTndIoFile, 470, GetLastError());
        return FALSE;
    }
    pListen->hSocket = hSocket;
    pListen->pfnEvent = pfnEvent;
    pListen->pNext = g_TND_ListenList;
    g_TND_ListenList = pListen;

    sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_port = htons(nPort);
    addr.sin_family = AF_INET;
    if (bind(hSocket, (sockaddr *)&addr, sizeof(addr))) {
        TND_LogPrintf("%s, %s, %d, %u", "bind", s_szTndIoFile, 482, WSAGetLastError());
        return FALSE;
    }
    if (listen(hSocket, 250)) {
        TND_LogPrintf("%s, %s, %d, %u", "listen", s_szTndIoFile, 489, WSAGetLastError());
        return FALSE;
    }
    if (WSAAsyncSelect(hSocket, g_TND_Hwnd, TND_WM_ACCEPT, FD_ACCEPT)) {
        TND_LogPrintf("%s, %s, %d, %u", "WSAAsyncSelect", s_szTndIoFile, 495, WSAGetLastError());
        return FALSE;
    }
    return TRUE;
}

// The window messages TND_IO owns: an accept on a listening socket (lParam compared whole with
// FD_ACCEPT, so an error in its high word drops the accept), and a socket TND_PostConnection
// posted. TRUE when the message was one of the two.
// 1.07 beta TelnetD: 6feb4250
BOOL __fastcall TND_HandleSocketMessage(UINT uMsg, WPARAM wParam, LPARAM lParam) {
    switch (uMsg) {
        case TND_WM_ACCEPT:
            if (lParam == FD_ACCEPT) {
                TND_AcceptConnection((SOCKET)wParam);
            }
            return TRUE;
        case TND_WM_ADDSOCKET:
            TND_CreateConnection((SOCKET)wParam, (TND_EVENTPROC)lParam);
            return TRUE;
    }
    return FALSE;
}

// Sends a block: directly while nothing is queued, the rest (or all) queued behind the writes in
// flight. Nothing in the DLL calls it. Line 521 in the original.
// 1.07 beta TelnetD: 6feb42f0
BOOL __fastcall TND_Send(CONNREC * pConn, const void * pData, uint32_t cbData) {
    EnterCriticalSection(&pConn->critsect);
    if (pConn->hSocket == INVALID_SOCKET) {
        LeaveCriticalSection(&pConn->critsect);
        return FALSE;
    }
    int bQueued = pConn->pSendQueue != nullptr;
    if (!bQueued) {
        int nSent = send(pConn->hSocket, (const char *)pData, cbData, 0);
        uint32_t cbSent = nSent != SOCKET_ERROR ? (uint32_t)nSent : 0;
        if (cbSent >= cbData) {
            LeaveCriticalSection(&pConn->critsect);
            return TRUE;
        }
        pData = (const char *)pData + cbSent;
        cbData -= cbSent;
    }
    SENDREC ** ppTail;
    for (ppTail = &pConn->pSendQueue; *ppTail; ppTail = &(*ppTail)->pNext) {
    }
    *ppTail = (SENDREC *)Storm::Source::SMem::SMemAlloc(cbData + sizeof(SENDREC), s_szTndIoFile, 548, 0);
    if (!*ppTail) {
        LeaveCriticalSection(&pConn->critsect);
        return FALSE;
    }
    (*ppTail)->pNext = nullptr;
    (*ppTail)->hFile = INVALID_HANDLE_VALUE;
    (*ppTail)->cbData = cbData;
    memcpy((*ppTail)->aData, pData, cbData);
    LeaveCriticalSection(&pConn->critsect);
    if (!bQueued) {
        TND_PostWrite(pConn);
    }
    return TRUE;
}

// Nothing in the DLL calls it.
// 1.07 beta TelnetD: 6feb4510
BOOL __fastcall TND_SetEventProc(CONNREC * pConn, TND_EVENTPROC pfnEvent) {
    EnterCriticalSection(&pConn->critsect);
    pConn->pfnEvent = pfnEvent;
    LeaveCriticalSection(&pConn->critsect);
    return TRUE;
}

// Queues a file for TransmitFile; the queue closes the handle when it is sent. Nothing in the
// DLL calls it. Line 578 in the original.
// 1.07 beta TelnetD: 6feb45a0
BOOL __fastcall TND_SendFile(CONNREC * pConn, HANDLE hFile) {
    EnterCriticalSection(&pConn->critsect);
    if (pConn->hSocket == INVALID_SOCKET) {
        LeaveCriticalSection(&pConn->critsect);
        return FALSE;
    }
    int bQueued = pConn->pSendQueue != nullptr;
    SENDREC ** ppTail;
    for (ppTail = &pConn->pSendQueue; *ppTail; ppTail = &(*ppTail)->pNext) {
    }
    void * pMem = Storm::Source::SMem::SMemAlloc(sizeof(SENDREC), s_szTndIoFile, 592, 0);
    *ppTail = new (pMem) SENDREC;
    if (!*ppTail) {
        LeaveCriticalSection(&pConn->critsect);
        return FALSE;
    }
    (*ppTail)->pNext = nullptr;
    (*ppTail)->hFile = hFile;
    (*ppTail)->cbData = 0;
    LeaveCriticalSection(&pConn->critsect);
    if (!bQueued) {
        TND_PostWrite(pConn);
    }
    return TRUE;
}

} // namespace TelnetD
