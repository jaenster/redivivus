// time.h: ours. The ISO C declarations the installer uses from the Metrowerks C library (MSL), for the
// bare PowerPC compile only (cmake/powerpc-clang.cmake, test/), where no C library headers exist.
// Other builds use their own C library's header. The MSL code itself is library code, not rebuilt.
#ifndef SI_LIBC_TIME_H
#define SI_LIBC_TIME_H
#ifdef __cplusplus
extern "C" {
#endif
// MSL's time_t on the Mac is an unsigned 32-bit count of seconds since 1900.
typedef unsigned int time_t;
time_t time(time_t *t);
#ifdef __cplusplus
}
#endif
#endif
