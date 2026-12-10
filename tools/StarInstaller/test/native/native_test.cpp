// native_test.cpp (test only): tests 1-3 of the native behaviour test, the Mac units against their
// Windows counterparts in one process (win_units.cpp says how both sides are linked together).
//
//   native_test crypt   EncodedSize, EncodeData, RandomString and the IDEA and SHA pieces
//   native_test cdkey   CheckNameAndCDKey and its helpers against UserDlg.cpp's CheckName/CheckCDKey
//   native_test hash    ENCRYPT.CPP's Hash, Encrypt, Decrypt, Compress against Mopaq2000/Encrypt.cpp
//   native_test lcg     prints the shim's vc_rand constants and sequences (vcrand.ts compares them
//                       with the Storm fragment's code)
//   native_test encode <password|-> <text> <outfile>
//                       EncodeData(text + NUL) with RandomString(20) as the password (`-`), or the
//                       given one, written to outfile (the MPQ test's member data)
//   native_test pkware  the shim's DCL: implode/explode round trips (the MPQ test relies on them)
//   native_test wav|insttype|vers|reset|decimal|font ...
//                       the real-data commands (data_test.cpp; test_data.ts runs them)
//
// Inputs come from a fixed-seed generator (STARINSTALLER_SEED overrides it). Each comparison prints
// a count and its mismatches; known differences (listed with their cause) are counted apart and
// do not fail. Exit status 1 on any other mismatch. Checksum-valid CD keys are generated in memory
// and never printed: a key that has to be named is named by a hash.
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "StarInstaller.h"
#include "storm_shim.h"
#include "win_api.h"


int realDataMain(int argc, char **argv); // data_test.cpp: -1 for a command it does not know

// ---- inputs ----
static uint64_t s_rng = 0x5eed5eed12345678ull;
static uint64_t rnd64() {
    uint64_t z = (s_rng += 0x9e3779b97f4a7c15ull);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
    return z ^ (z >> 31);
}
static uint32_t rnd32() {
    return (uint32_t)rnd64();
}
static uint32_t rndBelow(uint32_t n) {
    return n ? (uint32_t)(rnd64() % n) : 0;
}
static void rndBytes(uint8_t *p, size_t n) {
    for (size_t i = 0; i < n; i++)
        p[i] = (uint8_t)rnd32();
}
static void rndText(char *p, size_t n, int lo = 0x20, int hi = 0x7e) {
    for (size_t i = 0; i < n; i++)
        p[i] = (char)(lo + rndBelow((uint32_t)(hi - lo + 1)));
    p[n] = 0;
}

// FNV-1a, to name a key without printing it.
static uint32_t fnv(const char *s) {
    uint32_t h = 0x811c9dc5u;
    for (; *s; s++)
        h = (h ^ (uint8_t)*s) * 16777619u;
    return h;
}

// ---- reporting ----
static int s_failed;
struct Tally {
    const char *what;
    unsigned cases;
    unsigned mismatches;
    unsigned known;
    unsigned shown;
};
static void begin(Tally &t, const char *what) {
    t.what = what;
    t.cases = t.mismatches = t.known = t.shown = 0;
}
static bool check(Tally &t, bool equal, const char *detailFormat = nullptr, ...) {
    t.cases++;
    if (equal)
        return true;
    t.mismatches++;
    if (detailFormat && t.shown < 8) {
        t.shown++;
        va_list args;
        va_start(args, detailFormat);
        fprintf(stdout, "    MISMATCH %s: ", t.what);
        vfprintf(stdout, detailFormat, args);
        fprintf(stdout, "\n");
        va_end(args);
    }
    return false;
}
static void end(Tally &t, const char *knownReason = nullptr) {
    printf("  %-44s %8u cases, %u mismatches", t.what, t.cases, t.mismatches);
    if (t.known)
        printf(", %u known differences (%s)", t.known, knownReason ? knownReason : "?");
    printf("\n");
    if (t.mismatches)
        s_failed = 1;
}

// =============================================================================================
// 1. Crypt
// =============================================================================================

static bool encodeBoth(const uint8_t *input, uint32_t size, const char *password) {
    uint32_t encoded = EncodedSize(size);
    uint8_t *mac = (uint8_t *)malloc(encoded);
    uint8_t *win = (uint8_t *)malloc(encoded);
    memcpy(mac, input, size);
    memcpy(win, input, size);
    memset(mac + size, 0, encoded - size);
    memset(win + size, 0, encoded - size);
    EncodeData(mac, size, encoded, password);
    win::EncodeData(win, size, encoded, password);
    bool equal = memcmp(mac, win, encoded) == 0;
    free(mac);
    free(win);
    return equal;
}

static void testCrypt() {
    printf("test 1: Crypt (Source/Crypt.cpp against DiabInst Source/Crypt.cpp)\n");
    Tally t;

    begin(t, "EncodedSize(0..65600, random)");
    for (uint32_t size = 0; size <= 65600; size++)
        check(t, EncodedSize(size) == win::EncodedSize(size), "size %u", size);
    for (int i = 0; i < 100000; i++) {
        uint32_t size = rnd32();
        check(t, EncodedSize(size) == win::EncodedSize(size), "size %u", size);
    }
    g_shimLastSErr = 0;
    win::g_lastError = 0;
    uint32_t macZero = EncodedSize(0), winZero = win::EncodedSize(0);
    check(t, macZero == 0 && winZero == 0 && g_shimLastSErr == ERROR_INVALID_PARAMETER && win::g_lastError == 87,
          "EncodedSize(0) error: mac %u err %u, win %u err %u", macZero, g_shimLastSErr, winZero, win::g_lastError);
    end(t);

    begin(t, "RandomString(buffersize 1..300)");
    for (uint32_t n = 1; n <= 300; n++) {
        char mac[301], win[301];
        memset(mac, 0x55, sizeof(mac));
        memset(win, 0x55, sizeof(win));
        RandomString(mac, n);
        win::RandomString(win, n);
        check(t, memcmp(mac, win, sizeof(mac)) == 0, "buffersize %u", n);
    }
    end(t);

    // The installer's inputs: the 16-character key and a name of up to 31 characters, each with
    // its NUL, under RandomString(20) as the password.
    begin(t, "EncodeData, installer shape (key, name)");
    {
        char password[20];
        RandomString(password, sizeof(password));
        for (int i = 0; i < 2000; i++) {
            char text[40];
            uint32_t length = (i & 1) ? 16 : 1 + rndBelow(31);
            rndText(text, length, (i % 3) ? 0x20 : 0x01, (i % 3) ? 0x7e : 0xff);
            check(t, encodeBoth((const uint8_t *)text, length + 1, password), "text \"%s\"", text);
        }
    }
    end(t);

    begin(t, "EncodeData, sizes 1..1100 x passwords");
    {
        static const char *fixed[] = {"x", "password", "AAAAAAAAAAAAAAAA",
                                      "a very long password that is longer than sixty-four characters, repeated"};
        uint8_t input[1100];
        for (uint32_t size = 1; size <= 1100; size++) {
            rndBytes(input, size);
            const char *pw = fixed[size % 4];
            char randomPw[48];
            if (size % 5 == 0) {
                rndText(randomPw, 1 + rndBelow(40), 0x01, 0xff);
                pw = randomPw;
            }
            check(t, encodeBoth(input, size, pw), "size %u", size);
        }
    }
    end(t);

    begin(t, "EncodeData, large sizes");
    {
        static const uint32_t sizes[] = {4095, 4096, 4097, 8192, 65535, 65536, 100000, 1 << 20};
        for (uint32_t size : sizes) {
            uint8_t *input = (uint8_t *)malloc(size);
            rndBytes(input, size);
            check(t, encodeBoth(input, size, "large"), "size %u", size);
            free(input);
        }
    }
    end(t);

    begin(t, "IdeaMul (edges and random)");
    {
        static const uint32_t edge[] = {0, 1, 2, 0x7fff, 0x8000, 0xfffe, 0xffff};
        for (uint32_t a : edge)
            for (uint32_t b : edge)
                check(t, IdeaMul(a, b) == win::IdeaMul(a, b), "%x*%x", a, b);
        for (int i = 0; i < 1000000; i++) {
            uint32_t a = rnd32() & 0xffff, b = rnd32() & 0xffff;
            check(t, IdeaMul(a, b) == win::IdeaMul(a, b), "%x*%x", a, b);
        }
    }
    end(t);

    begin(t, "IdeaInverse(0..0x10000)");
    for (uint32_t x = 0; x <= 0x10000; x++)
        check(t, IdeaInverse(x) == win::IdeaInverse(x), "x %x", x);
    end(t);

    begin(t, "IdeaExpandKey/IdeaInvertKey/IdeaCipher");
    for (int i = 0; i < 20000; i++) {
        WORD user[8], keyM[52], keyW[52], invM[52], invW[52], in[4], outM[4], outW[4];
        for (WORD &w : user)
            w = (WORD)rnd32();
        for (WORD &w : in)
            w = (WORD)rnd32();
        IdeaExpandKey(user, keyM);
        win::IdeaExpandKey(user, keyW);
        check(t, memcmp(keyM, keyW, sizeof(keyM)) == 0, "expand %d", i);
        IdeaInvertKey(keyM, invM);
        win::IdeaInvertKey(keyW, invW);
        check(t, memcmp(invM, invW, sizeof(invM)) == 0, "invert %d", i);
        IdeaCipher(in, outM, keyM);
        win::IdeaCipher(in, outW, keyW);
        check(t, memcmp(outM, outW, sizeof(outM)) == 0, "cipher %d", i);
        // and the decryption subkeys undo it (IdeaInvertKey is unreached in the installer)
        WORD back[4];
        IdeaCipher(outM, back, invM);
        check(t, memcmp(back, in, sizeof(in)) == 0, "decrypt %d", i);
    }
    end(t);

    begin(t, "ShaTransform (random state and block)");
    for (int i = 0; i < 200000; i++) {
        SHACONTEXT mac;
        uint32_t win[5];
        uint8_t block[64];
        rndBytes(block, sizeof(block));
        for (int k = 0; k < 5; k++)
            mac.state[k] = win[k] = rnd32();
        memcpy(mac.buffer, block, sizeof(block));   // ShaProcess's swap is the identity here
        ShaTransform(&mac);
        win::t_ShaTransform(win, block);
        check(t, memcmp(mac.state, win, sizeof(win)) == 0, "case %d", i);
    }
    end(t);

    // The carry into count[1]: the Mac compiled the source's signed compare as "bytes * 8 is
    // negative" (Source/Crypt.cpp ShaProcess, 0x10002514); INSTALL.EXE compares the signed sum
    // with the old count (0x41556c: lea edx,[ecx+8*eax]; cmp edx,ecx; jge). They differ only when
    // count[0] crosses 0x7fffffff, i.e. after 2^31 bits through one context; EncodeData hashes one
    // block per 16 of its input into a fresh context.
    begin(t, "ShaProcess (counts, carry)");
    {
        static const uint32_t counts[] = {0, 0x200, 0x7ffffc00, 0x7ffffe00, 0x7fffffc0, 0xfffffe00, 0xffffffc0, 0x80000000};
        static const int sizes[] = {0, 1, 63, 64, 65, 128, 200, 256};
        uint8_t data[256];
        for (uint32_t c0 : counts)
            for (int bytes : sizes) {
                rndBytes(data, sizeof(data));
                SHACONTEXT mac;
                ShaInitContext(&mac);
                mac.count[0] = (int32_t)c0;
                mac.count[1] = 5;
                uint32_t winState[5];
                int32_t winCount[2] = {(int32_t)c0, 5};
                memcpy(winState, mac.state, sizeof(winState));
                ShaProcess(&mac, data, bytes);
                win::t_ShaProcess(winState, winCount, data, bytes);
                bool stateEqual = memcmp(mac.state, winState, sizeof(winState)) == 0 && mac.count[0] == winCount[0];
                bool carryEqual = mac.count[1] == winCount[1];
                int64_t sum = (int64_t)(int32_t)c0 + (int64_t)bytes * 8;
                bool signedOverflow = sum > INT32_MAX;
                if (stateEqual && !carryEqual && signedOverflow) {
                    t.cases++;
                    t.known++;
                    continue;
                }
                check(t, stateEqual && carryEqual, "count %08x bytes %d: mac count[1] %d, win %d", c0, bytes,
                      mac.count[1], winCount[1]);
            }
    }
    end(t, "carry at the signed overflow of count[0]: unreachable");
}

// =============================================================================================
// 2. CD key
// =============================================================================================

static const char kAlphabet[] = "246789BCDEFGHJKMNPRTVWXZ";

struct Verdict {
    bool valid;
    int title;
    int message;
};

// Windows: the dialog calls CheckName, then CheckCDKey (UserDlg.cpp CDKeyDlgProc). The ids map to
// the Mac's STR# 2199 indexes: 603 invalid name (title 4), 604 empty (5), 605 too long (6), 606 a
// quote (7); 600 invalid key (title 1), 602 length (3), 601 characters or checksum (2), 607 wrong
// product (the Mac reuses 2: CDKey.cpp's header).
static Verdict winVerdict(const char *name, const char *key) {
    win::g_msgBoxCount = 0;
    if (!win::CheckName(name, nullptr) || !win::CheckCDKey(key, nullptr)) {
        Verdict v = {false, -1, -1};
        if (win::g_msgBoxCount != 1)
            return v;
        if (win::g_lastTitleId == 603)
            v.title = 4;
        else if (win::g_lastTitleId == 600)
            v.title = 1;
        switch (win::g_lastTextId) {
        case 604: v.message = 5; break;
        case 605: v.message = 6; break;
        case 606: v.message = 7; break;
        case 602: v.message = 3; break;
        case 601: v.message = 2; break;
        case 607: v.message = 2; break;
        }
        return v;
    }
    Verdict v = {true, 0, 0};
    return v;
}

static Verdict macVerdict(const char *name, const char *key, int *arg) {
    int title = -1, message = -1;
    *arg = -1;
    Boolean ok = CheckNameAndCDKey(name, key, &title, &message, arg);
    Verdict v = {ok != 0, ok ? 0 : title, ok ? 0 : message};
    return v;
}

static unsigned s_validSeen;

static void compareKey(Tally &t, const char *name, const char *key) {
    int arg;
    Verdict m = macVerdict(name, key, &arg);
    Verdict w = winVerdict(name, key);
    bool equal = m.valid == w.valid && m.title == w.title && m.message == w.message && (m.valid || arg == 32);
    if (m.valid && w.valid)
        s_validSeen++;
    check(t, equal, "name \"%s\" key #%08x (len %u): mac %d/%d/%d arg %d, win %d/%d/%d", name, fnv(key),
          (unsigned)strlen(key), m.valid, m.title, m.message, arg, w.valid, w.title, w.message);
}

static void randomKey(char *key) {
    for (int i = 0; i < 16; i++) {
        char c = kAlphabet[rndBelow(24)];
        if (c >= 'A' && (rnd32() & 3) == 0)
            c = (char)(c - 'A' + 'a');
        key[i] = c;
    }
    key[16] = 0;
}

static void testCDKey() {
    printf("test 2: CD key (Source/CDKey.cpp against DiabInst Source/UserDlg.cpp)\n");
    Tally t;

    begin(t, "HexChar(-512..511)");
    for (int v = -512; v < 512; v++)
        check(t, HexChar(v) == win::t_HexChar(v), "%d", v);
    end(t);

    // Bytes 0x80-0xff go through the host's tolower on both sides (MSL's inline __lower_map on the
    // Mac, MSVC's on Windows): those 128 cases compare the code, not the two C libraries.
    begin(t, "HexValue(every char)");
    for (int c = -128; c < 128; c++)
        check(t, HexValue((char)c) == win::HexValue((char)c), "%d", c);
    end(t);

    begin(t, "KeyCharValue(every int byte and beyond)");
    for (int c = -1024; c < 1024; c++)
        check(t, KeyCharValue(c) == win::t_KeyCharValue(c), "%d", c);
    end(t);

    begin(t, "IsKeyAlphabet / DecodeKey");
    for (int i = 0; i < 200000; i++) {
        char key[17];
        randomKey(key);
        if (i & 1)
            key[rndBelow(16)] = (char)rnd32();
        if (!key[0])
            key[0] = 'B';
        check(t, (IsKeyAlphabet(key) != 0) == (win::t_IsKeyAlphabet(key) != 0), "#%08x", fnv(key));
        if (IsKeyAlphabet(key) && strlen(key) == 16) {
            char m[17], w[17];
            memcpy(m, key, 17);
            memcpy(w, key, 17);
            DWORD cm;
            uint32_t cw;
            DecodeKey(m, &cm);
            win::t_DecodeKey(w, &cw);
            check(t, memcmp(m, w, 17) == 0 && cm == cw, "decode #%08x", fnv(key));
        }
    }
    end(t);

    begin(t, "CheckNameAndCDKey: names");
    {
        char valid[17] = "";
        // any key will do here; the name is checked first on both sides
        for (int len = 0; len <= 40; len++) {
            char name[64];
            rndText(name, len);
            for (char *p = name; *p; p++)
                if (*p == '"')
                    *p = '\'';
            compareKey(t, name, valid);
            if (len) {
                name[rndBelow(len)] = '"';
                compareKey(t, name, valid);
            }
            rndText(name, len, 0x01, 0xff);
            compareKey(t, name, valid);
        }
        compareKey(t, "\"", valid);
        compareKey(t, "\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"", valid);
    }
    end(t);

    begin(t, "CheckNameAndCDKey: key lengths 0..24");
    for (int len = 0; len <= 24; len++)
        for (int i = 0; i < 200; i++) {
            char key[32];
            for (int k = 0; k < len; k++)
                key[k] = kAlphabet[rndBelow(24)];
            key[len] = 0;
            compareKey(t, "Owner", key);
        }
    end(t);

    // Random 16-character keys over the alphabet: about one in 32768 is valid (checksum 1/256,
    // product 6 or 7 of 256).
    static char validKeys[256][17];
    unsigned nValid = 0;
    begin(t, "CheckNameAndCDKey: random alphabet keys");
    s_validSeen = 0;
    for (int i = 0; i < 4000000; i++) {
        char key[17];
        randomKey(key);
        compareKey(t, "Owner Name", key);
        if (nValid < 256 && win::CheckCDKey(key, nullptr))
            memcpy(validKeys[nValid++], key, 17);
    }
    unsigned randomValid = s_validSeen;
    end(t);
    printf("    (%u of them valid on both sides; the keys are not shown)\n", randomValid);

    // Around each valid key: every byte value at every position (invalid characters, the other
    // case, other alphabet letters that break the checksum), and the key with one character added
    // or removed.
    begin(t, "CheckNameAndCDKey: mutations of valid keys");
    s_validSeen = 0;
    for (unsigned k = 0; k < nValid; k++) {
        compareKey(t, "Owner", validKeys[k]);
        for (int pos = 0; pos < 16; pos++)
            for (int c = 1; c < 256; c++) {
                char key[17];
                memcpy(key, validKeys[k], 17);
                key[pos] = (char)c;
                compareKey(t, "Owner", key);
            }
        char shorter[17], longer[18];
        memcpy(shorter, validKeys[k], 17);
        shorter[15] = 0;
        compareKey(t, "Owner", shorter);
        memcpy(longer, validKeys[k], 16);
        longer[16] = '2';
        longer[17] = 0;
        compareKey(t, "Owner", longer);
        // the name rules still apply to a valid key
        compareKey(t, "", validKeys[k]);
        compareKey(t, "a\"b", validKeys[k]);
        compareKey(t, "0123456789012345678901234567890", validKeys[k]);
        compareKey(t, "01234567890123456789012345678901", validKeys[k]);
    }
    end(t);
    printf("    (%u base keys, %u valid cases on both sides; the keys are not shown)\n", nValid, s_validSeen);
    if (!nValid) {
        printf("    FAIL: no valid key was found, the valid path is untested\n");
        s_failed = 1;
    }

    // Product codes: the Mac accepts what DecodeCDKey would call product 6 or 7. Every key whose
    // checksum holds, by product code, through DiabInst's DecodeCDKey.
    begin(t, "CheckNameAndCDKey: checksum-valid keys, any product");
    {
        unsigned perProduct[256] = {0};
        unsigned checksumValid = 0;
        for (int i = 0; i < 3000000 && checksumValid < 20000; i++) {
            char key[17];
            randomKey(key);
            uint32_t product, value;
            if (!win::DecodeCDKey(key, 0, &product, &value))
                continue;
            checksumValid++;
            perProduct[product & 0xff]++;
            compareKey(t, "Owner", key);
        }
        unsigned products = 0;
        for (unsigned p : perProduct)
            products += p != 0;
        printf("    (%u checksum-valid keys over %u product codes)\n", checksumValid, products);
    }
    end(t);
}

// =============================================================================================
// 3. MPQ hash and cipher
// =============================================================================================

static void testHash() {
    printf("test 3: MPQ hash and cipher (Mopaq/ENCRYPT.CPP against DiabInst Mopaq2000/Encrypt.cpp)\n");
    InitializeHashSource();
    win::InitializeHashSource();
    Tally t;

    static const char *names[] = {"(hash table)", "(block table)", "(listfile)", "(signature)",
                                  "data\\global\\sfx\\cursor\\wavindx.wav", "data\\global\\sfx\\cursor\\curindx.wav",
                                  "wavindx.wav", "curindx.wav", "DF.Diablo II", "RF.Diablo II", "", "a", "A"};
    begin(t, "Hash: names x 5 hash types");
    for (const char *n : names)
        for (int type = 0; type < 5; type++)
            check(t, Hash(n, type) == win::Hash(n, type), "\"%s\" %d", n, type);
    for (int type = 0; type < 5; type++)
        check(t, Hash(nullptr, type) == win::Hash(nullptr, type), "NULL %d", type);
    for (int c = 1; c < 128; c++) {
        char s[2] = {(char)c, 0};
        for (int type = 0; type < 5; type++)
            check(t, Hash(s, type) == win::Hash(s, type), "char %d type %d", c, type);
    }
    for (int i = 0; i < 300000; i++) {
        char s[80];
        rndText(s, rndBelow(79));
        int type = i % 5;
        check(t, Hash(s, type) == win::Hash(s, type), "\"%s\" %d", s, type);
    }
    end(t);

    // Bytes above 0x7f index before the hash type's row (signed char) on both sides; the
    // upper-casing of those bytes is the host's toupper here, so this compares the indexing.
    begin(t, "Hash: names with bytes 0x80-0xff (types 1-4)");
    for (int i = 0; i < 100000; i++) {
        char s[40];
        rndText(s, 1 + rndBelow(38), 0x01, 0xff);
        int type = 1 + i % 4;
        check(t, Hash(s, type) == win::Hash(s, type), "case %d", i);
    }
    end(t);

    begin(t, "Encrypt/Decrypt: bytes 0..2048, random keys");
    {
        uint8_t plain[2052], m[2052], w[2052];
        for (uint32_t bytes = 0; bytes <= 2048; bytes++) {
            for (int rep = 0; rep < 4; rep++) {
                uint32_t key = rnd32();
                rndBytes(plain, sizeof(plain));
                memcpy(m, plain, sizeof(m));
                memcpy(w, plain, sizeof(w));
                Encrypt((unsigned *)m, bytes, key);
                win::Encrypt((unsigned *)w, bytes, key);
                check(t, memcmp(m, w, sizeof(m)) == 0, "encrypt %u bytes key %08x", bytes, key);
                Decrypt((unsigned *)m, bytes, key);
                win::Decrypt((unsigned *)w, bytes, key);
                check(t, memcmp(m, plain, sizeof(m)) == 0 && memcmp(w, plain, sizeof(w)) == 0,
                      "round trip %u bytes key %08x", bytes, key);
                // and the other direction: Decrypt of random data agrees
                memcpy(m, plain, sizeof(m));
                memcpy(w, plain, sizeof(w));
                Decrypt((unsigned *)m, bytes, key);
                win::Decrypt((unsigned *)w, bytes, key);
                check(t, memcmp(m, w, sizeof(m)) == 0, "decrypt %u bytes key %08x", bytes, key);
            }
        }
    }
    end(t);

    // Compress (file flag 0x100): one call only. Bug kept in the Mac copy: its work buffer is
    // freed on every return but allocated once, so a second call double-frees.
    begin(t, "Compress (flag 0x100), one sector");
    {
        uint8_t src[4096], m[4096], w[4096];
        for (size_t i = 0; i < sizeof(src); i++)
            src[i] = (uint8_t)("installer text "[i % 15] + (i / 512));
        memset(m, 0, sizeof(m));
        memset(w, 0, sizeof(w));
        unsigned nm = Compress(m, src, sizeof(src));
        unsigned nw = win::Compress(w, src, sizeof(src));
        check(t, nm == nw && memcmp(m, w, sizeof(m)) == 0, "sizes %u/%u", nm, nw);
        check(t, nm < sizeof(src), "did not compress (%u)", nm);
        uint8_t back[4096];
        uint32_t nb = ShimExplode(m, nm, back, sizeof(back));
        check(t, nb == sizeof(src) && memcmp(back, src, sizeof(src)) == 0, "explode gives %u bytes", nb);
    }
    end(t);
}

// =============================================================================================
// lcg, encode, pkware
// =============================================================================================

static void printLcg() {
    printf("mul %u add %u shift %u mask %u init %u\n", kShimVcRandMul, kShimVcRandAdd, kShimVcRandShift, kShimVcRandMask,
           kShimVcRandInit);
    static const unsigned seeds[] = {0, 1, 0x4fa7, 0x150b, 0xffffffffu};
    for (unsigned seed : seeds) {
        vc_srand(seed);
        printf("seed %u:", seed);
        for (int i = 0; i < 8; i++)
            printf(" %d", vc_rand());
        printf("\n");
    }
}

static int encodeToFile(const char *password, const char *text, const char *path) {
    char pw[20];
    if (!strcmp(password, "-")) {
        RandomString(pw, sizeof(pw));
        password = pw;
    }
    uint32_t size = (uint32_t)strlen(text) + 1;
    uint32_t encoded = EncodedSize(size);
    uint8_t *buffer = (uint8_t *)calloc(1, encoded);
    memcpy(buffer, text, size);
    EncodeData(buffer, size, encoded, password);
    FILE *f = fopen(path, "wb");
    if (!f || fwrite(buffer, 1, encoded, f) != encoded) {
        fprintf(stderr, "cannot write %s\n", path);
        return 1;
    }
    fclose(f);
    free(buffer);
    return 0;
}

static void testPkware() {
    printf("pkware: the shim's DCL implode/explode (Source/Storm/3rdparty/PKWARE)\n");
    Tally t;
    begin(t, "implode -> explode round trips");
    static uint8_t in[8192], packed[16384], out[8192];
    for (int i = 0; i < 3000; i++) {
        uint32_t n = 1 + rndBelow(sizeof(in));
        int kind = i % 3;
        for (uint32_t k = 0; k < n; k++)
            in[k] = kind == 0 ? (uint8_t)rnd32() : kind == 1 ? (uint8_t)("abcab"[rndBelow(5)]) : (uint8_t)(k / 7);
        uint32_t dsize = 0x400u << (i % 3);
        uint32_t type = (i / 3) & 1;
        uint32_t np = ShimImplode(in, n, packed, sizeof(packed), type, dsize);
        uint32_t no = ShimExplode(packed, np, out, sizeof(out));
        check(t, no == n && memcmp(in, out, n) == 0, "case %d: %u -> %u -> %u", i, n, np, no);
    }
    end(t);
}

int main(int argc, char **argv) {
    const char *seed = getenv("STARINSTALLER_SEED");
    if (seed)
        s_rng = strtoull(seed, nullptr, 0);
    setvbuf(stdout, nullptr, _IOLBF, 0);
    if (argc < 2) {
        fprintf(stderr, "usage: native_test crypt|cdkey|hash|pkware|lcg|encode <password|-> <text> <out>\n");
        return 2;
    }
    if (!strcmp(argv[1], "crypt"))
        testCrypt();
    else if (!strcmp(argv[1], "cdkey"))
        testCDKey();
    else if (!strcmp(argv[1], "hash"))
        testHash();
    else if (!strcmp(argv[1], "pkware"))
        testPkware();
    else if (!strcmp(argv[1], "lcg"))
        printLcg();
    else if (!strcmp(argv[1], "encode") && argc == 5)
        return encodeToFile(argv[2], argv[3], argv[4]);
    else if (int r = realDataMain(argc, argv); r >= 0)
        return r;
    else {
        fprintf(stderr, "unknown command %s\n", argv[1]);
        return 2;
    }
    if (s_failed)
        printf("FAIL\n");
    return s_failed;
}
