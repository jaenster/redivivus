// The CD key half of the Battle.net sender: decoding a key, hashing it for
// SID_AUTH_CHECK (0x42), and the raw, string and file-time requests. Its own
// object in Game.exe (0051dc70..0051e431), with its own copy of time().

#include "Source/Bnclient/BnSend.h"
#include "Source/Bnclient/BnDownload.h"
#include "Source/Bnclient/BnMessQueue.h"
#include "Source/Bnclient/Debug.h"
#include "Source/Fog/Fog.h"
#include "Source/globals/globals.h"
#include "Source/Bnclient/Bnclient.globals.h"
#include "Source/D2Headers/d2_platform.h"
#include "Source/Bnclient/BnSend.data.h"
#include "Source/Bnclient/net_sid.data.h"

#define DEFAULT_SECURITY_COOKIE 0xBB40E64E

namespace Bnclient { namespace BnSend {

// Hashes CD key data using Storm SBig (SHA-1-like) algorithm. Used for both 16-char and 26-char CD keys. Produces 20-byte hash output.
void __fastcall HashCDKeyData(void * pOutHash, void * pTokenData, uint32_t nDataLength) {
    D2Sha1ContextStrc aSHA1Ctx;
    Storm::Source::SSignature::Sha1Init(&aSHA1Ctx);
    vc8_thiscall(Storm::Source::SSignature::Sha1Append)(&aSHA1Ctx, (uint8_t*)pTokenData, nDataLength);
    vc8_thiscall(Storm::Source::SSignature::Sha1Finalize)(&aSHA1Ctx, (uint8_t*)pOutHash);
}

// 0051dcd0 is the out-of-line copy, with no callers; DecodeCDKeyString expands it.
static inline void __stdcall sNewsTransformCDKeyCharacter(int nKeyIndex, uint32_t * pValue, uint8_t * pOutChar) {
    int nUpperChar = toupper((int)(char)*pOutChar);
    uint8_t bUpperChar = (uint8_t)nUpperChar;
    *pOutChar = bUpperChar;
    if ((char)bUpperChar <= '7') {
      *pOutChar = (uint8_t)*pValue & 7 ^ bUpperChar;
      *pValue >>= 3;
      return;
    }
    if ((char)bUpperChar >= 'A') {
      return;
    }

    *pOutChar = nKeyIndex & 1 ^ bUpperChar;
}

// Returns the upper-case hex digit for the low nibble of nValue.
// 0051dd10 is the out-of-line copy, with no callers; sCalcCDKeyChecksum expands it twice.
static inline int32_t NibbleToHexDigit(uint32_t nValue) {
    const uint32_t nNibble = nValue & 0xf;
    if (nNibble >= 10) {
      return nNibble + 'A' - 10;
    }

    return nNibble + '0';
}

// 0051dd20 is the out-of-line copy, with no callers; DecodeCDKeyString expands it.
static inline int32_t __stdcall HexDigitToNibble(char cHexDigit) {
    int nLower = tolower((int)cHexDigit);
    char cLower = (char)nLower;
    if (cLower >= 'a') {
      return cLower - 0x57;
    }

    return cLower - 0x30;
}

// The value of a CD-key character, -1 for a character a key cannot hold.
// 0051dd40 is the out-of-line copy, with no callers; sCalcCDKeyChecksum expands it.
static inline int FindCDKeyChar(uint8_t chKey) {
    // Static local variables (originally global data)
    static uint8_t gaCDKeyCharLookup[256] = {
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
    0x0,
    0xff,
    0x1,
    0xff,
    0x2,
    0x3,
    0x4,
    0x5,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0x6,
    0x7,
    0x8,
    0x9,
    0xa,
    0xb,
    0xc,
    0xff,
    0xd,
    0xe,
    0xff,
    0xf,
    0x10,
    0xff,
    0x11,
    0xff,
    0x12,
    0xff,
    0x13,
    0xff,
    0x14,
    0x15,
    0x16,
    0xff,
    0x17,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0x6,
    0x7,
    0x8,
    0x9,
    0xa,
    0xb,
    0xc,
    0xff,
    0xd,
    0xe,
    0xff,
    0xf,
    0x10,
    0xff,
    0x11,
    0xff,
    0x12,
    0xff,
    0x13,
    0xff,
    0x14,
    0x15,
    0x16,
    0xff,
    0x17,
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
}; D2_STATIC_GUARD(gaCDKeyCharLookup, "Bnclient::BnSend::FindCDKeyChar::gaCDKeyCharLookup");

    return (char)gaCDKeyCharLookup[chKey];
}

// Calculates checksum byte for CD key validation. Uses lookup table at 0x006df238. Iterates through 8 pairs of hex characters, accumulating checksum as bit flags.
static void sCalcCDKeyChecksum(char * szCDKey, uint32_t * pOutChecksum) {
    uint32_t nBitFlag = 1;
    *pOutChecksum = 0;
    uint8_t* pKeyPair = (uint8_t*)(szCDKey + 1);
    int nPairCount = 8;
    do {
      uint32_t nByteVal = FindCDKeyChar(pKeyPair[-1]) * 0x18 + FindCDKeyChar(*pKeyPair);
      if (nByteVal >= 0x100) {
        nByteVal -= 0x100;
        *pOutChecksum |= nBitFlag;
      }

      pKeyPair[-1] = NibbleToHexDigit(nByteVal >> 4);
      *pKeyPair = NibbleToHexDigit(nByteVal);
      pKeyPair += 2;
      nBitFlag *= 2;
    } while (--nPairCount);
}

// Decodes 16-character CD key string into three components (Product: 3 hex digits, Public: 7 hex digits, Private: 9 hex digits). Validates checksum and performs character shuffling/XOR transformations. Returns 1 on success, 0 on failure.
// 1.14d mac: 00055e50
int __fastcall DecodeCDKeyString(uint32_t * pOutProduct, uint32_t * pOutPublic, char * szCDKey, uint32_t * pOutPrivate) {
    *pOutProduct = 0;
    *pOutPublic = 0;
    *pOutPrivate = 0;
    if (!szCDKey) {
      return 0;
    }

    char szKeyBuf[0x20];
    Storm::Source::SSTR::SStrCopy(szKeyBuf, szCDKey, sizeof(szKeyBuf));

    uint32_t nValue;
    sCalcCDKeyChecksum(szKeyBuf, &nValue);

    uint32_t nChecksum = 3;
    for (uint32_t i = 0; i < 0x10; ++i) {
      nChecksum += (nChecksum * 2) ^ HexDigitToNibble(szKeyBuf[i]);
    }

    if ((uint8_t)nChecksum != nValue) {
      return 0;
    }

    for (int i = 15; i >= 0; --i) {
      int j = (i + 7) & 15;
      char chSwap = szKeyBuf[i];
      szKeyBuf[i] = szKeyBuf[j];
      szKeyBuf[j] = chSwap;
    }

    nValue = 0x13ac9741;
    for (int i = 15; i >= 0; --i) {
      sNewsTransformCDKeyCharacter(i, &nValue, (uint8_t*)&szKeyBuf[i]);
    }

    char szPublicBuf[7];
    char szPrivateBuf[9];
    Storm::Source::SSTR::SStrCopy((char*)&nValue, szKeyBuf, 3);
    Storm::Source::SSTR::SStrCopy(szPublicBuf, &szKeyBuf[2], sizeof(szPublicBuf));
    Storm::Source::SSTR::SStrCopy(szPrivateBuf, &szKeyBuf[8], sizeof(szPrivateBuf));
    *pOutProduct = strtoul((char*)&nValue, nullptr, 0x10);
    *pOutPublic = strtoul(szPublicBuf, nullptr, 0x10);
    *pOutPrivate = strtoul(szPrivateBuf, nullptr, 0x10);
    return 1;
}

BOOL __fastcall NewsDecodeCDKey26Char(char * szCDKey, uint32_t * pOutValue1, uint32_t * pOutValue2, uint16_t * pOutValue3) {
    if (!szCDKey) {
      return 0;
    }

    _net_sid::TransformCdKeyToken(szCDKey, pOutValue2, pOutValue1, pOutValue3);
    return 1;
}

// Prepares CD key hash structure for authentication. Supports both 16-char (classic) and 26-char (expansion) CD keys. Output structure contains: key length, public value, product value, and 20-byte SHA-1 hash.
static int32_t __stdcall sPrepareCDKeyHash(D2CDKeyHashStrc * pOutHash, char * szCDKey, uint32_t nToken, uint32_t nServerToken) {
    int bDecodeOk;
    uint32_t aCDKeyHashInput[6];
    uint32_t nPublic2;
    BnCDKeyHashInput26 sHashInput26;
    uint32_t pKeyLenPtr = Storm::Source::SSTR::SStrLen(szCDKey);
    switch (pKeyLenPtr) {
      case 0x10:
        {
          aCDKeyHashInput[0] = nToken;
          aCDKeyHashInput[1] = nServerToken;
          bDecodeOk = DecodeCDKeyString(aCDKeyHashInput + 2, &nPublic2, szCDKey, aCDKeyHashInput + 5);
          if (!bDecodeOk) {
            break;
          }

          aCDKeyHashInput[3] = nPublic2;
          aCDKeyHashInput[4] = 0;
          pKeyLenPtr = Storm::Source::SSTR::SStrLen(szCDKey);
          pOutHash->nProduct = aCDKeyHashInput[3];
          pOutHash->nKeyLength = pKeyLenPtr;
          pOutHash->nUnused = aCDKeyHashInput[4];
          pOutHash->nPublic = aCDKeyHashInput[2];
          _net_sid::XSHA1((D2XSHA1Strc*)pOutHash->abHash, (char*)aCDKeyHashInput, 0x18);
          return 1;
        }
      case 0x1a:
        {
          sHashInput26.dwClientToken = nToken;
          sHashInput26.dwServerToken = nServerToken;
          if (szCDKey) {
            _net_sid::TransformCdKeyToken(szCDKey, &sHashInput26.dwProductId, &nPublic2, (uint16_t*)sHashInput26.abPrivateValue);
            sHashInput26.dwPublicValue = nPublic2;
            pKeyLenPtr = Storm::Source::SSTR::SStrLen(szCDKey);
            pOutHash->nPublic = sHashInput26.dwProductId;
            pOutHash->nProduct = sHashInput26.dwPublicValue;
            pOutHash->nKeyLength = pKeyLenPtr;
            pOutHash->nUnused = 0;
            HashCDKeyData(pOutHash->abHash, &sHashInput26, 0x1a);
            return 1;
          }

          break;
        }
    }

    return 0;
}

// SID_AUTH_CHECK (0x42) payloads: one CD key for classic, two for the expansion; the EXE info string follows the keys.
struct BnAuthCheckClassicPacket {
    /* 0x00 */ uint32_t dwClientToken;
    /* 0x04 */ uint32_t nKeyCount;
    /* 0x08 */ uint32_t dwExeHash;
    /* 0x0C */ D2CDKeyHashStrc aKeys[1];
    /* 0x30 */ char szExeInfo[256];
};
struct BnAuthCheckExpansionPacket {
    /* 0x00 */ uint32_t dwClientToken;
    /* 0x04 */ uint32_t nKeyCount;
    /* 0x08 */ uint32_t dwExeHash;
    /* 0x0C */ D2CDKeyHashStrc aKeys[2];
    /* 0x54 */ char szExeInfo[256];
};

BOOL __stdcall SendCDKey3() {
    // Static local variables (originally global data)
    static uint32_t gnBNetCDKeyHashSize; D2_STATIC_GUARD_BSS(gnBNetCDKeyHashSize, "Bnclient::BnSend::SendCDKey3::gnBNetCDKeyHashSize");

    char* szExeInfo = _net_sid::GetCdKeyOwner();
    char* szClassicKey = _net_sid::GetCdKeyByType(0);
    char* szExpansionKey = _net_sid::GetCdKeyByType(1);
    uint32_t dwExeHash = _net_sid::GetProductId();
    gnBNetCDKeyHashSize += (uint32_t)time(nullptr);
    gnBNetCDKeyHashSize += GetTickCount();
    if (BnSend::D2CheckExpansionGame()) {
      BnAuthCheckExpansionPacket tPacket;
      if (!sPrepareCDKeyHash(&tPacket.aKeys[0], szClassicKey, gnBNetCDKeyHashSize, GetServerToken())) {
        return 0;
      }
      if (!sPrepareCDKeyHash(&tPacket.aKeys[1], szExpansionKey, gnBNetCDKeyHashSize, GetServerToken())) {
        return 0;
      }

      tPacket.dwClientToken = gnBNetCDKeyHashSize;
      tPacket.nKeyCount = 2;
      tPacket.dwExeHash = dwExeHash;
      if (Send(0x42, (char*)&tPacket, Storm::Source::SSTR::SStrCopy(tPacket.szExeInfo, szExeInfo, sizeof(tPacket.szExeInfo)) + offsetof(BnAuthCheckExpansionPacket, szExeInfo) + 1) < 0) {
        return 0;
      }
    } else {
      BnAuthCheckClassicPacket tPacket;
      tPacket.dwClientToken = gnBNetCDKeyHashSize;
      tPacket.nKeyCount = 1;
      tPacket.dwExeHash = dwExeHash;
      if (!sPrepareCDKeyHash(&tPacket.aKeys[0], szClassicKey, gnBNetCDKeyHashSize, GetServerToken())) {
        return 0;
      }

      if (Send(0x42, (char*)&tPacket, Storm::Source::SSTR::SStrCopy(tPacket.szExeInfo, szExeInfo, sizeof(tPacket.szExeInfo)) + offsetof(BnAuthCheckClassicPacket, szExeInfo) + 1) < 0) {
        return 0;
      }
    }

    return 1;
}

int DecodeAndSendCDKey3() {
    _net_sid::DecodeAndLoadKeys();
    BOOL bSent = SendCDKey3();
    _net_sid::FreeKeys();
    if (!bSent) {
      SetStateFlag1(3);
    }

    return bSent;
}

// Decodes the CD key of one type into its product and public values. NewsDecodeCDKeys expands it
// inline for the classic and the expansion key.
static inline BOOL BNSEND_DecodeCDKeyOfType(int nCDKeyType, uint32_t * pOutProduct, uint32_t * pOutPublic, uint32_t * pOutPrivate, uint16_t * pOutHash) {
    char* szCDKey = _net_sid::GetCdKeyByType(nCDKeyType);
    uint32_t nKeyLength = Storm::Source::SSTR::SStrLen(szCDKey);
    if (nKeyLength != 16) {
      if (nKeyLength != 26) {
        return FALSE;
      }
      if (!szCDKey) {
        return FALSE;
      }

      _net_sid::TransformCdKeyToken(szCDKey, pOutProduct, pOutPublic, pOutHash);
      return TRUE;
    }

    return DecodeCDKeyString(pOutProduct, pOutPublic, szCDKey, pOutPrivate);
}

// 1.14d mac: 00055d39
BOOL __stdcall NewsDecodeCDKeys() {
    uint32_t nProduct;
    uint32_t nPublic;
    uint32_t nPrivate;
    uint16_t aHash[6];
    _net_sid::DecodeAndLoadKeys();
    BOOL bResult = BNSEND_DecodeCDKeyOfType(0, &nProduct, &nPublic, &nPrivate, aHash);
    if (bResult && BnSend::D2CheckExpansionGame()) {
      bResult = BNSEND_DecodeCDKeyOfType(1, &nProduct, &nPublic, &nPrivate, aHash);
    }
    _net_sid::FreeKeys();
    return bResult;
}

// High-level CD key hash helper. Gets server token, retrieves CD key by type (0=classic, 1=expansion), and prepares hash structure for SID_AUTH_CHECK.
void __fastcall HashCDKeyByType(D2CDKeyHashStrc * pOutHash, uint32_t nToken, int32_t nCDKeyType) {
    sPrepareCDKeyHash(pOutHash, _net_sid::GetCdKeyByType(nCDKeyType), nToken, GetServerToken());
}

// 1.14d mac: 00052410
int __fastcall SendRawBytes(void * pBytes, uint32_t nSize) {
    /* LPCRITICAL_SECTION lpCriticalSection for EnterCriticalSection */ EnterCriticalSection(&BnDownload::gBnDownloadCritSect);
    Storm::Source::SMem::SMemCopy(BnDownload::gbBnetFtpFileTransferActive, pBytes, nSize);
    /* LPCRITICAL_SECTION lpCriticalSection for LeaveCriticalSection */ BnDownload::gnNetworkSendState = 0;
    LeaveCriticalSection(&BnDownload::gBnDownloadCritSect);
    return 1;
}

// 1.14d mac: 0005246a
int __fastcall SendString(char * szString) {
    Storm::Source::SSTR::SStrCopy(BnDownload::gszBNetChatInputBuffer, szString, 0x104);
    return 1;
}

// 1.14d mac: 0005249d
BOOL __fastcall SendGetFileTime(char * szText, uint32_t dwRequestId) {
    SID_C2S_GetFileTime dwFileTimeParam;
    dwFileTimeParam.dwRequestId = dwRequestId;
    dwFileTimeParam.dwUnknown = 0;
    char* pEnd = dwFileTimeParam.szFilename + Storm::Source::SSTR::SStrCopy(dwFileTimeParam.szFilename, szText, sizeof(dwFileTimeParam.szFilename)) + 1;
    Send(0x33, (char*)&dwFileTimeParam, (uint32_t)(pEnd - (char*)&dwFileTimeParam));
    return 1;
}

}} // namespace Bnclient::BnSend
