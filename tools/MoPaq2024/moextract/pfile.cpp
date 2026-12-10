#include "moextract.h"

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



    app_fatal("%s\n%ls\nfile: %s\n", pszMsg, lpMsg, pszFileName);
}






static void pf_ExitHdlr(int nExitVal) {
    while (sgpFileHead) {
        PFILE *pf = sgpFileHead;
        sgpFileHead = sgpFileHead->pNext;

        if (pf->bDeleteOnAbort && nExitVal)
            pf_DeleteFile(pf);
        else
            pf_CloseFile(pf);
    }
}







void pf_DeleteOnAbort(PFILE *pf, unsigned char bDelete) {
    ASSERT(pf);
    static unsigned char sbInstalledHandler;

    if (!sbInstalledHandler) {
        app_on_exit(pf_ExitHdlr);
        sbInstalledHandler = 1;
    }

    pf->bDeleteOnAbort = bDelete;
}








PFILE *pf_CreateFile(const char *pszFileName, unsigned dwDesiredAccess, unsigned dwCreationDistribution, unsigned dwFlagsAndAttributes) {
    PFILE *pf;


    ASSERT(pszFileName);
    pf = (PFILE *)SMemAlloc(sizeof(PFILE), __FILE__, __LINE__, 0);
    *pf = PFILE();
    pf->bDeleteOnAbort = 0;
    if (!_fullpath(pf->szFileName, pszFileName, MAX_PATH))
        app_fatal("Invalid path: %s", pszFileName);

    pf->hFile = OsCreateFile(pf->szFileName,
                             dwDesiredAccess,
                             (dwDesiredAccess == GENERIC_READ) ? FILE_SHARE_READ : 0,
                             dwCreationDistribution,
                             dwFlagsAndAttributes);


    if (pf->hFile == (HOSFILE)INVALID_HANDLE_VALUE) switch (dwCreationDistribution) {
        case CREATE_NEW:
        case CREATE_ALWAYS:
        case OPEN_ALWAYS:

            pf_FileError("unable to create file", pszFileName);
            break;

        case OPEN_EXISTING:
        case TRUNCATE_EXISTING:
        default:
            pf_FileError("unable to open file", pszFileName);
            break;
    }


    pf->pNext = sgpFileHead;
    sgpFileHead = pf;

    return pf;
}




void pf_CloseFile(PFILE *pf) {
    PFILE **ppList;
    ASSERT(pf);


    ASSERT(pf->hFile != (HOSFILE)INVALID_HANDLE_VALUE);
    OsCloseFile(pf->hFile);
    pf->hFile = (HOSFILE)INVALID_HANDLE_VALUE;


    ppList = &sgpFileHead;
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
    char szFileName[MAX_PATH];

    ASSERT(pf);
    strcpy(szFileName, pf->szFileName);
    pf_CloseFile(pf);
    OsDeleteFile(szFileName);
}




unsigned pf_ReadFile(PFILE *pf, void *lpBuffer, unsigned lBytes) {

    ASSERT(pf && lpBuffer);
    if (!OsReadFile(pf->hFile, lpBuffer, lBytes, (unsigned long *)&lBytes))
        pf_FileError("file read error", pf->szFileName);
    return lBytes;
}




void pf_WriteFile(PFILE *pf, void *lpBuffer, unsigned lBytes) {
    unsigned long lWritten;
    ASSERT(pf && lpBuffer);
    if (!OsWriteFile(pf->hFile, lpBuffer, lBytes, &lWritten)
        || lWritten != lBytes)
        pf_FileError("file write error", pf->szFileName);
}




unsigned pf_GetFileSize(PFILE *pf) {
    unsigned __int64 lLen;
    ASSERT(pf);

    if ((lLen = OsGetFileSize(pf->hFile, (unsigned __int64)-1)) == (unsigned __int64)-1)
        pf_FileError("file getsize error", pf->szFileName);
    return (unsigned)lLen;
}




unsigned pf_SetFilePointer(PFILE *pf, int lPos, unsigned dwMethod) {
    ASSERT(pf);
    unsigned __int64 pos = OsSetFilePointer(pf->hFile, lPos, dwMethod);
    if (pos == (unsigned __int64)-1)
        pf_FileError("file seek error", pf->szFileName);
    return (unsigned)pos;
}
