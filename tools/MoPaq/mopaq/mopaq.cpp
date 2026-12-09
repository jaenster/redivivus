#include <windows.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <stdlib.h>
#include <storm.h>
#include <StormStartup.h>
#include "mpqapi.h"
#include "pfile.h"

extern int gbListFile;
extern int gbAttribFile;
extern unsigned gdwWavCompressLevel;
extern unsigned gdwAttribFlags;
extern int gbVerbose;
extern int gbQuiet;
extern int gbAddFiles;
extern int gbFreshenFiles;
extern int gbUseArchiveTimestamp;
extern int gbUseArchiveChecksum;
extern int gbDeleteFiles;
extern int gbStorePaths;
extern unsigned gdwInitialHashSize;
extern unsigned gdwPaddingSize;
extern int gbCompactArchive;
extern int gbRecurseAlways;
extern int gbUseZlib;
extern unsigned gdwOptimization;
extern unsigned long gLcid;
extern PFILE *giORDER;
extern PFILE *giHARDLINK;
extern char gszArchiveName[];
extern char gszKeyFile[];
extern char gszPrependFile[];
extern char gszCustomRoot[];

void setup_io(int argc, char *argv[]);
void close_io();
void fflags_2_str(unsigned dwFlags, char *pszStr, int nLen);
unsigned fflags_get_method(const char *pszFullName);































struct FILESPEC : TSLinkedNode<FILESPEC> {
    char relPath[260];
    char fullPath[260];
    unsigned wavcompresslevel;
    unsigned long lcid;
    bool sorted;
    FILESPEC *next;
};

static TSList<FILESPEC, TSGetLink<FILESPEC>> sgFileList;
static _HARCHIVE *gHandle;
static unsigned gNumFiles;
static unsigned __int64 sgArchiveTime;
static bool sgbArchiveExists;
static bool sgbErrorCondition;

















static void SetupFile(FILESPEC *file, const char *relativepath, const char *fullpath, unsigned wavcompresslevel, unsigned long lcid) {
    char relpathUnnormalized[260];

    if (gszCustomRoot[0])
    {
        SStrPrintf(relpathUnnormalized, "%s/%s", gszCustomRoot, relativepath);
    }
    else
    {

        SStrCopySafe(relpathUnnormalized, relativepath);
    }

    bcNormalizePath(file->relPath, relpathUnnormalized);
    SStrCopySafe(file->fullPath, fullpath);
    file->wavcompresslevel = wavcompresslevel;
    file->lcid = lcid;
    file->sorted = false;
}



static void ProcessDirectory(const char *pszBase, char *pszDir, char *pszName) {
    bool processed = OsIterateFiles(pszDir, pszName, [&](const OS_FILE_DATA64 &finddata)
    {
        if (finddata.attributes & OS_FILE_ATTRIBUTE_DIRECTORY) {
            char szNewDir[260];
            bcConcatPath(szNewDir, pszDir, finddata.name);
            ProcessDirectory(pszBase, szNewDir, pszName);
        }
        else {
            gNumFiles++;

            char szCurrPath[260];
            bcConcatPath(szCurrPath, pszDir, finddata.name);
            char fullpath[260]; OsGetFullPathName(szCurrPath, fullpath, sizeof(fullpath));
            FILESPEC *file = sgFileList.NewNode(2);
            SetupFile(file, szCurrPath + strlen(pszBase), fullpath, gdwWavCompressLevel, gLcid);
        }
        return true;
    }, OS_FILE_ATTRIBUTE_HIDDEN | OS_FILE_ATTRIBUTE_SYSTEM, 0);
    if (!processed && !gbRecurseAlways) {
        fprintf(stderr, "Unable to process directory '%s%s'\n", pszDir, pszName);
        exit(1);
    }

    if (gbRecurseAlways) {
        OsIterateFiles(pszDir, "*", [&](const OS_FILE_DATA64 &finddata)
        {
            if (finddata.attributes & OS_FILE_ATTRIBUTE_DIRECTORY) {
                char szNewDir[260];
                bcConcatPath(szNewDir, pszDir, finddata.name);
                ProcessDirectory(pszBase, szNewDir, pszName);
            }
            return true;
        }, OS_FILE_ATTRIBUTE_HIDDEN | OS_FILE_ATTRIBUTE_SYSTEM, 0);
    }
}




int ProcessInputFilespec(const char *pszFileSpec) {
    if (gbDeleteFiles) {


        FILESPEC *file = sgFileList.NewNode(1);
        SetupFile(file, pszFileSpec, pszFileSpec, gdwWavCompressLevel, gLcid);
        return 1;
    }

    char szPath[260];
    SStrCopySafe(szPath, pszFileSpec);


    char *pszTemp;
    char *pszSpec = szPath;
    while ((pszTemp = strchr(pszSpec, ':')) != NULL)
        pszSpec = pszTemp + 1;
    while ((pszTemp = strchr(pszSpec, '\\')) != NULL)
        pszSpec = pszTemp + 1;
    if (!*pszSpec) return 1;


    char szSpec[260];
    SStrCopySafe(szSpec, pszSpec);


    *pszSpec = 0;

    const char *pszBase = gbStorePaths ? "" : szPath;
    ProcessDirectory(pszBase, szPath, szSpec);

    return 1;
}



static void Error(const char *message, ...) {
    sgbErrorCondition = true;


    fflush(stdout);
    fprintf(stdout, "\n\nERROR: ");

    va_list varargs;
    va_start(varargs, message);
    vfprintf(stdout, message, varargs);
    va_end(varargs);
    fflush(stdout);









}



static void ReportError(const char *pszFile) {
    sgbErrorCondition = true;

    unsigned error = GetLastError();
    if (error == 0x85200066)
        Error("\nCould not find file \"%s\"\n", pszFile);
    else {

        LPWSTR lpMsg;

        FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM,
                       NULL,
                       GetLastError(),
                       MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT),
                       (LPWSTR)&lpMsg,
                       0,
                       NULL);

        Error("\nCould not delete file \"%s\" : %ls\n", pszFile, lpMsg);
    }

}



static bool NotNewer(char *fullPath, char *relPath) {
    OSFILETIME diskfiletime;
    OsGetFileTime(fullPath, NULL, NULL, &diskfiletime);




    unsigned __int64 archfiletime = 0;

    if (gbUseArchiveTimestamp) {
        if (!MPQGetFileTime(gHandle, relPath, &archfiletime) || !archfiletime)
            Error("Unable to use internal archive timestamp for file \"%s\"\n", relPath);
        else
            if (diskfiletime.m_value > archfiletime) {
                fprintf(stderr, "Adding %s based on MPQ filetime\n", relPath);
                return false;
            }
    }



    if (gbUseArchiveChecksum) {
        unsigned mpqCrc = MPQGetFileCrc(gHandle, relPath);
        if (!mpqCrc)
            Error("Unable to use internal archive CRC for file \"%s\"\n", relPath);
        else {


            HOSFILE filehandle = OsCreateFile(fullPath, OS_GENERIC_READ, OS_FILE_SHARE_READ, OS_OPEN_EXISTING, 0);
            unsigned long dwSize = (unsigned long)OsGetFileSize(filehandle, 0);
            void *pBuffer = SMemAlloc(dwSize, __FILE__, __LINE__, 0);
            unsigned long dwSizeRead = 0;
            OsReadFile(filehandle, pBuffer, dwSize, &dwSizeRead);
            OsCloseFile(filehandle);
            unsigned fileCrc = CrcBuffer(pBuffer, dwSize, NULL, 7);
            SMemFree(pBuffer, __FILE__, __LINE__, 0);

            if (mpqCrc != fileCrc) {
                if (gbUseArchiveTimestamp) {
                    if (diskfiletime.m_value == archfiletime)
                        Error("Files had the same timestamp but were different \"%s\"\n", relPath);
                    else
                        Error("File on disk is older, adding anyway \"%s\"\n", relPath);
                }
                fprintf(stderr, "Adding %s based on MPQ crc\n", relPath);
                return false;
            }
        }
    }


    return diskfiletime.m_value <= sgArchiveTime;
}



static void ShowStatus(const char *pszFile, unsigned dwFlags) {
    static char szFmtAdd[] = "Adding: %s => %s";
    static char szFmtFreshen[] = "Freshening: %s => %s";
    static char status[260];
    static size_t prevlen;

    char *pszFmt = gbFreshenFiles ? szFmtFreshen : szFmtAdd;

    char szType[256];
    fflags_2_str(dwFlags, szType, 256);

    size_t nFileNameLen = 80 - strlen(pszFmt) - strlen(szType) + 4;
    char *pszFileName = (char *)SMemAlloc(nFileNameLen, __FILE__, __LINE__, SMEM_FLAG_ZEROMEMORY);

    size_t srcidx = strlen(pszFile) + 1;
    size_t dstidx = srcidx < nFileNameLen ? srcidx : nFileNameLen;
    while (dstidx)
        pszFileName[--dstidx] = pszFile[--srcidx];

    sprintf(status, pszFmt, pszFileName, szType);

    SMemFree(pszFileName, __FILE__, __LINE__, 0);

    size_t currlen = strlen(status);
    char *clear = status + currlen;
    while (clear < status + prevlen) *clear++ = ' ';
    *clear = 0;
    printf("%s%c", status, gbVerbose ? '\n' : '\r');
    prevlen = currlen;
}



static void OrderInputFiles() {
    char szBuf[260]; if (!giORDER) return;

    if (gbFreshenFiles) {
        printf("Ignoring -o option while -freshening\t\t\t\n");
        return;
    }

    if (!gbQuiet)
        printf("Ordering %sinput files\n", gbAddFiles ? "new " : "");


    FILESPEC *sortedendptr = sgFileList.Head();
    while (pf_FileGets(szBuf, sizeof(szBuf), giORDER)) {


        for (FILESPEC *node = sgFileList.Head(), *nodenext_node = NULL; LIST_IS_TERM(node) ? 0 : (nodenext_node = sgFileList.RawNext(node), 1); node = nodenext_node) {
            if (!_stricmp(node->relPath, szBuf)) {


                if (node->sorted) continue;
                node->sorted = true;

                if (node == sortedendptr) continue;
                sgFileList.UnlinkNode(node);
                sgFileList.LinkNode(node, 2, sortedendptr);
            }
        }
    }
    pf_CloseFile(giORDER);
    giORDER = NULL;
}



static void HardlinkFiles() {
    char szBuf[260]; if (!giHARDLINK) return;

    if (!gbQuiet)
        printf("Hard-linking files\n");



    int line = 1;
    bool ok = false;

    while (pf_FileGets(szBuf, sizeof(szBuf), giHARDLINK)) {
        ok = false;

        char linkData[520];
        char *links = linkData;
        size_t size = bcCountOf(linkData);

        char *delim = SStrChr(szBuf, ',');
        if (!delim)
            break;
        *delim++ = 0;
        links = SStrCopyAdv(links, szBuf, size) + 1;

        while (*delim == ' ' || *delim == '\t')
            delim++;
        links = SStrCopyAdv(links, delim, size) + 1;

        *links++ = 0;

        if (!MPQHardlinkFiles(gHandle, linkData))
            break;

        line++;
        ok = true;
    }

    pf_CloseFile(giHARDLINK);
    giHARDLINK = NULL;

    if (!ok)
        printf("hardlink err in line %d\n", line);
}



static bool AddFile(FILESPEC *spec) {

    unsigned dwFlags = fflags_get_method(spec->relPath);
    if (gbFreshenFiles && MPQFileExists(gHandle, spec->relPath)) {
        if (NotNewer(spec->fullPath, spec->relPath))
            return true;
        dwFlags |= 1;
    }

    if (!gbQuiet) ShowStatus(spec->relPath, dwFlags);
    bool result;
    const char *ext = strrchr(spec->relPath, '.');
    if (ext && !_stricmp(ext, ".wav") && spec->wavcompresslevel) {
        unsigned compresstype;
        switch (spec->wavcompresslevel) {
            case 1: compresstype = 1; break;
            case 2: compresstype = 0; break;
            case 3: compresstype = 2; break;
            default: compresstype = 0;
        }
        result = MPQAddWavFile(gHandle,
                               spec->fullPath,
                               spec->relPath,
                               dwFlags,
                               compresstype);
    }
    else
        result = MPQAddFile(gHandle, spec->fullPath, spec->relPath, dwFlags);





    if (!result) {
        switch (GetLastError()) {
            case 0x85200069:
                Error("Unable to add file \"%s\": Hash table is full!\n", spec->relPath);
                return false;
            case 0x8520006B:
                Error("Unable to add file \"%s\": Block table is full!\n", spec->relPath);
                return false;
            case 0x8520006A:
                Error("Unable to add file \"%s\": Hash collision with existing file!\n", spec->relPath);
                break;
            default:
                Error("Unable to process file \"%s\": ", spec->relPath);
        }
    }

    return true;
}



static void AddInputFiles() {
    for (FILESPEC *node = sgFileList.Head(), *nodenext_node = NULL; LIST_IS_TERM(node) ? 0 : (nodenext_node = sgFileList.RawNext(node), 1); node = nodenext_node) {
        MPQSetLocale(node->lcid);
        if (gbDeleteFiles) {
            if (!gbQuiet)
                printf("Deleting %s\n", node->fullPath);
            if (!MPQDeleteFile(gHandle, node->fullPath))
                ReportError(node->fullPath);
        }
        else if (!_stricmp(node->relPath, gszArchiveName))

            continue;
        else if (!AddFile(node)) {
            sgFileList.DeleteNode(node);
            break;
        }
    }
}



static void GetArchiveTime() {
    OSFILETIME filetime;
    OsGetFileTime(gszArchiveName, NULL, NULL, &filetime);
    sgArchiveTime = filetime.m_value;
}



static void Cleanup() {
    sgFileList.Clear();
}



static bool missing_files() {
    if (!sgFileList.IsEmpty()) return false;

    if (gbFreshenFiles || gbAddFiles || gbDeleteFiles)
        return true;



    bool archiveOperation = gbCompactArchive || gszKeyFile[0] || giHARDLINK;



    if (!sgbArchiveExists && archiveOperation)
        return true;


    if (!archiveOperation)
        return true;

    return false;
}



static unsigned setup_flags() {
    unsigned flags = 0;

    if (gbFreshenFiles || gbAddFiles || gbDeleteFiles)
        flags = 4;
    else if (gbCompactArchive || gszKeyFile[0] || giHARDLINK)
        flags = 0x20;

    if (gszPrependFile[0])
        flags |= 0x40;

    if (gbListFile)
        flags |= 0x80;

    return flags;
}



static void setup_compression() {
    if (gbUseZlib)
        MPQSetCompressionType(2);
    else
        MPQSetCompressionType(8);

}



static void setup_optimization() {
    MPQSetOptimizationType(gdwOptimization);
}




int bcMain(int argc, char *argv[]) {
    setup_io(argc, argv);
    setup_compression();
    setup_optimization();

    sgbArchiveExists = OsFileExists(gszArchiveName);

    unsigned dwCreateFlags = setup_flags();
    unsigned dwAttribFlags = gbAttribFile ? gdwAttribFlags : 0;

    if (missing_files()) {
        Error("No files found.\n");
        goto $FAILOUT;
    }

    if (!gbQuiet)
        printf("Output file: %s\n", gszArchiveName);

    if (gdwInitialHashSize)
        gNumFiles = gdwInitialHashSize;
    else
    {


        if (gszKeyFile[0]) gNumFiles++;
        if (gbListFile) gNumFiles++;
        gNumFiles++;
    }

    if (gbFreshenFiles)
        GetArchiveTime();
    if (gszPrependFile[0])
    {
        bool res = OsCopyFile(gszPrependFile, gszArchiveName, 1);
        if (!res) {
            Error("The specified archive already exists.\n");
            goto $FAILOUT;
        }
    }


    if ((gHandle = MPQCreateArchive(gszArchiveName, dwCreateFlags, gNumFiles, dwAttribFlags, gdwPaddingSize)) == NULL) {
        if (sgbArchiveExists)
            Error("The specified archive already exists.\n");
        else if (dwCreateFlags & 4)
            Error("Could not open archive \"%s\"\n", gszArchiveName);
        else
            Error("Could not create archive \"%s\"\n", gszArchiveName);
        goto $FAILOUT;
    }


    OrderInputFiles();
    AddInputFiles();
    if (!gbQuiet) printf("\n");


    if ((dwCreateFlags & 4) && gdwInitialHashSize) {
        if (!MPQIncreaseMaxFiles(gHandle, gdwInitialHashSize)) {
            switch (GetLastError()) {
                case 0x85200067:
                    Error("Failed to increase hash table size -- archive has no listfile.\n");

                    break;
                default:
                    Error("Failed to increase hash table size -- internal error.\n");
            }
        }
    }



    if (gbCompactArchive) {
        printf("Compacting archive...");
        if (!MPQCompactArchive(gHandle)) {
            switch (GetLastError()) {
                case 0x85200067:
                    Error("Compacting failed -- archive has no listfile.\n");
                    break;
                case 0x85200066:
                    Error("Compacting failed -- the listfile specifies a file that does not\n"
                          "exist in the archive.\n");
                    break;
                default:
                    Error("Compacting failed -- internal error.\n");
            }
        }
        else
            printf("success.\n");
    }


    HardlinkFiles();

    if (gszKeyFile[0])
        printf("Signing archive...");


    if (!MPQCloseArchive(gHandle, !gszKeyFile[0] ? NULL : gszKeyFile)) {
        switch (GetLastError()) {
            case 0x85200068:
                Error("An file IO error occurred closing the archive. Check that there is\n"
                      "sufficient disk space and that the archive is writable.\n");
                break;
            case 0x8520006D:
                Error("An error occurred while signing the archive. Check that you have\n"
                      "advapi32.dll installed in your system directory, and that the drive\n"
                      "the key file is on supports non-buffered reads.\n");
                break;
            default:

                Error("An error occurred closing the archive.\n");
        }

        goto $FAILOUT;
    } else if (gszKeyFile[0])
        printf("success.\n");

$FAILOUT:
    close_io();
    Cleanup();
    return sgbErrorCondition ? 1 : 0;
}
