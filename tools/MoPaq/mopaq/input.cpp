#include <stdio.h>
#include <stdlib.h>
#include <storm.h>
#include "pfile.h"
extern unsigned gdwFileFlags;
void fflags_init();
void fflags_free();
void fflags_print_types();
unsigned *fflags_create_type(const char *pszExt);
int ProcessInputFilespec(const char *pszFileSpec);
int gbListFile = 1;
int gbAttribFile = 1;
unsigned gdwWavCompressLevel = 2;
unsigned gdwAttribFlags = 3;
int gbVerbose;
int gbQuiet;
int gbSignature;
int gbAddFiles;
int gbFreshenFiles;
int gbUseArchiveTimestamp;
int gbUseArchiveChecksum;
int gbDeleteFiles;
int gbStorePaths;
unsigned gdwInitialHashSize;
unsigned gdwPaddingSize;
int gbCompatible;
int gbCompactArchive;
int gbRecurseAlways;
int gbUseZlib;
unsigned gdwOptimization;
unsigned long gLcid;
PFILE *giORDER;
PFILE *giHARDLINK;
char gszArchiveName[260];
char gszKeyFile[260];
char gszPrependFile[260];
char gszCustomRoot[260];
static const char sgszBanner[] =
    "\nMOPAQ   Archive Create/Update Utility  Version 4.20  " __DATE__ "\n"
    "Copyright (C) 1996-2003, Blizzard Entertainment.  All rights reserved.\n\n";
































void usage() {
    printf(
        "Usage:\n"
        "    mopaq [options] <outfile>[.MPQ] [<filespec> [<filespec>...]]\n"
        "    mopaq [options] @cmdfile\n"
        "\n"
        "    -?            show this help\n"
        "    -a            add files to existing .MPQ archive\n"
        "    -b[+|-]       enable/disable datetime attrib section for archive [default = enabled]\n"
        "    -c[+|-]       enable/disable compression [default = enabled]\n"
        "    -c[+|-]<ext>  force/disable compression for files with extension <ext>\n"
        "    -C            use compatible compression and encryption\n"
        "    -d            delete files from existing .MPQ archive\n"
        "    -e[+|-]       enable/disable encryption  [default = enabled]\n"
        "    -e[+|-]<ext>  force/disable encryption for files with extension <ext>\n"
        "    -f[f|c]       freshen files in existing .MPQ archive\n"
        "                      f = use internal .MPQ archive filetimes [default = off]\n"
        "                      c = use internal .MPQ archive checksums [default = off]\n"
        "    -h<value>     specify hash table size\n"
        "    -l[+|-]       build file list into .MPQ archive [default = on]\n"
        "    -L<value>     specify the locale ID to store subsequent files with\n"
        "    -n<file>      create hardlinks in outfile using <file>\n"
        "    -o<file>      order files in outfile using <file>\n"
        "    -O<value>     specify file compression level:\n"
        "                      0 = default compression quality\n"
        "                      1 = favor size\n"
        "                      2 = favor speed\n"
        "    -p<file>      prepend file to .MPQ archive\n"
        "    -P<value>     prepend <value> bytes of data to .MPQ archive\n"
        "    -q            quiet mode\n"
        "    -r[+|-]       store specified pathnames [default = off]\n"
        "    -R            always recurse subdirectories\n"
        "    -s<file>      sign .MPQ archive using key in <file>\n"
        "    -t            perform compacting (removes free space in the archive)\n"
        "    -v            verbose mode (good for piping to a file)\n"
        "    -x[+|-]       build file attributes into .MPQ archive [default = on]\n"
        "    -z<value>     specify .WAV file compression level for subsequent files:\n"
        "                      0 = normal non-lossy compression (if enabled)\n"
        "                      1 = favor size\n"
        "                      2 = normal (default)\n"
        "                      3 = favor quality\n"
        "    -Z            use Zlib compression instead of PKWare (better compression)\n"
    );
}



static int order_open(CMDPARAMS *ptr, const char *argData) {


    giORDER = pf_CreateFile(argData,
                            OS_GENERIC_READ,
                            OS_OPEN_EXISTING,
                            OS_FILE_FLAG_SEQUENTIAL_SCAN);


    return 1;
}



static int hardlink_open(CMDPARAMS *ptr, const char *argData) {


    giHARDLINK = pf_CreateFile(argData,
                               OS_GENERIC_READ,
                               OS_OPEN_EXISTING,
                               OS_FILE_FLAG_SEQUENTIAL_SCAN);


    return 1;
}




static int key_open(CMDPARAMS *ptr, const char *argData) {



    HOSFILE hKeyFile = OsCreateFile(argData,
                                    OS_GENERIC_READ,
                                    0,
                                    OS_OPEN_EXISTING,
                                    OS_FILE_ATTRIBUTE_NORMAL);


    if (hKeyFile == HOSFILE_INVALID) {
        fprintf(stderr, "Signature file '%s' does not exist\n", argData);
        exit(1);
    }
    OsCloseFile(hKeyFile);
    gbSignature = 1;
    return 1;
}



static int prepend_open(CMDPARAMS *ptr, const char *argData) {



    HOSFILE hPreFile = OsCreateFile(argData,
                                    OS_GENERIC_READ,
                                    0,
                                    OS_OPEN_EXISTING,
                                    OS_FILE_ATTRIBUTE_NORMAL);


    if (hPreFile == HOSFILE_INVALID) {
        fprintf(stderr, "Prepend file '%s' does not exist\n", argData);
        exit(1);
    }
    OsCloseFile(hPreFile);
    return 1;
}



static unsigned *get_ext_flags(const char *pszArg, bool *pbState) {


    if (*pszArg == '+') {
        pszArg++;
        *pbState = true;
    }
    else if (*pszArg == '-') {
        pszArg++;
        *pbState = false;
    }



    if (*pszArg == '.')
        return fflags_create_type(pszArg);
    else if (*pszArg) {
        fprintf(stderr, "Invalid file extension '%s'\n", pszArg);
        exit(1);
    }
    return &gdwFileFlags;
}



static unsigned *get_attrib_flags(const char *pszArg, bool *pbState) {


    if (*pszArg == '+') {
        pszArg++;
        *pbState = true;
    }
    else if (*pszArg == '-') {
        pszArg++;
        *pbState = false;
    }
    return &gdwAttribFlags;
}



static int fix_timestamp(CMDPARAMS *ptr, const char *argData) {


    bool bState = true;
    unsigned *pdwFlags = get_attrib_flags(argData, &bState);

    if (bState)
        *pdwFlags |= 2;
    else
        *pdwFlags &= ~2;

    return 1;
}



static int fix_encryption(CMDPARAMS *ptr, const char *argData) {


    bool bState = true;
    unsigned *pdwFlags = get_ext_flags(argData, &bState);

    if (bState)
        *pdwFlags |= gdwFileFlags & 0xF0000;
    else
        *pdwFlags &= ~0xF0000;

    return 1;
}




static int fix_compression(CMDPARAMS *ptr, const char *argData) {


    bool bState = true;
    unsigned *pdwFlags = get_ext_flags(argData, &bState);

    if (bState)
        *pdwFlags |= 0x200;
    else
        *pdwFlags &= ~0xFF00;

    return 1;
}



static int fix_compatibility(CMDPARAMS *ptr, const char *argData) {



    if (gdwFileFlags & 0xFF00) {
        gdwFileFlags &= ~0xFF00;
        gdwFileFlags |= 0x100;
    }
    if (gdwFileFlags & 0xF0000) {
        gdwFileFlags &= ~0xF0000;
        gdwFileFlags |= 0x10000;
    }
    return 1;
}



static int fix_freshen(CMDPARAMS *ptr, const char *argData) {


    gbFreshenFiles = 1;
    const char *p = argData;

    while (*p) {
        if (*p == 'f')
            gbUseArchiveTimestamp = 1;
        else if (*p == 'c')
            gbUseArchiveChecksum = 1;
        else
            break;
        p++;
    }
    return 1;
}



void setup_io(int argc, char *argv[]) {
    char szOrder[260];
    int bDummy;
    char szTemp[260];




    fflags_init();


    int showhelp = 0;
    char szHardlink[260];
    SCmdRegisterArgument(SCMD_ARG_REQUIRED | SCMD_TYPE_STRING, -1, NULL, gszArchiveName, 260, 0, 0, NULL);
    SCmdRegisterArgument(0, -1, "?", &showhelp, 4, 1, 0xFFFFFFFF, NULL);
    SCmdRegisterArgument(0, -1, "a", &gbAddFiles, 4, 1, 0xFFFFFFFF, NULL);
    SCmdRegisterArgument(SCMD_TYPE_STRING, -1, "b", szTemp, 260, 0, 0, fix_timestamp);
    SCmdRegisterArgument(SCMD_TYPE_STRING | SCMD_CASESENSITIVE, -1, "c", szTemp, 260, 0, 0, fix_compression);

    SCmdRegisterArgument(SCMD_CASESENSITIVE, -1, "C", &bDummy, 4, 1, 0xFFFFFFFF, fix_compatibility);
    SCmdRegisterArgument(0, -1, "d", &gbDeleteFiles, 4, 1, 0xFFFFFFFF, NULL);
    SCmdRegisterArgument(SCMD_TYPE_STRING, -1, "e", szTemp, 260, 0, 0, fix_encryption);

    SCmdRegisterArgument(SCMD_TYPE_STRING, -1, "f", szTemp, 260, 0, 0, fix_freshen);
    SCmdRegisterArgument(SCMD_TYPE_NUMERIC, -1, "h", &gdwInitialHashSize, 4, 0, 0, NULL);
    SCmdRegisterArgument(SCMD_TYPE_STRING | SCMD_CASESENSITIVE, -1, "k", gszCustomRoot, 260, 0, 0, NULL);
    SCmdRegisterArgument(SCMD_CASESENSITIVE, -1, "l", &gbListFile, 4, 1, 0xFFFFFFFF, NULL);
    SCmdRegisterArgument(SCMD_TYPE_NUMERIC | SCMD_CASESENSITIVE, -1, "L", &gLcid, 4, 0, 0, NULL);
    SCmdRegisterArgument(SCMD_TYPE_STRING | SCMD_CASESENSITIVE, -1, "n", szHardlink, 260, 0, 0, hardlink_open);
    SCmdRegisterArgument(SCMD_TYPE_STRING | SCMD_CASESENSITIVE, -1, "o", szOrder, 260, 0, 0, order_open);
    SCmdRegisterArgument(SCMD_TYPE_NUMERIC | SCMD_CASESENSITIVE, -1, "O", &gdwOptimization, 4, 0, 0, NULL);
    SCmdRegisterArgument(SCMD_TYPE_STRING | SCMD_CASESENSITIVE, -1, "p", gszPrependFile, 260, 0, 0, prepend_open);
    SCmdRegisterArgument(SCMD_TYPE_NUMERIC | SCMD_CASESENSITIVE, -1, "P", &gdwPaddingSize, 4, 0, 0, NULL);
    SCmdRegisterArgument(0, -1, "q", &gbQuiet, 4, 1, 0xFFFFFFFF, NULL);
    SCmdRegisterArgument(SCMD_CASESENSITIVE, -1, "r", &gbStorePaths, 4, 1, 0xFFFFFFFF, NULL);
    SCmdRegisterArgument(SCMD_CASESENSITIVE, -1, "R", &gbRecurseAlways, 4, 1, 0xFFFFFFFF, NULL);
    SCmdRegisterArgument(SCMD_TYPE_STRING, -1, "s", gszKeyFile, 260, 0, 0, key_open);
    SCmdRegisterArgument(0, -1, "t", &gbCompactArchive, 4, 1, 0xFFFFFFFF, NULL);
    SCmdRegisterArgument(0, -1, "v", &gbVerbose, 4, 1, 0xFFFFFFFF, NULL);
    SCmdRegisterArgument(0, -1, "x", &gbAttribFile, 4, 1, 0xFFFFFFFF, NULL);
    SCmdRegisterArgument(SCMD_TYPE_NUMERIC | SCMD_CASESENSITIVE, -1, "z", &gdwWavCompressLevel, 4, 0, 0, NULL);
    SCmdRegisterArgument(SCMD_CASESENSITIVE, -1, "Z", &gbUseZlib, 4, 1, 0xFFFFFFFF, NULL);
    SCmdProcessCommandLine(ProcessInputFilespec, NULL, SCMD_NONE);


    if (gbAddFiles) {
        if (gbFreshenFiles) {
            fprintf(stderr, "Cannot specify both -add and -freshen options\n");
            exit(1);
        }
        if (gszPrependFile[0]) {
            fprintf(stderr, "Cannot specify both -add and -prepend options\n");
            exit(1);
        }
    }
    if (gbDeleteFiles) {
        if (gbFreshenFiles) {
            fprintf(stderr, "Cannot specify both -delete and -freshen options\n");
            exit(1);
        }
        if (gszPrependFile[0]) {
            fprintf(stderr, "Cannot specify both -delete and -prepend options\n");
            exit(1);
        }
    }

    if (!gbQuiet) printf(sgszBanner);

    if (!SStrChr(gszArchiveName, '.'))
        SStrCatSafe(gszArchiveName, ".MPQ");

    if (!gbQuiet) {
        if (!showhelp) printf("Use -? for help\n");
        fflags_print_types();
    }
    if (showhelp) {
        usage();
        exit(1);
    }
}




void close_io() {
    fflags_free();
}
