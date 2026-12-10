// Crypt.cpp (name ours): the data cipher the installer uses for the encrypted members it writes
// into an MPQ archive (the CD key and the owner name, StarInstallerFiles.cpp). 0x10000720-0x100027a3,
// 22 functions. No __FILE__ and no string literal attests the unit: it references no strings and
// validates with SErrSetLastError, not SMemAlloc. The name is that of its Windows counterpart,
// tools/DiabInst/Source/Crypt.cpp, which it matches function for function; the first literal pool
// (0x1001985c) belongs to the code from 0x100027a4 on, so this may also be the head of
// StarInstallerFiles.cpp. A buffer is cut into 64-byte blocks; each block is whitened with the
// running SHA digest of slot 0 and every eighth block also goes through IDEA. The keys come from
// the password and Storm's MSVC-compatible rand() after fixed seeds, so the output is
// deterministic. Only the encoder is linked.
//
// Where the Mac code differs from DiabInst:
// - Two out-of-line byte-swap helpers lead the unit (SwapWordsLE, SwapDwordsLE; the latter is also
//   called from MPQAPI.cpp and ENCRYPT.CPP). IdeaSetKey swaps the 8 key words after copying them,
//   IdeaCrypt swaps the 4 input words in place around the cipher (and back) and the 4 output words,
//   ShaProcess swaps the 16 buffer words before the transform and ShaGetDigest swaps the 5 digest
//   words. The SHA and IDEA arithmetic therefore sees the values an x86 sees, and digest bytes,
//   ciphertext and the trailer are byte-identical to Windows for the same input (given Storm's
//   vc_rand reproduces the MSVC generator).
// - After each fixed-seed run (CryptInit, RandomString) the generator is reseeded with
//   time(NULL); this does not reach the output.
// - Extra wipes of stack buffers: ZeroMemory in CryptInit, IdeaSetKey and EncodeData, and
//   ShaTransform clears its 80-word schedule before returning. CopyMemory/ZeroMemory (Storm) stand
//   where DiabInst calls memcpy/memset.
// - ShaProcess's carry into the high bit count is the compiler's fold of the signed overflow test:
//   it increments when bytes * 8 is negative.
// - The code order differs from the Windows link order: RandomString comes last, ShaInitContext
//   precedes ShaTransform and ShaInit follows ShaUpdate.
//
// Byte order is written with the compat/Endian.h helpers, so on a little-endian host the swaps
// are the identity and the unit computes the same bytes. The SHA words are unsigned here, with the
// arithmetic right shift of the original's rotate made explicit in ROTATE.
#include "StarInstaller.h"
#include <time.h>

// Parameter validation as Storm's macros compile on the Mac: the flag starts at -1 and each test
// ANDs in -1 or 0; a failed block sets ERROR_INVALID_PARAMETER.
#define VALIDATEBEGIN   { int storm_valid = -1;
#define VALIDATE(x)     storm_valid &= (x) ? -1 : 0;
#define VALIDATEEND     if (!storm_valid) { SErrSetLastError(ERROR_INVALID_PARAMETER); return 0; } }
#define VALIDATEENDVOID if (!storm_valid) { SErrSetLastError(ERROR_INVALID_PARAMETER); return; } }

#define LOW16(x)      ((x) & 0xffff)
// Bug kept: the words are signed in the original, so the right shift is arithmetic (srawi) and
// this is not a rotate when the top bit is set.
#define ROTATE(bits, word)  (((DWORD)(word) << (bits)) | (DWORD)((int32_t)(word) >> (32 - (bits))))

// 1.00 Mac: 1001ff10
WORD g_IdeaKeys[CRYPT_SLOTS][52];
// 1.00 Mac: 10020048
SHACONTEXT g_ShaContexts[CRYPT_SLOTS];

// Swaps `count` 16-bit words in place between little-endian and host order (lhbrx/sth, unrolled
// by 8). Only IdeaSetKey calls it.
// 1.00 Mac: 10000720
void SwapWordsLE(WORD *data, int count) {
    for (int i = 0; i < count; i++) {
        *data = SwapLE16(*data);
        data++;
    }
}

// The same for 32-bit words (lwbrx/stw). The count is compared signed (cmpwi).
// 1.00 Mac: 100007e0
void SwapDwordsLE(DWORD *data, int count) {
    for (int i = 0; i < count; i++) {
        *data = SwapLE32(*data);
        data++;
    }
}

// 1.00 Mac: 1000087c
void CryptClear(void) {
    IdeaClearKeys();
    ShaClearContexts();
}

// Keys the three IDEA slots and the three SHA slots. 112 bytes from rand() (seed 0x4fa7) are XORed
// with the SHA digest of the password repeated to 64 bytes; slot s gets IDEA key bytes 16s-16s+15
// and SHA state hashed over bytes 48-111 (the same bytes for every slot).
// Bug kept: an empty password reads past its terminator.
// 1.00 Mac: 100008a0
void CryptInit(BOOL encrypt, LPCSTR password) {
    VALIDATEBEGIN;
    VALIDATE(password);
    VALIDATEENDVOID;

    BYTE digest[20];
    BYTE repeated[0x40];
    BYTE random[0x70];

    vc_srand(0x4fa7);
    for (int i = 0; i < (int)sizeof(random); i++)
        random[i] = (BYTE)vc_rand();
    vc_srand(time(NULL));
    for (int i = 0, j = 0; i < (int)sizeof(repeated); i++) {
        if (!password[j])
            j = 0;
        repeated[i] = password[j++];
    }
    ShaInit(0);
    ShaUpdate(0, repeated, (DWORD *)digest);
    ShaClearContexts();
    ZeroMemory(repeated, sizeof(repeated));
    for (int i = 0; i < (int)sizeof(random); i++)
        random[i] ^= digest[i % 20];
    ZeroMemory(digest, sizeof(digest));
    for (int slot = 0; slot < CRYPT_SLOTS; slot++) {
        IdeaSetKey(slot, encrypt, random + slot * 16);
        ShaInit(slot);
        ShaUpdate(slot, random + 0x30, NULL);
    }
    ZeroMemory(random, sizeof(random));
}

// The size EncodeData needs: rounded up to 64 bytes, plus an 8-byte trailer.
// 1.00 Mac: 10000cc0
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
// first digest word, a 0 byte, the length of the last block and a 0 word. The block and the
// whitened block are one 128-byte stack buffer: the final wipe clears both with one ZeroMemory.
// 1.00 Mac: 10000d24
void EncodeData(LPBYTE data, DWORD size, DWORD buffersize, LPCSTR password) {
    VALIDATEBEGIN;
    VALIDATE(data);
    VALIDATE(password);
    VALIDATE(buffersize == EncodedSize(size));
    VALIDATEENDVOID;

    DWORD trailer[5];
    DWORD hash[5];
    BYTE work[0x80];
    LPBYTE block = work;
    LPBYTE whitened = work + 0x40;
    DWORD count = 0;
    DWORD last = 0;

    CryptInit(TRUE, password);
    while (size) {
        DWORD length = (size < 0x40) ? size : 0x40;
        CopyMemory(block, data, length);
        if (length < 0x40)
            ZeroMemory(block + length, 0x40 - length);
        ShaGetDigest(0, hash);
        if (!(count & 0xf))
            ShaUpdate(0, block, NULL);
        for (int i = 0; i < 0x40; i++)
            whitened[i] = block[i] + ((LPBYTE)hash)[(DWORD)(0x3f - i) % 20];
        if (!(count & 7)) {
            for (int i = 0; i < 0x40; i += 8)
                IdeaCrypt(0, (WORD *)(whitened + i), (WORD *)(block + i));
        }
        else
            CopyMemory(block, whitened, 0x40);
        ZeroMemory(hash, sizeof(hash));
        CopyMemory(data, block, 0x40);
        last = length;
        size -= length;
        count++;
        data += 0x40;
    }
    ZeroMemory(work, sizeof(work));
    ShaGetDigest(0, trailer);
    *(DWORD *)data = trailer[0];
    data[4] = 0;
    data[5] = (BYTE)last;
    *(WORD *)(data + 6) = 0;
    CryptClear();
}

// Multiplication modulo 65537, with 0 standing for 65536.
// 1.00 Mac: 10001068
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

// The multiplicative inverse modulo 65537 (extended Euclid).
// 1.00 Mac: 100010b0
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

// The 52 encryption subkeys from the 8 key words.
// 1.00 Mac: 10001134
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
// out. Unreached: the only caller passes encrypt = TRUE.
// 1.00 Mac: 100012d4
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

// One 8-byte block (host-order words) through the eight rounds and the output transform.
// 1.00 Mac: 100014fc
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

// 1.00 Mac: 10001608
void IdeaClearKeys(void) {
    ZeroMemory(g_IdeaKeys, sizeof(g_IdeaKeys));
}

// Encrypts one 8-byte block with the slot's subkeys. The block is little-endian words: the input
// is swapped to host order in place, enciphered, and swapped back, and the output is swapped to
// little-endian.
// 1.00 Mac: 10001634
void IdeaCrypt(int slot, WORD *in, WORD *out) {
    in[0] = SwapLE16(in[0]);
    in[1] = SwapLE16(in[1]);
    in[2] = SwapLE16(in[2]);
    in[3] = SwapLE16(in[3]);
    IdeaCipher(in, out, g_IdeaKeys[slot]);
    in[0] = SwapLE16(in[0]);
    in[1] = SwapLE16(in[1]);
    in[2] = SwapLE16(in[2]);
    in[3] = SwapLE16(in[3]);
    out[0] = SwapLE16(out[0]);
    out[1] = SwapLE16(out[1]);
    out[2] = SwapLE16(out[2]);
    out[3] = SwapLE16(out[3]);
}

// The key bytes are 8 little-endian words. Only the encrypting direction is used.
// 1.00 Mac: 10001720
void IdeaSetKey(int slot, BOOL encrypt, const BYTE *userkey) {
    WORD expanded[52];
    WORD words[8];

    CopyMemory(words, userkey, sizeof(words));
    SwapWordsLE(words, 8);
    if (encrypt)
        IdeaExpandKey(words, g_IdeaKeys[slot]);
    else {
        IdeaExpandKey(words, expanded);
        IdeaInvertKey(expanded, g_IdeaKeys[slot]);
        ZeroMemory(expanded, sizeof(expanded));
    }
    ZeroMemory(words, sizeof(words));
}

// The standard initial state.
// 1.00 Mac: 100017d8
void ShaInitContext(SHACONTEXT *context) {
    context->state[0] = 0x67452301;
    context->state[1] = 0xefcdab89;
    context->state[2] = 0x98badcfe;
    context->state[3] = 0x10325476;
    context->state[4] = 0xc3d2e1f0;
    context->count[0] = 0;
    context->count[1] = 0;
}

// Eighty rounds over the buffer. The schedule has no rotate, and the rotates shift signed words
// (see ROTATE). Rounds 41-60 use the majority function. The schedule is cleared before returning.
// 1.00 Mac: 10001824
void ShaTransform(SHACONTEXT *context) {
    DWORD w[80];
    DWORD a, b, c, d, e, temp;
    int i;

    for (i = 0; i < 16; i++)
        w[i] = context->buffer[i];
    for (i = 16; i < 80; i++)
        w[i] = w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16];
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
        temp = (((c | b) & d) | (c & b)) + ROTATE(5, a) + w[i] + e + 0x8f1bbcdc;
        e = d;
        d = c;
        c = ROTATE(30, b);
        b = a;
        a = temp;
    }
    for (; i < 80; i++) {
        temp = ROTATE(5, a) + (d ^ c ^ b) + w[i] + e + 0xca62c1d6;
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
    for (i = 0; i < 80; i++)
        w[i] = 0;
}

// Hashes whole 64-byte blocks (little-endian words, swapped to host order in the context buffer);
// a partial block is dropped, and there is no padding step anywhere.
// unsure: the carry test is written as the Mac compiled it (bytes * 8 negative), which is how
// Metrowerks folded the source's signed `count < count[0]`; only 0x40 is ever passed.
// 1.00 Mac: 10002514
void ShaProcess(SHACONTEXT *context, const BYTE *data, int bytes) {
    if ((int32_t)((uint32_t)bytes << 3) < 0)
        context->count[1]++;
    context->count[0] = (int32_t)((uint32_t)context->count[0] + ((uint32_t)bytes << 3));
    context->count[1] += bytes >> 29;
    for (; bytes >= 0x40; bytes -= 0x40) {
        CopyMemory(context->buffer, data, sizeof(context->buffer));
        SwapDwordsLE(context->buffer, 16);
        ShaTransform(context);
        data += 0x40;
    }
}

// 1.00 Mac: 100025c0
void ShaClearContexts(void) {
    ZeroMemory(g_ShaContexts, sizeof(g_ShaContexts));
}

// The state as five little-endian words.
// 1.00 Mac: 100025ec
void ShaGetDigest(int slot, DWORD *digest) {
    if (digest) {
        for (int i = 0; i < 5; i++)
            digest[i] = g_ShaContexts[slot].state[i];
        SwapDwordsLE(digest, 5);
    }
}

// Hashes one 64-byte block into the slot and optionally returns the state.
// 1.00 Mac: 1000267c
void ShaUpdate(int slot, const BYTE *block, DWORD *digest) {
    ShaProcess(&g_ShaContexts[slot], block, 0x40);
    if (digest)
        ShaGetDigest(slot, digest);
}

// 1.00 Mac: 100026d8
void ShaInit(int slot) {
    ShaInitContext(&g_ShaContexts[slot]);
}

// `buffersize`-1 non-zero bytes from rand() (seed 0x150b) and a terminator: the same string every
// time. The only caller passes 0x14.
// 1.00 Mac: 10002704
void RandomString(LPSTR buffer, DWORD buffersize) {
    vc_srand(0x150b);
    for (int i = 0; i < (int)(buffersize - 1);) {
        char c = (char)vc_rand();
        if (c)
            buffer[i++] = c;
    }
    vc_srand(time(NULL));
    buffer[buffersize - 1] = 0;
}
