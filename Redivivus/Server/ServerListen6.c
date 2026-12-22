/*
 * Redivivus' own code, not recovered from any Blizzard binary.
 *
 * The server library's IPv6 front (listen_address "::"). The engine's listener (Fog's QServer)
 * binds IPv4 only, 0.0.0.0 on the game port, and keeps every client as an IPv4 address. This
 * listens on [::] on the same port, IPv6 only (IPV6_V6ONLY, so the two binds share the port),
 * and splices each connection byte for byte to the engine at 127.0.0.1. IPv4 clients never pass
 * through here; the engine sees every IPv6 client as 127.0.0.1.
 *
 * Plain C on the system's own socket headers: the library's C++ units are compiled against the
 * Win32 surface (d2_platform.h), whose Winsock records are IPv4 only, so this unit is built on
 * its own (cmake/server-library.cmake) and called through ServerListen6.h.
 *
 * One thread listens; one thread per connection, at most kMaxConnections. A side that closes is
 * passed on as a half-close to the other; a connection ends when both sides closed, on an error,
 * or when the front stops.
 */
#if !defined(_WIN32) && !defined(__APPLE__) && !defined(_POSIX_C_SOURCE)
#define _POSIX_C_SOURCE 200809L  /* nanosleep and the IPv6 socket names under a strict -std */
#endif
#include "Redivivus/Server/ServerListen6.h"

#include <stdio.h>
#include <string.h>

#if defined(_WIN32)
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
typedef SOCKET Socket;
#define kInvalidSocket INVALID_SOCKET
#define CloseSocket closesocket
#define SHUT_WR SD_SEND
#else
#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <pthread.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>
typedef int Socket;
#define kInvalidSocket (-1)
#define CloseSocket close
#endif

enum { kMaxConnections = 256, kBufferSize = 16 * 1024, kPollMs = 200 };

static volatile long gbStop = 0;
static volatile long gnLive = 0;
static Socket ghListen = kInvalidSocket;
static uint16_t gnPort = 0;
#if defined(_WIN32)
static HANDLE ghThread = NULL;
#else
static pthread_t gtThread;
static int gbThread = 0;
#endif

static long AtomicAdd(volatile long * p, long n) {
#if defined(_WIN32)
    return InterlockedExchangeAdd(p, n) + n;
#else
    return __sync_add_and_fetch(p, n);
#endif
}

static long AtomicRead(volatile long * p) {
    return AtomicAdd(p, 0);
}

static void SleepMs(unsigned n) {
#if defined(_WIN32)
    Sleep(n);
#else
    struct timespec t;
    t.tv_sec = n / 1000;
    t.tv_nsec = (long)(n % 1000) * 1000000L;
    nanosleep(&t, NULL);
#endif
}

/* Waits up to kPollMs for a or b (either may be kInvalidSocket) to be readable (or closed).
 * Returns the number ready, or -1; *pa / *pb say which. */
static int WaitReadable(Socket a, Socket b, int * pa, int * pb) {
#if defined(_WIN32)
    /* Winsock's fd_set is an array of sockets: no limit on their values. */
    fd_set tSet;
    struct timeval tWait;
    int n;
    FD_ZERO(&tSet);
    if (a != kInvalidSocket) {
        FD_SET(a, &tSet);
    }
    if (b != kInvalidSocket) {
        FD_SET(b, &tSet);
    }
    tWait.tv_sec = 0;
    tWait.tv_usec = kPollMs * 1000;
    n = select(0, &tSet, NULL, NULL, &tWait);
    *pa = n > 0 && a != kInvalidSocket && FD_ISSET(a, &tSet);
    *pb = n > 0 && b != kInvalidSocket && FD_ISSET(b, &tSet);
    return n;
#else
    /* poll, not select: a descriptor past FD_SETSIZE is fine. */
    struct pollfd aPoll[2];
    int n;
    aPoll[0].fd = a;
    aPoll[0].events = POLLIN;
    aPoll[0].revents = 0;
    aPoll[1].fd = b;
    aPoll[1].events = POLLIN;
    aPoll[1].revents = 0;
    n = poll(aPoll, 2, kPollMs);  /* a negative fd is skipped */
    *pa = n > 0 && a != kInvalidSocket && (aPoll[0].revents & (POLLIN | POLLHUP | POLLERR));
    *pb = n > 0 && b != kInvalidSocket && (aPoll[1].revents & (POLLIN | POLLHUP | POLLERR));
    return n;
#endif
}

static int SendAll(Socket s, const char * p, int n) {
    while (n > 0) {
        const int nSent = (int)send(s, p, n, 0);
        if (nSent <= 0) {
            return 0;
        }
        p += nSent;
        n -= nSent;
    }
    return 1;
}

static void NoDelay(Socket s) {
    int nOne = 1;
    setsockopt(s, IPPROTO_TCP, TCP_NODELAY, (const char *)&nOne, sizeof(nOne));
}

/* One connection: the client's socket, spliced to a new one to the engine. */
static void Splice(Socket hClient) {
    struct sockaddr_in tEngine;
    char aBuffer[kBufferSize];
    Socket hEngine = socket(AF_INET, SOCK_STREAM, 0);
    int bClientOpen = 1, bEngineOpen = 1;
    if (hEngine == kInvalidSocket) {
        CloseSocket(hClient);
        return;
    }
    memset(&tEngine, 0, sizeof(tEngine));
    tEngine.sin_family = AF_INET;
    tEngine.sin_port = htons(gnPort);
    tEngine.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (connect(hEngine, (const struct sockaddr *)&tEngine, sizeof(tEngine)) != 0) {
        CloseSocket(hEngine);
        CloseSocket(hClient);
        return;
    }
    NoDelay(hClient);
    NoDelay(hEngine);
    while ((bClientOpen || bEngineOpen) && !AtomicRead(&gbStop)) {
        int bFromClient = 0, bFromEngine = 0;
        const int n = WaitReadable(bClientOpen ? hClient : kInvalidSocket, bEngineOpen ? hEngine : kInvalidSocket,
            &bFromClient, &bFromEngine);
        if (n < 0) {
            break;
        }
        if (bFromClient) {
            const int nRead = (int)recv(hClient, aBuffer, sizeof(aBuffer), 0);
            if (nRead < 0) {
                break;
            }
            if (nRead == 0) {
                bClientOpen = 0;
                shutdown(hEngine, SHUT_WR);
            } else if (!SendAll(hEngine, aBuffer, nRead)) {
                break;
            }
        }
        if (bFromEngine) {
            const int nRead = (int)recv(hEngine, aBuffer, sizeof(aBuffer), 0);
            if (nRead < 0) {
                break;
            }
            if (nRead == 0) {
                bEngineOpen = 0;
                shutdown(hClient, SHUT_WR);
            } else if (!SendAll(hClient, aBuffer, nRead)) {
                break;
            }
        }
    }
    CloseSocket(hEngine);
    CloseSocket(hClient);
}

#if defined(_WIN32)
static DWORD WINAPI SpliceThread(LPVOID pArg) {
    Splice((Socket)(uintptr_t)pArg);
    AtomicAdd(&gnLive, -1);
    return 0;
}
#else
static void * SpliceThread(void * pArg) {
    Splice((Socket)(intptr_t)pArg);
    AtomicAdd(&gnLive, -1);
    return NULL;
}
#endif

static int StartSplice(Socket hClient) {
    AtomicAdd(&gnLive, 1);
#if defined(_WIN32)
    {
        HANDLE h = CreateThread(NULL, 128 * 1024, SpliceThread, (LPVOID)(uintptr_t)hClient,
            STACK_SIZE_PARAM_IS_A_RESERVATION, NULL);
        if (h) {
            CloseHandle(h);
            return 1;
        }
    }
#else
    {
        pthread_t t;
        pthread_attr_t tAttr;
        int bStarted;
        pthread_attr_init(&tAttr);
        pthread_attr_setstacksize(&tAttr, 128 * 1024);
        pthread_attr_setdetachstate(&tAttr, PTHREAD_CREATE_DETACHED);
        bStarted = pthread_create(&t, &tAttr, SpliceThread, (void *)(intptr_t)hClient) == 0;
        pthread_attr_destroy(&tAttr);
        if (bStarted) {
            return 1;
        }
    }
#endif
    AtomicAdd(&gnLive, -1);
    return 0;
}

static void ListenLoop(void) {
    while (!AtomicRead(&gbStop)) {
        int bReady = 0, bUnused = 0;
        Socket hClient;
        if (WaitReadable(ghListen, kInvalidSocket, &bReady, &bUnused) <= 0 || !bReady) {
            continue;
        }
        hClient = accept(ghListen, NULL, NULL);
        if (hClient == kInvalidSocket) {
            continue;
        }
        if (AtomicRead(&gnLive) >= kMaxConnections || !StartSplice(hClient)) {
            CloseSocket(hClient);
        }
    }
}

#if defined(_WIN32)
static DWORD WINAPI ListenThread(LPVOID pArg) {
    (void)pArg;
    ListenLoop();
    return 0;
}
#else
static void * ListenThread(void * pArg) {
    (void)pArg;
    ListenLoop();
    return NULL;
}
#endif

int RedivivusServer_Listen6Start(uint16_t nPort, char * szError, size_t nErrorSize) {
    struct sockaddr_in6 tAddr;
    int nOne = 1;
#if defined(_WIN32)
    WSADATA tData;
    WSAStartup(MAKEWORD(2, 2), &tData);
#endif
    gbStop = 0;
    gnPort = nPort;
    ghListen = socket(AF_INET6, SOCK_STREAM, 0);
    if (ghListen == kInvalidSocket) {
        snprintf(szError, nErrorSize, "no IPv6 socket on this system");
        return -1;
    }
    setsockopt(ghListen, IPPROTO_IPV6, IPV6_V6ONLY, (const char *)&nOne, sizeof(nOne));
#if !defined(_WIN32)
    /* The connections of a run before this one may still be in TIME_WAIT on the port. (On
     * Windows the option would let another socket take a port in use; its bind does not need it.) */
    setsockopt(ghListen, SOL_SOCKET, SO_REUSEADDR, (const char *)&nOne, sizeof(nOne));
#endif
    memset(&tAddr, 0, sizeof(tAddr));
    tAddr.sin6_family = AF_INET6;
    tAddr.sin6_port = htons(nPort);
    tAddr.sin6_addr = in6addr_any;
    if (bind(ghListen, (const struct sockaddr *)&tAddr, sizeof(tAddr)) != 0 || listen(ghListen, 64) != 0) {
        snprintf(szError, nErrorSize, "cannot listen on [::]:%u (error %d)", (unsigned)nPort,
#if defined(_WIN32)
            WSAGetLastError());
#else
            errno);
#endif
        CloseSocket(ghListen);
        ghListen = kInvalidSocket;
        return -1;
    }
#if defined(_WIN32)
    ghThread = CreateThread(NULL, 0, ListenThread, NULL, 0, NULL);
    if (!ghThread) {
#else
    gbThread = pthread_create(&gtThread, NULL, ListenThread, NULL) == 0;
    if (!gbThread) {
#endif
        snprintf(szError, nErrorSize, "no thread for the IPv6 listener");
        CloseSocket(ghListen);
        ghListen = kInvalidSocket;
        return -1;
    }
    return 0;
}

void RedivivusServer_Listen6Stop(void) {
    int nWait;
    if (ghListen == kInvalidSocket) {
        return;
    }
    AtomicAdd(&gbStop, 1);
#if defined(_WIN32)
    WaitForSingleObject(ghThread, INFINITE);
    CloseHandle(ghThread);
    ghThread = NULL;
#else
    if (gbThread) {
        pthread_join(gtThread, NULL);
        gbThread = 0;
    }
#endif
    CloseSocket(ghListen);
    ghListen = kInvalidSocket;
    /* The connections see the stop within one poll. */
    for (nWait = 0; nWait < 50 && AtomicRead(&gnLive) > 0; nWait++) {
        SleepMs(kPollMs / 4);
    }
}
