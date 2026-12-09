#pragma once











struct PFILE {
    HOSFILE hFile;
    PFILE *pNext;
    char szFileName[260];
    unsigned char bDeleteOnAbort;
};

void pf_FileError(const char *pszMsg, const char *pszFileName);
PFILE *pf_CreateFile(const char *pszFileName, unsigned dwDesiredAccess, unsigned dwCreationDistribution, unsigned dwFlagsAndAttributes);
void pf_CloseFile(PFILE *pf);
void pf_DeleteFile(PFILE *pf);
unsigned pf_ReadFile(PFILE *pf, void *lpBuffer, unsigned lBytes);
void pf_WriteFile(PFILE *pf, void *lpBuffer, unsigned lBytes);
unsigned pf_GetFileSize(PFILE *pf);
unsigned pf_SetFilePointer(PFILE *pf, int lPos, unsigned dwMethod);
bool pf_FileGets(char *pszBuf, int lLen, PFILE *pf);
