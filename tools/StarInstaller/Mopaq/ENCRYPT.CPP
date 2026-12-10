// ENCRYPT.CPP: the Mopaq-API's name hash, the MPQ cipher and the PKWARE sector compressor, as the
// Mac Diablo II 1.00 installer links them. 0x10011c24-0x100120c3, 7 functions. The file name is
// attested: Compress passes __FILE__ "ENCRYPT.CPP" to SMemAlloc (line 163) and SMemFree (lines 188
// and 193). The counterparts are tools/DiabInst/Mopaq2000/Encrypt.cpp (the Windows 1.00 build of
// the same source) and tools/MoPaq2024/src/encrypt.cpp (its 2024 descendant); the function names are
// theirs.
//
// Where the Mac copy differs:
// - Decrypt and Encrypt swap the buffer to host order (SwapDwordsLE, Source/Crypt.cpp) before the
//   cipher and back to little-endian after it: the cipher runs on the values an x86 sees, and the
//   data stays little-endian in memory and on disk.
// - Hash upper-cases through MSL's inline toupper (__upper_map, with EOF passed through); the
//   signed-char table index is the same.
// - The two PKWARE callbacks are defined before Compress (Windows emits them after it), copy with
//   Storm's CopyMemory, and get the size by value: this build's implode passes it in r4 as a
//   number, not a pointer.
// - Compress keeps the 36312-byte implode work buffer in a function-local static allocated with
//   SMemAlloc on the first call, where Windows has it on the stack, and frees it on every return
//   (see the Bug kept note there). implode takes the type and the dictionary size by value.
#include "mpqapi.h"
#include <ctype.h>

// 1.00 Mac: 1001afd8
static BOOL s_hashinitialized;
// 1.00 Mac: 10020400
static unsigned s_hashsource[5][256];

// 1.00 Mac: 10011c24
void Decrypt(unsigned *data, unsigned bytes, unsigned key) {
    unsigned adjust = 0xEEEEEEEE;
    unsigned iter = bytes >> 2;
    unsigned *ptr = data;
    SwapDwordsLE(data, bytes >> 2);
    while (iter--) {
        adjust += s_hashsource[HASH_ENCRYPTDATA][key & 0xFF];
        adjust += (*ptr++ ^= adjust + key) + (adjust << 5) + 3;
        key = (key >> 11) | (((key << 21) ^ 0xFFE00000) + 0x11111111);
    }
    SwapDwordsLE(data, bytes >> 2);
}

// 1.00 Mac: 10011cdc
void Encrypt(unsigned *data, unsigned bytes, unsigned key) {
    unsigned adjust = 0xEEEEEEEE;
    unsigned iter = bytes >> 2;
    unsigned *ptr = data;
    SwapDwordsLE(data, bytes >> 2);
    while (iter--) {
        unsigned origdata = *ptr;
        adjust += s_hashsource[HASH_ENCRYPTDATA][key & 0xFF];
        *ptr++ = origdata ^ (adjust + key);
        adjust += origdata + (adjust << 5) + 3;
        key = (key >> 11) | (((key << 21) ^ 0xFFE00000) + 0x11111111);
    }
    SwapDwordsLE(data, bytes >> 2);
}

// The name hash, case-insensitive.
// Bug kept: a character above 0x7f is a negative signed char and indexes before the hash type's
// row (before the table for HASH_INDEX).
// 1.00 Mac: 10011d94
unsigned Hash(const char *filename, int hashtype) {
    unsigned result = 0x7FED7FED;
    unsigned adjust = 0xEEEEEEEE;
    while (filename && *filename) {
        char origchar = (char)toupper(*filename++);
        result = (result + adjust) ^ (&s_hashsource[0][0])[(hashtype << 8) + origchar];
        adjust += origchar + result + (adjust << 5) + 3;
    }
    return result;
}

// 1.00 Mac: 10011e20
void InitializeHashSource() {
    if (s_hashinitialized)
        return;

    unsigned seed = 0x00100001;
    for (int loop1 = 0; loop1 < 256; loop1++) {
        for (int loop2 = 0; loop2 < 5; loop2++) {
            seed = (seed * 125 + 3) % 0x2AAAAB;
            unsigned rand1 = seed & 0xFFFF;
            seed = (seed * 125 + 3) % 0x2AAAAB;
            unsigned rand2 = seed & 0xFFFF;
            s_hashsource[loop2][loop1] = (rand1 << 16) | rand2;
        }
    }
    s_hashinitialized = TRUE;
}

// The state the two PKWARE callbacks share (Compress's stack frame +0x40).
struct EncryptPKWAREINFO {
/*0x00*/ const void *source;
/*0x04*/ unsigned sourcepos;
/*0x08*/ void *dest;
/*0x0c*/ unsigned destpos;
/*0x10*/ unsigned size;
};

// Feeds implode from the source, at most what is asked. Transition vector 0x1001b0d0.
// 1.00 Mac: 10011ec4
static unsigned int EncryptPkwareBufferRead(char *buffer, unsigned int size, void *param) {
    EncryptPKWAREINFO *infoptr = (EncryptPKWAREINFO *)param;
    unsigned int bytes = (size < infoptr->size - infoptr->sourcepos) ? size : infoptr->size - infoptr->sourcepos;
    CopyMemory(buffer, (const char *)infoptr->source + infoptr->sourcepos, bytes);
    infoptr->sourcepos += bytes;
    return bytes;
}

// Takes implode's output, cut off at the source size. Transition vector 0x1001b0c8.
// 1.00 Mac: 10011f3c
static void EncryptPkwareBufferWrite(char *buffer, unsigned int size, void *param) {
    EncryptPKWAREINFO *infoptr = (EncryptPKWAREINFO *)param;
    unsigned int bytes = (size < infoptr->size - infoptr->destpos) ? size : infoptr->size - infoptr->destpos;
    CopyMemory((char *)infoptr->dest + infoptr->destpos, buffer, bytes);
    infoptr->destpos += bytes;
}





































// PKWARE implode (binary, 4 KB dictionary) of one sector, for file flag 0x100. Output that would
// not be smaller than the input is replaced by the input. The work buffer's guard byte is at
// data 0x1001afd0 and its pointer at 0x1001afd4.
// Bug kept: the buffer is allocated once but freed on every return, so from the second call on
// implode works in freed memory and the block is freed again. The installer adds its members
// with SComp (0x200) or raw, so it may never get here twice.
// 1.00 Mac: 10011fb4
unsigned Compress(unsigned char *dstdata, unsigned char *srcdata, unsigned bytes) {
    static char *workbuf = (char *)SMemAlloc(CMP_BUFFER_SIZE, __FILE__, __LINE__, 0);
    EncryptPKWAREINFO info;
    unsigned int type = CMP_BINARY;
    unsigned int dictsize = 0x1000;

    if (!workbuf)
        return 0;




    info.source    = srcdata;
    info.sourcepos = 0;
    info.dest      = dstdata;
    info.destpos   = 0;
    info.size      = bytes;

    // The callbacks get the size by value, as this build's implode passes it (see the
    // PKWAREREADPROC/PKWAREWRITEPROC shapes in Libraries.h).
    implode(EncryptPkwareBufferRead, EncryptPkwareBufferWrite, workbuf, &info,
            type, dictsize);


    if (info.destpos >= bytes) {
        CopyMemory(dstdata, srcdata, bytes);
        SMemFree(workbuf, __FILE__, __LINE__, 0);
        return bytes;
    }


    SMemFree(workbuf, __FILE__, __LINE__, 0);
    return info.destpos;
}
