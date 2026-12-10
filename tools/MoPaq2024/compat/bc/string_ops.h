// Ours, not original: the 2024 Storm/OsClient/bc API the MoPaq tools were written against, mapped
// onto Redivivus's 1.14d Storm.
//
// bc string comparison (string_ops.inl): ASCII-only case folding, as bcToLower (ascii.inl) does.
#pragma once

inline int bcStrCmpI(const char *a, const char *b) {
    for (;; ++a, ++b) {
        unsigned ca = (unsigned char)*a, cb = (unsigned char)*b;
        if (ca >= 'A' && ca <= 'Z')
            ca += 0x20;
        if (cb >= 'A' && cb <= 'Z')
            cb += 0x20;
        if (ca != cb)
            return ca < cb ? -1 : 1;
        if (!ca)
            return 0;
    }
}
