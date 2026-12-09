#include "pch.h"
#include "mpqapi.h"
static unsigned s_hashsource[5][256];
static bool s_hashinitialized;






























void Decrypt(unsigned *data, unsigned bytes, unsigned key)
{
    unsigned adjust = 0xEEEEEEEE;
    unsigned iter = bytes >> 2;
    while (iter--) {
        adjust += s_hashsource[HASH_ENCRYPTDATA][key & 0xFF];
        adjust += (*data++ ^= adjust + key) + (adjust << 5) + 3;
        key = (key >> 11) | ((key << 21) ^ 0xFFE00000) + 0x11111111;
    }
}



void Encrypt(unsigned *data, unsigned bytes, unsigned key)
{
    unsigned adjust = 0xEEEEEEEE;
    unsigned iter = bytes >> 2;
    while (iter--) {
        unsigned origdata = *data;
        adjust += s_hashsource[HASH_ENCRYPTDATA][key & 0xFF];
        *data++ = origdata ^ (adjust + key);
        adjust += origdata + (adjust << 5) + 3;
        key = (key >> 11) | ((key << 21) ^ 0xFFE00000) + 0x11111111;
    }
}



unsigned Hash(const char *filename, int hashtype)
{
    unsigned result = 0x7FED7FED;
    unsigned adjust = 0xEEEEEEEE;
    while (filename && *filename) {
        char origchar = (char)toupper(*filename++);
        result = (result + adjust) ^ s_hashsource[hashtype][origchar];
        adjust += origchar + result + (adjust << 5) + 3;
    }

    return result;
}



void InitializeHashSource()
{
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


unsigned Compress(unsigned char *dstdata, unsigned char *srcdata, unsigned bytes)
{




    BC_ASSERT(!"PKWARE compression is deprecated DO NOT USE!!");
    return bytes;
}






struct EncryptPKWAREINFO {
    void *dest;
    unsigned destpos;
    unsigned destsize;
    const void *source;
    unsigned sourcepos;
    unsigned sourcesize;
};




unsigned EncryptPkwareBufferRead(void *param, unsigned char **buffer)
{
    EncryptPKWAREINFO *infoptr = (EncryptPKWAREINFO *)param;
    *buffer = (unsigned char *)infoptr->source;
    return infoptr->sourcesize;
}




int EncryptPkwareBufferWrite(void *param, unsigned char *buffer, unsigned size)
{
    EncryptPKWAREINFO *infoptr = (EncryptPKWAREINFO *)param;
    memcpy((unsigned char *)infoptr->dest + infoptr->destpos, buffer, size);
    infoptr->destpos += size;
    BC_ASSERT(infoptr->destpos <= infoptr->destsize);
    return 0;
}


bool Decompress(unsigned char *dest, unsigned char *source, unsigned sourcebytes)
{
    EncryptPKWAREINFO info;


    info.dest = dest;
    info.destpos = 0;
    info.destsize = 0xFFFFFFFF;
    info.source = source;
    info.sourcepos = 0;
    info.sourcesize = sourcebytes;


    int err = blast(EncryptPkwareBufferRead, &info, EncryptPkwareBufferWrite, &info, NULL, NULL);






    if (err) {
        BC_ASSERT_MESSAGE("Bad Pkware data");
        return false;
    }

    return true;
}
