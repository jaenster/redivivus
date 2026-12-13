// Extra D2Hell functions for the local VC8 whole-image experiment.
// The final file comparison checks the unpaired ranges separately from the
// audited game functions. The flag table lives in D2HellRoot.cpp.
#include <string.h>

namespace D2Hell {

extern "C" unsigned char gaCharTypeFlags[256];

int __fastcall StringEqual(const char * a, const char * b) {
    while (*a && *b && *a == *b) {
        ++a;
        ++b;
    }
    return *a == *b;
}

int __fastcall IsDigit(char c) {
    return gaCharTypeFlags[c] & 2;
}

uint32_t __fastcall ParseFieldValue(char * szText, char ** ppszCursor, int * pnOut) {
    if (!(gaCharTypeFlags[*szText] & 2)) {
        *ppszCursor = szText;
        return 0;
    }
    int value = 0;
    while (*szText && (gaCharTypeFlags[*szText] & 2)) {
        value = value * 10 + *szText++ - '0';
    }
    *pnOut = value;
    *ppszCursor = szText;
    return 1;
}

int __fastcall IsSpace(char c) {
    return gaCharTypeFlags[c] & 1;
}

char * __fastcall SkipSpace(char * p) {
    while (*p && (gaCharTypeFlags[*p] & 1)) {
        ++p;
    }
    return p;
}

char * __fastcall CopyToken(char * dest, char * src) {
    while (*src && !(gaCharTypeFlags[*src] & 1)) {
        *dest++ = *src++;
    }
    *dest = 0;
    return src;
}

char * __fastcall FindCharInString(char * szText, char cSearchChar) {
    char * last = 0;
    for (char * p = szText; *p; ++p) {
        if (*p == cSearchChar) {
            last = p;
        }
    }
    return last;
}

char * __fastcall PathDirname(char * path) {
    char * last = FindCharInString(path, '\\');
    if (!last) {
        *path = 0;
    } else {
        *last = 0;
    }
    return path;
}

char * __fastcall PathFilename(char * path) {
    char * last = FindCharInString(path, '\\');
    if (!last) {
        return path;
    }
    return last + 1;
}

char * __fastcall TrimTrailingSlash(char * path) {
    char * last = FindCharInString(path, '\\');
    if (last && !*CharNextA(last)) {
        *last = 0;
    }
    return path;
}
}
