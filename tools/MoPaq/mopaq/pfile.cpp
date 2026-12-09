#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <storm.h>
#include "pfile.h"

static PFILE *sgpFileHead;












void pf_FileError(const char *pszMsg, const char *pszFileName) {
    LPWSTR lpMsg;

    FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM,
                   NULL,
                   GetLastError(),
                   MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT),
                   (LPWSTR)&lpMsg,
                   0,
                   NULL);



    fprintf(stderr, "%hs\n%ls\nfile: %hs\n", pszMsg, lpMsg, pszFileName);
    LocalFree(lpMsg);
    exit(1);
}








PFILE *pf_CreateFile(const char *pszFileName, unsigned dwDesiredAccess, unsigned dwCreationDistribution, unsigned dwFlagsAndAttributes) {
    PFILE *pf;


    BC_ASSERT(pszFileName);
    pf = (PFILE *)SMemAlloc(sizeof(PFILE), __FILE__, __LINE__, 0);
    *pf = PFILE();
    pf->bDeleteOnAbort = 0;
    if (!_fullpath(pf->szFileName, pszFileName, 260)) {
        fprintf(stderr, "Invalid path: %s", pszFileName);
        exit(1);
    }

    pf->hFile = OsCreateFile(pf->szFileName,
                             dwDesiredAccess,
                             (dwDesiredAccess == OS_GENERIC_READ) ? OS_FILE_SHARE_READ : 0,
                             dwCreationDistribution,
                             dwFlagsAndAttributes);


    if (pf->hFile == HOSFILE_INVALID) switch (dwCreationDistribution) {
        case OS_CREATE_NEW:
        case OS_CREATE_ALWAYS:
        case OS_OPEN_ALWAYS:

            pf_FileError("unable to create file", pszFileName);
            break;

        case OS_OPEN_EXISTING:
        case OS_TRUNCATE_EXISTING:
        default:
            pf_FileError("unable to open file", pszFileName);
    }



    pf->pNext = sgpFileHead;
    sgpFileHead = pf;

    return pf;
}




void pf_CloseFile(PFILE *pf) {

    BC_ASSERT(pf);


    BC_ASSERT(pf->hFile != HOSFILE_INVALID);
    OsCloseFile(pf->hFile);
    pf->hFile = HOSFILE_INVALID;


    PFILE **ppList = &sgpFileHead;
    while (*ppList) {
        if (*ppList == pf) {
            *ppList = pf->pNext;
            break;
        }
        ppList = &(*ppList)->pNext;
    }


    pf->pNext = NULL;
    pf->bDeleteOnAbort = 0;
    SMemFree(pf, __FILE__, __LINE__, 0);
}




void pf_DeleteFile(PFILE *pf) {
    char szFileName[260];

    BC_ASSERT(pf);
    strcpy(szFileName, pf->szFileName);
    pf_CloseFile(pf);
    OsDeleteFile(szFileName);
}




unsigned pf_ReadFile(PFILE *pf, void *lpBuffer, unsigned lBytes) {

    BC_ASSERT(pf && lpBuffer);
    if (!OsReadFile(pf->hFile, lpBuffer, lBytes, (unsigned long *)&lBytes))
        pf_FileError("file read error", pf->szFileName);
    return lBytes;
}




void pf_WriteFile(PFILE *pf, void *lpBuffer, unsigned lBytes) {
    unsigned long lWritten;
    BC_ASSERT(pf && lpBuffer);
    if (!OsWriteFile(pf->hFile, lpBuffer, lBytes, &lWritten) ||
        lWritten != lBytes)
        pf_FileError("file write error", pf->szFileName);
}




unsigned pf_GetFileSize(PFILE *pf) {
    unsigned __int64 lLen;
    BC_ASSERT(pf);

    if ((lLen = OsGetFileSize(pf->hFile, (unsigned __int64)-1)) == (unsigned __int64)-1)
        pf_FileError("file getsize error", pf->szFileName);
    return (unsigned)lLen;
}




unsigned pf_SetFilePointer(PFILE *pf, int lPos, unsigned dwMethod) {
    BC_ASSERT(pf);
    unsigned __int64 pos = OsSetFilePointer(pf->hFile, lPos, dwMethod);
    if (pos == OS_INVALID_SET_FILE_POINTER)
        pf_FileError("file seek error", pf->szFileName);
    return (unsigned)pos;
}
