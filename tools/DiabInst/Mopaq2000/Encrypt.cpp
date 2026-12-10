// Encrypt.cpp: the Mopaq-API's name hash, the MPQ cipher and the old PKWARE compressor, as linked
// into the 1.00 INSTALL.EXE (0x41cdca-0x41d024). No __FILE__ in the binary; the unit and function
// names are those of the 2024 descendant (tools/MoPaq2024/src/encrypt.cpp), which keeps the same
// functions. Built with /Gr like MPQAPI.cpp: the functions are __fastcall.
#include <windows.h>
#include <ctype.h>
#include <string.h>
#include "mpqimports.h"
#include "mpqapi.h"

#ifndef min
#define min(a, b) (((a) < (b)) ? (a) : (b))
#endif

static unsigned s_hashsource[5][256];
static bool s_hashinitialized;

// Attested via the descendant (2024 Decrypt).
// 1.00 INSTALL: 0041cdca
void __fastcall Decrypt(unsigned *data, unsigned bytes, unsigned key) {
    unsigned adjust = 0xEEEEEEEE;
    unsigned iter = bytes >> 2;
    while (iter--) {
        adjust += s_hashsource[HASH_ENCRYPTDATA][key & 0xFF];
        adjust += (*data++ ^= adjust + key) + (adjust << 5) + 3;
        key = (key >> 11) | (((key << 21) ^ 0xFFE00000) + 0x11111111);
    }
}

// Attested via the descendant (2024 Encrypt).
// 1.00 INSTALL: 0041ce20
void __fastcall Encrypt(unsigned *data, unsigned bytes, unsigned key) {
    unsigned adjust = 0xEEEEEEEE;
    unsigned iter = bytes >> 2;
    while (iter--) {
        unsigned origdata = *data;
        adjust += s_hashsource[HASH_ENCRYPTDATA][key & 0xFF];
        *data++ = origdata ^ (adjust + key);
        adjust += origdata + (adjust << 5) + 3;
        key = (key >> 11) | (((key << 21) ^ 0xFFE00000) + 0x11111111);
    }
}

// The name hash, case-insensitive; a character above 0x7f indexes the table with a negative value
// (signed char), as the original does. Attested via the descendant (2024 Hash).
// 1.00 INSTALL: 0041ce7a
unsigned __fastcall Hash(const char *filename, int hashtype) {
    unsigned result = 0x7FED7FED;
    unsigned adjust = 0xEEEEEEEE;
    while (filename && *filename) {
        char origchar = (char)toupper(*filename++);
        result = (result + adjust) ^ (&s_hashsource[0][0])[(hashtype << 8) + origchar];
        adjust += origchar + result + (adjust << 5) + 3;
    }

    return result;
}

// Attested via the descendant (2024 InitializeHashSource).
// 1.00 INSTALL: 0041cec9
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
    s_hashinitialized = true;
}

// The state the two PKWARE callbacks share. Name from the descendant; the 2000 layout has one size
// for both sides.
struct EncryptPKWAREINFO {
    const void *source;
    unsigned sourcepos;
    void *dest;
    unsigned destpos;
    unsigned size;
};

static unsigned int EncryptPkwareBufferRead(char *buffer, unsigned int *size, void *param);
static void EncryptPkwareBufferWrite(char *buffer, unsigned int *size, void *param);

// PKWARE implode (binary, 4 KB dictionary) of one sector, for file flag 0x100. Output that would
// not be smaller than the input is replaced by the input. Attested via the descendant (2024
// Compress, a stub there).
// 1.00 INSTALL: 0041cf4b
unsigned __fastcall Compress(unsigned char *dstdata, unsigned char *srcdata, unsigned bytes) {
    unsigned workbuf[CMP_BUFFER_SIZE];
    EncryptPKWAREINFO info;
    unsigned int type = CMP_BINARY;
    unsigned int dictsize = 0x1000;

    info.source    = srcdata;
    info.sourcepos = 0;
    info.dest      = dstdata;
    info.destpos   = 0;
    info.size      = bytes;
    implode(EncryptPkwareBufferRead, EncryptPkwareBufferWrite, (char *)workbuf, &info, &type, &dictsize);

    if (info.destpos >= bytes) {
        memcpy(dstdata, srcdata, bytes);
        return bytes;
    }
    return info.destpos;
}

// Feeds implode from the source, at most what is asked. Name from the descendant (2024
// EncryptPkwareBufferRead, which hands over the whole source).
// 1.00 INSTALL: 0041cfbd
static unsigned int EncryptPkwareBufferRead(char *buffer, unsigned int *size, void *param) {
    EncryptPKWAREINFO *infoptr = (EncryptPKWAREINFO *)param;
    unsigned int bytes = min(*size, infoptr->size - infoptr->sourcepos);
    memcpy(buffer, (const char *)infoptr->source + infoptr->sourcepos, bytes);
    infoptr->sourcepos += bytes;
    return bytes;
}

// Takes implode's output, cut off at the source size. Name from the descendant (2024
// EncryptPkwareBufferWrite).
// 1.00 INSTALL: 0041cfef
static void EncryptPkwareBufferWrite(char *buffer, unsigned int *size, void *param) {
    EncryptPKWAREINFO *infoptr = (EncryptPKWAREINFO *)param;
    unsigned int bytes = min(*size, infoptr->size - infoptr->destpos);
    memcpy((char *)infoptr->dest + infoptr->destpos, buffer, bytes);
    infoptr->destpos += bytes;
}
