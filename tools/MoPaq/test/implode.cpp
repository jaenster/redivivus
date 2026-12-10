// Ours: the PKWARE implode the rebuilt Mopaq-API calls (mpqimports.h), for the test. The patcher's
// compat layer has no implode; it is forwarded here to the tree's (Source/Storm/3rdparty/PKWARE), or
// to the 2003 one inside the mapped BNUpdate image when mopaq2003test sets g_origimplode. The Storm
// calls go to the patcher's real compat (compat/Storm.cpp), which run.sh links.
#include <stdint.h>
#include "mpqimports.h"

extern void *g_origimplode;

struct TCmpStruct;
namespace Storm::_3rdparty::PKWARE::implode {
uint32_t implode(uint32_t (*read_buf)(void *, uint32_t *, void *), void (*write_buf)(void *, uint32_t *, void *),
                 TCmpStruct *work_buf, void *param, uint32_t *type, uint32_t *dsize);
}

typedef unsigned int (*IMPLODE)(unsigned int (*)(char *, unsigned int *, void *), void (*)(char *, unsigned int *, void *),
                                char *, void *, unsigned int *, unsigned int *);

unsigned int implode(unsigned int (*read_buf)(char *buf, unsigned int *size, void *param),
                     void (*write_buf)(char *buf, unsigned int *size, void *param), char *work_buf, void *param,
                     unsigned int *type, unsigned int *dsize) {
    if (g_origimplode)
        return ((IMPLODE)g_origimplode)(read_buf, write_buf, work_buf, param, type, dsize);
    return Storm::_3rdparty::PKWARE::implode::implode((uint32_t(*)(void *, uint32_t *, void *))(void *)read_buf,
                                                      (void (*)(void *, uint32_t *, void *))(void *)write_buf,
                                                      (TCmpStruct *)work_buf, param, type, dsize);
}
