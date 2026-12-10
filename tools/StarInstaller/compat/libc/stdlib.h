// stdlib.h: ours. The ISO C declarations the installer uses from the Metrowerks C library (MSL), for the
// bare PowerPC compile only (cmake/powerpc-clang.cmake, test/), where no C library headers exist.
// Other builds use their own C library's header. The MSL code itself is library code, not rebuilt.
#ifndef SI_LIBC_STDLIB_H
#define SI_LIBC_STDLIB_H
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
long strtol(const char *s, char **end, int base);
unsigned long strtoul(const char *s, char **end, int base);
int atoi(const char *s);
long atol(const char *s);
size_t wcstombs(char *dst, const wchar_t *src, size_t n);
void exit(int status);
int atexit(void (*func)(void));
void *malloc(size_t n);
void free(void *p);
int abs(int v);
#ifdef __cplusplus
}
#endif
#endif
