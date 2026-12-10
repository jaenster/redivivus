// storm_shim.cpp (test only): the Mac Storm library the reconstructed units import, on POSIX, for
// the native behaviour test. Declarations are compat/MacStorm.h's and compat/Libraries.h's; the
// semantics are the ones the units rely on (status/MPQAPI.cpp.api.txt):
//
// - SMemAlloc: malloc, so the global operator delete (which MPQAPI.cpp uses on list nodes) can free
//   it. Flag 8 zero-fills. Without flag 8 the block is filled with 0xA5, so code that relies on
//   zeroed memory it did not ask for shows up as a difference (fresh memory on the real machine is
//   often zero; the fill is deterministic, so both sides of a comparison see the same bytes).
// - The Win32 file layer: CreateFile returns 0 on failure (the Mac tests for 0, not
//   INVALID_HANDLE_VALUE); dispositions 1-5 as Win32; ReadFile succeeds with a short count at end of
//   file; SetFilePointer returns the new position or 0xFFFFFFFF; SetEndOfFile cuts at the file
//   pointer.
// - SStrCopy: at most destsize-1 characters and a NUL, returns the characters copied; destsize 0
//   copies nothing (Storm's SSTR.CPP).
// - SCompCompress/SCompDecompress: Storm's SComp framing (the method byte in front, a pass that does
//   not shrink the data is dropped and the input stored; srcsize == destsize means stored) for
//   method 8, PKWARE implode/explode, the tree's DCL (Source/Storm/3rdparty/PKWARE). The dictionary
//   size follows the input size (0x400 below 0x600 bytes, 0x800 below 0xc00, else 0x1000) and level
//   2 selects the ASCII coding, as Storm's PkwareCompress does. Any other method fails the test.
// - implode (Libraries.h, ENCRYPT.CPP's Compress): this build passes type, dictionary size and the
//   callbacks' size by value; the adapter calls the tree's by-pointer implode with a work buffer
//   of the host's TCmpStruct size (the 36312 bytes Compress allocates are the 32-bit size).
// - vc_rand/vc_srand: the generator decoded from the Storm fragment's vc_rand (test/native/vcrand.ts
//   checks these constants against the binary at run time).
// - qd: Storm exports the QuickDraw globals; defined here so the dialog code links (never used).
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

#include "MacStorm.h"
#include "Libraries.h"

#include "scomp_common.h"
#include "storm_shim.h"

extern "C" {

QDGlobals qd;

// ---- error state ----
uint32_t g_shimLastError;
uint32_t g_shimLastSErr;

void SetLastError(DWORD dwErrCode) {
    g_shimLastError = dwErrCode;
}
void SErrSetLastError(DWORD errorcode) {
    g_shimLastSErr = errorcode;
}

// ---- SMem ----
uint32_t g_shimAllocs;
uint32_t g_shimFrees;

void *SMemAlloc(uint32_t bytes, const char *, uint32_t, uint32_t flags) {
    void *p = malloc(bytes ? bytes : 1);
    if (!p)
        return NULL;
    memset(p, (flags & SMEM_FLAG_ZEROMEMORY) ? 0 : 0xA5, bytes);
    g_shimAllocs++;
    return p;
}
BOOL SMemFree(void *ptr, const char *, int32_t, DWORD) {
    if (!ptr)
        return FALSE;
    free(ptr);
    g_shimFrees++;
    return TRUE;
}

void ZeroMemory(void *Destination, DWORD Length) {
    memset(Destination, 0, Length);
}
void CopyMemory(void *Destination, const void *Source, DWORD Length) {
    memmove(Destination, Source, Length);
}

// ---- SStr ----
uint32_t SStrCopy(char *dest, const char *source, int32_t destsize) {
    if (!dest || !source) {
        SErrSetLastError(ERROR_INVALID_PARAMETER);
        return 0;
    }
    if (!destsize)
        return 0;
    uint32_t i = 0;
    for (; i + 1 < (uint32_t)destsize && source[i]; i++)
        dest[i] = source[i];
    dest[i] = 0;
    return i;
}
uint32_t SStrLen(const char *string) {
    return string ? (uint32_t)strlen(string) : 0;
}
int _stricmp(const char *string1, const char *string2) {
    return strcasecmp(string1, string2);
}

// ---- vc_rand ----
static uint32_t s_vcState = kShimVcRandInit;
void vc_srand(unsigned int seed) {
    s_vcState = seed;
}
int vc_rand(void) {
    s_vcState = s_vcState * kShimVcRandMul + kShimVcRandAdd;
    return (int)((s_vcState >> kShimVcRandShift) & kShimVcRandMask);
}

// ---- the Win32 file layer ----
struct ShimFile {
    int fd;
};
uint32_t g_shimOpenFiles;

HANDLE CreateFile(LPCSTR lpFileName, DWORD dwDesiredAccess, DWORD, LPSECURITY_ATTRIBUTES, DWORD dwCreationDisposition,
                  DWORD, HANDLE) {
    int access;
    bool rd = (dwDesiredAccess & (DWORD)GENERIC_READ) != 0;
    bool wr = (dwDesiredAccess & (DWORD)GENERIC_WRITE) != 0;
    access = (rd && wr) ? O_RDWR : wr ? O_WRONLY : O_RDONLY;
    int mode;
    switch (dwCreationDisposition) {
    case CREATE_NEW: mode = O_CREAT | O_EXCL; break;
    case CREATE_ALWAYS: mode = O_CREAT | O_TRUNC; break;
    case OPEN_EXISTING: mode = 0; break;
    case OPEN_ALWAYS: mode = O_CREAT; break;
    case TRUNCATE_EXISTING: mode = O_TRUNC; break;
    default: SetLastError(ERROR_INVALID_PARAMETER); return NULL;
    }
    int fd = open(lpFileName, access | mode, 0644);
    if (fd < 0) {
        SetLastError(errno == ENOENT ? ERROR_FILE_NOT_FOUND : errno == EEXIST ? ERROR_ALREADY_EXISTS : ERROR_ACCESS_DENIED);
        return NULL;
    }
    ShimFile *f = (ShimFile *)malloc(sizeof(ShimFile));
    f->fd = fd;
    g_shimOpenFiles++;
    return (HANDLE)f;
}

static int fdOf(HANDLE h) {
    return (h && h != INVALID_HANDLE_VALUE) ? ((ShimFile *)h)->fd : -1;
}

BOOL ReadFile(HANDLE hFile, LPVOID lpBuffer, DWORD n, LPDWORD lpRead, LPOVERLAPPED) {
    int fd = fdOf(hFile);
    if (lpRead)
        *lpRead = 0;
    if (fd < 0) {
        SetLastError(ERROR_INVALID_HANDLE);
        return FALSE;
    }
    DWORD done = 0;
    while (done < n) {
        ssize_t r = read(fd, (char *)lpBuffer + done, n - done);
        if (r < 0) {
            if (errno == EINTR)
                continue;
            if (lpRead)
                *lpRead = done;
            SetLastError(ERROR_ACCESS_DENIED);
            return FALSE;
        }
        if (r == 0)
            break;
        done += (DWORD)r;
    }
    if (lpRead)
        *lpRead = done;
    return TRUE;
}

BOOL WriteFile(HANDLE hFile, LPCVOID lpBuffer, DWORD n, LPDWORD lpWritten, LPOVERLAPPED) {
    int fd = fdOf(hFile);
    if (lpWritten)
        *lpWritten = 0;
    if (fd < 0) {
        SetLastError(ERROR_INVALID_HANDLE);
        return FALSE;
    }
    DWORD done = 0;
    while (done < n) {
        ssize_t w = write(fd, (const char *)lpBuffer + done, n - done);
        if (w < 0) {
            if (errno == EINTR)
                continue;
            if (lpWritten)
                *lpWritten = done;
            SetLastError(errno == ENOSPC ? ERROR_DISK_FULL : ERROR_ACCESS_DENIED);
            return FALSE;
        }
        done += (DWORD)w;
    }
    if (lpWritten)
        *lpWritten = done;
    return TRUE;
}

DWORD SetFilePointer(HANDLE hFile, LONG lDistanceToMove, PLONG lpDistanceToMoveHigh, DWORD dwMoveMethod) {
    int fd = fdOf(hFile);
    if (fd < 0) {
        SetLastError(ERROR_INVALID_HANDLE);
        return INVALID_SET_FILE_POINTER;
    }
    int64_t distance = lpDistanceToMoveHigh ? (int64_t)(((uint64_t)(uint32_t)*lpDistanceToMoveHigh << 32) |
                                                        (uint32_t)lDistanceToMove)
                                            : (int64_t)lDistanceToMove;
    int whence = dwMoveMethod == FILE_BEGIN ? SEEK_SET : dwMoveMethod == FILE_CURRENT ? SEEK_CUR : SEEK_END;
    off_t pos = lseek(fd, (off_t)distance, whence);
    if (pos < 0) {
        SetLastError(ERROR_INVALID_PARAMETER);
        return INVALID_SET_FILE_POINTER;
    }
    if (lpDistanceToMoveHigh)
        *lpDistanceToMoveHigh = (LONG)((uint64_t)pos >> 32);
    return (DWORD)pos;
}

DWORD GetFileSize(HANDLE hFile, LPDWORD lpFileSizeHigh) {
    struct stat st;
    int fd = fdOf(hFile);
    if (fd < 0 || fstat(fd, &st) < 0) {
        SetLastError(ERROR_INVALID_HANDLE);
        return INVALID_FILE_SIZE;
    }
    if (lpFileSizeHigh)
        *lpFileSizeHigh = (DWORD)((uint64_t)st.st_size >> 32);
    return (DWORD)st.st_size;
}

BOOL SetEndOfFile(HANDLE hFile) {
    int fd = fdOf(hFile);
    if (fd < 0) {
        SetLastError(ERROR_INVALID_HANDLE);
        return FALSE;
    }
    off_t pos = lseek(fd, 0, SEEK_CUR);
    if (pos < 0 || ftruncate(fd, pos) < 0) {
        SetLastError(ERROR_ACCESS_DENIED);
        return FALSE;
    }
    return TRUE;
}

BOOL CloseHandle(HANDLE hObject) {
    int fd = fdOf(hObject);
    if (fd < 0) {
        SetLastError(ERROR_INVALID_HANDLE);
        return FALSE;
    }
    close(fd);
    free(hObject);
    g_shimOpenFiles--;
    return TRUE;
}

// The units delete only the archive they created themselves (an empty new archive) and, with a
// key file, "(signature)" in the current directory. The test never passes a key file; a delete of
// anything else is reported and refused.
BOOL DeleteFile(LPCSTR lpFileName) {
    const char *allowed = getenv("STARINSTALLER_SHIM_DELETE_PREFIX");
    if (!allowed || strncmp(lpFileName, allowed, strlen(allowed)) != 0) {
        fprintf(stderr, "storm_shim: refused DeleteFile(\"%s\")\n", lpFileName);
        SetLastError(ERROR_ACCESS_DENIED);
        return FALSE;
    }
    if (unlink(lpFileName) < 0) {
        SetLastError(ERROR_FILE_NOT_FOUND);
        return FALSE;
    }
    return TRUE;
}

} // extern "C"

// ---- SComp (method 8 only, scomp_common.cpp) ----
extern "C" BOOL SCompCompress(uint8_t *dest, uint32_t *destsize, uint32_t *source, uint32_t sourcesize,
                              uint32_t methodmask, uint32_t level, uint32_t) {
    int r = ShimSCompCompress(dest, destsize, (const uint8_t *)source, sourcesize, methodmask, level);
    if (r < 0)
        SErrSetLastError(ERROR_INVALID_PARAMETER);
    return r > 0;
}

extern "C" BOOL SCompDecompress(uint32_t *dest, uint32_t *destsize, uint32_t *source, uint32_t sourcesize) {
    int r = ShimSCompDecompress((uint8_t *)dest, destsize, (const uint8_t *)source, sourcesize);
    if (r < 0)
        SErrSetLastError(ERROR_INVALID_PARAMETER);
    return r > 0;
}

// ---- ENCRYPT.CPP's implode: by value, and the callbacks take the size by value ----
struct TCmpStruct;
namespace Storm::_3rdparty::PKWARE::implode {
uint32_t implode(uint32_t (*read_buf)(void *, uint32_t *, void *), void (*write_buf)(void *, uint32_t *, void *),
                 TCmpStruct *work_buf, void *param, uint32_t *type, uint32_t *dsize);
}
namespace {
struct ByValue {
    PKWAREREADPROC read;
    PKWAREWRITEPROC write;
    void *param;
};
uint32_t byValueRead(void *buf, uint32_t *size, void *param) {
    ByValue *b = (ByValue *)param;
    return b->read((char *)buf, *size, b->param);
}
void byValueWrite(void *buf, uint32_t *size, void *param) {
    ByValue *b = (ByValue *)param;
    b->write((char *)buf, *size, b->param);
}
} // namespace

uint32_t g_shimImplodeCalls;

extern "C" unsigned int implode(PKWAREREADPROC read_buf, PKWAREWRITEPROC write_buf, char *work_buf, void *param,
                                unsigned int type, unsigned int dsize) {
    (void)work_buf;
    g_shimImplodeCalls++;
    ByValue b;
    b.read = read_buf;
    b.write = write_buf;
    b.param = param;
    void *work = calloc(1, ShimSizeofTCmpStruct());
    uint32_t t = type;
    uint32_t d = dsize;
    uint32_t r = Storm::_3rdparty::PKWARE::implode::implode(byValueRead, byValueWrite, (TCmpStruct *)work, &b, &t, &d);
    free(work);
    return r;
}
