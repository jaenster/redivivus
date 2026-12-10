// AppShell.cpp (name ours): 0x10000384-0x1000047f, the first unit after the MSL startup code. Two
// functions: a memory-allocation wrapper reached only through its transition vector (0x1001b020),
// and FatalError. The file name is not attested (the unit has no string literals and calls neither
// SMemAlloc nor SMemFree); it is named for its place at the head of the program. Its one global,
// the exit hook at 0x1001ff0c, sits just before the Crypt.cpp bss.
#include <stdarg.h>

#include "StarInstaller.h"

// Called after a fatal error instead of ExitToShell. Nothing in the installer sets it.
// 1.00 Mac: 1001ff0c
static void (*g_FatalExitProc)(void);

// Storm's allocator with no flags. Nothing calls it directly; FatalError takes its address.
// 1.00 Mac: 10000384
void *AllocMemory(size_t size) {
    return MemAlloc(size, 0);
}

// Reports a fatal error. With AllocMemory linked (always, in this program) Storm's FPvfatal shows
// the message; if it reports the error as fatal the program exits, through g_FatalExitProc when one
// is set, else ExitToShell. The unlinked branch drops into the debugger with the format string.
// Bug kept: on the DebugStr path `exitNow` is never set, so whether the program then exits depends
// on what the register holding it contained.
// Bug kept: BlockMove copies 256 bytes from the format string whatever its length.
// The test of AllocMemory against NULL is the original's: Metrowerks keeps it as a load of the
// transition vector's address from the TOC and a compare. A modern compiler knows a defined
// function's address is never NULL and drops the whole DebugStr branch, so the address is read
// through a volatile copy here.
#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wsometimes-uninitialized"
#pragma clang diagnostic ignored "-Wuninitialized"
#elif defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmaybe-uninitialized"
#pragma GCC diagnostic ignored "-Wuninitialized"
#endif
// 1.00 Mac: 100003ac
void FatalError(const char *format, ...) {
    va_list args;
    Boolean exitNow;
    Str255 message;
    void *(*volatile allocMemory)(size_t) = AllocMemory;

    va_start(args, format);
    if (allocMemory == NULL) {
        BlockMove(format, message, 256);
        c2pstr((char *)message);
        DebugStr(message);
    } else {
        exitNow = FPvfatal(format, args) != 0;
    }
    if (exitNow) {
        if (g_FatalExitProc)
            g_FatalExitProc();
        else
            ExitToShell();
    }
    va_end(args);
}
#if defined(__clang__)
#pragma clang diagnostic pop
#elif defined(__GNUC__)
#pragma GCC diagnostic pop
#endif
