#include "moextract.h"
#include <StormStartup.h>

static HSARCHIVE sgArchive;
static bool      sgVerifyFiles;
static char      sgszListFile[MAX_PATH] = "(listfile)";
static char      sgszCurrentDirectory[MAX_PATH];




























static void TransferFile(HSFILE infile, PFILE *outfile) {
    OSFILETIME time;
    unsigned dwFileSize = SFileGetFileSize(infile, NULL);
    void *lpBuf = SMemAlloc(0x4000, __FILE__, __LINE__, 0);

    while (dwFileSize) {
        unsigned long dwBytesRead;
        unsigned dwBytes = min(dwFileSize, 0x4000);
        SFileReadFile(infile, lpBuf, dwBytes, &dwBytesRead, NULL);

        if (dwBytesRead != dwBytes)
            app_fatal("SFILE Read error\n%d %d", dwBytesRead, dwBytes);

        pf_WriteFile(outfile, lpBuf, dwBytes);
        dwFileSize -= dwBytes;
    }


    if (SFileGetFileTime(infile, &time)) {

        if (time.m_value)
            OsSetFileTime(outfile->hFile, NULL, NULL, &time);
    }

    SMemFree(lpBuf, __FILE__, __LINE__, 0);
}



static bool exists(const char *szPath) {
    return OsGetFileAttributes(szPath) != INVALID_FILE_ATTRIBUTES;
}



static void extract_file(const char *pszPath) {
    char *pszTemp, szPath[MAX_PATH];
    const char *pszName;
    printf("Extracting '%s':", pszPath);

    PFILE *outfile;
    HSFILE infile;
    if (!SFileOpenFile(pszPath, &infile)) {
        printf(" Can't find file '%s'\n", pszPath);
        return;
    }

    strcpy(szPath, sgszCurrentDirectory);
    strcat(szPath, "\\");
    strcat(szPath, pszPath);


    pszTemp = szPath;
    pszName = szPath;
    while ((pszTemp = strchr(pszTemp, '\\')) != NULL) {
        char c = *++pszTemp;
        *pszTemp = 0;
        if (!exists(pszName))
            OsCreateDirectory(pszName, 0, 0);
        *pszTemp = c;
    }


    outfile = pf_CreateFile(szPath, GENERIC_WRITE, CREATE_ALWAYS, 0);



    pf_DeleteOnAbort(outfile, 1);


    TransferFile(infile, outfile);
    printf(" ...done");

    unsigned dwCrcMpq = 0, dwCrcFile;

    if (sgVerifyFiles)
        dwCrcMpq = SFileGetFileCrc(infile);

    pf_CloseFile(outfile);
    SFileCloseFile(infile);

    if (sgVerifyFiles) {
        dwCrcFile = SFileCalcFileCrc(pszPath);


        if (dwCrcMpq && dwCrcFile && dwCrcMpq != dwCrcFile)
            printf(", CRC check failed");
    }
    printf("\n");
}



static void extract_all_files(void) {
    unsigned char *pBuffer;
    unsigned dwLen;
    unsigned long bytes;
    HSFILE listfile;
    char *end;
    if (!SFileOpenFile(sgszListFile, &listfile))
        app_fatal("Unable to open list file '%s' in archive", sgszListFile);



    dwLen = SFileGetFileSize(listfile, NULL);
    pBuffer = (unsigned char *)SMemAlloc(dwLen + 1, __FILE__, __LINE__, 0);
    SFileReadFile(listfile, pBuffer, dwLen, &bytes, NULL);
    ASSERT(bytes == dwLen);


    pBuffer[dwLen] = 0;



    for (const char *curr = (const char *)pBuffer;
         curr && *curr && curr < (const char *)(pBuffer + dwLen);
         curr = end) {


        end = (char *)strpbrk(curr, ";\r\n");
        if (end)
            *end++ = 0;


        extract_file(curr);


        if (end)
            end += strspn(end, ";\r\n");
    }

    SMemFree(pBuffer, __FILE__, __LINE__, 0);
    SFileCloseFile(listfile);
}



static void path_add_extension(char *pszName, const char *pszExt) {
    ASSERT(pszName && pszExt);
    char szDrive[4], szDir[MAX_PATH], szName[MAX_PATH], szExt[5];
    _splitpath(pszName, szDrive, szDir, szName, szExt);
    if (!szExt[0]) _makepath(pszName, szDrive, szDir, szName, pszExt);
}



static int open_infile(CMDPARAMSPTR argtype, const char *pArg) {


    char *pszFile = (char *)pArg;
    path_add_extension(pszFile, ".MPQ");

    if (!SFileOpenArchive(pszFile, 0, 0, &sgArchive))
        app_fatal("Unable to open archive %s\n", pszFile);
    return 1;
}




static void close_io(int nExitVal) {


    if (sgArchive && !SFileCloseArchive(sgArchive))
        app_fatal("Unable to close archive file");
}




static void setup_io(int argc, char **argv) {
    char szFile[MAX_PATH];
    char szDir[MAX_PATH];


    app_on_exit(close_io);


    SCmdRegisterArgument(0x00000000, (unsigned)-1, "v", &sgVerifyFiles, sizeof(sgVerifyFiles), 1, (unsigned)-1, NULL);
    SCmdRegisterArgument(SCMD_ARG_REQUIRED | SCMD_TYPE_STRING, (unsigned)-1, NULL, szFile, sizeof(szFile), 0, 0, open_infile);
    SCmdRegisterArgument(SCMD_ARG_OPTIONAL | SCMD_TYPE_STRING, (unsigned)-1, NULL, sgszListFile, sizeof(sgszListFile), 0, 0, NULL);

    SCmdProcessCommandLine(NULL, NULL, SCMD_NONE);

    SFileEnableDirectAccess(SFILE_DIRECT_ENABLE_RELATIVE);


    OsGetCurrentDirectory(MAX_PATH, szDir);
    SFileSetBasePath(szDir);
}




void usage(void) {
    printf("\nMOEXTRACT Version 4.01 " __DATE__ "\n"
           "Copyright (C) 1996-2001, Blizzard Entertainment.  All rights reserved.\n"
           "\n"
           "Usage:\n"
           "    moextract [options] <infile>[.MPQ] [<listfile>]\n"
           "\n"
           "    -v    verify file(s) extracted (if CRCs known)\n"
           "              Note that files using lossy compression will fail,\n"
           "              .WAV files often use lossy compression.\n"
           "\n"
           "Extracts all file from the specified .MPQ to the current directory\n"
           "while preserving their directory tree. The .MPQ must have a listfile.\n"
           "The default name for the listfile is (listfile). The listfile must have\n"
           "the names of the files in the .MPQ with relative paths specified.\n"
           );


}





int bcMain(int argc, char **argv) {
    app_init();
    if (argc == 1) {
        usage();
        return 1;
    }
    setup_io(argc, argv);
    OsGetCurrentDirectory(MAX_PATH, sgszCurrentDirectory);
    extract_all_files();
    app_exit(0);
    return 0;
}
