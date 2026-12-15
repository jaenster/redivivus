// Stream writer for the private VC8 layout build. Share the two paths
// that write an end marker, including the empty-input case.

static inline void WriteSymbol(TCmpStruct* pCmp, uint32_t nSymbol) {
    OutputBits(pCmp, pCmp->nChBits[nSymbol], pCmp->nChCodes[nSymbol]);
}

static inline void FinishOutput(TCmpStruct* pCmp) {
    WriteSymbol(pCmp, 0x305);
    if (pCmp->out_bits) {
        ++pCmp->out_bytes;
    }
    pCmp->write_buf(pCmp->out_buff, &pCmp->out_bytes, pCmp->param);
}

void WriteCmpData(TCmpStruct* pCmp) {
    // A 4 KiB dictionary needs two passes before the full history is available.
    int nPass = 0;
    BOOL bEndOfInput = FALSE;
    uint8_t* pWindow = pCmp->work_buff + pCmp->dsize_bytes + 0x204;
    pCmp->out_buff[0] = (uint8_t)pCmp->ctype;
    pCmp->out_buff[1] = (uint8_t)pCmp->dsize_bits;
    pCmp->out_bytes = 2;
    lmemset((uint32_t*)(pCmp->out_buff + 2), 0, 0x800);
    pCmp->out_bits = 0;
    for (;;) {
        uint32_t nLeft = 0x1000;
        uint32_t nTotal = 0;
        do {
            uint32_t nRequest = nLeft;
            uint8_t* pInput = pCmp->work_buff + pCmp->dsize_bytes + 0x204 + nTotal;
            const uint32_t nRead = pCmp->read_buf(pInput, &nRequest, pCmp->param);
            if (!nRead) {
                if (!nTotal && !nPass) {
                    FinishOutput(pCmp);
                    return;
                }
                bEndOfInput = TRUE;
                break;
            }
            nTotal += nRead;
            nLeft -= nRead;
        } while (nLeft);
        const uint32_t nDictSize = pCmp->dsize_bytes;
        uint8_t* pEnd = pCmp->work_buff + nDictSize + nTotal;
        if (bEndOfInput) {
            pEnd += 0x204;
        }

        if (!nPass) {
            SortBuffer(pCmp, pWindow, pEnd + 1);
            ++nPass;
            if (pCmp->dsize_bytes != 0x1000) {
                ++nPass;
            }
        } else if (nPass == 1) {
            SortBuffer(pCmp, pWindow + 0x204 - nDictSize, pEnd + 1);
            ++nPass;
        } else {
            SortBuffer(pCmp, pWindow - nDictSize, pEnd + 1);
        }

        while (pWindow < pEnd) {
            uint32_t nLength = FindRep(pCmp, pWindow);
            while (nLength != 0 && (nLength != 2 || pCmp->distance < 0x100)) {
                if (bEndOfInput && nLength > (uint32_t)(pEnd - pWindow)) {
                    nLength = (uint32_t)(pEnd - pWindow);
                    break;
                }
                if (nLength >= 8 || pWindow + 1 >= pEnd) {
                    break;
                }
                // Look ahead one byte. Keep the current distance if the next match loses.
                const uint32_t nDistance = pCmp->distance;
                const uint32_t nNext = FindRep(pCmp, pWindow + 1);
                if (nNext <= nLength || (nNext == nLength + 1 && nDistance <= 0x80)) {
                    pCmp->distance = nDistance;
                    break;
                }
                WriteSymbol(pCmp, *pWindow++);
                nLength = nNext;
            }
            if (nLength < 2 || (nLength == 2 && pCmp->distance >= 0x100)) {
                WriteSymbol(pCmp, *pWindow++);
                continue;
            }
            pWindow += nLength;
            WriteSymbol(pCmp, nLength + 0xfe);
            if (nLength == 2) {
                const uint32_t nIndex = pCmp->distance >> 2;
                OutputBits(pCmp, pCmp->dist_bits[nIndex], pCmp->dist_codes[nIndex]);
                OutputBits(pCmp, 2, pCmp->distance & 3);
            } else {
                const uint32_t nIndex = pCmp->distance >> pCmp->dsize_bits;
                OutputBits(pCmp, pCmp->dist_bits[nIndex], pCmp->dist_codes[nIndex]);
                OutputBits(pCmp, pCmp->dsize_bits, pCmp->distance & pCmp->dsize_mask);
            }
        }
        if (bEndOfInput) {
            break;
        }
        pWindow -= 0x1000;
        implode::lmemcpy((uint32_t*)pCmp->work_buff, (uint32_t*)(pCmp->work_buff + 0x1000),
                         pCmp->dsize_bytes + 0x204);
    }

    FinishOutput(pCmp);
}
