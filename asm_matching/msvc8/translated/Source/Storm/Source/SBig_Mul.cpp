// BigBuffer_Mul (004242c0), the schoolbook product of two bignums, in a file of its own with
// SBIG_BigBuffer_GetWord (004212d0). Mul is compiled /Ob2 (asm_matching/msvc8/flags.tsv): the
// container members it expands are the ones /Ob2 chooses, where Storm's /Ob1 expands only what is
// marked inline and allocates the registers differently.
// codegen-chosen: own translation unit with /Ob2

#include "Source/Storm/Source/SBig.h"
#include "Source/Storm/D2Srp.h"
#include "Source/D2Headers/d2_platform.h"
#include "Source/Storm/Source/SSystem.h"

namespace Storm { namespace Source { namespace SBig {

// TSGrowableArray as SBig.cpp declares it; its CalcChunkSize is the instantiation SBig.cpp
// also emits (TSGrowableArray_Ui_CalcChunkSize, 004210a0).
template<class T>
struct TSGrowableArray {
    uint32_t nCapacity;
    uint32_t nLen;
    T * pData;
    uint32_t nGrowStep;

    uint32_t CalcChunkSize(uint32_t nValue);
};

template<class T>
uint32_t TSGrowableArray<T>::CalcChunkSize(uint32_t nValue) {
    if (nValue < 0x100 / sizeof(T)) {
      while (nValue & nValue - 1) {
        nValue &= nValue - 1;
      }

      if (nValue < 1) {
        return 1;
      }
    } else {
      nGrowStep = 0x100 / sizeof(T);
      nValue = 0x100 / sizeof(T);
    }

    return nValue;
}

// BigBuffer as Storm's container templates see it, with their inline members: the digit
// array {alloc, count, data, chunk}, its count a one-field struct, then the start offset.
// codegen-chosen: a view of BigBuffer with the count in a one-field struct and the
// container members inline, as /Ob2 expands them
struct SBigMulCount {
    uint32_t n;
};

D2_PACKED_BEGIN __pragma(pack(push, 1)) struct SBigMulDigits {
    uint32_t nCapacity;
    SBigMulCount tCount;
    uint32_t * pData;
    uint32_t nGrowStep;

    static uint32_t __stdcall RoundToChunk(uint32_t nValue, uint32_t nChunk) {
        uint32_t nRemainder = nValue % nChunk;
        if (nRemainder) {
          nValue += nChunk - nRemainder;
        }
        return nValue;
    }
    void Reserve(uint32_t nCount, BOOL bRound) {
        nCount += tCount.n;
        if (nCount > nCapacity) {
          if (bRound) {
            uint32_t nChunk = nGrowStep ? nGrowStep : ((TSGrowableArray<uint32_t>*)this)->CalcChunkSize(nCount);
            nCount = RoundToChunk(nCount, nChunk);
          }
          vc8_thiscall(TSFixedArray_Ui_ReallocData)((BigBuffer*)this, nCount);
        }
    }
    void SetCount(uint32_t nCount) {
        if (nCount > tCount.n) {
          Reserve(nCount - tCount.n, TRUE);
        }
        tCount.n = nCount;
    }
    void GrowToFit(uint32_t nIndex, BOOL bZero) {
        if (nIndex < tCount.n) {
          return;
        }
        Reserve(nIndex - tCount.n + 1, TRUE);
        if (bZero) {
          SMem::SMemZero(&pData[tCount.n], (nIndex - tCount.n + 1) * sizeof(uint32_t));
        }
        tCount.n = nIndex + 1;
    }
}; __pragma(pack(pop)) D2_PACKED_END

struct SBigMulNum {
    SBigMulDigits tDigits;
    uint32_t nStart;

    BOOL InRange(uint32_t nIndex) const {
        return nStart + nIndex < tDigits.tCount.n;
    }
    BOOL IsUsed(uint32_t nIndex) const {
        const SBigMulCount tCount = tDigits.tCount;
        return nIndex + nStart < tCount.n;
    }
    uint32_t operator[](uint32_t nIndex) const {
        return InRange(nIndex) ? tDigits.pData[nStart + nIndex] : 0;
    }
    D2_FORCEINLINE uint32_t & operator[](uint32_t nIndex) {
        tDigits.GrowToFit(nStart + nIndex, TRUE);
        return tDigits.pData[nStart + nIndex];
    }
    void SetCount(uint32_t nCount) {
        tDigits.SetCount(nStart + nCount);
    }
};

struct SBigMulStack {
    SBigMulNum aNums[16];
    uint32_t nUsed;

    SBigMulNum & Alloc() {
        return aNums[nUsed++];
    }
    SBigMulNum & MakeDistinct(SBigMulNum & tOrig, BOOL bRequired) {
        return bRequired ? Alloc() : tOrig;
    }
};

// the digit array is packed so that a 64-bit target adds no tail padding before the start offset
static_assert(sizeof(SBigMulNum) == sizeof(BigBuffer) && offsetof(SBigMulNum, nStart) == offsetof(BigBuffer, nStartWord), "SBigMulNum is a view of BigBuffer");
static_assert(sizeof(SBigMulStack) == sizeof(BigStack) && offsetof(SBigMulStack, nUsed) == offsetof(BigStack, nUsed), "SBigMulStack is a view of BigStack");

// SBIG_BigBuffer_GetWord lives in this file with Mul: VC8 compiles it first and, knowing its body,
// leaves the registers it does not touch live across Mul's call (an unused thiscall slot is not
// set up). In SBig.cpp its callers see only the declaration, as in the original.
// codegen-chosen: defined in Mul's translation unit
// @was SBIG_BitSet_GetWord (pass 6, 2026.08.28)
// @module-history Pass 5 established the module: this function sits in the contiguous COMDAT run 00420eb0-00421d80 that SBig.cpp instantiates, and it was moved out of D2Client::WindowHandle into Storm::Source::SBig with a mechanical WND_ -> SBIG_ prefix swap, its descriptive tail left unverified. Pass 6 bound the tail.
// @oracle-method NOUN CORRECTION ONLY. Reads a limb at an offset. Tail unchanged and unverified.
// @struct The container header is {+0 m_alloc, +4 m_count, +8 m_data, +0xc m_chunk}. BigBuffer extends it with {+0x10 m_offset}, proven by the oracle's .Count__9BigBuffer being m_count - m_offset. The Ghidra type still called D2WndBitSetStrc IS BigBuffer; it is not a bitset. Chunk cap = 256/sizeof(element).
__declspec(noinline) uint32_t __fastcall SBIG_BigBuffer_GetWord(BigBuffer * pThis, int, int32_t nOffset) {
    if (pThis->nStartWord + nOffset < pThis->nCount) {
      return pThis->pData[pThis->nStartWord + nOffset];
    }

    return 0;
}

// The 64-bit accumulator, handing out its low limb and keeping the carry. A member rather than
// SBig.cpp's SBIG_ExtractLowPart: VC8 leaves an inline function's body in the object, and a second
// body identical to the original's one copy (00420e90) would leave that copy unplaceable.
// codegen-chosen: the low-limb helper as a member of an accumulator struct
struct SBigMulAccum {
    uint64_t n;

    uint32_t LowPart() {
        uint32_t nLow = (uint32_t)n;
        n >>= 32;
        return nLow;
    }
};

// A view of a digit array: its data and its count.
struct SBigMulView {
    uint32_t * pData;
    uint32_t nCount;
};

// @renamed-from SBIG_MontgomeryMulHelper (2026-08-28, Storm PowerPC oracle pass 4)
// @oracle Mac PPC 1.10b Storm mangled symbol .Mul__FR9BigBufferRC9BigBufferRC9BigBufferR8BigStack @1009d720 -- 4 args; like .Mul it calls no other bignum routine, only array growth. Called by .Rand, .Pow, .PowMod, .InvMod, .IsPrime exactly where 1.14d calls this. There is NO Montgomery arithmetic anywhere in Storm's bignum - was SBIG_MontgomeryMulHelper, an invention.
// @oracle-note Internal, NOT an export: absent from the 337-name export table by design. The real symbol is the free function without a class qualifier; the BigBuffer_ prefix is a local disambiguator, and _Ui / _Ux are the MWCC mangling tokens for the scalar overloads.
void __stdcall BigBuffer_Mul(BigBuffer * pnResult, BigBuffer * pnA, BigBuffer * pnB, BigStack * pStack) {
    SBigMulStack * pScratch = (SBigMulStack*)pStack;
    SBigMulNum & tResult = *(SBigMulNum*)pnResult;
    const SBigMulNum & tLhs = *(const SBigMulNum*)pnA;
    const SBigMulNum & tRhs = *(const SBigMulNum*)pnB;
    SBigMulNum & tAcc = pScratch->MakeDistinct(tResult, &tResult == &tLhs || &tResult == &tRhs);

    tAcc.SetCount(0);

    int32_t i = 0;
    for (; tLhs.IsUsed(i); i++) {
      SBigMulAccum tData;
      tData.n = 0;
      int32_t j = 0;
      for (; tRhs.IsUsed(j); j++) {
        tData.n += (uint64_t)vc8_thiscall(SBIG_BigBuffer_GetWord)(pnA, i) * tRhs[j] + tAcc[i + j];
        tAcc[i + j] = tData.LowPart();
      }
      tAcc[i + j] = tData.LowPart();
    }

    if (&tResult != &tAcc) {
      // codegen-chosen: the source digits read into a view struct before the copy
      SBigMulView tView;
      tView.pData = tAcc.tDigits.pData;
      tView.nCount = tAcc.tDigits.tCount.n;
      vc8_thiscall(TSBaseArray_Ui_Copy)((TSGrowableArray_Ui*)pnResult, tView.nCount, tView.pData);
      tResult.tDigits.nGrowStep = tAcc.tDigits.nGrowStep;
      tResult.nStart = tAcc.nStart;
      pScratch->nUsed--;
    }
}

}}} // namespace Storm::Source::SBig
