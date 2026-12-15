// The CD key token transform that the CD key sender (CDKey.cpp) calls: the nibble
// and bit accessors, the base-5 expansion, the bit permutation and the S-box
// shuffle. Its own object in Game.exe (00522500..00522baf), between the SRP logon
// senders and grid's copy of time(); the Mac build keeps it in a file of its own,
// after BNNews.

#include "Source/Bnclient/net_sid.h"
#include "Source/Bnclient/Bnclient.globals.h"
#include "Source/D2Headers/d2_platform.h"

#define DEFAULT_SECURITY_COOKIE 0xBB40E64E

namespace Bnclient { namespace _net_sid {

// Nibble nNibbleIndex of a 128-bit big-endian word array; expanded inline in
// SubstitutionBoxShuffle, the out-of-line copies below call the same twins.
static inline uint32_t NET_SID_CLIENT_GetCDKeyNibbleInline(uint32_t * pCdKeyData, uint32_t nNibbleIndex) {
    int nShift = (nNibbleIndex & 7) * 4;
    uint32_t nWordIndex = 3 - (nNibbleIndex >> 3);
    return (pCdKeyData[nWordIndex] & (0xf << nShift)) >> nShift;
}

D2_INLINE void __fastcall SetCDKeyNibble(uint32_t * pCdKeyData, uint32_t nNibbleIndex, uint8_t nNibbleValue) {
    int nShift = (nNibbleIndex & 7) * 4;
    uint32_t nWordIndex = 3 - (nNibbleIndex >> 3);
    pCdKeyData[nWordIndex] = (pCdKeyData[nWordIndex] & ~(0xf << nShift)) | ((nNibbleValue & 0xf) << nShift);
}

uint32_t __fastcall ExtractCDKeyNibble(uint32_t * pCdKeyData, uint32_t nNibbleIndex) {
    return NET_SID_CLIENT_GetCDKeyNibbleInline(pCdKeyData, nNibbleIndex);
}

// Bit nBitIndex of a 128-bit big-endian word array (word 3 holds bits 0..31). The original expands
// both accessors inline in PermuteBitsLFSR and keeps the out-of-line copies below.
static inline uint32_t NET_SID_CLIENT_GetCDKeyBitInline(uint32_t * pBits, uint32_t nBitIndex) {
    uint32_t nShift = nBitIndex & 0x1f;
    return (pBits[3 - (nBitIndex >> 5)] & (1 << nShift)) >> nShift;
}

D2_INLINE void __fastcall SetCDKeyBit(uint32_t * pCdKeyData, uint32_t nBitIndex, uint8_t nBitValue) {
    uint32_t nShift = nBitIndex & 0x1f;
    uint32_t nWordIndex = 3 - (nBitIndex >> 5);
    pCdKeyData[nWordIndex] = (nBitValue & 1) << nShift | ~(1 << nShift) & pCdKeyData[nWordIndex];
}

int __fastcall GetCDKeyBit(uint32_t * pBits, int nBitIndex) {
    return NET_SID_CLIENT_GetCDKeyBitInline(pBits, nBitIndex);
}

uint32_t __fastcall BigNumMultiplyAccumulate(int32_t nWords, uint32_t multiplier, uint32_t * pSrc, uint32_t * pDst, uint32_t carryIn)
{
    uint32_t nRemaining = nWords;
    pSrc += nRemaining;
    pDst += nRemaining;
    while (nRemaining-- > 0) {
      uint64_t product = (uint64_t)*--pSrc * multiplier + carryIn;
      *--pDst = (uint32_t)product;
      carryIn = (uint32_t)(product >> 32);
    }

    return carryIn;
}

void __fastcall ExpandCdKeyToBase5(char * pCdKeyString, uint8_t * pOutBase5) {
    // Static local variables (originally global data)
    static uint8_t g_CdKeyCharToDigitTable[256] = {
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    '\x00',
    0xff,
    '\x01',
    0xff,
    '\x02',
    '\x03',
    '\x04',
    '\x05',
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    '\x06',
    '\x07',
    '\x08',
    '\x09',
    '\x0a',
    '\x0b',
    '\x0c',
    0xff,
    '\x0d',
    '\x0e',
    0xff,
    '\x0f',
    '\x10',
    0xff,
    '\x11',
    0xff,
    '\x12',
    0xff,
    '\x13',
    0xff,
    '\x14',
    '\x15',
    '\x16',
    '\x17',
    '\x18',
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    '\x06',
    '\x07',
    '\x08',
    '\x09',
    '\x0a',
    '\x0b',
    '\x0c',
    0xff,
    '\x0d',
    '\x0e',
    0xff,
    '\x0f',
    '\x10',
    0xff,
    '\x11',
    0xff,
    '\x12',
    0xff,
    '\x13',
    0xff,
    '\x14',
    '\x15',
    '\x16',
    '\x17',
    '\x18',
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff
}; D2_STATIC_GUARD(g_CdKeyCharToDigitTable, "Bnclient::_net_sid::ExpandCdKeyToBase5::g_CdKeyCharToDigitTable");

    uint32_t nextInIdx;
    uint8_t digitValue;
    uint32_t outIdx2 = 0x21;
    uint32_t inIdx = 0;
    do {
      uint32_t outIdx1;
      outIdx1 = (outIdx2 + 0x7b5) % 0x34;
      outIdx2 = (outIdx1 + 0x7b5) % 0x34;
      digitValue = g_CdKeyCharToDigitTable[(uint8_t)pCdKeyString[inIdx]];
      pOutBase5[outIdx1] = digitValue / 5;
      nextInIdx = inIdx + 1;
      pOutBase5[outIdx2] = digitValue % 5;
      inIdx = nextInIdx;
    } while (nextInIdx < 0x1a);
}

static void __fastcall PermuteBitsLFSR(uint32_t * pToken) {
    uint32_t aTokenCopy[4];
    aTokenCopy[0] = pToken[0];
    aTokenCopy[1] = pToken[1];
    aTokenCopy[2] = pToken[2];
    aTokenCopy[3] = pToken[3];
    uint32_t nSrcBit = 0;
    for (uint32_t nDstBit = 0; nDstBit < 120; nDstBit++) {
      SetCDKeyBit(pToken, nDstBit, (uint8_t)NET_SID_CLIENT_GetCDKeyBitInline(aTokenCopy, nSrcBit));
      nSrcBit += 11;
      if (nSrcBit >= 120) {
        nSrcBit -= 120;
        if ((int)nSrcBit < 0) {
          nSrcBit += 11;
        }
      }
    }
}

void __stdcall SubstitutionBoxShuffle(uint32_t * pToken) {
    // The box is 30 rows of 16 entries, one row per nibble position.
    for (int nNibble = 29; nNibble >= 0; nNibble--) {
      uint8_t nValue = (uint8_t)NET_SID_CLIENT_GetCDKeyNibbleInline(pToken, nNibble);
      for (int nOther = 29; nOther > nNibble; nOther--) {
        nValue = gaNetSidSubstitutionBox[nNibble * 16 + ((uint8_t)NET_SID_CLIENT_GetCDKeyNibbleInline(pToken, nOther) ^ gaNetSidSubstitutionBox[nNibble * 16 + nValue])];
      }

      for (int nOther = nNibble - 1; nOther >= 0; nOther--) {
        nValue = gaNetSidSubstitutionBox[nNibble * 16 + ((uint8_t)NET_SID_CLIENT_GetCDKeyNibbleInline(pToken, nOther) ^ gaNetSidSubstitutionBox[nNibble * 16 + nValue])];
      }

      SetCDKeyNibble(pToken, nNibble, gaNetSidSubstitutionBox[nNibble * 16 + nValue]);
    }
}

// 1.14d mac: 0005cc8d
void __fastcall TransformCdKeyToken(char * nCdKeyValue, uint32_t * pOutPublic, uint32_t * pOutProduct, uint16_t * pOutHash) {
    uint8_t abBase5Digits[52];
    if (nCdKeyValue && pOutHash) {
      ExpandCdKeyToBase5(nCdKeyValue, abBase5Digits);
      uint32_t aBigNum[4] = {0};
      for (int i = 0x34; i > 0; i--) {
        BigNumMultiplyAccumulate(4, 5, aBigNum, aBigNum, (uint32_t)abBase5Digits[i - 1]);
      }

      SubstitutionBoxShuffle(aBigNum);
      PermuteBitsLFSR(aBigNum);
      *pOutPublic = aBigNum[0] >> 10;
      *pOutProduct = (aBigNum[0] & 0x3ff) << 0x10 | aBigNum[1] >> 0x10;
      *pOutHash = (short int)aBigNum[1];
      *(uint32_t*)(pOutHash + 1) = aBigNum[2];
      *(uint32_t*)(pOutHash + 3) = aBigNum[3];
    }
}

}} // namespace Bnclient::_net_sid
