// Ours, not original: the 2024 Storm/OsClient/bc API the MoPaq tools were written against, mapped
// onto Redivivus's 1.14d Storm.
//
// bc: the program entry (main.win32.inl's wmain and _bcMain), the error record behind BC_ASSERT and
// VALIDATE (compat/bc/debug.h), and the path helpers of bc/path.h.
#include <windows.h>
#include <malloc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "storm.h"
#include "bc/debug.h"
#include "StormStartup.h"
#include "bc/path.h"

// _bcMain takes argc and the wide argv from the CRT, converts each argument to UTF-8 and returns
// bcMain's result, which the CRT passes to exit(). Nothing else is set up before bcMain in 2024.
int _bcMain() {
    int argc = *__p___argc();
    wchar_t **wargv = *__p___wargv();
    char **argv = (char **)alloca(sizeof(char *) * (argc + 1));
    for (int i = 0; i < argc; ++i) {
        int bytes = WideCharToMultiByte(CP_UTF8, 0, wargv[i], -1, NULL, 0, NULL, NULL);
        argv[i] = (char *)alloca(bytes > 0 ? bytes : 1);
        argv[i][0] = 0;
        if (bytes > 0)
            WideCharToMultiByte(CP_UTF8, 0, wargv[i], -1, argv[i], bytes, NULL, NULL);
    }
    argv[argc] = NULL;
    return bcMain(argc, argv);
}

extern "C" int wmain(int, wchar_t **) {
    return _bcMain();
}

bcSourceLoc::bcSourceLoc(const char *file, unsigned line) : file(file), line(line) {}

// 2024: _bcCallHandleError(*this, detail) shows bc's assertion dialog and returns whether the caller
// should break into the debugger. Here the record is written to stderr and the caller breaks (the
// __debugbreak at the site), which ends the process when no debugger is attached. Only a failed
// assertion or validation gets here.
bool bcErrorRecord::operator()() {
    fprintf(stderr, "%s(%u): %s: %s\n", file ? file : "?", line, title ? title : "", message ? message : "");
    fflush(stderr);
    return !ignored;
}

// ---------------------------------------------------------------------------------------------------
// path.cpp. Each body follows the 2024 one step by step.

static unsigned bcToLower(unsigned c) {
    return (c >= 'A' && c <= 'Z') ? c + 0x20 : c;
}

// Copy with truncation; source and destination may overlap.
static size_t bcStrCopyOverlapping(char *dst, size_t dstLen, const char *src) {
    size_t len = strlen(src);
    if (!dstLen)
        return len;
    size_t n = len < dstLen - 1 ? len : dstLen - 1;
    memmove(dst, src, n);
    dst[n] = 0;
    return len;
}

static size_t bcStrCat(char *dst, size_t dstLen, const char *src) {
    size_t used = strnlen(dst, dstLen);
    if (used >= dstLen)
        return used + strlen(src);
    return used + bcStrCopyOverlapping(dst + used, dstLen - used, src);
}

bool __cdecl bcIsRootPath(const char *path) {
    return path[0] == '/' || path[0] == '\\' ||
           (path[0] && path[1] == ':' && (path[2] == '/' || path[2] == '\\'));
}

void __cdecl bcNormalizePath(char *dst, size_t dstLen, const char *path) {
    const char *dstEnd = dst + dstLen - 1;
    const char *p = path;
    char *q = dst;
    const char *elemStart = p;
    unsigned depth = 0;
    unsigned parentDepth = 0;
    for (;;) {
        unsigned c = (unsigned)(int)(signed char)*p++;
        if (c == '/' || c == '\\' || c == 0) {
            const char *elemEnd = p - 1;
            size_t elemLen = (size_t)(elemEnd - elemStart);
            bool parent = false;
            if (elemLen == 1 && elemStart[0] == '.') {
                elemLen = 0;
            } else if (elemLen == 2 && elemStart[0] == '.' && elemStart[1] == '.') {
                if (depth > 0) {
                    elemLen = 0;
                    while (q > dst) {
                        --q;
                        if (*q == '/')
                            break;
                    }
                    --depth;
                }
                parent = true;
            }
            if (elemLen > 0 || q == dst || (q == dst + 1 && dst[0] == '/') || c == 0) {
                if (elemStart == path && elemEnd == path && c != 0) {
                    if (q < dstEnd)
                        *q++ = '/';
                } else if (elemStart == path + 1 && elemEnd == path + 1 && q == dst + 1 && dst[0] == '/' &&
                           c != 0) {
                    if (q < dstEnd)
                        *q++ = '/';
                } else {
                    if ((depth > 0 || parentDepth > 0) && q < dstEnd)
                        *q++ = '/';
                    for (size_t i = 0; i < elemLen; ++i) {
                        if (q < dstEnd)
                            *q++ = elemStart[i];
                    }
                    if (elemLen) {
                        if (parent)
                            ++parentDepth;
                        else
                            ++depth;
                    }
                }
            }
            elemStart = p;
        }
        if (c == 0)
            break;
    }
    *q = 0;
    if (dst[0] && dst[1] == ':' && dst[2] == '/')
        dst[0] = (char)bcToLower((unsigned)(int)(signed char)dst[0]);
}

void __cdecl bcConcatPath(char *dst, size_t dstLen, const char *base, const char *add) {
    if (base && base != dst)
        bcStrCopyOverlapping(dst, dstLen, base);
    char *end = dst + strlen(dst);
    if (end > dst && end[-1] == '\\')
        end[-1] = '/';
    if (end > dst && end[-1] != '/')
        bcStrCat(dst, dstLen, "/");
    if (add && add[0]) {
        if (bcIsRootPath(add))
            dst[0] = 0;
        bcStrCat(dst, dstLen, add);
    }
    bcNormalizePath(dst, dstLen, dst);
}
