// stdio.h: ours. The ISO C declarations the installer uses from the Metrowerks C library (MSL), for the
// bare PowerPC compile only (cmake/powerpc-clang.cmake, test/), where no C library headers exist.
// Other builds use their own C library's header. The MSL code itself is library code, not rebuilt.
#ifndef SI_LIBC_STDIO_H
#define SI_LIBC_STDIO_H
#include <stddef.h>
#include <stdarg.h>
#ifdef __cplusplus
extern "C" {
#endif
int sprintf(char *dst, const char *format, ...);
int snprintf(char *dst, size_t n, const char *format, ...);
int vsprintf(char *dst, const char *format, va_list args);
int vsnprintf(char *dst, size_t n, const char *format, va_list args);
int sscanf(const char *src, const char *format, ...);
#ifdef __cplusplus
}
#endif
#endif
