// Ours, not original: the 2024 Storm/OsClient/bc API the MoPaq tools were written against, mapped
// onto Redivivus's 1.14d Storm.
//
// zlib contrib blast 1.3 takes two more arguments than the 1.2 in 3rdparty/blast: `left` and `in`,
// through which it hands back input it did not use. Every caller in the tools passes NULL for both
// (encrypt.cpp: Decompress), and with NULL 1.3 decodes exactly as 1.2, so this forwards.
extern "C" {
#include "blast.h"
}

int blast(unsigned (*infun)(void *, unsigned char **), void *inhow,
          int (*outfun)(void *, unsigned char *, unsigned), void *outhow, unsigned *left, unsigned char **in) {
    if (left)
        *left = 0;
    if (in)
        *in = 0;
    return ::blast(infun, inhow, outfun, outhow);
}
