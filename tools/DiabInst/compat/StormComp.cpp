// Ours, not original: the compression calls of the installer's Mopaq-API (Mopaq2000/mpqimports.h),
// forwarded to the tree's 1.14d Storm through tools/MoPaq2024/compat/storm114. SCompCompress goes
// straight to the 1.14d SComp, which implodes type 8 (SCOMP_TYPE_PKWARE) as the 1.00 one does.
// implode is the PKWARE Data Compression Library the tree carries in Source/Storm/3rdparty/PKWARE.
// Only the installer links this file; the uninstaller makes none of these calls.
#include <stdint.h>
#include "mpqimports.h"
#include "tools/MoPaq2024/compat/storm114/Storm114.h"

struct TCmpStruct;
namespace Storm::_3rdparty::PKWARE::implode {
uint32_t implode(uint32_t (*read_buf)(void *, uint32_t *, void *), void (*write_buf)(void *, uint32_t *, void *),
                 TCmpStruct *work_buf, void *param, uint32_t *type, uint32_t *dsize);
}

BOOL STORMAPI SCompCompress(LPVOID dest, LPDWORD destsize, LPCVOID source, DWORD sourcesize, DWORD compressiontypes,
                            DWORD hint, DWORD optimization) {
    uint32_t size = (uint32_t)*destsize;
    BOOL result = storm114::CompCompress(dest, &size, source, sourcesize, compressiontypes, hint, optimization);
    *destsize = size;
    return result;
}

BOOL STORMAPI SCompDecompress(LPVOID dest, LPDWORD destsize, LPCVOID source, DWORD sourcesize) {
    uint32_t size = (uint32_t)*destsize;
    BOOL result = storm114::CompDecompress(dest, &size, source, sourcesize);
    *destsize = size;
    return result;
}

unsigned int implode(unsigned int (*read_buf)(char *buf, unsigned int *size, void *param),
                     void (*write_buf)(char *buf, unsigned int *size, void *param), char *work_buf, void *param,
                     unsigned int *type, unsigned int *dsize) {
    return Storm::_3rdparty::PKWARE::implode::implode((uint32_t(*)(void *, uint32_t *, void *))(void *)read_buf,
                                                      (void (*)(void *, uint32_t *, void *))(void *)write_buf,
                                                      (TCmpStruct *)work_buf, param, type, dsize);
}
