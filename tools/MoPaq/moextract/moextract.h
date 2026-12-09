#ifndef MOEXTRACT_H
#define MOEXTRACT_H

#include <windows.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <storm.h>

#define ASSERT(x)  ((x) ? (void)0 : app_fail(__FILE__, __LINE__))

void app_init(void);
void app_exit(int nExitVal);
void app_on_exit(void (*fnExit)(int));
void app_remove_exit(void (*fnExit)(int));
void app_message(const char *pszFmt, const va_list varargs);
void app_fatal(const char *pszFmt, ...);
void app_fail(const char *pszFile, int nLine);

void usage(void);





















struct PFILE {
    HOSFILE       hFile;
    PFILE        *pNext;
    char          szFileName[MAX_PATH];
    unsigned char bDeleteOnAbort;
};

void     pf_FileError(const char *pszMsg, const char *pszFileName);
PFILE   *pf_CreateFile(const char *pszFileName, unsigned dwDesiredAccess, unsigned dwCreationDistribution, unsigned dwFlagsAndAttributes);
void     pf_DeleteOnAbort(PFILE *pf, unsigned char bDelete);
void     pf_CloseFile(PFILE *pf);
void     pf_DeleteFile(PFILE *pf);
unsigned pf_ReadFile(PFILE *pf, void *lpBuffer, unsigned lBytes);
void     pf_WriteFile(PFILE *pf, void *lpBuffer, unsigned lBytes);
unsigned pf_GetFileSize(PFILE *pf);
unsigned pf_SetFilePointer(PFILE *pf, int lPos, unsigned dwMethod);

#endif
