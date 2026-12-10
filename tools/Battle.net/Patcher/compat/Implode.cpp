// Ours: the PKWARE Data Compression Library 1.11 implode that the 2003 Mopaq-API calls directly
// (tools/MoPaq/src/mpqimports.h; BNUpdate 0x4177a0, inside the statically linked Storm). It
// forwards to the PKWARE implode the tree carries (Source/Storm/3rdparty/PKWARE). The Mopaq-API
// test (tools/MoPaq/test) compared the two on every member of the 1.10 and 1.14d patches: the
// output is the same.
#include <stdint.h>

#include "tools/MoPaq/src/mpqimports.h"

struct TCmpStruct;
namespace Storm::_3rdparty::PKWARE::implode {
uint32_t implode(uint32_t (*read_buf)(void *, uint32_t *, void *), void (*write_buf)(void *, uint32_t *, void *),
                 TCmpStruct *work_buf, void *param, uint32_t *type, uint32_t *dsize);
}

unsigned int implode(unsigned int (*read_buf)(char *buf, unsigned int *size, void *param),
                     void (*write_buf)(char *buf, unsigned int *size, void *param), char *work_buf, void *param,
                     unsigned int *type, unsigned int *dsize) {
    return Storm::_3rdparty::PKWARE::implode::implode((uint32_t(*)(void *, uint32_t *, void *))(void *)read_buf,
                                                      (void (*)(void *, uint32_t *, void *))(void *)write_buf,
                                                      (TCmpStruct *)work_buf, param, type, dsize);
}
