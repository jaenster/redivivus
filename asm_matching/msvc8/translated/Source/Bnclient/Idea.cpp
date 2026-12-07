// The IDEA cipher of the CD-key file: 005242c0..00524780 in 1.14d, after the SHA-0 unit, and on the
// Mac a unit of its own (IDEA_*, 0005b525..0005b945) apart from grid.cpp.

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

namespace Bnclient { namespace _net_sid {

// The out-of-line copy; unreferenced in 1.14d.
D2_INLINE uint32_t __fastcall NET_SID_CLIENT_IDEAMul(uint32_t nA, uint32_t nB) {
    if (nA) {
      if (nB) {
        const uint32_t nProduct = nA * nB;
        nB = nProduct & 0xffff;
        nA = nProduct >> 16;
        return nB - nA + (nB < nA);
      }

      return 1 - nA;
    }

    return 1 - nB;
}

// 1.14d mac: 0005b525
uint32_t __fastcall NET_SID_CLIENT_IDEAMultInverse(uint32_t x) {
    uint32_t t0, t1, q, y;
    if (x <= 1) {
      return x;
    }

    t1 = 0x10001 / x;
    y = 0x10001 % x;
    if (y == 1) {
      return (1 - t1) & 0xffff;
    }

    t0 = 1;
    do {
      q = x / y;
      x = x % y;
      t0 += q * t1;
      if (x == 1) {
        return t0;
      }

      q = y / x;
      y = y % x;
      t1 += q * t0;
    } while (y != 1);

    return (1 - t1) & 0xffff;
}

void __fastcall NET_SID_CLIENT_IDEAExpandKey(uint16_t * pUserKey, uint16_t * pExpandedSubkeys) {
    *pExpandedSubkeys = *pUserKey;
    pExpandedSubkeys[1] = pUserKey[1];
    pExpandedSubkeys[2] = pUserKey[2];
    pExpandedSubkeys[3] = pUserKey[3];
    pExpandedSubkeys[4] = pUserKey[4];
    pExpandedSubkeys[5] = pUserKey[5];
    pExpandedSubkeys[6] = pUserKey[6];
    pExpandedSubkeys[7] = pUserKey[7];
    uint32_t i = 0;
    int nRemaining = 0x2c;
    do {
      i++;
      pExpandedSubkeys[i + 7] = pExpandedSubkeys[i + 1 & 7] >> 7 | pExpandedSubkeys[i & 7] << 9;
      pExpandedSubkeys += i & 8;
      i &= 7;
    } while (--nRemaining);
}

// 1.14d mac: 0005b5ec
void __fastcall NET_SID_CLIENT_IDEAInvertKey(uint16_t * pEncryptKey, uint16_t * pDecryptKey) {
    uint32_t t1, t2, t3;
    uint16_t aTemp[52];
    uint16_t* p = aTemp + 52;
    t1 = NET_SID_CLIENT_IDEAMultInverse(*pEncryptKey++);
    t2 = -*pEncryptKey++;
    t3 = -*pEncryptKey++;
    *--p = NET_SID_CLIENT_IDEAMultInverse(*pEncryptKey++);
    *--p = t3;
    *--p = t2;
    *--p = t1;
    for (int i = 1; i < 8; i++) {
      t1 = *pEncryptKey++;
      *--p = *pEncryptKey++;
      *--p = t1;
      t1 = NET_SID_CLIENT_IDEAMultInverse(*pEncryptKey++);
      t2 = -*pEncryptKey++;
      t3 = -*pEncryptKey++;
      *--p = NET_SID_CLIENT_IDEAMultInverse(*pEncryptKey++);
      *--p = t2;
      *--p = t3;
      *--p = t1;
    }

    t1 = *pEncryptKey++;
    *--p = *pEncryptKey++;
    *--p = t1;
    t1 = NET_SID_CLIENT_IDEAMultInverse(*pEncryptKey++);
    t2 = -*pEncryptKey++;
    t3 = -*pEncryptKey++;
    *--p = NET_SID_CLIENT_IDEAMultInverse(*pEncryptKey++);
    *--p = t3;
    *--p = t2;
    *--p = t1;
    p = aTemp;
    for (int i = 0; i < 52; i++) {
      *pDecryptKey++ = *p;
      *p++ = 0;
    }
}

// 1.14d mac: 0005b707
void __fastcall NET_SID_CLIENT_IDEACrypt(uint16_t * pPlaintext, short * pCiphertext, uint16_t * pSubkeys) {
    uint32_t x1 = *pPlaintext++;
    uint32_t x2 = *pPlaintext++;
    uint32_t x3 = *pPlaintext++;
    uint32_t x4 = *pPlaintext;
    uint32_t t1;
    uint32_t t2;
    int nRounds = 8;
    do {
      x1 = NET_SID_CLIENT_IDEAMul(x1 & 0xffff, *pSubkeys++);
      x2 += *pSubkeys++;
      x3 += *pSubkeys++;
      x4 = NET_SID_CLIENT_IDEAMul(x4 & 0xffff, *pSubkeys++);
      t2 = x1 ^ x3;
      t2 = NET_SID_CLIENT_IDEAMul(t2 & 0xffff, *pSubkeys++);
      t1 = t2 + (x2 ^ x4);
      t1 = NET_SID_CLIENT_IDEAMul(t1 & 0xffff, *pSubkeys++);
      t2 = t1 + t2;
      x1 ^= t1;
      x4 ^= t2;
      t2 ^= x2;
      x2 = x3 ^ t1;
      x3 = t2;
    } while (--nRounds);

    x1 = NET_SID_CLIENT_IDEAMul(x1 & 0xffff, *pSubkeys++);
    *pCiphertext++ = x1;
    *pCiphertext++ = x3 + *pSubkeys++;
    *pCiphertext++ = x2 + *pSubkeys++;
    x4 = NET_SID_CLIENT_IDEAMul(x4 & 0xffff, *pSubkeys);
    *pCiphertext = x4;
}

// 1.14d mac: 0005b8ec
void __stdcall NET_SID_CLIENT_ClearIDEAContexts() {
    memset(g_IDEAKeySchedules, 0, sizeof(g_IDEAKeySchedules));
}

}} // namespace Bnclient::_net_sid

namespace Bnclient {

// IDEA cipher encrypt/decrypt dispatch: selects the key schedule at index nKeyScheduleIdx from g_IDEAKeySchedules (stride 0x68) and calls NET_SID_CLIENT_IDEACrypt on pPlaintext→pCiphertext. Used for SID/BNCS session encryption.
// 1.14d mac: 0005b913
void __fastcall NET_SID_CLIENT_IDEAEncryptDecrypt(int32_t nKeyScheduleIdx, uint16_t * pPlaintext, short * pCiphertext) {
    _net_sid::NET_SID_CLIENT_IDEACrypt(pPlaintext, pCiphertext, (uint16_t*)(g_IDEAKeySchedules + nKeyScheduleIdx * 0x68));
}

// Initializes an IDEA key schedule from a 128-bit key (4 dwords at pdwKeyMaterial) into slot nKeyScheduleIdx of g_IDEAKeySchedules. bEncryptMode!=0: expand key directly (encrypt schedule); ==0: expand then invert (decrypt schedule). Stack-cookie guarded.
// 1.14d mac: 0005b945
void __fastcall NET_SID_CLIENT_SetupIDEAKey(int32_t nKeyScheduleIdx, int32_t bEncryptMode, uint32_t * pdwKeyMaterial) {
    uint16_t aKeyScheduleBuf[52];
    uint16_t aUserKey[8];
    *(uint32_t*)(char*)&aUserKey = *pdwKeyMaterial;
    *(uint32_t*)((char*)&aUserKey + 4) = pdwKeyMaterial[1];
    *(uint32_t*)((char*)&aUserKey + 8) = pdwKeyMaterial[2];
    *(uint32_t*)((char*)&aUserKey + 12) = pdwKeyMaterial[3];
    if (bEncryptMode) {
      _net_sid::NET_SID_CLIENT_IDEAExpandKey(aUserKey, (uint16_t*)(g_IDEAKeySchedules + nKeyScheduleIdx * 0x68));
      return;
    }

    _net_sid::NET_SID_CLIENT_IDEAExpandKey(aUserKey, aKeyScheduleBuf);
    _net_sid::NET_SID_CLIENT_IDEAInvertKey(aKeyScheduleBuf, (uint16_t*)(g_IDEAKeySchedules + nKeyScheduleIdx * 0x68));
}

} // namespace Bnclient
