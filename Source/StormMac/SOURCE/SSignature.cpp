// Storm Mac: SSignature.cpp, named by the __FILE__ literal of the verify stream's data buffer
// (1.14d Intel Mac 0001d458, SMemFree line 0xd4). The streaming RSA/SHA-1 signature verifier:
// begin, feed data, finish. 1.14d Mac band 0001d302..0001d5f8. Windows'
// Source/Storm/Source/SSignature.cpp is the same module.
//
// The stream keeps the last nBufferSize bytes (the "SIGN" magic and the signature) in a window
// and hashes everything that falls out of it.
#include "Source/StormMac/H/stpl.h"

#if !defined(_WIN32) && D2_MAC_CARBON

#include "Source/StormMac/H/StormApi.h"

#include <alloca.h>
#include <string.h>

struct Sha1;
struct BigData;

// The verify stream's context. Its first fields are Windows' SSignatureData's.
struct SSignatureData {
    uint32_t modulusSize;     // 0x00: RSA modulus length in bytes, also the signature length
    uint32_t pubExponentSize;    // 0x04
    uint32_t magicBufferUsed;  // 0x08: bytes in pDataBuffer
    uint32_t magicBufferSize;     // 0x0C: nModulusLen + 4, the "SIGN" magic and the signature
    uint8_t* magicBuffer;     // 0x10
    uint32_t aSha1State[23];  // 0x14: the Sha1 object (Sha1.cpp), opaque here
};
typedef SSignatureData SsigContext;

void* operator new(size_t nBytes);
void Sha1Init(Sha1* pContext);
void CryptRSAPrepare(BigData** pRsa, const void* pModulus, uint32_t nModulusLen, const void* pExponent, uint32_t nExponentLen);
void CryptRSAProcess(BigData** pRsa, uint8_t* pData, uint32_t nLen);

// A big number for the length of a scope: SBigNew on construction, SBigDel on destruction.
struct SBigScoped {
    BigData* pBig;
    SBigScoped() { SBigNew(&pBig); }
    ~SBigScoped() { SBigDel(pBig); }
};

// The RSA key's two numbers, side by side: CryptRSA takes them as a pair.
struct RsaKey {
    SBigScoped tModulus;
    SBigScoped tExponent;
};

// 1.14d mac: 0001d302
void SSignatureVerifyStreamBegin(SsigContext** ppContext, uint32_t nModulusLen, uint32_t nExponentLen) {
    *ppContext = (SsigContext*)operator new(sizeof(SsigContext));
    (*ppContext)->modulusSize = nModulusLen;
    (*ppContext)->pubExponentSize = nExponentLen;
    (*ppContext)->magicBufferUsed = 0;
    (*ppContext)->magicBufferSize = nModulusLen + 4;
    (*ppContext)->magicBuffer = (uint8_t*)SMemAlloc((*ppContext)->magicBufferSize, __FILE__, 0x5b, SMEM_FLAG_ZEROMEMORY);
    Sha1Init((Sha1*)(*ppContext)->aSha1State);
}

// 1.14d mac: 0001d374
uint32_t SSignatureVerifyStreamGetSignatureLength(SsigContext* pContext) {
    return pContext->magicBufferSize;
}

// 1.14d mac: 0001d37f
void SSignatureVerifyStreamProvideData(SsigContext* pContext, uint8_t* pData, size_t nDataLen) {
    uint32_t nBuffered = pContext->magicBufferUsed;
    int nRemaining = nDataLen - pContext->magicBufferSize;
    size_t nNewBuffered;
    if (nRemaining < 0) {
        int nFlush = nRemaining + nBuffered;
        if (0 < nFlush) {
            Sha1Append((Sha1*)pContext->aSha1State, pContext->magicBuffer, nFlush);
            nNewBuffered = pContext->magicBufferUsed - nFlush;
            pContext->magicBufferUsed = nNewBuffered;
            if (0 < (int)nNewBuffered) {
                memmove(pContext->magicBuffer, pContext->magicBuffer + nFlush, nNewBuffered);
            }
        }
        if (0 < (int)nDataLen) {
            memmove(pContext->magicBuffer + pContext->magicBufferUsed, pData, nDataLen);
        }
        nNewBuffered = nDataLen + pContext->magicBufferUsed;
    } else {
        if (nBuffered != 0) {
            Sha1Append((Sha1*)pContext->aSha1State, pContext->magicBuffer, nBuffered);
        }
        if (0 < nRemaining) {
            Sha1Append((Sha1*)pContext->aSha1State, pData, nRemaining);
        }
        nNewBuffered = pContext->magicBufferSize;
        if (0 < (int)nNewBuffered) {
            memmove(pContext->magicBuffer, pData + nRemaining, nNewBuffered);
            nNewBuffered = pContext->magicBufferSize;
        }
    }
    pContext->magicBufferUsed = nNewBuffered;
}

// 1.14d mac: 0001d458
// Verifies the signature in the window against the SHA-1 of the data that left it, then frees
// the buffer and the context.
int SSignatureVerifyStreamFinish(SsigContext* pContext, void* pModulus, void* pExponent) {
    int bVerified = 0;
    if (pContext->magicBufferUsed == pContext->magicBufferSize) {
        if (*(int*)pContext->magicBuffer == 0x5349474e) {
            // Both buffers are on the stack at run-time size: the original moves esp by
            // (nModulusLen + 15) & ~15 for each.
            uint32_t nSigLen = pContext->modulusSize;
            uint8_t* pHash = (uint8_t*)alloca(nSigLen);
            memset(pHash, 0xbb, nSigLen);
            pHash[nSigLen - 1] = 0x0b;
            Sha1Finalize((Sha1*)pContext->aSha1State, pHash);
            uint8_t* pSig = (uint8_t*)alloca(pContext->modulusSize);
            if (0 < (int)pContext->modulusSize) {
                memmove(pSig, pContext->magicBuffer + 4, pContext->modulusSize);
            }
            RsaKey tKey;
            CryptRSAPrepare(&tKey.tModulus.pBig, pModulus, pContext->modulusSize, pExponent, pContext->pubExponentSize);
            CryptRSAProcess(&tKey.tModulus.pBig, (uint8_t*)pSig, pContext->modulusSize);
            bVerified = memcmp(pSig, pHash, pContext->modulusSize) == 0;
        }
        SMemFree(pContext->magicBuffer, __FILE__, 0xd4, 0);
        if (pContext == NULL) {
            return bVerified;
        }
    } else {
        SMemFree(pContext->magicBuffer, __FILE__, 0xd4, 0);
    }
    operator delete(pContext);
    return bVerified;
}

#endif  // D2_OS_MAC
