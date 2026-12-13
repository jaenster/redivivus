// Like D2MemCopyRows in D2HellRoot.cpp, the original spills the two
// fastcall arguments and processes the leading bytes before whole words.
// In the zero-word case CMPSD does not run, so JNE tests the SHR result.
BOOL __fastcall D2MemCompareBytes(uint8_t * pBuf1, uint8_t * pBuf2, uint32_t nByteCount) {
#if defined(_MSC_VER) && defined(_M_IX86) && !defined(D2HELL_PORTABLE_COMPARE)
    __asm {
        mov edi, pBuf1
        mov esi, pBuf2
        mov edx, nByteCount
        mov ecx, edx
        and edx, 3
        jz CompareDwords
        cmp edx, 1
        jz CompareOne
        cmp edx, 2
        jz CompareTwo

        mov al, [esi]
        mov bl, [edi]
        cmp al, bl
        jne Different
        mov al, [esi+1]
        mov bl, [edi+1]
        cmp al, bl
        jne Different
        mov al, [esi+2]
        mov bl, [edi+2]
        cmp al, bl
        jne Different
        add edi, 3
        add esi, 3
        jmp CompareDwords
    CompareTwo:
        mov al, [esi]
        mov bl, [edi]
        cmp al, bl
        jne Different
        mov al, [esi+1]
        mov bl, [edi+1]
        cmp al, bl
        jne Different
        add edi, 2
        add esi, 2
        jmp CompareDwords
    CompareOne:
        mov al, [esi]
        mov bl, [edi]
        cmp al, bl
        jne Different
        inc edi
        inc esi
    CompareDwords:
        shr ecx, 2
        repe cmpsd
        jne Different
    }
    return TRUE;
Different:
    return FALSE;
#else
    const uint32_t nRemainder = nByteCount & 3;
    if (nRemainder == 1) {
        if (*pBuf2 != *pBuf1) {
            return FALSE;
        }
        ++pBuf1;
        ++pBuf2;
    } else if (nRemainder == 2) {
        if (*pBuf2 != *pBuf1 || pBuf2[1] != pBuf1[1]) {
            return FALSE;
        }
        pBuf1 += 2;
        pBuf2 += 2;
    } else if (nRemainder == 3) {
        if (*pBuf2 != *pBuf1 || pBuf2[1] != pBuf1[1] || pBuf2[2] != pBuf1[2]) {
            return FALSE;
        }
        pBuf1 += 3;
        pBuf2 += 3;
    }
    const uint32_t nWords = (nByteCount - nRemainder) / sizeof(uint32_t);
    // Either address may be unaligned. With /Oi the two fixed-size
    // copies become word loads in the x86 loop.
    uint32_t i = 0;
    for (; i < nWords; ++i) {
        uint32_t a, b;
        memcpy(&a, pBuf1 + i * sizeof(a), sizeof(a));
        memcpy(&b, pBuf2 + i * sizeof(b), sizeof(b));
        if (a != b) {
            break;
        }
    }
    return i == nWords;
#endif
}
