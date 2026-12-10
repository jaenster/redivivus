// DiabInst Crypt.cpp (name ours; no __FILE__ or string attests it): the data cipher for encrypted
// files added to an MPQ archive. A buffer is cut into 64-byte blocks; each block is whitened with
// the running SHA digest of slot 0 and every eighth block is also run through IDEA. The keys come
// from the password and the C runtime's rand() after fixed seeds, so the output is deterministic.
// Only the encoder is in the installer.
#include <stdlib.h>
#include <string.h>
#include "Crypt.h"

WORD g_IdeaKeys[CRYPT_SLOTS][52];                    // 0x1456d80
SHACONTEXT g_ShaContexts[CRYPT_SLOTS];               // 0x1456eb8

#ifndef VALIDATEENDVOID
#define VALIDATEENDVOID if (!storm_valid) { SErrSetLastError(ERROR_INVALID_PARAMETER); return; } }
#endif

#define LOW16(x)      ((x) & 0xffff)
// Bug kept: on a signed word the right shift is arithmetic, so this is not a rotate
// when the top bit is set.
#define ROTATE(bits, word)  (((word) << (bits)) | ((word) >> (32 - (bits))))

// 1.00 INSTALL: 00414c70
void CryptClear() {
    IdeaClearKeys();
    ShaClearContexts();
}

// Keys the three IDEA slots and the three SHA slots. 112 bytes from rand() (seed 0x4fa7) are XORed
// with the SHA digest of the password repeated to 64 bytes; slot s gets IDEA key bytes 16s-16s+15
// and SHA state hashed over bytes 48-111 (the same bytes for every slot).
// Bug kept: an empty password reads past its terminator.
// 1.00 INSTALL: 00414c80
void CryptInit(BOOL encrypt, LPCSTR password) {
    VALIDATEBEGIN;
    VALIDATE(password);
    VALIDATEENDVOID;

    BYTE digest[20];
    BYTE random[0x70];
    BYTE repeated[0x40];

    srand(0x4fa7);
    for (int i = 0; i < (int)sizeof(random); i++)
        random[i] = (BYTE)rand();
    for (int i = 0, j = 0; i < (int)sizeof(repeated); i++) {
        if (!password[j])
            j = 0;
        repeated[i] = password[j++];
    }
    ShaInit(0);
    ShaUpdate(0, repeated, (DWORD *)digest);
    ShaClearContexts();
    for (int i = 0; (unsigned)i < sizeof(random); i++)
        random[i] ^= digest[i % 20];
    for (int slot = 0; slot < CRYPT_SLOTS; slot++) {
        IdeaSetKey(slot, encrypt, random + slot * 16);
        ShaInit(slot);
        ShaUpdate(slot, random + 0x30, NULL);
    }
}

// The size EncodeData needs: rounded up to 64 bytes, plus an 8-byte trailer. 1.00 INSTALL: 00414d70
DWORD EncodedSize(DWORD size) {
    VALIDATEBEGIN;
    VALIDATE(size);
    VALIDATEEND;

    if (size & 0x3f)
        size += 0x40 - (size & 0x3f);
    return size + 8;
}

// Encrypts `size` bytes in place; the buffer must be exactly EncodedSize(size) long. Each block i
// becomes block + SHA digest bytes (reversed, cyclic); slot 0's digest is updated with the plain
// block every 16 blocks and the result goes through IDEA slot 0 every 8 blocks. The trailer is the
// first digest word, a 0 byte, the length of the last block and a 0 word. 1.00 INSTALL: 00414da0
void EncodeData(LPBYTE data, DWORD size, DWORD buffersize, LPCSTR password) {
    VALIDATEBEGIN;
    VALIDATE(data);
    VALIDATE(password);
    VALIDATE(buffersize == EncodedSize(size));
    VALIDATEENDVOID;

    BYTE block[0x40];
    BYTE whitened[0x40];
    DWORD hash[5];
    DWORD trailer[5];
    DWORD count = 0;
    DWORD last = 0;

    CryptInit(TRUE, password);
    while (size) {
        DWORD length = (size < 0x40) ? size : 0x40;
        memcpy(block, data, length);
        if (length < 0x40)
            memset(block + length, 0, 0x40 - length);
        ShaGetDigest(0, hash);
        if (!(count & 0xf))
            ShaUpdate(0, block, NULL);
        for (int i = 0; i < 0x40; i++)
            whitened[i] = block[i] + ((LPBYTE)hash)[(DWORD)(0x3f - i) % 20];
        if (!(count & 7)) {
            for (int i = 0; i < 0x40; i += 8)
                IdeaCrypt(0, (const WORD *)(whitened + i), (WORD *)(block + i));
        }
        else
            memcpy(block, whitened, sizeof(block));
        memset(hash, 0, sizeof(hash));
        memcpy(data, block, sizeof(block));
        data += 0x40;
        size -= length;
        count++;
        last = length;
    }
    ShaGetDigest(0, trailer);
    *(DWORD *)data = trailer[0];
    data[4] = 0;
    data[5] = (BYTE)last;
    *(WORD *)(data + 6) = 0;
    CryptClear();
}

// `buffersize`-1 non-zero bytes from rand() (seed 0x150b) and a terminator: the same string every
// time. 1.00 INSTALL: 00414f80
void RandomString(LPSTR buffer, DWORD buffersize) {
    srand(0x150b);
    for (DWORD i = 0; i < buffersize - 1;) {
        char c = (char)rand();
        if (c)
            buffer[i++] = c;
    }
    buffer[buffersize - 1] = 0;
}

// Multiplication modulo 65537, with 0 standing for 65536. 1.00 INSTALL: 00414fd0
DWORD IdeaMul(DWORD a, DWORD b) {
    if (a) {
        if (b) {
            DWORD product = a * b;
            DWORD low = LOW16(product);
            DWORD high = product >> 16;
            return low - high + (low < high);
        }
        return 1 - a;
    }
    return 1 - b;
}

// The multiplicative inverse modulo 65537 (extended Euclid). 1.00 INSTALL: 00415010
DWORD IdeaInverse(DWORD x) {
    if (x <= 1)
        return x;
    DWORD t1 = 0x10001 / x;
    DWORD y = 0x10001 % x;
    if (y == 1)
        return LOW16(1 - t1);
    DWORD t0 = 1;
    do {
        DWORD q = x / y;
        x = x % y;
        t0 += q * t1;
        if (x == 1)
            return t0;
        q = y / x;
        y = y % x;
        t1 += q * t0;
    } while (y != 1);
    return LOW16(1 - t1);
}

// The 52 encryption subkeys from the 8 key words. 1.00 INSTALL: 004150b0
void IdeaExpandKey(const WORD *userkey, WORD *key) {
    int i;
    int j;
    for (j = 0; j < 8; j++)
        key[j] = *userkey++;
    for (i = 0; j < 52; j++) {
        i++;
        key[i + 7] = (WORD)((key[i & 7] << 9) | (key[(i + 1) & 7] >> 7));
        key += i & 8;
        i &= 7;
    }
}

// The decryption subkeys from the encryption subkeys. The work buffer is cleared as it is copied
// out. 1.00 INSTALL: 00415110
void IdeaInvertKey(const WORD *key, WORD *inverse) {
    WORD work[52];
    WORD *p = work + 52;
    WORD t1;
    WORD t2;
    WORD t3;

    t1 = (WORD)IdeaInverse(*key++);
    t2 = (WORD)-*key++;
    t3 = (WORD)-*key++;
    *--p = (WORD)IdeaInverse(*key++);
    *--p = t3;
    *--p = t2;
    *--p = t1;
    for (int i = 1; i < 8; i++) {
        t1 = *key++;
        *--p = *key++;
        *--p = t1;
        t1 = (WORD)IdeaInverse(*key++);
        t2 = (WORD)-*key++;
        t3 = (WORD)-*key++;
        *--p = (WORD)IdeaInverse(*key++);
        *--p = t2;
        *--p = t3;
        *--p = t1;
    }
    t1 = *key++;
    *--p = *key++;
    *--p = t1;
    t1 = (WORD)IdeaInverse(*key++);
    t2 = (WORD)-*key++;
    t3 = (WORD)-*key++;
    *--p = (WORD)IdeaInverse(*key++);
    *--p = t3;
    *--p = t2;
    *--p = t1;
    for (int i = 0; i < 52; i++) {
        *inverse++ = work[i];
        work[i] = 0;
    }
}

// One 8-byte block through the eight rounds and the output transform. 1.00 INSTALL: 004152a0
void IdeaCipher(const WORD *in, WORD *out, const WORD *key) {
    DWORD x1 = *in++;
    DWORD x2 = *in++;
    DWORD x3 = *in++;
    DWORD x4 = *in;
    DWORD s2;
    DWORD s3;

    int rounds = 8;
    do {
        x1 = IdeaMul(LOW16(x1), *key++);
        x2 += *key++;
        x3 += *key++;
        x4 = IdeaMul(LOW16(x4), *key++);
        s3 = x3;
        x3 = IdeaMul(LOW16(x3 ^ x1), *key++);
        s2 = x2;
        x2 = IdeaMul(LOW16((x2 ^ x4) + x3), *key++);
        x3 += x2;
        x1 ^= x2;
        x4 ^= x3;
        x2 ^= s3;
        x3 ^= s2;
    } while (--rounds);
    *out++ = (WORD)IdeaMul(LOW16(x1), *key++);
    *out++ = (WORD)(x3 + *key++);
    *out++ = (WORD)(x2 + *key++);
    *out = (WORD)IdeaMul(LOW16(x4), *key);
}

// 1.00 INSTALL: 004153f0
void IdeaClearKeys() {
    memset(g_IdeaKeys, 0, sizeof(g_IdeaKeys));
}

// 1.00 INSTALL: 00415410
void IdeaCrypt(int slot, const WORD *in, WORD *out) {
    IdeaCipher(in, out, g_IdeaKeys[slot]);
}

// Only the encrypting direction is used by the installer. 1.00 INSTALL: 00415440
void IdeaSetKey(int slot, BOOL encrypt, const BYTE *userkey) {
    WORD words[8];
    WORD expanded[52];

    memcpy(words, userkey, sizeof(words));
    if (encrypt) {
        IdeaExpandKey(words, g_IdeaKeys[slot]);
        return;
    }
    IdeaExpandKey(words, expanded);
    IdeaInvertKey(expanded, g_IdeaKeys[slot]);
}

// 1.00 INSTALL: 004154d0
void ShaClearContexts() {
    memset(g_ShaContexts, 0, sizeof(g_ShaContexts));
}

// 1.00 INSTALL: 004154f0
void ShaGetDigest(int slot, DWORD *digest) {
    if (digest) {
        for (int i = 0; i < 5; i++)
            digest[i] = (DWORD)g_ShaContexts[slot].state[i];
    }
}

// Hashes one 64-byte block into the slot and optionally returns the state. 1.00 INSTALL: 00415520
void ShaUpdate(int slot, const BYTE *block, DWORD *digest) {
    ShaProcess(&g_ShaContexts[slot], block, 0x40);
    if (digest)
        ShaGetDigest(slot, digest);
}

// Hashes whole 64-byte blocks; a partial block is dropped, and there is no padding step anywhere.
// Bug kept: the carry into the high count is a signed compare.
// 1.00 INSTALL: 00415560
void ShaProcess(SHACONTEXT *context, const BYTE *data, int bytes) {
    int count = context->count[0] + bytes * 8;
    if (count < context->count[0])
        context->count[1]++;
    context->count[0] = count;
    context->count[1] += bytes >> 29;
    for (int i = bytes; i >= 0x40; i -= 0x40) {
        memcpy(context->buffer, data, sizeof(context->buffer));
        ShaTransform(context);
        data += 0x40;
    }
}

// Eighty rounds over the buffer. The schedule has no rotate, and the rotates shift signed words
// (see ROTATE). Rounds 41-60 use (B | C) & D | (B & C). 1.00 INSTALL: 004155d0
void ShaTransform(SHACONTEXT *context) {
    int w[80];
    int a, b, c, d, e, temp;
    int i;

    memcpy(w, context->buffer, sizeof(context->buffer));
    for (i = 16; i < 80; i++)
        w[i] = w[i - 3] ^ w[i - 8] ^ w[i - 16] ^ w[i - 14];
    a = context->state[0];
    b = context->state[1];
    c = context->state[2];
    d = context->state[3];
    e = context->state[4];
    for (i = 0; i < 20; i++) {
        temp = ((~b & d) | (c & b)) + ROTATE(5, a) + w[i] + e + 0x5a827999;
        e = d;
        d = c;
        c = ROTATE(30, b);
        b = a;
        a = temp;
    }
    for (; i < 40; i++) {
        temp = ROTATE(5, a) + (d ^ c ^ b) + w[i] + e + 0x6ed9eba1;
        e = d;
        d = c;
        c = ROTATE(30, b);
        b = a;
        a = temp;
    }
    for (; i < 60; i++) {
        temp = (((c | b) & d) | (c & b)) + ROTATE(5, a) + w[i] + e + (int)0x8f1bbcdc;
        e = d;
        d = c;
        c = ROTATE(30, b);
        b = a;
        a = temp;
    }
    for (; i < 80; i++) {
        temp = ROTATE(5, a) + (d ^ c ^ b) + w[i] + e + (int)0xca62c1d6;
        e = d;
        d = c;
        c = ROTATE(30, b);
        b = a;
        a = temp;
    }
    context->state[0] += a;
    context->state[1] += b;
    context->state[2] += c;
    context->state[3] += d;
    context->state[4] += e;
}

// 1.00 INSTALL: 004157e0
void ShaInit(int slot) {
    ShaInitContext(&g_ShaContexts[slot]);
}

// The standard initial state. It starts at the boundary of the next unit's range but belongs here.
// 1.00 INSTALL: 00415800
void ShaInitContext(SHACONTEXT *context) {
    context->state[0] = 0x67452301;
    context->state[1] = (int)0xefcdab89;
    context->state[2] = (int)0x98badcfe;
    context->state[3] = 0x10325476;
    context->state[4] = (int)0xc3d2e1f0;
    context->count[0] = 0;
    context->count[1] = 0;
}
