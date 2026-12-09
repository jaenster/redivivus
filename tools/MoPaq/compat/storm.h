// Ours, not original: the 2024 Storm/OsClient/bc API the MoPaq tools were written against, mapped
// onto Redivivus's 1.14d Storm.
//
// What the tools include as <storm.h>: the 2024 Storm declarations as the tools call them, with the
// signatures of the W3 2.0.1 PDBs (size_t where the original has unsigned __int64). No D2 header is
// included here; compat/Storm.cpp, SCmd.cpp and SFile.cpp implement these over the 1.14d Storm through
// storm114/Storm114.h. Every declaration carries an explicit calling convention, so a unit compiled
// with -mrtd (sign.cpp on x86) still calls them correctly.
#pragma once
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <new>
#include "Os.h"

#ifndef STORMAPI
#define STORMAPI __cdecl
#endif

// Handles (opaque).
struct HSARCHIVE__ { int unused; };
typedef HSARCHIVE__ *HSARCHIVE;
struct HSFILE__ { int unused; };
typedef HSFILE__ *HSFILE;
struct SOVERLAPPED;

// ---------------------------------------------------------------------------------------------------
// SMem (SMemOsClient.obj, SMemNew.obj). C++ linkage, as in the 2024 Storm.
#define SMEM_FLAG_ZEROMEMORY 0x00000008

void *STORMAPI SMemAlloc(size_t bytes, const char *filename, int linenumber, unsigned flags = 0);
bool STORMAPI SMemFree(void *ptr, const char *filename, int linenumber, unsigned flags = 0);
void *STORMAPI SMemReAlloc(void *ptr, size_t bytes, const char *filename, int linenumber, unsigned flags = 0);

void *STORMAPI operator new(size_t bytes, const char *filename, int linenumber);
void STORMAPI operator delete(void *ptr, const char *filename, int linenumber);

// ---------------------------------------------------------------------------------------------------
// SErr, SSystem (extern "C" in the 2024 Storm).
extern "C" {
void STORMAPI SErrSetLastError(unsigned errorcode);
unsigned STORMAPI SErrGetLastError();
void STORMAPI SErrDisplayAppFatal(const char *filename, int linenumber, const char *format, ...);
void STORMAPI StormExitProcess(unsigned exitcode);
}

// ---------------------------------------------------------------------------------------------------
// SStr (SStr.obj and the SStr.inl templates). C++ linkage.
size_t STORMAPI SStrLen(const char *string);
const char *STORMAPI SStrChr(const char *string, int ch);
char *STORMAPI SStrChr(char *string, int ch);
const char *STORMAPI SStrChrR(const char *string, int ch);
char *STORMAPI SStrChrR(char *string, int ch);
size_t STORMAPI SStrCopySafe(char *dest, const char *source, size_t destsize);
size_t STORMAPI SStrCatSafe(char *dest, const char *source, size_t destsize);
char *STORMAPI SStrCopyAdv(char *dest, const char *source, size_t &destsize);
#if SIZE_MAX < UINT64_MAX
// The 2024 size_t is 64 bits; callers that keep the remaining size in an unsigned __int64 get the
// same behaviour through this overload.
char *STORMAPI SStrCopyAdv(char *dest, const char *source, unsigned __int64 &destsize);
#endif
unsigned long STORMAPI SStrVPrintf(char *dest, size_t destsize, const char *format, char *arglist);
unsigned long STORMAPI SStrPrintf(char *dest, size_t destsize, const char *format, ...);
void STORMAPI SStrTokenize(const char **string, char *buffer, size_t buffersize, const char *whitespace,
                           int *quoted);
unsigned STORMAPI SStrToUnsigned(const char *string);
char *STORMAPI SStrUpper(char *string);
int STORMAPI SStrCmpI(const char *string1, const char *string2);
int STORMAPI SStrNCmpI(const char *string1, const char *string2, size_t maxchars);
const char *STORMAPI SStrStrI(const char *string, const char *search);

template <size_t N> inline size_t SStrCopySafe(char (&dest)[N], const char *source) {
    return SStrCopySafe(dest, source, N);
}
template <size_t N> inline size_t SStrCatSafe(char (&dest)[N], const char *source) {
    return SStrCatSafe(dest, source, N);
}
template <size_t N> inline unsigned long SStrPrintf(char (&dest)[N], const char *format, ...) {
    va_list args;
    va_start(args, format);
    unsigned long result = SStrVPrintf(dest, N, format, (char *)args);
    va_end(args);
    return result;
}

// ---------------------------------------------------------------------------------------------------
// SCmd (extern "C"). _CMDPARAMS and _CMDERROR carry the 2024 field order; their value members are the
// 64-bit union of the 2024 Storm.
union _CMDVALUE {
    unsigned long unsignedvalue;
    long signedvalue;
    unsigned __int64 unsignedvalue64;
    __int64 signedvalue64;
    const char *stringvalue;
};
struct _CMDPARAMS {
    unsigned long flags;
    unsigned long id;
    const char *name;
    void *variable;
    unsigned long setvalue;
    unsigned long setmask;
    _CMDVALUE value;
};
typedef _CMDPARAMS CMDPARAMS;
typedef _CMDPARAMS *CMDPARAMSPTR;
struct _CMDERROR {
    unsigned long errorcode;
    const char *itemstr;
    const char *errorstr;
};
typedef _CMDERROR CMDERROR;
typedef _CMDERROR *CMDERRORPTR;
// SCmdRegisterArgument flags: argument type, positional kind, name matching.
#define SCMD_TYPE_NUMERIC  (1 << 16)
#define SCMD_TYPE_STRING   (2 << 16)
#define SCMD_ARG_OPTIONAL  (1 << 24)
#define SCMD_ARG_REQUIRED  (2 << 24)
#define SCMD_CASESENSITIVE (0x01 << 8)

enum SCMD_OPTIONS {
    SCMD_NONE = 0,
    SCMD_IGNORE_UNKNOWN_ARGS = 1,
};
typedef int (STORMAPI *SCMDCALLBACK)(_CMDPARAMS *params, const char *data);
typedef int (STORMAPI *SCMDEXTRACALLBACK)(const char *data);
typedef void (STORMAPI *SCMDERRORCALLBACK)(_CMDERROR *error);

extern "C" {
int STORMAPI SCmdRegisterArgument(unsigned flags, unsigned id, const char *name, void *variableptr,
                                  unsigned variablebytes, unsigned setvalue, unsigned setmask,
                                  SCMDCALLBACK callback);
int STORMAPI SCmdProcessCommandLine(SCMDEXTRACALLBACK extracallback, SCMDERRORCALLBACK errorcallback,
                                    SCMD_OPTIONS options);
}

// ---------------------------------------------------------------------------------------------------
// SComp (extern "C").
#define SCOMP_HINT_NONE       0
#define SCOMP_OPT_DEFAULT     0
#define SCOMP_OPT_COMPRESSION 1
#define SCOMP_OPT_SPEED       2
#define SCOMP_OPT_QUALITY     3
#define SCOMP_TYPE_HUFFMAN    0x01
#define SCOMP_TYPE_PKWARE     0x08

extern "C" {
int STORMAPI SCompCompress(void *dest, unsigned long *destsize, const void *source, unsigned long sourcesize,
                           unsigned long compressiontypes, unsigned long hint, unsigned long optimization);
int STORMAPI SCompDecompress(void *dest, unsigned long *destsize, const void *source, unsigned long sourcesize);
}

// CRC.obj.
unsigned long STORMAPI CrcBuffer(const void *buffer, unsigned long bytes, unsigned long *crc, unsigned long stage);

// ---------------------------------------------------------------------------------------------------
// SFile (extern "C").
enum {
    SFILE_DIRECT_ENABLE_RELATIVE = 1,
    SFILE_DIRECT_ENABLE_NOPATH = 2,
};
enum {
    SFILE_AUTH_UNABLETOAUTHENTICATE = 0,
    SFILE_AUTH_NOSIGNATURE = 1,
    SFILE_AUTH_BADSIGNATURE = 2,
    SFILE_AUTH_UNKNOWNSIGNATURE = 3,
    SFILE_AUTH_FIRSTAUTHENTIC = 5,
    SFILE_AUTH_AUTHENTICBLIZZARD = 5,
};

extern "C" {
int STORMAPI SFileOpenArchive(const char *archivename, int priority, unsigned long flags, HSARCHIVE *handle);
int STORMAPI SFileCloseArchive(HSARCHIVE handle);
unsigned long STORMAPI SFileOpenFile(const char *filename, HSFILE *handle);
int STORMAPI SFileOpenFileEx(HSARCHIVE archive, const char *filename, unsigned long searchscope, HSFILE *handle);
int STORMAPI SFileOpenFileAsArchive(HSARCHIVE archive, const char *filename, int priority, unsigned long flags,
                                    HSARCHIVE *handle);
int STORMAPI SFileCloseFile(HSFILE handle);
int STORMAPI SFileReadFile(HSFILE handle, void *buffer, unsigned long bytestoread, unsigned long *bytesread,
                           SOVERLAPPED *overlapped);
unsigned long STORMAPI SFileGetFileSize(HSFILE handle, unsigned long *filesizehigh);
unsigned long STORMAPI SFileSetFilePointer(HSFILE handle, long distancetomove, long *distancetomovehigh,
                                           unsigned long movemethod);
int STORMAPI SFileLoadFileEx(HSARCHIVE archive, const char *filename, void **buffer, unsigned long *bytes,
                             unsigned long extrabytes, unsigned long searchscope, SOVERLAPPED *overlapped);
unsigned long STORMAPI SFileCalcFileCrc(const char *filename);
unsigned long STORMAPI SFileGetFileCrc(HSFILE handle);
HOSFILE STORMAPI SFileReopenFileNative(HSFILE handle);
int STORMAPI SFileGetFileTime(HSFILE handle, OSFILETIME *filetime);
int STORMAPI SFileEnableDirectAccess(unsigned long flags);
int STORMAPI SFileSetBasePath(const char *path);
void STORMAPI SFileSetLocale(unsigned long lcid);
int STORMAPI SFileAuthenticateArchive(HSARCHIVE handle, unsigned long *extendedresult);
}

// ---------------------------------------------------------------------------------------------------
// MD5 (SFileCommon.h), a 16-byte value class.
class MD5 {
public:
    unsigned long val[4];

    MD5() { val[0] = val[1] = val[2] = val[3] = 0; }
    MD5(unsigned long a, unsigned long b, unsigned long c, unsigned long d) {
        val[0] = a;
        val[1] = b;
        val[2] = c;
        val[3] = d;
    }
    MD5(const unsigned char *bytes) { memcpy(val, bytes, sizeof(val)); }
    MD5(const MD5 &source) { memcpy(val, source.val, sizeof(val)); }
    const MD5 &operator=(const MD5 &source) {
        memcpy(val, source.val, sizeof(val));
        return *this;
    }
    bool operator==(const MD5 &other) const { return !memcmp(val, other.val, sizeof(val)); }
    bool operator!=(const MD5 &other) const { return !(*this == other); }
    bool Exists() const { return *this != MD5(); }
    void Clear() { *this = MD5(); }
    unsigned char *ToArray(unsigned char *out) const {
        if (out)
            memcpy(out, val, sizeof(val));
        return out;
    }
};
static_assert(sizeof(MD5) == 16, "MD5");

#include "STPL.h"
#include "bc/debug.h"
#include "bc/array_ops.h"
#include "bc/path.h"

// The C++ standard headers above #undef windows.h's min and max (libstdc++'s thread layer defines
// NOMINMAX), which MSVC's do not; sources that included windows.h before this header use them
// (moextract.cpp, mounpaq.cpp: TransferFile).
#if defined(_MINWINDEF_)
#ifndef max
#define max(a, b) (((a) > (b)) ? (a) : (b))
#endif
#ifndef min
#define min(a, b) (((a) < (b)) ? (a) : (b))
#endif
#endif
