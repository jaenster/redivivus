// Encrypt.cpp: the Mopaq-API's name hash, the MPQ cipher and the old PKWARE compressor, as linked
// into BNUpdate 2.72 (2003; 0x4230b0-0x42335c). No __FILE__ in the binary; the unit and function
// names are those of the 2024 descendant (tools/MoPaq2024/src/encrypt.cpp), which keeps the same
// functions. The code is the 1.00 installer's copy (tools/DiabInst/Mopaq2000/Encrypt.cpp) built
// __cdecl instead of /Gr.
#include <windows.h>
#include <ctype.h>
#include <string.h>
#include "mpqimports.h"
#include "mpqapi.h"

#ifndef min
#define min(a, b) (((a) < (b)) ? (a) : (b))
#endif

static unsigned s_hashsource[5][256];   // 0x43b4b0
static bool s_hashinitialized;          // 0x43b4a4

// Attested via the descendant (2024 Decrypt).
// 2003 BNUpdate: 0x4230b0
void Decrypt(unsigned *data, unsigned bytes, unsigned key) {
    unsigned adjust = 0xEEEEEEEE;
    unsigned iter = bytes >> 2;
    while (iter--) {
        adjust += s_hashsource[HASH_ENCRYPTDATA][key & 0xFF];
        adjust += (*data++ ^= adjust + key) + (adjust << 5) + 3;
        key = (key >> 11) | (((key << 21) ^ 0xFFE00000) + 0x11111111);
    }
}

// Attested via the descendant (2024 Encrypt).
// 2003 BNUpdate: 0x423110
void Encrypt(unsigned *data, unsigned bytes, unsigned key) {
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
// 2003 BNUpdate: 0x423170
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

// Attested via the descendant (2024 InitializeHashSource).
// 2003 BNUpdate: 0x4231d0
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

// The state the two PKWARE callbacks share. Name from the descendant; the layout has one size for both
// sides, as in 2000.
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
// 2003 BNUpdate: 0x423250
unsigned Compress(unsigned char *dstdata, unsigned char *srcdata, unsigned bytes) {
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
// 2003 BNUpdate: 0x4232e0
static unsigned int EncryptPkwareBufferRead(char *buffer, unsigned int *size, void *param) {
    EncryptPKWAREINFO *infoptr = (EncryptPKWAREINFO *)param;
    unsigned int bytes = min(*size, infoptr->size - infoptr->sourcepos);
    memcpy(buffer, (const char *)infoptr->source + infoptr->sourcepos, bytes);
    infoptr->sourcepos += bytes;
    return bytes;
}

// Takes implode's output, cut off at the source size. Name from the descendant (2024
// EncryptPkwareBufferWrite).
// 2003 BNUpdate: 0x423320
static void EncryptPkwareBufferWrite(char *buffer, unsigned int *size, void *param) {
    EncryptPKWAREINFO *infoptr = (EncryptPKWAREINFO *)param;
    unsigned int bytes = min(*size, infoptr->size - infoptr->destpos);
    memcpy((char *)infoptr->dest + infoptr->destpos, buffer, bytes);
    infoptr->destpos += bytes;
}

// Open questions
// - The unit name: no __FILE__ is passed from these functions; "Encrypt.cpp" is the 2024 name.
// - 0x423360 and 0x423380, two dynamic initialisers that store +INF floats, sit between this unit and
//   md5c; which unit they belong to is not known, and nothing in the Mopaq-API reads them.
