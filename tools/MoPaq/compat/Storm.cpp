// Ours, not original: the 2024 Storm/OsClient/bc API the MoPaq tools were written against, mapped
// onto Redivivus's 1.14d Storm.
//
// SMem, SMemNew, SErr, SSystem, SStr, SComp and CRC: each function does what the 2024 Storm function
// does (W3 2.0.1 debug PDBs and disassembly), on top of the 1.14d Storm where it has the call.
// compat/README.md has the table.
#include <windows.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <new>
#include "storm.h"
#include "storm114/Storm114.h"

// ---------------------------------------------------------------------------------------------------
// SMem. The 2024 allocator honours flag 8 (zero fill) as 1.14d does. Differences handled here: 2024
// treats size 0 as 1; SMemFree(NULL) is a successful no-op (1.14d fails and sets 0x85100081);
// SMemReAlloc ignores flag 8, frees on size 0 and allocates on NULL. Where 2024 returns NULL on
// exhaustion, 1.14d ends the process with its error box.

void *STORMAPI SMemAlloc(size_t bytes, const char *filename, int linenumber, unsigned flags) {
    return storm114::MemAlloc(bytes ? (uint32_t)bytes : 1, filename, linenumber, flags);
}

bool STORMAPI SMemFree(void *ptr, const char *filename, int linenumber, unsigned flags) {
    if (!ptr)
        return true;
    storm114::MemFree(ptr, filename, linenumber, flags);
    return true;
}

void *STORMAPI SMemReAlloc(void *ptr, size_t bytes, const char *filename, int linenumber, unsigned flags) {
    flags &= ~8u;
    if (!ptr) {
        if (flags & 0x10)
            return NULL;
        return SMemAlloc(bytes, filename, linenumber, flags);
    }
    if (!bytes) {
        if (flags & 0x10)
            return NULL;
        SMemFree(ptr, filename, linenumber, 0);
        return NULL;
    }
    return storm114::MemReAlloc(ptr, (uint32_t)bytes, filename, linenumber, flags);
}

// SMemNew.obj: the global allocation operators all go to SMem, with no zero fill. On failure the new
// handler is run and the allocation retried; without a handler std::bad_alloc is thrown.
static void *SMemNewAllocate(size_t bytes, const char *filename, int linenumber, unsigned flags) {
    for (;;) {
        void *ptr = SMemAlloc(bytes, filename, linenumber, flags);
        if (ptr)
            return ptr;
        std::new_handler handler = std::get_new_handler();
        if (!handler)
            throw std::bad_alloc();
        handler();
    }
}

void *STORMAPI operator new(size_t bytes, const char *filename, int linenumber) {
    return SMemNewAllocate(bytes, filename, linenumber, 0);
}

void STORMAPI operator delete(void *ptr, const char *filename, int linenumber) {
    if (ptr)
        SMemFree(ptr, filename, linenumber, 0);
}

void *operator new(size_t bytes) {
    return SMemNewAllocate(bytes, "new", -1, 0);
}

void *operator new[](size_t bytes) {
    return SMemNewAllocate(bytes, "new[]", -1, 0);
}

void *operator new(size_t bytes, const std::nothrow_t &) noexcept {
    return SMemAlloc(bytes, "new", -1, 0);
}

void *operator new[](size_t bytes, const std::nothrow_t &) noexcept {
    return SMemAlloc(bytes, "new[]", -1, 0);
}

void operator delete(void *ptr) noexcept {
    if (ptr)
        SMemFree(ptr, "delete", -1, 0);
}

void operator delete[](void *ptr) noexcept {
    if (ptr)
        SMemFree(ptr, "delete[]", -1, 0);
}

void operator delete(void *ptr, size_t) noexcept {
    if (ptr)
        SMemFree(ptr, "delete(size_t)", -1, 0);
}

void operator delete[](void *ptr, size_t) noexcept {
    if (ptr)
        SMemFree(ptr, "delete[](size_t)", -1, 0);
}

void operator delete(void *ptr, const std::nothrow_t &) noexcept {
    if (ptr)
        SMemFree(ptr, "delete", -1, 0);
}

void operator delete[](void *ptr, const std::nothrow_t &) noexcept {
    if (ptr)
        SMemFree(ptr, "delete[]", -1, 0);
}

// ---------------------------------------------------------------------------------------------------
// SErr, SSystem.

extern "C" void STORMAPI SErrSetLastError(unsigned errorcode) {
    storm114::ErrSetLastError(errorcode);
}

// 2024 keeps the value per thread; 1.14d keeps one global. The tools are single-threaded.
extern "C" unsigned STORMAPI SErrGetLastError() {
    return storm114::ErrGetLastError();
}

// 2024 formats into 0x800 bytes and shows its fatal box, then exits with code 1. The 2024 crash log,
// minidump and StormExceptionContext have no 1.14d counterpart; the 1.14d error box with the caller's
// file and line as its context takes their place.
extern "C" void STORMAPI SErrDisplayAppFatal(const char *filename, int linenumber, const char *format, ...) {
    char text[0x800];
    va_list args;
    va_start(args, format);
    SStrVPrintf(text, sizeof(text), format, (char *)args);
    va_end(args);
    storm114::ErrDisplayAppFatal(filename, linenumber, text);
}

extern "C" void STORMAPI StormExitProcess(unsigned exitcode) {
    ExitProcess(exitcode);
}

// ---------------------------------------------------------------------------------------------------
// SStr. The 2024 functions are thin CRT wrappers with strlcpy-style return values; 1.14d's SStrCopy and
// SStrPack return what they wrote, so the copies are written out here.

size_t STORMAPI SStrLen(const char *string) {
    return strlen(string);
}

const char *STORMAPI SStrChr(const char *string, int ch) {
    return strchr(string, ch);
}

char *STORMAPI SStrChr(char *string, int ch) {
    return strchr(string, ch);
}

const char *STORMAPI SStrChrR(const char *string, int ch) {
    return strrchr(string, ch);
}

char *STORMAPI SStrChrR(char *string, int ch) {
    return strrchr(string, ch);
}

// Copies min(len, destsize - 1) bytes and terminates; writes nothing for destsize 0. Returns strlen(source).
size_t STORMAPI SStrCopySafe(char *dest, const char *source, size_t destsize) {
    size_t length = strlen(source);
    if (destsize) {
        size_t copy = length < destsize - 1 ? length : destsize - 1;
        memcpy(dest, source, copy);
        dest[copy] = 0;
    }
    return length;
}

// Appends within destsize total. Returns strnlen(dest, destsize) + strlen(source); a dest with no
// terminator inside destsize is left alone and destsize is returned.
size_t STORMAPI SStrCatSafe(char *dest, const char *source, size_t destsize) {
    size_t destlength = strnlen(dest, destsize);
    if (destlength == destsize)
        return destsize;
    return destlength + SStrCopySafe(dest + destlength, source, destsize - destlength);
}

// Copies like SStrCopySafe, advances past the copied text (onto the terminator) and takes the copied
// length off destsize, which keeps counting the terminator's slot.
char *STORMAPI SStrCopyAdv(char *dest, const char *source, size_t &destsize) {
    if (!destsize)
        return dest;
    size_t copied = SStrCopySafe(dest, source, destsize);
    if (copied >= destsize)
        copied = destsize - 1;
    destsize -= copied;
    return dest + copied;
}

#if SIZE_MAX < UINT64_MAX
char *STORMAPI SStrCopyAdv(char *dest, const char *source, unsigned __int64 &destsize) {
    size_t size = destsize > SIZE_MAX ? SIZE_MAX : (size_t)destsize;
    size_t before = size;
    char *result = SStrCopyAdv(dest, source, size);
    destsize -= before - size;
    return result;
}
#endif

// The MS C runtime formatter (as 2024 uses by default). destsize 0 writes nothing; 0x7fffffff is
// unbounded; otherwise a result that does not fit is cut to destsize - 1 and terminated. Returns the
// number of characters written.
unsigned long STORMAPI SStrVPrintf(char *dest, size_t destsize, const char *format, char *arglist) {
    if (!destsize)
        return 0;
    int result;
    if (destsize == 0x7fffffff)
        result = vsprintf(dest, format, (va_list)arglist);
    else
        result = _vsnprintf(dest, destsize, format, (va_list)arglist);
    if (result < 0 || (size_t)result >= destsize) {
        result = (int)(destsize - 1);
        dest[result] = 0;
    }
    return (unsigned long)result;
}

unsigned long STORMAPI SStrPrintf(char *dest, size_t destsize, const char *format, ...) {
    va_list args;
    va_start(args, format);
    unsigned long result = SStrVPrintf(dest, destsize, format, (char *)args);
    va_end(args);
    return result;
}

// Same tokenizer as 1.14d (same quote handling); only the types differ.
void STORMAPI SStrTokenize(const char **string, char *buffer, size_t buffersize, const char *whitespace,
                           int *quoted) {
    uint32_t wasquoted = 0;
    storm114::StrTokenize((char **)string, buffer, (uint32_t)buffersize, whitespace, quoted ? &wasquoted : NULL);
    if (quoted)
        *quoted = (int)wasquoted;
}

// 2024 SStr.cpp:790: decimal digits from the first character on, no sign or whitespace, wrapping on
// overflow (strtoul would skip spaces, take a sign and clamp).
unsigned STORMAPI SStrToUnsigned(const char *string) {
    unsigned result = 0;
    unsigned digit;
    while ((digit = (unsigned)(*string - '0')) < 10) {
        result = result * 10 + digit;
        ++string;
    }
    return result;
}

char *STORMAPI SStrUpper(char *string) {
    return _strupr(string);
}

int STORMAPI SStrCmpI(const char *string1, const char *string2) {
    return _stricmp(string1, string2);
}

int STORMAPI SStrNCmpI(const char *string1, const char *string2, size_t maxchars) {
    return _strnicmp(string1, string2, maxchars);
}

const char *STORMAPI SStrStrI(const char *string, const char *search) {
    size_t length = strlen(search);
    for (const char *curr = string; *curr; ++curr)
        if (!_strnicmp(curr, search, length))
            return curr;
    return NULL;
}

// ---------------------------------------------------------------------------------------------------
// SComp. Forwarded with casts; the 1.14d codec set is PKWARE, zlib, Huffman and the two ADPCM codecs
// (no bzip2, no LZMA). The meaning of the last three arguments is the same position in both.

extern "C" int STORMAPI SCompCompress(void *dest, unsigned long *destsize, const void *source,
                                      unsigned long sourcesize, unsigned long compressiontypes, unsigned long hint,
                                      unsigned long optimization) {
    // 2024 SComp.cpp:1055 PkwareCompress is a stub that fails (it reports the input size), and
    // SCompCompressEx (SComp.cpp:2147-2163) abandons the whole chain when any stage does not shrink
    // the data, leaving the source as the result. So any request that includes PKWARE stores the data
    // as is; 1.14d would implode it.
    if (compressiontypes & SCOMP_TYPE_PKWARE) {
        if (dest != source)
            memmove(dest, source, sourcesize);
        *destsize = sourcesize;
        return 1;
    }
    uint32_t size = (uint32_t)*destsize;
    int result = storm114::CompCompress(dest, &size, source, (uint32_t)sourcesize, (uint32_t)compressiontypes,
                                        (uint32_t)hint, (uint32_t)optimization);
    *destsize = size;
    return result;
}

extern "C" int STORMAPI SCompDecompress(void *dest, unsigned long *destsize, const void *source,
                                        unsigned long sourcesize) {
    uint32_t size = (uint32_t)*destsize;
    int result = storm114::CompDecompress(dest, &size, source, (uint32_t)sourcesize);
    *destsize = size;
    return result;
}

// ---------------------------------------------------------------------------------------------------
// CRC.obj. Reflected CRC-32 (0xEDB88320). stage is a mask: 1 starts (0xFFFFFFFF), 2 runs the bytes,
// 4 finishes (complement). Without 1 the running value comes from *crc (0 when crc is NULL). The
// result is stored to *crc when it is not NULL, and returned. Stage 7 equals zlib crc32(0, buf, len).

static unsigned long s_crctable[256];

static void CrcInitTable() {
    for (unsigned long n = 0; n < 256; n++) {
        unsigned long c = n;
        for (int k = 0; k < 8; k++)
            c = (c & 1) ? 0xEDB88320ul ^ (c >> 1) : c >> 1;
        s_crctable[n] = c;
    }
}

unsigned long STORMAPI CrcBuffer(const void *buffer, unsigned long bytes, unsigned long *crc, unsigned long stage) {
    if (!s_crctable[1])
        CrcInitTable();
    unsigned long c = crc ? *crc : 0;
    if (stage & 1)
        c = 0xFFFFFFFFul;
    if (stage & 2) {
        const unsigned char *data = (const unsigned char *)buffer;
        for (unsigned long i = 0; i < bytes; i++)
            c = s_crctable[(c ^ data[i]) & 0xFF] ^ (c >> 8);
    }
    if (stage & 4)
        c = ~c;
    if (crc)
        *crc = c;
    return c;
}
