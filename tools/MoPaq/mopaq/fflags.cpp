#include <stdio.h>
#include <string.h>
#include <storm.h>

















struct FILEEXT {
    char szExt[260];
    unsigned dwFlags;
    FILEEXT *next;
};

unsigned gdwFileFlags = 0x200;
static FILEEXT *sgpFileExtList;

static const FILEEXT sFileExtTbl[] = {
    {".MPQ", 0},
    {".SMK", 0},
    {".BIK", 0},
    {".AVI", 0},
    {".GIF", 0},
    {".JPG", 0},
    {".MP3", 0},
    {".DCC", 0},
    {".W3M", 0},
};






void fflags_2_str(unsigned dwFlags, char *pszStr, int nLen) {


    if (!pszStr) return;

    typedef struct _t {
        unsigned dwType;
        char szType[256];
    } TYPESTR;
    static TYPESTR TypeTbl[] = {
        {0x100, "PK_COMPRESS"},
        {0x200, "COMPRESS"},
        {0x10000, "ENCRYPT"},
    };


    *pszStr = 0;
    int nNum = 0;
    int nTblLen = sizeof(TypeTbl) / sizeof(TypeTbl[0]);
    for (int idx = 0; idx < nTblLen; idx++)
        if (dwFlags & TypeTbl[idx].dwType) {
            if (nNum++) strcat(pszStr, " + ");
            strcat(pszStr, TypeTbl[idx].szType);
        }
    if (!nNum) strcat(pszStr, "NONE");
}




void fflags_print_types() {
    printf("Registered file types:\n");
    for (FILEEXT *pExt = sgpFileExtList; pExt; pExt = pExt->next) {
        char szType[256];
        fflags_2_str(pExt->dwFlags, szType, 256);
        printf("  %s = %s\n", pExt->szExt, szType);
    }
    printf("\n");
}




static FILEEXT *fflags_find_type(const char *pszExt) {
    FILEEXT *pExt = sgpFileExtList;
    for (; pExt; pExt = pExt->next)
    {
        if (!_stricmp(pExt->szExt, pszExt))
            break;
    }
    return pExt;
}




unsigned *fflags_create_type(const char *pszExt) {
    FILEEXT *pExt;
    if (!(pExt = fflags_find_type(pszExt))) {
        pExt = (FILEEXT *)SMemAlloc(sizeof(FILEEXT), __FILE__, __LINE__, 0);
        strncpy(pExt->szExt, pszExt, 260);
        pExt->next = sgpFileExtList;
        sgpFileExtList = pExt;
        pExt->dwFlags = gdwFileFlags;
    }

    return &pExt->dwFlags;
}




unsigned fflags_get_method(const char *pszFullName) {
    const char *pszTemp;
    const char *pszExt = pszFullName;
    while ((pszTemp = strchr(pszExt, ':')) != NULL)
        pszExt = pszTemp + 1;
    while ((pszTemp = strchr(pszExt, '\\')) != NULL)
        pszExt = pszTemp + 1;

    if ((pszTemp = strrchr(pszExt, '.')) != NULL)
        pszExt = pszTemp;

    const FILEEXT *pExt;


    if (*pszExt == '.' && (pExt = fflags_find_type(pszExt)) != NULL)
        return pExt->dwFlags;

    return gdwFileFlags;
}




void fflags_init() {
    for (int i = 0; i < sizeof(sFileExtTbl) / sizeof(sFileExtTbl[0]); i++) {
        unsigned *pdwFlags = fflags_create_type(sFileExtTbl[i].szExt);
        BC_ASSERT(pdwFlags);
        *pdwFlags = sFileExtTbl[i].dwFlags;
    }
}




void fflags_free() {
    while (sgpFileExtList) {
        FILEEXT *pNext = sgpFileExtList->next;
        SMemFree(sgpFileExtList, __FILE__, __LINE__, 0);
        sgpFileExtList = pNext;
    }
}
