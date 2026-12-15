// The CD-key hash's SHA-0 contexts: 00523ac0..005242b0 in 1.14d, after grid.cpp's last function
// (SHA1Init and sSHA0Update are the uncalled copies of the two inline helpers),
// and on the Mac a unit apart from both grid.cpp and the IDEA cipher (XSHA1_*, 0005bdb9..), in the
// other order. The callers in grid.cpp do not see these bodies: the original keeps the copied
// block in DecodeCDKeyHash across GetSHAState, which VC8 forwards when the callee is in its TU.

#include "Source/Bnclient/net_sid.h"
#include "Source/Bnclient/BnDownload.h"
#include "Source/Bnclient/BnMessQueue.h"
#include "Source/Bnclient/BnSend.h"
#include "Source/Bnclient/BnclientRoot.h"
#include "Source/Bnclient/Bnet.h"
#include "Source/Bnclient/Debug.h"
#include "Source/Bnclient/SRP/SRP.h"
#include "Source/D2Lang/D2Lang.h"
#include "Source/Fog/Fog.h"
#include "Source/globals/globals.h"
#include "Source/Bnclient/Bnclient.globals.h"
#include "Source/D2Headers/d2_platform.h"
#include "Source/Bnclient/net_sid.data.h"

#define DEFAULT_SECURITY_COOKIE 0xBB40E64E

static D2BnSha1ContextStrc g_SHA1Contexts[3] = {0}; D2_STATIC_GUARD(g_SHA1Contexts, "g_SHA1Contexts");

namespace Bnclient { namespace _net_sid {

// Sets a context's state to the SHA initial values and clears its bit count.
static inline void __stdcall SHA1Init(uint32_t * pSha1Context) {
    *pSha1Context = 0x67452301;
    pSha1Context[1] = 0xefcdab89;
    pSha1Context[2] = 0x98badcfe;
    pSha1Context[3] = 0x10325476;
    pSha1Context[4] = 0xc3d2e1f0;
    pSha1Context[5] = 0;
    pSha1Context[6] = 0;
}

// SHA-0 block transform (plain XOR schedule, no rotate). Every state rotate is SHL|SAR on a signed word, so for negative words it differs from both SHA-0 and SHA-1.
// Name per redivivus issue #36 (asm-verified hash variant, 00523ba0..00523be3).
void __stdcall TransformHash(uint32_t * pShaCtx) {
    int W[80];
    int i;
    int a, b, c, d, e, t;
    for (i = 0; i < 16; i++)
        W[i] = pShaCtx[7 + i];
    for (i = 16; i < (int)_countof(W); i++)
        W[i] = W[i - 3] ^ W[i - 8] ^ W[i - 14] ^ W[i - 16];
    a = pShaCtx[0];
    b = pShaCtx[1];
    c = pShaCtx[2];
    d = pShaCtx[3];
    e = pShaCtx[4];
    for (i = 0; i < 20; i++) {
        t = ((a << 5) | (a >> 27)) + ((b & c) | (~b & d)) + e + W[i] + 0x5A827999;
        e = d;
        d = c;
        c = (b << 30) | (b >> 2);
        b = a;
        a = t;
    }
    for (i = 20; i < 40; i++) {
        t = ((a << 5) | (a >> 27)) + (b ^ c ^ d) + e + W[i] + 0x6ED9EBA1;
        e = d;
        d = c;
        c = (b << 30) | (b >> 2);
        b = a;
        a = t;
    }
    for (i = 40; i < 60; i++) {
        t = ((a << 5) | (a >> 27)) + ((b & c) | (b & d) | (c & d)) + e + W[i] + 0x8F1BBCDC;
        e = d;
        d = c;
        c = (b << 30) | (b >> 2);
        b = a;
        a = t;
    }
    for (i = 60; i < (int)_countof(W); i++) {
        t = ((a << 5) | (a >> 27)) + (b ^ c ^ d) + e + W[i] + 0xCA62C1D6;
        e = d;
        d = c;
        c = (b << 30) | (b >> 2);
        b = a;
        a = t;
    }
    pShaCtx[0] += a;
    pShaCtx[1] += b;
    pShaCtx[2] += c;
    pShaCtx[3] += d;
    pShaCtx[4] += e;
}

// 1.14d mac: 0005bdb9
// SHA-0 update: adds to the bit count with signed carry, copies each 64-byte block to ctx+0x1c and calls TransformHash.
// Name per redivivus issue #36 (asm-verified hash variant).
static inline void __stdcall sSHA0Update(uint32_t * pnData, uint32_t nLength, uint32_t * pnContext) {
    uint32_t nBlocksRemaining;
    uint32_t nNewBitLen = pnContext[5] + nLength * 8;
    if ((int)nNewBitLen < (int)pnContext[5]) {
      pnContext[6]++;
    }

    pnContext[6] += (int)nLength >> 0x1d;
    pnContext[5] = nNewBitLen;
    if ((int)nLength < 0x40) {
      return;
    }

    nBlocksRemaining = nLength >> 6;
    do {
      memcpy(pnContext + 7, pnData, 0x40);
      TransformHash(pnContext);
      pnData += 0x10;
      nBlocksRemaining--;
    } while (nBlocksRemaining);
}

void __stdcall ShaDestroy() {
    memset(g_SHA1Contexts, 0, sizeof(g_SHA1Contexts));
}

// 1.14d mac: 0005bde0
void __fastcall ShaGetLastHash(int32_t nCtxIndex, uint32_t * pdwStateOut) {
    if (!pdwStateOut) {
      return;
    }

    pdwStateOut[0] = g_SHA1Contexts[nCtxIndex].aState[0];
    pdwStateOut[1] = g_SHA1Contexts[nCtxIndex].aState[1];
    pdwStateOut[2] = g_SHA1Contexts[nCtxIndex].aState[2];
    pdwStateOut[3] = g_SHA1Contexts[nCtxIndex].aState[3];
    pdwStateOut[4] = g_SHA1Contexts[nCtxIndex].aState[4];
}

// 1.14d mac: 0005be0f
void __fastcall ShaHash(int32_t nCtxIndex, uint32_t * pdwBlock, uint32_t * pdwOutHash) {
    sSHA0Update(pdwBlock, 0x40, g_SHA1Contexts[nCtxIndex].aState);
    if (!pdwOutHash) {
      return;
    }

    for (int i = 0; i < (int)_countof(g_SHA1Contexts[nCtxIndex].aState); i++) {
      pdwOutHash[i] = g_SHA1Contexts[nCtxIndex].aState[i];
    }
}

// 1.14d mac: 0005c217
void __fastcall ShaInitialize(int32_t nCtxIndex) {
    SHA1Init(g_SHA1Contexts[nCtxIndex].aState);
}

}} // namespace Bnclient::_net_sid
