// Stand-alone VC8 check for D2MemCompareBytes. Only the comparison routine
// is needed from the layout's D2Hell object.
#include "Source/D2Hell/D2HellRoot.h"
#include <stdio.h>
#include <string.h>

static uint8_t left[65536 + 16];
static uint8_t right[65536 + 16];
static unsigned cases;

static bool check(uint8_t* p, uint8_t* q, uint32_t n, BOOL equal) {
    ++cases;
    if (D2Hell::D2MemCompareBytes(p, q, n) == equal) {
        return true;
    }
    fprintf(stderr, "offsets %u/%u, length %u, expected %d\n",
            (unsigned)(p - left), (unsigned)(q - right), n, equal);
    return false;
}

static bool run(uint8_t* p, uint8_t* q, uint32_t n) {
    memcpy(q, p, n);
    q[-1] = p[-1] ^ 0xFF;
    q[n] = p[n] ^ 0xFF;
    if (!check(p, q, n, TRUE)) {
        return false;
    }
    for (unsigned i = 0; i < n; ++i) {
        if (n > 256 && i > 7 && i != n / 2 && i + 8 < n) {
            continue;
        }
        q[i] ^= (uint8_t)(1u << (i % 8));
        if (!check(p, q, n, FALSE)) {
            fprintf(stderr, "missed mismatch at %u\n", i);
            return false;
        }
        q[i] = p[i];
    }
    return memcmp(p, q, n) == 0;
}

int main() {
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
    for (unsigned j = 0; j < sizeof(left); ++j) {
        left[j] = (uint8_t)(j * 167u + j / 29);
    }
    const unsigned lengths[] = {257, 258, 259, 260, 4095, 4096, 4097, 65533, 65534, 65535, 65536};
    for (unsigned a = 1; a <= 8; ++a) {
        for (unsigned b = 1; b <= 8; ++b) {
            for (unsigned n = 0; n <= 256; ++n) {
                if (!run(left + a, right + b, n)) {
                    return 1;
                }
            }
            for (unsigned i = 0; i < sizeof(lengths) / sizeof(*lengths); ++i) {
                if (!run(left + a, right + b, lengths[i])) {
                    return 1;
                }
            }
        }
    }
    printf("%u comparisons passed\n", cases);
    return 0;
}
