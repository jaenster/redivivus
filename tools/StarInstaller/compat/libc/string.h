// string.h: ours. The ISO C declarations the installer uses from the Metrowerks C library (MSL), for the
// bare PowerPC compile only (cmake/powerpc-clang.cmake, test/), where no C library headers exist.
// Other builds use their own C library's header. The MSL code itself is library code, not rebuilt.
#ifndef SI_LIBC_STRING_H
#define SI_LIBC_STRING_H
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
void *memcpy(void *dst, const void *src, size_t n);
void *memmove(void *dst, const void *src, size_t n);
void *memset(void *dst, int c, size_t n);
void *memchr(const void *s, int c, size_t n);
int memcmp(const void *a, const void *b, size_t n);
size_t strlen(const char *s);
char *strcpy(char *dst, const char *src);
char *strncpy(char *dst, const char *src, size_t n);
char *strcat(char *dst, const char *src);
char *strncat(char *dst, const char *src, size_t n);
int strcmp(const char *a, const char *b);
int strncmp(const char *a, const char *b, size_t n);
char *strchr(const char *s, int c);
char *strrchr(const char *s, int c);
char *strstr(const char *s, const char *find);
size_t strspn(const char *s, const char *set);
size_t strcspn(const char *s, const char *set);
#ifdef __cplusplus
}
#endif
#endif
