// ctype.h: ours. The ISO C declarations the installer uses from the Metrowerks C library (MSL), for the
// bare PowerPC compile only (cmake/powerpc-clang.cmake, test/), where no C library headers exist.
// Other builds use their own C library's header. The MSL code itself is library code, not rebuilt.
#ifndef SI_LIBC_CTYPE_H
#define SI_LIBC_CTYPE_H
#ifdef __cplusplus
extern "C" {
#endif
int toupper(int c);
int tolower(int c);
int isdigit(int c);
int isspace(int c);
int isalpha(int c);
int isalnum(int c);
int isxdigit(int c);
int isupper(int c);
int islower(int c);
int isprint(int c);
#ifdef __cplusplus
}
#endif
#endif
