// Ours, not original: the 2024 Storm/OsClient/bc API the MoPaq tools were written against, mapped
// onto Redivivus's 1.14d Storm.
//
// bc array helpers the tools instantiate (array_ops.inl, util.h).
#pragma once
#include <stddef.h>
#include <string.h>

// The element count of an array.
template <typename T, size_t N> inline unsigned bcCountOf(T (&)[N]) {
    return (unsigned)N;
}

// Zero `count` elements at `ptr` and return `ptr`.
template <typename T> inline T *bcClear(T *ptr, unsigned __int64 count) {
    memset(ptr, 0, (size_t)count * sizeof(T));
    return ptr;
}
