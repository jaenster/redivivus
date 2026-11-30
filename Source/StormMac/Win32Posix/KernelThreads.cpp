// Win32Posix: threads, Sleep and the critical sections (Win32Mac's Win32_Threads.cpp and the
// critical sections of Win32_Process.cpp).
//
// A thread is a pthread behind a waitable object that is signaled when the thread ends; the
// thread holds its own reference, so its handle may be closed while it runs. The thread id is
// the pthread's Mach port name on macOS: 32 bits, nonzero and unique while the thread lives, as a
// Windows thread id is. Elsewhere it is the layer's own number, handed out once per thread (a
// thread the layer starts gets its number before it runs, any other on its first ask), so
// CreateThread can return it without waiting for the thread. A critical section is re-entrant, as on Windows and in Win32Mac: a
// recursive pthread mutex, which the SDK record holds in LockSemaphore. A section the game
// zero-initialises and enters without InitializeCriticalSection gets its mutex on first use.
#if !defined(_WIN32) && D2_BACKEND_POSIX

#include <errno.h>
#include <pthread.h>
#include <string.h>
#include <sched.h>
#include <time.h>
#include <unistd.h>

#include "Source/StormMac/Win32Posix/Win32PosixKernelPriv.h"

using namespace Win32Posix;

namespace {

struct ThreadObject : Object {
    ThreadObject() : Object(OBJECT_THREAD) {
        bWaitable = true;
        bManualReset = true;
    }
    DWORD (*pfnStart)(LPVOID) = nullptr;
    unsigned (*pfnStartEx)(void*) = nullptr;
    LPVOID pParameter = nullptr;
    DWORD dwExitCode = 0x103;  // STILL_ACTIVE
    DWORD dwThreadId = 0;
    int nPriority = 0;
};

thread_local ThreadObject* tl_pThread = nullptr;
thread_local int tl_nPriority = 0;  // a thread the layer did not start (the main one)

#if !defined(__APPLE__)
// Multiples of four from 0x1000, as Windows hands them out.
std::atomic<DWORD> g_nNextThreadId{0x1000};
thread_local DWORD tl_dwThreadId = 0;

DWORD NewThreadId() {
    return g_nNextThreadId.fetch_add(4, std::memory_order_relaxed);
}
#endif

void FinishThread(ThreadObject* pThread, DWORD dwExitCode) {
    {
        std::lock_guard<std::mutex> tGuard(DispatcherLock());
        pThread->dwExitCode = dwExitCode;
    }
    Dispatcher_Signal(pThread, true);
}

struct StartBlock {
    std::shared_ptr<ThreadObject> pThread;
};

void* ThreadEntry(void* pArg) {
    StartBlock* pStart = (StartBlock*)pArg;
    std::shared_ptr<ThreadObject> pThread = std::move(pStart->pThread);
    delete pStart;
    tl_pThread = pThread.get();
#if !defined(__APPLE__)
    tl_dwThreadId = pThread->dwThreadId;
#endif
    DWORD dwExitCode = pThread->pfnStart ? pThread->pfnStart(pThread->pParameter)
                                         : (DWORD)pThread->pfnStartEx(pThread->pParameter);
    FinishThread(pThread.get(), dwExitCode);
    tl_pThread = nullptr;
    return nullptr;
}

HANDLE StartThread(std::shared_ptr<ThreadObject> pThread, size_t nStackSize, LPDWORD pdwThreadId) {
    HANDLE hThread = Handle_Insert(pThread);
    if (!hThread) {
        return 0;
    }
    pthread_attr_t tAttr;
    pthread_attr_init(&tAttr);
    pthread_attr_setdetachstate(&tAttr, PTHREAD_CREATE_DETACHED);
    // Windows rounds the stack up and never goes below its 1 MB default for the game's
    // threads; a pthread's 512 KB default is too small for the game's deep frames.
    size_t nStack = nStackSize < 0x100000 ? 0x100000 : (nStackSize + 0xFFFF) & ~(size_t)0xFFFF;
    pthread_attr_setstacksize(&tAttr, nStack);
#if !defined(__APPLE__)
    pThread->dwThreadId = NewThreadId();
#endif
    StartBlock* pStart = new StartBlock{pThread};
    pthread_t tThread;
    int nError = pthread_create(&tThread, &tAttr, ThreadEntry, pStart);
    pthread_attr_destroy(&tAttr);
    if (nError != 0) {
        delete pStart;
        Handle_Remove(hThread);
        SetError(ErrorFromErrno(nError));
        return 0;
    }
#if defined(__APPLE__)
    pThread->dwThreadId = pthread_mach_thread_np(tThread);
#endif
    if (pdwThreadId) {
        *pdwThreadId = pThread->dwThreadId;
    }
    return hThread;
}

}  // namespace

extern "C" HANDLE CreateThread(LPSECURITY_ATTRIBUTES lpThreadAttributes, SIZE_T dwStackSize,
                               LPTHREAD_START_ROUTINE lpStartAddress, LPVOID lpParameter, DWORD dwCreationFlags,
                               LPDWORD lpThreadId) {
    (void)lpThreadAttributes;
    (void)dwCreationFlags;  // CREATE_SUSPENDED: the layer has no ResumeThread, so it starts now
    auto pThread = std::make_shared<ThreadObject>();
    pThread->pfnStart = lpStartAddress;
    pThread->pParameter = lpParameter;
    return StartThread(pThread, dwStackSize, lpThreadId);
}

uintptr_t _beginthreadex(void* lpSecurity, unsigned nStackSize, unsigned (*pfnStart)(void*), void* pArgList,
                         unsigned nInitFlag, unsigned* pThreadId) {
    (void)lpSecurity;
    (void)nInitFlag;
    auto pThread = std::make_shared<ThreadObject>();
    pThread->pfnStartEx = pfnStart;
    pThread->pParameter = pArgList;
    DWORD dwThreadId = 0;
    HANDLE hThread = StartThread(pThread, nStackSize, &dwThreadId);
    if (pThreadId) {
        *pThreadId = dwThreadId;
    }
    return (uintptr_t)hThread;
}

void ExitThread(DWORD dwExitCode) {
    if (tl_pThread) {
        FinishThread(tl_pThread, dwExitCode);
        tl_pThread = nullptr;
    }
    pthread_exit(nullptr);
}

extern "C" DWORD GetCurrentThreadId() {
#if defined(__APPLE__)
    return pthread_mach_thread_np(pthread_self());
#else
    if (!tl_dwThreadId) {
        tl_dwThreadId = NewThreadId();
    }
    return tl_dwThreadId;
#endif
}

HANDLE GetCurrentThread(void) {
    return (HANDLE)(intptr_t)-2;
}

BOOL SetThreadPriority(HANDLE hThread, int nPriority) {
    if (hThread == GetCurrentThread()) {
        if (tl_pThread) {
            tl_pThread->nPriority = nPriority;
        } else {
            tl_nPriority = nPriority;
        }
        return TRUE;
    }
    auto pThread = Handle_GetAs<ThreadObject>(hThread, OBJECT_THREAD);
    if (!pThread) {
        SetError(6);
        return FALSE;
    }
    pThread->nPriority = nPriority;
    return TRUE;
}

int GetThreadPriority(HANDLE hThread) {
    if (hThread == GetCurrentThread()) {
        return tl_pThread ? tl_pThread->nPriority : tl_nPriority;
    }
    auto pThread = Handle_GetAs<ThreadObject>(hThread, OBJECT_THREAD);
    if (!pThread) {
        SetError(6);
        return 0x7FFFFFFF;  // THREAD_PRIORITY_ERROR_RETURN
    }
    return pThread->nPriority;
}

namespace Win32Posix {
bool Thread_ExitCode(HANDLE hThread, LPDWORD pdwExitCode) {
    auto pThread = Handle_GetAs<ThreadObject>(hThread, OBJECT_THREAD);
    if (!pThread) {
        return false;
    }
    std::lock_guard<std::mutex> tGuard(DispatcherLock());
    *pdwExitCode = pThread->dwExitCode;
    return true;
}
}  // namespace Win32Posix

extern "C" void Sleep(DWORD dwMilliseconds) {
    if (dwMilliseconds == 0) {
        sched_yield();
        return;
    }
    if (dwMilliseconds == INFINITE) {
        for (;;) {
            pause();
        }
    }
    struct timespec tLeft = {(time_t)(dwMilliseconds / 1000), (long)(dwMilliseconds % 1000) * 1000000L};
    while (nanosleep(&tLeft, &tLeft) != 0 && errno == EINTR) {
    }
}

// ---- critical sections ----

namespace {

pthread_mutex_t* NewSectionMutex() {
    pthread_mutex_t* pMutex = new pthread_mutex_t;
    pthread_mutexattr_t tAttr;
    pthread_mutexattr_init(&tAttr);
    pthread_mutexattr_settype(&tAttr, PTHREAD_MUTEX_RECURSIVE);
    pthread_mutex_init(pMutex, &tAttr);
    pthread_mutexattr_destroy(&tAttr);
    return pMutex;
}

// The game keeps CRITICAL_SECTIONs inside packed records: Fog's D2PoolManagerStrc and
// D2MemoryManagerStrc at +4, every D2PoolStrc (+0) of a manager's pPools[] at +0x20 + i*0x30 on
// 32-bit, the QS socket records (D2QSSocketStrc.h). On a 64-bit target the LockSemaphore slot
// can sit on a 4-byte boundary, where an atomic access faults (SIGBUS on arm64). An aligned slot
// is read and claimed atomically; an unaligned one under a lock picked by the section's address
// from a stripe of them, so unrelated pools do not wait on one another, and a reader of that
// slot never sees it half written.
std::mutex& UnalignedSlotLock(const void* pSlot) {
    static std::mutex aLocks[64];
    return aLocks[((uintptr_t)pSlot >> 4) % (sizeof(aLocks) / sizeof(aLocks[0]))];
}

pthread_mutex_t* SectionMutex(LPCRITICAL_SECTION pSection) {
    HANDLE* ppSlot = &pSection->LockSemaphore;
    if ((uintptr_t)ppSlot % alignof(HANDLE) != 0) {
        std::lock_guard<std::mutex> tGuard(UnalignedSlotLock(ppSlot));
        HANDLE pMutex;
        memcpy(&pMutex, ppSlot, sizeof(pMutex));
        if (!pMutex) {
            pMutex = (HANDLE)NewSectionMutex();
            memcpy(ppSlot, &pMutex, sizeof(pMutex));
        }
        return (pthread_mutex_t*)pMutex;
    }
    pthread_mutex_t* pMutex = (pthread_mutex_t*)__atomic_load_n(ppSlot, __ATOMIC_ACQUIRE);
    if (pMutex) {
        return pMutex;
    }
    pthread_mutex_t* pNew = NewSectionMutex();
    HANDLE pExpected = nullptr;
    if (__atomic_compare_exchange_n(ppSlot, &pExpected, (HANDLE)pNew, false, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) {
        return pNew;
    }
    pthread_mutex_destroy(pNew);
    delete pNew;
    return (pthread_mutex_t*)pExpected;
}

}  // namespace

extern "C" void InitializeCriticalSection(LPCRITICAL_SECTION lpCriticalSection) {
    lpCriticalSection->DebugInfo = nullptr;
    lpCriticalSection->LockCount = -1;
    lpCriticalSection->RecursionCount = 0;
    lpCriticalSection->OwningThread = nullptr;
    lpCriticalSection->SpinCount = 0;
    lpCriticalSection->LockSemaphore = (HANDLE)NewSectionMutex();
}

extern "C" void EnterCriticalSection(LPCRITICAL_SECTION lpCriticalSection) {
    pthread_mutex_lock(SectionMutex(lpCriticalSection));
    lpCriticalSection->OwningThread = (HANDLE)(uintptr_t)GetCurrentThreadId();
    lpCriticalSection->RecursionCount++;
    lpCriticalSection->LockCount++;
}

extern "C" void LeaveCriticalSection(LPCRITICAL_SECTION lpCriticalSection) {
    lpCriticalSection->LockCount--;
    if (--lpCriticalSection->RecursionCount == 0) {
        lpCriticalSection->OwningThread = nullptr;
    }
    pthread_mutex_unlock(SectionMutex(lpCriticalSection));
}

extern "C" void DeleteCriticalSection(LPCRITICAL_SECTION lpCriticalSection) {
    pthread_mutex_t* pMutex = (pthread_mutex_t*)lpCriticalSection->LockSemaphore;
    lpCriticalSection->LockSemaphore = nullptr;
    if (pMutex) {
        pthread_mutex_destroy(pMutex);
        delete pMutex;
    }
}

#endif  // !defined(_WIN32) && D2_BACKEND_POSIX
