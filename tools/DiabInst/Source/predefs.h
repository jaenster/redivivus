// DiabInst predefs.h: the definitions every DiabInst unit includes.
// Only line 138, the string free in SafeFree, is attested (the undo record destructors pass
// "predefs.h" and 138 to SMemFree); the rest of the original header is not in the binary.
#pragma once
#include <windows.h>
#include "storm.h"

// new with the caller's file and line, as the undo record reader passes them to SMemAlloc.
inline void *operator new(size_t bytes, const char *filename, int linenumber) noexcept {
    return SMemAlloc((unsigned)bytes, filename, linenumber, 0);
}
inline void operator delete(void *ptr, const char *, int) {
    SMemFree(ptr, "delete", -1, 0);
}
#define NEW new (__FILE__, __LINE__)

// The void form of Storm's argument check (storm.h has the one that returns 0).
#define VALIDATEENDVOID if (!storm_valid) { SErrSetLastError(ERROR_INVALID_PARAMETER); return; } }




















































































































template <class T>
inline void SafeFree(T *&ptr) {
    if (ptr) {
        SMemFree(ptr, __FILE__, __LINE__, 0);
        ptr = 0;
    }
}
