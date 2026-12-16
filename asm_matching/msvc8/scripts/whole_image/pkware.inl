// VC8 sources used only by the separate x86 layout measurement.
// pkware.ts supplies the original translated static tables at each marker.
// No code from IMPLODE.LIB is included.

// Both stream directions have this forward, word-at-a-time copy. Their
// windows can overlap, so do not replace the whole operation with memcpy.
void lmemcpy(uint32_t* pDst, uint32_t* pSrc, uint32_t nSize) {
    uint8_t* pOut = (uint8_t*)pDst;
    const uint8_t* pIn = (const uint8_t*)pSrc;
    uint32_t nWords = nSize >> 2;
    while (nWords--) {
        uint32_t value;
        memcpy(&value, pIn, sizeof(value));
        memcpy(pOut, &value, sizeof(value));
        pOut += sizeof(value);
        pIn += sizeof(value);
    }
    for (uint32_t nBytes = nSize & 3; nBytes; --nBytes) {
        const uint8_t byte = *pIn++;
        *pOut++ = byte;
    }
}

void GenDecodeTabs(int nCount, uint8_t* pBitsTable, uint8_t* pBaseTable, char* pOutTable) {
    pBitsTable += nCount;
    pBaseTable += nCount;
    while (--nCount >= 0) {
        const uint8_t nBits = *--pBitsTable;
        uint32_t nIndex = *--pBaseTable;
        do {
            pOutTable[nIndex] = (char)nCount;
            nIndex += 1u << D2_SHIFT_COUNT(nBits);
        } while (nIndex < 256);
    }
}

uint32_t explode(pfnPkwareRead pfnRead, pfnPkwareWrite pfnWrite, TDcmpStruct* pWorkBuf, void* pUserData) {
    // DCL_TABLES

    uint32_t* pBufByteCount = &pWorkBuf->in_pos;
    pWorkBuf->read_buf = pfnRead;
    pWorkBuf->write_buf = pfnWrite;
    pWorkBuf->param = pUserData;
    *pBufByteCount = 0x800;
    const uint32_t nRead = pWorkBuf->read_buf(pWorkBuf->in_buff, pBufByteCount, pWorkBuf->param);
    pWorkBuf->in_bytes = nRead;
    if (nRead <= 4) {
        return 3;
    }

    pWorkBuf->ctype = pWorkBuf->in_buff[0];
    pWorkBuf->dsize_bits = pWorkBuf->in_buff[1];
    pWorkBuf->bit_buff = pWorkBuf->in_buff[2];
    pWorkBuf->extra_bits = 0;
    *pBufByteCount = 3;
    // Dictionary sizes from 1 KiB to 4 KiB have four to six low distance bits.
    if (pWorkBuf->dsize_bits >= 4 && pWorkBuf->dsize_bits <= 6) {
        pWorkBuf->dsize_mask = 0x0f;
        if (pWorkBuf->dsize_bits >= 5) {
            pWorkBuf->dsize_mask |= 0x10;
        }
        if (pWorkBuf->dsize_bits >= 6) {
            pWorkBuf->dsize_mask |= 0x20;
        }
        switch (pWorkBuf->ctype) {
        case 0:
            break;
        case 1:
            explode::lmemcpy((uint32_t*)pWorkBuf->ChBitsAsc, (uint32_t*)gaCRT_PKWareLitLenBitsTableC, 0x100);
            GenAscTabs(pWorkBuf);
            break;
        default:
            return 2;
        }
        explode::lmemcpy((uint32_t*)pWorkBuf->LenBits, (uint32_t*)gaCRT_PKWareLitLenBitsTableA, 0x10);
        GenDecodeTabs(0x10, pWorkBuf->LenBits, gaCRT_PKWareLitLenBaseTableA, (char*)pWorkBuf->LengthCodes);
        explode::lmemcpy((uint32_t*)pWorkBuf->ExLenBits, (uint32_t*)gaCRT_PKWareDistBitsTable, 0x10);
        explode::lmemcpy((uint32_t*)pWorkBuf->LenBase, (uint32_t*)gaCRT_PKWareDistBaseTable, 0x20);
        explode::lmemcpy((uint32_t*)pWorkBuf->DistBits, (uint32_t*)gaCRT_PKWareLitLenBitsTableB, 0x40);
        GenDecodeTabs(0x40, pWorkBuf->DistBits, gaCRT_PKWareLitLenBaseTableB, (char*)pWorkBuf->DistPosCodes);
        return Expand(pWorkBuf) == 0x306 ? 4 : 0;
    }
    return 1;
}

uint32_t Expand(TDcmpStruct* pState) {
    uint32_t nResult;
    pState->outputPos = 0x1000;
    for (;;) {
        nResult = DecodeLit(pState);
        if (nResult < 0x100) {
            pState->out_buff[pState->outputPos++] = (uint8_t)nResult;
        } else {
            if (nResult >= 0x305) {
                break;
            }
            // Match lengths here range from 2 to 518.
            uint16_t nLength = (uint16_t)(nResult - 0xfe);
            const int nDistance = DecodeDist(pState, nLength);
            if (!nDistance) {
                nResult = 0x306;
                break;
            }
            // A match can extend into its own output. Copy forwards.
            uint8_t* pNext = pState->out_buff + pState->outputPos;
            const uint8_t* pSrc = pNext - nDistance;
            pState->outputPos += nLength;
            do {
                *pNext++ = *pSrc++;
            } while (--nLength);
        }
        if (pState->outputPos >= 0x2000) {
            uint32_t nBytes = 0x1000;
            pState->write_buf(pState->out_buff + 0x1000, &nBytes, pState->param);
            explode::lmemcpy((uint32_t*)pState->out_buff, (uint32_t*)(pState->out_buff + 0x1000),
                             pState->outputPos - 0x1000);
            pState->outputPos -= 0x1000;
        }
    }
    uint32_t nBytes = pState->outputPos - 0x1000;
    pState->write_buf(pState->out_buff + 0x1000, &nBytes, pState->param);
    return nResult;
}

uint32_t DecodeLit(TDcmpStruct* pDcmp) {
    bool bOutOfInput;
    // A set bit introduces a length. Otherwise decode a single literal.
    if (pDcmp->bit_buff & 1) {
        bOutOfInput = WasteBits(pDcmp, 1) != 0;
        if (bOutOfInput) {
            return 0x306;
        }

        const uint16_t nLengthCode = pDcmp->LengthCodes[pDcmp->bit_buff & 0xff];
        bOutOfInput = WasteBits(pDcmp, pDcmp->LenBits[nLengthCode]) != 0;
        if (bOutOfInput) {
            return 0x306;
        }

        const uint32_t nExtraBitCount = pDcmp->ExLenBits[nLengthCode];
        if (nExtraBitCount) {
            // ExLenBits contains 0 through 8. Select that many bits from the low byte.
            const uint16_t nExtraBitsValue = (uint16_t)((0xffU >> (8 - nExtraBitCount)) & pDcmp->bit_buff);
            bOutOfInput = WasteBits(pDcmp, nExtraBitCount) != 0;
            if (bOutOfInput && nLengthCode + nExtraBitsValue != 0x10e) {
                return 0x306;
            }

            return 0x100 + pDcmp->LenBase[nLengthCode] + nExtraBitsValue;
        }

        return 0x100 + nLengthCode;
    }

    uint16_t nDecodedValue;
    bOutOfInput = WasteBits(pDcmp, 1) != 0;
    if (bOutOfInput) {
        return 0x306;
    }
    if (!pDcmp->ctype) {
        nDecodedValue = pDcmp->bit_buff & 0xff;
        bOutOfInput = WasteBits(pDcmp, 8) != 0;
        if (bOutOfInput) {
            return 0x306;
        }
        return nDecodedValue;
    }
    const uint8_t nByte = (uint8_t)pDcmp->bit_buff;
    if (nByte) {
        nDecodedValue = pDcmp->offs2C34[nByte];
        if (nDecodedValue == 0xff) {
            if (pDcmp->bit_buff & 0x3f) {
                bOutOfInput = WasteBits(pDcmp, 4) != 0;
                if (bOutOfInput) {
                    return 0x306;
                }

                nDecodedValue = pDcmp->offs2D34[pDcmp->bit_buff & 0xff];
            } else {
                bOutOfInput = WasteBits(pDcmp, 6) != 0;
                if (bOutOfInput) {
                    return 0x306;
                }

                nDecodedValue = pDcmp->offs2E34[pDcmp->bit_buff & 0x7f];
            }
        }
    } else {
        bOutOfInput = WasteBits(pDcmp, 8) != 0;
        if (bOutOfInput) {
            return 0x306;
        }

        nDecodedValue = pDcmp->offs2EB4[pDcmp->bit_buff & 0xff];
    }

    bOutOfInput = WasteBits(pDcmp, pDcmp->ChBitsAsc[nDecodedValue]) != 0;
    if (bOutOfInput) {
        return 0x306;
    }
    return nDecodedValue;
}

int DecodeDist(TDcmpStruct* pState, int nMatchLength) {
    uint32_t nCode = pState->DistPosCodes[pState->bit_buff & 0xff];
    const uint32_t nBits = pState->DistBits[nCode];
    if (WasteBits(pState, nBits)) {
        return 0;
    }
    // A two-byte match always uses two low distance bits.
    if (nMatchLength == 2) {
        nCode <<= 2;
        nCode += pState->bit_buff & 3;
        if (!WasteBits(pState, 2)) {
            return nCode + 1;
        }
    } else {
        nCode <<= pState->dsize_bits;
        nCode += pState->bit_buff & pState->dsize_mask;
        if (!WasteBits(pState, pState->dsize_bits)) {
            return nCode + 1;
        }
    }
    return 0;
}

static inline void FillCodes(uint8_t* pTable, uint32_t nSize, uint32_t nIndex, uint8_t nBits, uint8_t nSymbol) {
    // All entries with this low-bit prefix decode to the same symbol.
    const uint32_t nStep = 1U << nBits;
    do {
        pTable[nIndex] = nSymbol;
        nIndex += nStep;
    } while (nIndex < nSize);
}

void GenAscTabs(TDcmpStruct* pState) {
    // DCL_TABLES

    // Populate the four lookup tables in descending symbol order.
    uint8_t nSymbol = 255;
    const uint16_t* pCode = gaCRT_PKWareHuffCodeWidths + _countof(gaCRT_PKWareHuffCodeWidths) - 1;
    do {
        uint8_t& nBits = pState->ChBitsAsc[nSymbol];
        const uint16_t nCode = *pCode;
        if (nBits <= 8) {
            FillCodes(pState->offs2C34, 0x100, nCode, nBits, nSymbol);
        } else if ((uint8_t)nCode) {
            pState->offs2C34[(uint8_t)nCode] = 0xff;
            if (nCode & 0x3f) {
                nBits -= 4;
                FillCodes(pState->offs2D34, 0x100, nCode >> 4, nBits, nSymbol);
            } else {
                nBits -= 6;
                FillCodes(pState->offs2E34, 0x80, nCode >> 6, nBits, nSymbol);
            }
        } else {
            nBits -= 8;
            FillCodes(pState->offs2EB4, 0x100, nCode >> 8, nBits, nSymbol);
        }
        --nSymbol;
        if (pCode == gaCRT_PKWareHuffCodeWidths) {
            break;
        }
        --pCode;
    } while (true);
}

uint32_t implode(pfnPkwareRead pfnRead, pfnPkwareWrite pfnWrite, TCmpStruct* pWorkBuf, void* pUserData,
                 uint32_t* pnType, uint32_t* pnDictSize) {
    // DCL_TABLES

    pWorkBuf->read_buf = pfnRead;
    pWorkBuf->write_buf = pfnWrite;
    pWorkBuf->dsize_bytes = *pnDictSize;
    pWorkBuf->ctype = *pnType;
    pWorkBuf->param = pUserData;
    pWorkBuf->dsize_bits = 4;
    pWorkBuf->dsize_mask = 0xf;
    uint32_t nCodeIndex;
    switch (pWorkBuf->dsize_bytes) {
    case 0x1000:
        ++pWorkBuf->dsize_bits;
        pWorkBuf->dsize_mask |= 0x20;
        // fall through
    case 0x800:
        ++pWorkBuf->dsize_bits;
        pWorkBuf->dsize_mask |= 0x10;
        // fall through
    case 0x400:
        break;
    default:
        return 1;
    }
    if (*pnType > 1) {
        return 2;
    }
    if (*pnType == 0) {
        for (nCodeIndex = 0; nCodeIndex < 256; ++nCodeIndex) {
            pWorkBuf->nChBits[nCodeIndex] = 9;
            pWorkBuf->nChCodes[nCodeIndex] = (uint16_t)(nCodeIndex * 2);
        }
    } else {
        nCodeIndex = 0;
        uint16_t* psCodeTable = pWorkBuf->nChCodes;
        for (const short* pDistCodeEntry = gaPKWARE_DistCodeTable;
             pDistCodeEntry != gaPKWARE_DistCodeTable + _countof(gaPKWARE_DistCodeTable); ++pDistCodeEntry) {
            pWorkBuf->nChBits[nCodeIndex] = gaCRT_PKWareLenBitsTable[nCodeIndex] + 1;
            *psCodeTable++ = (uint16_t)(*pDistCodeEntry << 1);
            ++nCodeIndex;
        }
    }
    // Allocate a code for each value represented by the extra bits.
    for (uint32_t nLenCodeGroup = 0; nLenCodeGroup < 16; ++nLenCodeGroup) {
        for (uint32_t nGroupCodeIndex = 0; nGroupCodeIndex < (1U << gbCRT_BitwiseOpState[nLenCodeGroup]);
             ++nGroupCodeIndex) {
            pWorkBuf->nChCodes[nCodeIndex] =
                (uint16_t)((nGroupCodeIndex << (gaPKWARE_ExtraLenBitsTable[nLenCodeGroup] + 1)) |
                           (2 * gaCRT_PKWareLenBaseTable[nLenCodeGroup]) | 1);
            pWorkBuf->nChBits[nCodeIndex] =
                gbCRT_BitwiseOpState[nLenCodeGroup] + gaPKWARE_ExtraLenBitsTable[nLenCodeGroup] + 1;
            ++nCodeIndex;
        }
    }
    implode::lmemcpy((uint32_t*)pWorkBuf->dist_codes, (uint32_t*)gaCRT_PKWareDistDecodeTable, 0x40);
    implode::lmemcpy((uint32_t*)pWorkBuf->dist_bits, (uint32_t*)gaCRT_PKWareLitDecodeTable, 0x40);
    WriteCmpData(pWorkBuf);
    return 0;
}

void OutputBits(TCmpStruct* pCmp, uint32_t nBitCount, uint32_t nBitValue) {
    if (nBitCount > 8) {
        nBitCount -= 8;
        OutputBits(pCmp, 8, nBitValue);
        nBitValue >>= 8;
    }
    const uint8_t nShift = (uint8_t)pCmp->out_bits;
    pCmp->out_buff[pCmp->out_bytes] |= (uint8_t)(nBitValue << nShift);
    const uint32_t nEnd = nShift + nBitCount;
    pCmp->out_bits = nEnd;
    if (nEnd > 8) {
        ++pCmp->out_bytes;
        pCmp->out_buff[pCmp->out_bytes] = (uint8_t)(nBitValue >> (uint8_t)(8 - nShift));
        pCmp->out_bits &= 7;
    } else {
        pCmp->out_bits = nEnd & 7;
        if (!pCmp->out_bits) {
            ++pCmp->out_bytes;
        }
    }
    if (pCmp->out_bytes >= 0x800) {
        FlushBuf(pCmp);
    }
}

BOOL WasteBits(TDcmpStruct* pState, uint32_t nBitCount) {
    uint32_t* pInPos = &pState->in_pos;
    const uint32_t nAvailable = pState->extra_bits;
    if (nBitCount <= nAvailable) {
        pState->extra_bits = nAvailable - nBitCount;
        pState->bit_buff >>= D2_SHIFT_COUNT(nBitCount);
        return FALSE;
    }
    pState->bit_buff >>= D2_SHIFT_COUNT(nAvailable);

    if (*pInPos == pState->in_bytes) {
        *pInPos = sizeof(pState->in_buff);
        pState->in_bytes = pState->read_buf(pState->in_buff, pInPos, pState->param);
        if (!pState->in_bytes) {
            return TRUE;
        }
        *pInPos = 0;
    }

    // Keep the low bits already in the buffer. The next byte supplies the high eight.
    const uint32_t nNext = (uint32_t)pState->in_buff[*pInPos] << 8;
    ++(*pInPos);
    pState->bit_buff = nNext | pState->bit_buff;
    nBitCount -= pState->extra_bits;
    pState->bit_buff >>= D2_SHIFT_COUNT(nBitCount);
    pState->extra_bits = 8 - nBitCount;
    return FALSE;
}

void lmemset(uint32_t* pDst, uint8_t byFill, uint32_t nSize) {
    // The output buffer need not be word-aligned. Copy each four-byte
    // pattern with a fixed-size memcpy just as in lmemcpy.
    uint8_t* p = (uint8_t*)pDst;
    if (nSize / sizeof(*pDst)) {
        const uint32_t nPattern =
            ((uint32_t)byFill << 24) | ((uint32_t)byFill << 16) | ((uint32_t)byFill << 8) | byFill;
        uint8_t* const pEnd = p + (nSize & ~3u);
        while (p < pEnd) {
            memcpy(p, &nPattern, sizeof(nPattern));
            p += sizeof(nPattern);
        }
    }

    switch (nSize & 3) {
    case 3:
        *p++ = byFill;
        // fall through
    case 2:
        *p++ = byFill;
        // fall through
    case 1:
        *p = byFill;
    }
}

void FlushBuf(TCmpStruct* pCmp) {
    uint32_t nBlockSize = 0x800;
    uint8_t* pDst = pCmp->out_buff;
    pCmp->write_buf(pDst, &nBlockSize, pCmp->param);

    // Preserve any complete byte beyond the block and the unfinished byte.
    const uint32_t nCarry = pDst[0x800];
    const uint32_t nLeft = pCmp->out_bytes - 0x800;
    const uint32_t nPartial = pDst[nLeft + 0x800];
    pCmp->out_bytes = nLeft;
    lmemset((uint32_t*)pDst, 0, sizeof(pCmp->out_buff));
    if (nLeft) {
        pCmp->out_buff[0] = (uint8_t)nCarry;
    }
    if (pCmp->out_bits) {
        pCmp->out_buff[nLeft] = (uint8_t)nPartial;
    }
}

void SortBuffer(TCmpStruct* pCmp, uint8_t* pbStart, uint8_t* pbEnd) {
    uint16_t* const pCounts = pCmp->phash_to_index;
    uint16_t* const pCountEnd = pCounts + _countof(pCmp->phash_to_index);
    unsigned nTotal = 0;
    for (unsigned i = 0; i < _countof(pCmp->phash_to_index); ++i) {
        pCounts[i] = 0;
    }

    uint8_t* p = pbStart;
    do {
        const uint8_t nFirst = *p++;
        ++pCounts[nFirst * 4 + *p * 5];
    } while (p < pbEnd);

    // Turn counts into exclusive ends for the buckets.
    for (uint16_t* pCount = pCounts; pCount < pCountEnd; ++pCount) {
        nTotal += *pCount;
        *pCount = (uint16_t)nTotal;
    }

    // Fill each bucket backwards to keep offsets in input order.
    const uint8_t* pEntry = pbEnd;
    do {
        --pEntry;
        const uint16_t nOffset = (uint16_t)(pEntry - pCmp->work_buff);
        uint16_t& nEnd = pCmp->phash_to_index[pEntry[0] * 4 + pEntry[1] * 5];
        const uint16_t nSlot = --nEnd;
        pCmp->phash_offs[nSlot] = nOffset;
    } while (pEntry > pbStart);
}
