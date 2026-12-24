// Storm Mac: SSTR.CPP, named by the __FILE__ literal of SStrDup's allocation (1.14d Intel Mac
// 0001c9bd, line 0x2b1). The string API: bounded copy and append, compare, search, length, hash,
// tokenizer and printf. 1.14d Mac band 0001c730..0001d2f9. Windows' Source/Storm/Source/SSTR.cpp
// is the same module; this file follows the Mac object's own code.
//
// SStrLen, SStrCopy and SStrPack are the C runtime's word-at-a-time scans (the 0x7efefeff
// zero-byte test); they are written here as their plain per-byte meaning, so they compare as
// different instructions.
#include "Source/StormMac/H/stpl.h"

#if !defined(_WIN32) && D2_MAC_CARBON

#include "Source/StormMac/H/StormApi.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

// The Win32 layer's case-insensitive compare and case folds.
int _strnicmp(const char* szString1, const char* szString2, int nMaxChars);
char* _strupr(char* szString);
char* _strlwr(char* szString);

#define ERROR_INVALID_PARAMETER 0x57

static const uint32_t s_hashtable[16] = {
    0x486e26ee, 0xdcaa16b3, 0xe1918eef, 0x202dafdb, 0x341c7dc7, 0x1c365303, 0x40ef2d37, 0x65fd5e49,
    0xd6057177, 0x904ece93, 0x1c38024f, 0x98fd323b, 0xe3061ae7, 0xa39b0fa1, 0x9797f25f, 0xe4444563,
};

// 1.14d mac: 0001c730
char* Storm::Source::SSTR::SStrChr(const char* string, char ch) {
    if (string == NULL) {
        SErrSetLastError(ERROR_INVALID_PARAMETER);
        return NULL;
    }
    for (; *string != '\0'; string++) {
        if (*string == ch) {
            return (char*)string;
        }
    }
    return NULL;
}

// 1.14d mac: 0001c766
char* Storm::Source::SSTR::SStrChrR(const char* string, char ch) {
    char* pLastMatch;
    if (string == NULL) {
        SErrSetLastError(ERROR_INVALID_PARAMETER);
        return NULL;
    }
    pLastMatch = NULL;
    for (; *string != '\0'; string++) {
        if (*string == ch) {
            pLastMatch = (char*)string;
        }
    }
    return pLastMatch;
}

// 1.14d mac: 0001c7a0
int Storm::Source::SSTR::SStrCmp(const char* string1, const char* string2, uint32_t maxchars) {
    if (string2 == NULL || string1 == NULL) {
        SErrSetLastError(ERROR_INVALID_PARAMETER);
        return (int)string1 - (int)string2;
    }
    return strncmp(string1, string2, maxchars);
}

// 1.14d mac: 0001c7d3
int Storm::Source::SSTR::SStrCmpI(const char* string1, const char* string2, uint32_t maxchars) {
    if (string2 == NULL || string1 == NULL) {
        SErrSetLastError(ERROR_INVALID_PARAMETER);
        return (int)string1 - (int)string2;
    }
    return _strnicmp(string1, string2, maxchars);
}

// 1.14d mac: 0001c806
uint32_t Storm::Source::SSTR::SStrCopy(char* dest, const char* source, int destsize) {
    int n;
    if (source == NULL || dest == NULL) {
        SErrSetLastError(ERROR_INVALID_PARAMETER);
        return 0;
    }
    if (destsize == 0) {
        return 0;
    }
    for (n = 0; n < destsize - 1; n++) {
        dest[n] = source[n];
        if (source[n] == '\0') {
            return n;
        }
    }
    dest[n] = '\0';
    return n;
}

// 1.14d mac: 0001c9bd
char* Storm::Source::SSTR::SStrDup(const char* szText) {
    if (szText == NULL) {
        SErrSetLastError(ERROR_INVALID_PARAMETER);
        return NULL;
    }
    size_t nBytes = SStrLen(szText) + 1;
    char* pCopy = (char*)SMemAlloc(nBytes, __FILE__, 0x2b1, 0);
    if ((int)nBytes > 0) {
        memmove(pCopy, szText, nBytes);
    }
    return pCopy;
}

// 1.14d mac: 0001ca30
uint32_t Storm::Source::SSTR::SStrLen(const char* string) {
    if (string == NULL) {
        SErrSetLastError(ERROR_INVALID_PARAMETER);
        return 0;
    }
    const char* p = string;
    while (*p != '\0') {
        p++;
    }
    return p - string;
}

// 1.14d mac: 0001caaf
uint32_t Storm::Source::SSTR::SStrPack(char* dest, const char* source, uint32_t destsize) {
    if (source == NULL || dest == NULL) {
        SErrSetLastError(ERROR_INVALID_PARAMETER);
        return 0;
    }
    if (destsize == 0) {
        return 0;
    }
    char* pDstLast = dest + destsize - 1;
    if (destsize != SSTR_UNBOUNDED) {
        *pDstLast = '\0';
    }
    char* pEnd = dest;
    while (*pEnd != '\0') {
        pEnd++;
    }
    int n = 0;
    while (pEnd + n < pDstLast) {
        pEnd[n] = source[n];
        if (source[n] == '\0') {
            return (pEnd + n) - dest;
        }
        n++;
    }
    *pDstLast = '\0';
    return pDstLast - dest;
}

// 1.14d mac: 0001ccd5
uint32_t Storm::Source::SSTR::SStrPrintf(char* dest, uint32_t maxchars, const char* format, ...) {
    size_t nWritten = 0;
    if (format == NULL || dest == NULL) {
        SErrSetLastError(ERROR_INVALID_PARAMETER);
        return 0;
    }
    if (maxchars != 0) {
        va_list vaArgs;
        va_start(vaArgs, format);
        nWritten = vsnprintf(dest, maxchars, format, vaArgs);
        va_end(vaArgs);
        if ((int)nWritten < 0) {
            dest[maxchars - 1] = '\0';
            nWritten = maxchars - 1;
        }
    }
    return nWritten;
}

// 1.14d mac: 0001cd31
uint32_t Storm::Source::SSTR::SStrVPrintf(char* dest, uint32_t maxchars, const char* format, va_list arglist) {
    uint32_t nWritten = 0;
    if (format == NULL || dest == NULL) {
        SErrSetLastError(ERROR_INVALID_PARAMETER);
        return 0;
    }
    if (maxchars != 0) {
        nWritten = vsnprintf(dest, maxchars, format, arglist);
        if ((int)nWritten < 0) {
            dest[maxchars - 1] = '\0';
            nWritten = maxchars - 1;
        }
    }
    return nWritten;
}

// 1.14d mac: 0001cd8c
// Copies the next token of *string into buffer. Characters of whitespace separate
// tokens; when the double quote is one of them, a quoted run is one token.
void Storm::Source::SSTR::SStrTokenize(char** string, char* buffer, uint32_t bufferchars, const char* whitespace, uint32_t* quoted) {
    if (whitespace == NULL || *string == NULL || string == NULL || (bufferchars != 0 && buffer == NULL)) {
        SErrSetLastError(ERROR_INVALID_PARAMETER);
        return;
    }
    char* pszCur = *string;
    uint32_t nLength = 0;
    int bQuoted = 0;
    bool bInQuotes = false;
    char* pszQuoteSep = SStrChr(whitespace, '"');

    // skip the separators in front of the token
    for (;;) {
        char c = *pszCur;
        if (c == '\0' || SStrChr(whitespace, c) == NULL) {
            break;
        }
        pszCur++;
        if (pszQuoteSep != NULL && c == '"') {
            bInQuotes = true;
            bQuoted = 1;
            break;
        }
    }

    for (;;) {
        char c = *pszCur;
        if (c == '\0') {
            break;
        }
        if (pszQuoteSep != NULL && c == '"') {
            if (nLength != 0 && !bInQuotes) {
                break;
            }
            pszCur++;
            if (bInQuotes) {
                bQuoted = 1;
                break;
            }
            bInQuotes = true;
            bQuoted = 1;
            continue;
        }
        if (!bInQuotes && SStrChr(whitespace, c) != NULL) {
            pszCur++;
            break;
        }
        if (nLength + 1 < bufferchars) {
            buffer[nLength++] = c;
        }
        pszCur++;
    }
    if (nLength < bufferchars) {
        buffer[nLength] = '\0';
    }
    *string = pszCur;
    if (quoted != NULL) {
        *quoted = bQuoted;
    }
}

// 1.14d mac: 0001ceaa
uint32_t Storm::Source::SSTR::SStrHash(char* string, uint8_t flags, uint32_t seed) {
    if (string == NULL) {
        SErrSetLastError(ERROR_INVALID_PARAMETER);
        return 0;
    }
    if (seed == 0) {
        seed = 0x7fed7fed;
    }
    if ((flags & SSTR_HASH_CASESENSITIVE) == 0) {
        int nAccum = -0x11111112;
        for (uint32_t nChar = (uint8_t)*string; nChar != 0; nChar = (uint8_t)*string) {
            string++;
            if (nChar >= 'a' && nChar <= 'z') {
                nChar -= 0x20;
            }
            if (nChar == '/') {
                nChar = '\\';
            }
            seed = (seed + nAccum) ^ (s_hashtable[nChar >> 4] - s_hashtable[nChar & 0xf]);
            nAccum = seed + 3 + nAccum * 0x21 + nChar;
        }
    } else {
        int nAccum = -0x11111112;
        for (uint32_t nChar = (uint8_t)*string; nChar != 0; nChar = (uint8_t)*string) {
            string++;
            seed = (seed + nAccum) ^ (s_hashtable[nChar >> 4] - s_hashtable[nChar & 0xf]);
            nAccum = seed + 3 + nAccum * 0x21 + nChar;
        }
    }
    return seed + (seed == 0);
}

// Jenkins' mix: the table-key hash SStrHashHT runs over the folded key.
#define SSTR_JENKINS_MIX(a, b, c) \
    a = (a - b - c) ^ (c >> 13);  \
    b = (b - c - a) ^ (a << 8);   \
    c = (c - a - b) ^ (b >> 13);  \
    a = (a - b - c) ^ (c >> 12);  \
    b = (b - c - a) ^ (a << 16);  \
    c = (c - a - b) ^ (b >> 5);   \
    a = (a - b - c) ^ (c >> 3);   \
    b = (b - c - a) ^ (a << 10);  \
    c = (c - a - b) ^ (b >> 15)

// 1.14d mac: 0001cfaf
// The key is upper-cased and '/' becomes '\\' in a 1024-byte buffer first.
uint32_t Storm::Source::SSTR::SStrHashHT(uint8_t* string) {
    uint8_t szUpper[1024];
    uint32_t nLen = 0;
    uint32_t a = 0x9e3779b9, b = 0x9e3779b9, c = 0;
    uint8_t cChar = *string;
    while (cChar != 0 && nLen < 0x3ff) {
        if ((uint8_t)(cChar - 'a') < 26) {
            cChar -= 0x20;
        } else if (cChar == '/') {
            cChar = '\\';
        }
        szUpper[nLen++] = cChar;
        cChar = string[nLen];
    }
    szUpper[nLen] = 0;

    uint32_t nLeft = nLen;
    const uint8_t* p = szUpper;
    const uint32_t kJenkinsBlock = 3 * sizeof(uint32_t);
    while (nLeft >= kJenkinsBlock) {
        c += (uint32_t)p[8] | (uint32_t)p[9] << 8 | (uint32_t)p[10] << 16 | (uint32_t)p[11] << 24;
        b += (uint32_t)p[4] | (uint32_t)p[5] << 8 | (uint32_t)p[6] << 16 | (uint32_t)p[7] << 24;
        a += (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
        SSTR_JENKINS_MIX(a, b, c);
        p += kJenkinsBlock;
        nLeft -= 12;
    }
    c += nLen;
    switch (nLeft) {
    case 11: c += (uint32_t)p[10] << 24;
    case 10: c += (uint32_t)p[9] << 16;
    case 9:  c += (uint32_t)p[8] << 8;
    case 8:  b += (uint32_t)p[7] << 24;
    case 7:  b += (uint32_t)p[6] << 16;
    case 6:  b += (uint32_t)p[5] << 8;
    case 5:  b += p[4];
    case 4:  a += (uint32_t)p[3] << 24;
    case 3:  a += (uint32_t)p[2] << 16;
    case 2:  a += (uint32_t)p[1] << 8;
    case 1:  a += p[0];
    }
    SSTR_JENKINS_MIX(a, b, c);
    return c;
}

// 1.14d mac: 0001d2f0
void Storm::Source::SSTR::SStrUpper(char* string) {
    _strupr(string);
}

// 1.14d mac: 0001d2f9
void Storm::Source::SSTR::SStrLower(char* string) {
    _strlwr(string);
}

#endif  // D2_OS_MAC
