// Ours, not original: the 2024 Storm/OsClient/bc API the MoPaq tools were written against, mapped
// onto Redivivus's 1.14d Storm.
//
// bc path helpers (path.cpp) the tools call: separators become '/', "." and empty elements drop, ".."
// removes the previous element where there is one, and a drive letter is lowercased; nothing else
// changes case. compat/bc.cpp has the bodies.
#pragma once
#include <stddef.h>

bool __cdecl bcIsRootPath(const char *path);
void __cdecl bcNormalizePath(char *dst, size_t dstLen, const char *path);
void __cdecl bcConcatPath(char *dst, size_t dstLen, const char *base, const char *add);

template <size_t N> inline void bcNormalizePath(char (&dst)[N], const char *path) {
    bcNormalizePath(dst, N, path);
}
template <size_t N> inline void bcConcatPath(char (&dst)[N], const char *base, const char *add) {
    bcConcatPath(dst, N, base, add);
}
