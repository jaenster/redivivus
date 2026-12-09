#include "mounpaq.h"
#include <StormStartup.h>

static HSARCHIVE     sgArchive;
static bool          sgVerifyFiles;
static unsigned long sgLcid;
bool                 sgQuiet;




























static void TransferFile(HSFILE infile, PFILE *outfile) {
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

    OSFILETIME time;
    if (SFileGetFileTime(infile, &time)) {

        if (time.m_value)
            OsSetFileTime(outfile->hFile, NULL, NULL, &time);
    }

    SMemFree(lpBuf, __FILE__, __LINE__, 0);
}




static int ProcessInputFilespec(const char *pszPath) {
    SFileSetLocale(sgLcid);

    HSFILE infile;
    if (!SFileOpenFile(pszPath, &infile))
        app_fatal("Unable to open file '%s' in archive", pszPath);

    const char *pszTemp, *pszName;

    pszName = pszPath;
    while ((pszTemp = strchr(pszName, ':')) != NULL)
        pszName = pszTemp + 1;
    while ((pszTemp = strchr(pszName, '\\')) != NULL)
        pszName = pszTemp + 1;
    if (!*pszName) return 0;

    PFILE *outfile;
    outfile = pf_CreateFile(pszName, GENERIC_WRITE, CREATE_ALWAYS, 0);




    pf_DeleteOnAbort(outfile, 1);


    if (!sgQuiet)
        printf("Extracting %s", pszName);
    TransferFile(infile, outfile);

    unsigned dwCrcMpq = 0, dwCrcFile;

    if (sgVerifyFiles)
        dwCrcMpq = SFileGetFileCrc(infile);

    pf_CloseFile(outfile);
    SFileCloseFile(infile);

    if (sgVerifyFiles) {
        dwCrcFile = SFileCalcFileCrc(pszName);



        if (dwCrcMpq && dwCrcFile && dwCrcMpq != dwCrcFile && !sgQuiet)
            printf(", CRC check failed");
    }
    if (!sgQuiet)
        printf("\n");

    return 1;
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



    app_on_exit(close_io);


    SCmdRegisterArgument(SCMD_TYPE_NUMERIC, (unsigned)-1, "l", &sgLcid, sizeof(sgLcid), 0, 0, NULL);
    SCmdRegisterArgument(0x00000000, (unsigned)-1, "v", &sgVerifyFiles, sizeof(sgVerifyFiles), 1, (unsigned)-1, NULL);
    SCmdRegisterArgument(0x00000000, (unsigned)-1, "q", &sgQuiet, sizeof(sgQuiet), 1, (unsigned)-1, NULL);
    SCmdRegisterArgument(SCMD_ARG_REQUIRED | SCMD_TYPE_STRING, (unsigned)-1, NULL, szFile, sizeof(szFile), 0, 0, open_infile);
    SCmdProcessCommandLine(ProcessInputFilespec, NULL, SCMD_NONE);
}




void usage(void) {
    printf("\nMOUNPAQ Version 4.01 " __DATE__ "\n"
           "Copyright (C) 1996-2001, Blizzard Entertainment.  All rights reserved.\n"
           "\n"
           "Usage:\n"
           "    mounpaq [options] <infile>[.MPQ] <filename> [<filename>...]\n"
           "\n"
           "    -q            quiet\n"
           "    -l<locale>    specify the locale ID to extract subsequent file(s) with\n"
           "    -v            verify file(s) extracted (if CRCs known)\n"
           "                      Note that files using lossy compression will fail,\n"
           "                      .WAV files often use lossy compression.\n"
           "    -c            extract the compressed data\n"
           "\n"
           "Extracts specified file(s) to the current directory\n"
           "\n"
           );

}





int bcMain(int argc, char **argv) {
    app_init();
    if (argc == 1) {
        usage();
        return 1;
    }
    setup_io(argc, argv);
    app_exit(0);
    return 0;
}
