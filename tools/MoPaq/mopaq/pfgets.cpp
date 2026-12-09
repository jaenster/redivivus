#include <storm.h>
#include "pfile.h"












bool pf_FileGets(char *pszBuf, int lLen, PFILE *pf) {
    BC_ASSERT(pf && pszBuf);
    BC_ASSERT(lLen > 1);
    if ((lLen = pf_ReadFile(pf, pszBuf, lLen - 1)) == 0)
        return false;


    while (lLen) {
        lLen--;
        if (*pszBuf == '\r' || *pszBuf == '\n' || *pszBuf == 0x1A)
            break;
        pszBuf++;
    }


    *pszBuf++ = 0;


    while (lLen) {
        if (*pszBuf == '\r' || *pszBuf == '\n' || *pszBuf == 0x1A) {
            lLen--;
            pszBuf++;
        }
        else {
            break;
        }
    }


    if (lLen) pf_SetFilePointer(pf, -lLen, OS_FILE_CURRENT);

    return true;
}
