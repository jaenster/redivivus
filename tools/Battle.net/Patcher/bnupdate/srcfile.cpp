// BNUpdate srcfile.cpp (attested: C:\Src\Battle.net\Patcher\bnupdate\srcfile.cpp, lines 26, 215,
// 240, 326, 352, 364, 365): the archives a patch reads its source files from, and whole files read
// from disk. 2003 BNUpdate 0x407ed0-0x408570. Blank lines stand for code not linked. The lines put
// the functions in this order; the binary has the two static ones after OpenSourceArchives and the
// destructor after FreeSourceArchives. Compiler-generated: g_sourceArchives's initialiser 0x407ed0
// (construct 0x407ee0, atexit 0x407ef0, destructor 0x407f00 = TSList<T>::~TSList 0x422f40),
// `dynamic initializer for inf' 0x408480 (body 0x408490) and TSList<ARCHIVENODE>::NewNode 0x4084a0.
#include "bnupdate/bnupdate.h"

// The open source archives, in search order: the destination archive (DstData) when it exists,
// then the SrcData or product archives. 2003 BNUpdate: 0x430edc
TSList<ARCHIVENODE> g_sourceArchives;

static BOOL OpenSourceArchiveFile(const char *name, HSARCHIVE *archive, BOOL *report);





// Closes the archive and frees the name; the link unlinks itself.
// 2003 BNUpdate: 0x408280
ARCHIVENODE::~ARCHIVENODE() {
    if (archive)
        SFileCloseArchive(archive);
    if (name)
        SMemFree(name, __FILE__, __LINE__, 0);
}

// Opens name. When that fails and name is on a CD-ROM drive, looks for its file name in the root of
// every CD-ROM drive, asking for the CD until it is found or the user cancels (then the patch has
// failed and *report is FALSE: the caller shows no second error). 2003 BNUpdate: 0x4080b0
static BOOL OpenSourceArchiveFile(const char *name, HSARCHIVE *archive, BOOL *report) {
    *report = TRUE;
    if (SFileOpenArchive(name, 0, 0, archive))
        return TRUE;

    BOOL result = FALSE;
    char *root = NULL;
    char drives[MAX_PATH];
    char path[MAX_PATH];
    DWORD length = GetLogicalDriveStringsA(MAX_PATH, drives);
    if (length && length <= MAX_PATH && GetRootPath(name, &root) && drives[0]) {
        char *drive = drives;
        while (SStrCmpI(drive, root, 0x7fffffff)) {
            drive += SStrLen(drive) + 1;
            if (!*drive)
                goto done;
        }
        BOOL cdrom = GetDriveTypeA(drive) == DRIVE_CDROM;
        if (!cdrom)
            goto done;
        const char *filename = SStrChrR(name, '\\');
        if (filename)
            name = filename + 1;
        for (;;) {
            for (drive = drives; *drive; drive += SStrLen(drive) + 1) {
                if (GetDriveTypeA(drive) == DRIVE_CDROM) {
                    SStrCopy(path, drive, MAX_PATH);
                    AppendPath(path, name, MAX_PATH);
                    if (SFileOpenArchive(path, 0, 0, archive)) {
                        result = TRUE;
                        goto done;
                    }
                }
            }
            if (!ShowErrorDialog(IDD_ERROR_INSERTCD, name, 0, NULL))
                break;
        }
        SetPatchFailed();
        *report = FALSE;
    }
done:
    if (root)
        FreeRootPath(root);
    return result;
}



























































































































// One source archive, opened once: a name already in the list is skipped. 2003 BNUpdate: 0x407ff0
static BOOL OpenSourceArchive(const char *name) {
    for (ARCHIVENODE *node = g_sourceArchives.Head(); node; node = g_sourceArchives.Next(node))
        if (!SStrCmpI(node->name, name, 0x7fffffff))
            return TRUE;
    HSARCHIVE archive;
    BOOL report;
    if (!OpenSourceArchiveFile(name, &archive, &report)) {
        if (report)
            ShowErrorDialog(IDD_ERROR_FILE, name, 0, NULL);
        LogPrintf("ERROR: unable to open archive '%s'\n\n", name);
        return FALSE;
    }
    ARCHIVENODE *node = g_sourceArchives.NewNode(STPL_LINK_TAIL, 0, 0);
    node->archive = archive;
    node->name = SStrDup(name, __FILE__, __LINE__);
    node->listed = TRUE;
    return TRUE;
}











// Opens the destination archive (DstData; a missing one is fine) and then every archive of the
// ';'-separated source list, which BuildSourceList may first replace with the product's archives.
// The list is split in place. 2003 BNUpdate: 0x407f10
BOOL OpenSourceArchives(char *srcdata, unsigned srcdatasize, const char *dstdata) {
    if (!BuildSourceList(srcdata, srcdatasize, dstdata))
        return FALSE;
    HSARCHIVE archive;
    if (SFileOpenArchive(dstdata, 0, 0, &archive)) {
        ARCHIVENODE *node = g_sourceArchives.NewNode(STPL_LINK_TAIL, 0, 0);
        node->archive = archive;
        node->name = SStrDup(dstdata, __FILE__, __LINE__);
        node->listed = FALSE;
    }
    else if (GetLastError() != ERROR_FILE_NOT_FOUND) {
        ShowErrorDialog(IDD_ERROR_ARCHIVE, dstdata, 0, NULL);
        LogPrintf("ERROR: unable to open archive '%s'\n\n", dstdata);
        return FALSE;
    }
    for (char *name = srcdata; name;) {
        char *next = SStrChr(name, ';');
        if (next)
            *next++ = 0;
        if (!OpenSourceArchive(name))
            return FALSE;
        name = next;
    }
    return TRUE;
}

// 2003 BNUpdate: 0x408250
void FreeSourceArchives() {
    while (ARCHIVENODE *node = g_sourceArchives.Head()) {
        node->~ARCHIVENODE();
        SMemFree(node, typeid(ARCHIVENODE).name(), -2, 0);
    }
}

// Loads name from the first source archive that has it; with listedonly, the destination archive is
// skipped. The data comes from SMemAlloc. bytes is zeroed before the argument check, data by it, so
// both read 0 also when the check fails.
// 2003 BNUpdate: 0x4082e0
BOOL LoadFromSourceArchives(const char *name, void **data, DWORD *bytes, BOOL listedonly) {
    if (bytes)
        *bytes = 0;
    VALIDATEBEGIN;
    VALIDATE(name);
    VALIDATEANDBLANK(data);
    VALIDATEEND;

    for (ARCHIVENODE *node = g_sourceArchives.Head(); node; node = g_sourceArchives.Next(node))
        if ((!listedonly || node->listed) && SFileLoadFileEx(node->archive, name, data, bytes, 0, 0, NULL))
            return TRUE;
    return FALSE;
}






























// A whole file from disk into an SMemAlloc block; an empty file fails. The fourth parameter is not
// read (the one caller, 0x406c70, pushes 0). bytes is zeroed before the argument check, data by it,
// so both read 0 also when the check fails.
// 2003 BNUpdate: 0x408370
BOOL LoadDiskFile(const char *filename, void **data, DWORD *bytes, BOOL) {
    if (bytes)
        *bytes = 0;
    VALIDATEBEGIN;
    VALIDATE(filename);
    VALIDATEANDBLANK(data);
    VALIDATEEND;

    char *name = SStrDup(filename, __FILE__, __LINE__);
    void *buffer = NULL;
    HANDLE file = CreateFileA(name, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, NULL);
    if (file != INVALID_HANDLE_VALUE) {
        DWORD size = GetFileSize(file, NULL);
        if (size && size != 0xffffffff) {




















            buffer = SMemAlloc(size, __FILE__, __LINE__, 0);
            DWORD read;
            if (ReadFile(file, buffer, size, &read, NULL) && size == read) {
                *data = buffer;
                if (bytes)
                    *bytes = size;
                buffer = NULL;
            }
        }
    }


    if (buffer) SMemFree(buffer, __FILE__, __LINE__, 0);
    if (name) SMemFree(name, __FILE__, __LINE__, 0);
    if (file != INVALID_HANDLE_VALUE)
        CloseHandle(file);
    return *data != NULL;
}

// Open questions
// - The name is copied before CreateFileA and freed after; why is not visible.
// - OpenSourceArchiveFile only searches the CD-ROM drives when the archive's own drive is a CD-ROM
//   drive among the logical drives; a missing archive on a hard disk fails at once.
