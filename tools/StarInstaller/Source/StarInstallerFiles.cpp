// StarInstallerFiles.cpp: the install engine, 0x10002b28-0x10006507, 33 functions in address order.
// The name is attested: __FILE__ "StarInstallerFiles.cpp" is passed to SMemAlloc/SMemFree on lines
// 262..1356, rising with the address; each such statement sits on that line (blank lines pad to
// it). The unit's literal pool opens with the install table's strings, so the table comes first.
// ReserveInstallFiles resolves and pre-allocates every target of the install table (the disk-space
// check); InstallThreadProc, a Storm thin thread, then copies Tome members into a fork of a Mac file
// (with the 'REV:' trailer), CD files with both forks, and members into the Sounds MPQ through the
// Mopaq-API. CommitInstall moves staged system files into place and logs; RollbackInstall deletes.
// CompareVersRecords (0x10006450, the last function) is placed here with medium confidence: the
// progress dialog after it is a unit of its own (ProgressDialog.cpp, bounded by __sinit in the LoD
// 1.07 build), but LoD dropped this function, so whether it closes this unit or opens the next is
// undecided. The record state byte (+0x24) is single-bit fields in the original (rlwimi writes);
// the header declares a byte, so masks are used. Pascal strings are (const unsigned char *) literals.
#include "StarInstaller.h"
#include <ctype.h>
#include <stdio.h>
#include <string.h>

// The status line is formatted with MSL's sprintf; the macOS SDK marks it deprecated.
#if defined(__APPLE__)
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#endif

enum {
    kCreatorDiablo2         = 0x44626C32,   // 'Dbl2'
    kTypeDiabloArchive      = 0x44327071,   // 'D2pq'
    kCopyChunkSize          = 0x20000,      // 128 KB per read/write
    kIconLocationBias       = 20001,        // table icon positions are stored biased by this
    kMaxCreatedSpecs        = 16,
    kNoCacheMask            = 0x20          // ioPosMode: do not cache the transfer
};

static OSErr CopyFileBothForks(const FSSpec *source, const FSSpec *target, Point iconLocation);

// The 32 bytes at the end of a Tome DF. member, little-endian on disk.
struct RevTrailer {
/*0x00*/ UInt32 magic;                  // kRevTrailerMagic
/*0x04*/ UInt32 creationDate;           // Mac seconds
/*0x08*/ UInt32 flags;                  // kRevFlag*; Finder flags in the high 16 bits
/*0x0c*/ OSType fileType;
/*0x10*/ OSType creator;
/*0x14*/ UInt32 date;                   // [-][year - 1900][month][day]: the modification date
/*0x18*/ UInt32 time;                   // [-][hour][minute][second]
/*0x1c*/ UInt32 unused;
};                                      // 0x20
enum {                                  // kRevFlagTrailer: the trailer is not file data
    kRevTrailerMagic = 0x5245563A,      // 'REV:'
    kRevFlagTrailer = 0x1, kRevFlagTypeCreator = 0x2, kRevFlagDates = 0x4, kRevFlagFinderFlags = 0x8
};

// 1.00 Mac: 1001af10
static BOOL g_InstallResult;
// 1.00 Mac: 1001af14
static BOOL g_InstallThreadRunning;
// 1.00 Mac: 1001af18
static BOOL g_InstallCancelled;
// 1.00 Mac: 1001af1c
static UInt32 g_InstallBytesDone;
// 1.00 Mac: 1001af20
static UInt32 g_InstallBytesTotal;
// 1.00 Mac: 1001af24
// Only ever cleared.
static UInt32 g_InstallUnused24;
// 1.00 Mac: 1001af28
static SInt32 g_TempFolderDirID;
// 1.00 Mac: 1001af2c
static SInt32 g_CreatedDirCount;
// 1.00 Mac: 1001af30
static SInt32 g_CreatedAliasCount;

// 1.00 Mac: 1001b230
// Fields: volume, destination, source, file name, flags, icon location {v, h}, creator, file type,
// fixed size, then the runtime part (state, padding, target, final location), all zero.
// Install-type bits of the flags (InstallTypeToFlags): 0x08 type 1, 0x04 type 2, 0x02 type 3,
// 0x10 types 4 and 5, 0x20 types 5 and 6, 0x40 DrawSprocket, 0x80 InputSprocket (types 1-3).
static InstallFileEntry g_InstallFiles[kInstallFileCount] = {
    /* 0 1001b230: the Install disc */ { "Diablo II Install", "Support\\Installer Resources",
        "Support\\Installer Tome", "Diablo II Install Disc", 0x1E000000 | kInstallDiscChange,
        {0, 0}, 0, 0, 0, 0, {}, {}, {} },
    /* 1 1001b2e4: the game, data fork */ { "", "Diablo II Files", "DF.Diablo II", "",
        0x0E000000 | kInstallFromTome, {0, 0}, 0, 0, 0, 0, {}, {}, {} },
    /* 2 1001b398: the game, resource fork, registered with an alias */ { "", "Diablo II Files",
        "RF.Diablo II", "", 0x0E000000 | kInstallFlag80 | kInstallRegisterApp | kInstallFromTome,
        {0, 0}, 0, 0, 0, 0, {}, {}, {} },
    /* 3 1001b44c */ { "", "", "DF.DrawSprocketLib", "", 0x40000000 | kInstallExtension | kInstallFromTome,
        {0, 0}, 0, 0, 0, 0, {}, {}, {} },
    /* 4 1001b500 */ { "", "", "RF.DrawSprocketLib", "", 0x40000000 | kInstallExtension | kInstallFromTome,
        {0, 0}, 0, 0, 0, 0, {}, {}, {} },
    /* 5 1001b5b4 */ { "", "", "DF.InputSprocket Extension", "",
        0x80000000 | kInstallExtension | kInstallFromTome, {0, 0}, 0, 0, 0, 0, {}, {}, {} },
    /* 6 1001b668 */ { "", "", "RF.InputSprocket Extension", "",
        0x80000000 | kInstallExtension | kInstallFromTome, {0, 0}, 0, 0, 0, 0, {}, {}, {} },
    /* 7 1001b71c */ { "", "Diablo II Files", "DF.Storm", "", 0x0E000000 | kInstallFromTome,
        {0, 128}, 0, 0, 0, 0, {}, {}, {} },
    /* 8 1001b7d0 */ { "", "Diablo II Files", "RF.Storm", "", 0x0E000000 | kInstallFromTome,
        {0, 128}, 0, 0, 0, 0, {}, {}, {} },
    /* 9 1001b884 */ { "", "Diablo II Files", "DF.BNUpdate", "", 0x16000000 | kInstallFromTome,
        {0, 256}, 0, 0, 0, 0, {}, {}, {} },
    /*10 1001b938 */ { "", "Diablo II Files", "RF.BNUpdate", "", 0x16000000 | kInstallFromTome,
        {0, 256}, 0, 0, 0, 0, {}, {}, {} },
    /*11 1001b9ec: CD file */ { "", "Diablo II Files", "Support:Diablo II Game Data", "Diablo II Game Data",
        0x0E000000, {64, 0}, kCreatorDiablo2, kTypeDiabloArchive, 0, 0, {}, {}, {} },
    /*12 1001baa0: CD file */ { "", "Diablo II Files", "Support:Diablo II Speech", "Diablo II Speech",
        0x0E000000, {64, 128}, kCreatorDiablo2, kTypeDiabloArchive, 0, 0, {}, {}, {} },
    /*13 1001bb54: CD file */ { "", "Diablo II Files", "Support:Diablo II Sounds", "Diablo II Sounds",
        0x0E000000, {64, 256}, kCreatorDiablo2, kTypeDiabloArchive, 0, 0, {}, {}, {} },
    /*14 1001bc08: the encrypted CD key */ { "", "Diablo II Files\\Diablo II Sounds",
        "data\\global\\sfx\\cursor\\wavindx.wav", "",
        0x0E000000 | kInstallCDKey | kInstallIntoArchive | kInstallFromTome, {64, 256}, 0, 0, 0, 0, {}, {}, {} },
    /*15 1001bcbc: the encrypted owner name */ { "", "Diablo II Files\\Diablo II Sounds",
        "data\\global\\sfx\\cursor\\curindx.wav", "",
        0x0E000000 | kInstallOwnerName | kInstallIntoArchive | kInstallFromTome, {64, 256}, 0, 0, 0, 0, {}, {},
        {} },
    /*16 1001bd70 */ { "", "Diablo II Files\\Diablo II Sounds", "DF.Diablo II", "",
        0x0E000000 | kInstallIntoArchive | kInstallFromTome, {64, 256}, 0, 0, 0, 0, {}, {}, {} },
    /*17 1001be24 */ { "", "Diablo II Files\\Diablo II Sounds", "RF.Diablo II", "",
        0x0E000000 | kInstallIntoArchive | kInstallFromTome, {64, 256}, 0, 0, 0, 0, {}, {}, {} },
    /*18 1001bed8 */ { "", "Diablo II Files\\Diablo II Sounds", "DF.Storm", "",
        0x0E000000 | kInstallIntoArchive | kInstallFromTome, {64, 256}, 0, 0, 0, 0, {}, {}, {} },
    /*19 1001bf8c */ { "", "Diablo II Files\\Diablo II Sounds", "RF.Storm", "",
        0x0E000000 | kInstallIntoArchive | kInstallFromTome, {64, 256}, 0, 0, 0, 0, {}, {}, {} },
    /*20 1001c040 */ { "", "Diablo II Files\\Diablo II Sounds", "DF.BNUpdate", "",
        0x0E000000 | kInstallIntoArchive | kInstallFromTome, {64, 256}, 0, 0, 0, 0, {}, {}, {} },
    /*21 1001c0f4 */ { "", "Diablo II Files\\Diablo II Sounds", "RF.BNUpdate", "",
        0x0E000000 | kInstallIntoArchive | kInstallFromTome, {64, 256}, 0, 0, 0, 0, {}, {}, {} },
    /*22 1001c1a8: the Play disc */ { "Diablo II Play Disc", "", "", "Diablo II Play Disc",
        0x16000000 | kInstallDiscChange, {0, 0}, 0, 0, 0, 0, {}, {}, {} },
    /*23 1001c25c: from the Play disc */ { "", "Diablo II Files", "Diablo II Graphics", "Diablo II Graphics",
        0x16000000, {128, 0}, kCreatorDiablo2, kTypeDiabloArchive, 263372551, 0, {}, {}, {} },
    /*24 1001c310: the Cinematics disc */ { "Diablo II Cinematics", "", "", "Diablo II Cinematics Disc",
        0x22000000 | kInstallDiscChange, {0, 0}, 0, 0, 0, 0, {}, {}, {} },
    /*25 1001c3c4: from the Cinematics disc */ { "", "Diablo II Files", "Diablo II Movies", "Diablo II Movies",
        0x22000000, {128, 128}, kCreatorDiablo2, kTypeDiabloArchive, 441700749, 0, {}, {}, {} }
};

// 1.00 Mac: 1001c478
static FSSpec g_CreatedAliases[kMaxCreatedSpecs];
// 1.00 Mac: 1001c8d8
static FSSpec g_CreatedDirs[kMaxCreatedSpecs];
// 1.00 Mac: 1001cd38
// The staging folder for system files; created when name[0] is nonzero.
static FSSpec g_TempFolder;
// 1.00 Mac: 1001cd80
// Deleted by CommitInstall and RollbackInstall; nothing in 1.00 sets it.
static FSSpec g_TempFolder2;
// 1.00 Mac: 1001cdc6
static Str255 g_ProgressStatus;

// 1.00 Mac: 10002b28
void ResetInstallState(void)
{
    SInt32 i;

    for (i = 0; i < kInstallFileCount; i++) {
        g_InstallFiles[i].target.vRefNum = 0;
        g_InstallFiles[i].target.parID = 0;
        g_InstallFiles[i].target.name[0] = 0;
        g_InstallFiles[i].state &= ~kInstallStateCreated;
        g_InstallFiles[i].state &= ~kInstallStateResFork;
        g_InstallFiles[i].state &= ~kInstallStateDataFork;
    }
    for (i = 0; i < kMaxCreatedSpecs; i++) {
        g_CreatedAliases[i].vRefNum = 0;
        g_CreatedAliases[i].parID = 0;
        g_CreatedAliases[i].name[0] = 0;
    }
    g_CreatedAliasCount = 0;
    for (i = 0; i < kMaxCreatedSpecs; i++) {
        g_CreatedDirs[i].vRefNum = 0;
        g_CreatedDirs[i].parID = 0;
        g_CreatedDirs[i].name[0] = 0;
    }
    g_CreatedDirCount = 0;
    g_TempFolder.vRefNum = 0;
    g_TempFolder.parID = 0;
    g_TempFolder.name[0] = 0;
    g_TempFolderDirID = 0;
    g_TempFolder2.vRefNum = 0;
    g_TempFolder2.parID = 0;
    g_TempFolder2.name[0] = 0;
    g_InstallUnused24 = 0;
    g_InstallBytesTotal = 0;
    g_InstallBytesDone = 0;
    g_ProgressStatus[0] = 0;
    g_InstallCancelled = FALSE;
    g_InstallThreadRunning = FALSE;
    g_InstallResult = FALSE;
}

// 1.00 Mac: 10002d7c
// The size of the encrypted copy of a Tome member (with its terminating zero); 0 when absent.
static DWORD GetMpqFileEncryptedSize(const char *name)
{
    DWORD size = 0;
    HSFILE file;

    if (SFileOpenFile(name, &file)) {
        size = EncodedSize(SFileGetFileSize(file, NULL) + 1);
        SFileCloseFile(file);
    }
    return size;
}

// 1.00 Mac: 10002de8
static DWORD GetMpqFileSize(const char *name)
{
    DWORD size = 0;
    HSFILE file;

    if (SFileOpenFile(name, &file)) {
        size = SFileGetFileSize(file, NULL);
        SFileCloseFile(file);
    }
    return size;
}

// 1.00 Mac: 10002e4c
// The data fork size of a file on the disc; path is relative to the disc (g_SourcePath).
static SInt32 GetSourceFileSize(const char *path)
{
    SInt32 size = 0;
    char fullPath[260] = {0};
    FSSpec spec;
    SInt16 refNum;

    strcpy(fullPath, g_SourcePath);
    strcat(fullPath, path);
    c2pstr(fullPath);
    if (FSMakeFSSpec(0, 0, (ConstStr255Param)fullPath, &spec) == noErr
        && FSpOpenDF(&spec, fsRdPerm, &refNum) == noErr) {
        GetEOF(refNum, &size);
        FSClose(refNum);
    }
    return size;
}


















// 1.00 Mac: 10002f2c
// DiabInst DiskUndo.cpp's encrypted add: the string and its zero, encrypted with a random 20-byte
// key, become member `member` (compressed and encrypted, flags 0x30201).
static BOOL AddEncryptedStringToMpq(HARCHIVE archive, const char *string, DWORD length, const char *member)
{
    BOOL result = FALSE;
    char key[20];
    DWORD encodedSize = EncodedSize(length + 1);
    LPBYTE buffer = (LPBYTE)SMemAlloc(encodedSize, __FILE__, __LINE__, 0x10000000);
    if (buffer != NULL) {
        RandomString(key, sizeof(key));
        memcpy(buffer, string, length);
        buffer[length] = 0;
        EncodeData(buffer, length + 1, encodedSize, key);
        result = MPQCreateFileFromMemory(archive, member,
                                         MPQAPI_FILE_FLAG_1 | MPQ_COMPRESSED_SCOMP | MPQ_ENCRYPTED | MPQ_ENCRYPTED_FIXLOC,
                                         buffer, encodedSize);
        g_InstallBytesDone += encodedSize;





        SMemFree(buffer, __FILE__, __LINE__, 0);
    }
    return result;
}






// 1.00 Mac: 10003010
// The same for a Tome member, with the CD key as the password (flag 0x800, unused in 1.00).
static BOOL AddEncryptedFileToMpq(HARCHIVE archive, const char *source, const char *member, const char *password)
{
    BOOL result = FALSE;
    HSFILE file;
    DWORD size;
    DWORD encodedSize;
    uint32_t bytesRead;
    LPBYTE buffer;

    if (SFileOpenFile(source, &file)) {
        size = SFileGetFileSize(file, NULL);
        encodedSize = EncodedSize(size + 1);
        buffer = (LPBYTE)SMemAlloc(encodedSize, __FILE__, __LINE__, 0x10000000);
        if (buffer != NULL) {
            if (SFileReadFile(file, buffer, size, &bytesRead, NULL) && size == bytesRead) {
                buffer[size] = 0;
                EncodeData(buffer, size + 1, encodedSize, password);
                result = MPQCreateFileFromMemory(archive, member,
                                                 MPQAPI_FILE_FLAG_1 | MPQ_COMPRESSED_SCOMP | MPQ_ENCRYPTED |
                                                     MPQ_ENCRYPTED_FIXLOC,
                                                 buffer, encodedSize);
                g_InstallBytesDone += encodedSize;
            }





            SMemFree(buffer, __FILE__, __LINE__, 0);
        }
        SFileCloseFile(file);
    }
    return result;
}










// 1.00 Mac: 1000313c
// A file on the disc, both forks and its Finder info, to target.
static BOOL CopySourceFile(const char *sourcePath, const FSSpec *target, Point iconLocation)
{
    char fullPath[260] = {0};
    FSSpec source;

    strcpy(fullPath, g_SourcePath);
    strcat(fullPath, sourcePath);
    c2pstr(fullPath);
    FSMakeFSSpec(0, 0, (ConstStr255Param)fullPath, &source);
    return CopyFileBothForks(&source, target, iconLocation) == noErr;
}

// 1.00 Mac: 10003200
// A Tome member into the open archive: raw (flags 1) or compressed and encrypted (0x30201).
static BOOL CopyMpqFileToMpq(HARCHIVE archive, const char *source, const char *member, BOOL raw)
{
    BOOL result = FALSE;
    HSFILE file;
    DWORD size;
    uint32_t bytesRead;
    LPBYTE buffer;

    if (SFileOpenFile(source, &file)) {
        size = SFileGetFileSize(file, NULL);
        buffer = (LPBYTE)SMemAlloc(size, __FILE__, __LINE__, 0x10000000);
        if (buffer != NULL) {
            if (SFileReadFile(file, buffer, size, &bytesRead, NULL) && size == bytesRead) {
                result = MPQCreateFileFromMemory(archive, member,
                                                 raw ? MPQAPI_FILE_FLAG_1
                                                     : MPQAPI_FILE_FLAG_1 | MPQ_COMPRESSED_SCOMP | MPQ_ENCRYPTED |
                                                           MPQ_ENCRYPTED_FIXLOC,
                                                 buffer, size);
                g_InstallBytesDone += size;
            }






            SMemFree(buffer, __FILE__, __LINE__, 0);
        }
        SFileCloseFile(file);
    }
    return result;
}




// 1.00 Mac: 10003314
// Tome member `member` into one fork of target, in 128 KB chunks with progress, then sets type,
// creator, Finder flags and dates. readTrailer (the DF. records) honours a 'REV:' trailer.
static BOOL ExtractMpqFileToFork(const char *member, const FSSpec *target, Point iconLocation, OSType creator,
                                 OSType fileType, Boolean resourceFork, Boolean readTrailer)
{
    BOOL result = FALSE;
    Boolean haveFinderFlags = false;
    Boolean haveDates = false;
    HSFILE file = NULL;
    SInt16 refNum = 0;
    CInfoPBRec pb = {};
    LPBYTE buffer;
    DWORD size;
    DWORD done;
    uint32_t count;
    SInt32 written;
    uint32_t bytesRead;
    RevTrailer trailer;
    DateTimeRec dateTime;
    UInt32 creationDate;
    UInt32 modificationDate;
    UInt16 finderFlags;
    FInfo finderInfo;
    Str63 name;
    OSErr err;

    buffer = (LPBYTE)SMemAlloc(kCopyChunkSize, __FILE__, __LINE__, 0x10000000);
    if (buffer != NULL && SFileOpenFile(member, &file)) {
        size = SFileGetFileSize(file, NULL);
        done = 0;
        if (readTrailer && size >= sizeof(RevTrailer)) {
            SFileSetFilePointer(file, -(int32_t)sizeof(RevTrailer), NULL, FILE_END);
            if (SFileReadFile(file, &trailer, sizeof(RevTrailer), &bytesRead, NULL) && bytesRead == sizeof(RevTrailer)
                && SwapLE32(trailer.magic) == kRevTrailerMagic) {
                trailer.magic = SwapLE32(trailer.magic);
                trailer.creationDate = SwapLE32(trailer.creationDate);
                trailer.flags = SwapLE32(trailer.flags);
                trailer.fileType = SwapLE32(trailer.fileType);
                trailer.creator = SwapLE32(trailer.creator);
                trailer.date = SwapLE32(trailer.date);
                trailer.time = SwapLE32(trailer.time);
                trailer.unused = SwapLE32(trailer.unused);
                if (trailer.flags & kRevFlagTypeCreator) {
                    creator = trailer.creator;
                    fileType = trailer.fileType;
                }
                if (trailer.flags & kRevFlagDates) {
                    creationDate = trailer.creationDate;
                    dateTime.year = (SInt16)(((trailer.date >> 16) & 0xFF) + 1900);
                    dateTime.month = (SInt16)((trailer.date >> 8) & 0xFF);
                    dateTime.day = (SInt16)(trailer.date & 0xFF);
                    dateTime.hour = (SInt16)((trailer.time >> 16) & 0xFF);
                    dateTime.minute = (SInt16)((trailer.time >> 8) & 0xFF);
                    dateTime.second = (SInt16)(trailer.time & 0xFF);
                    dateTime.dayOfWeek = 0;
                    DateToSeconds(&dateTime, &modificationDate);
                    haveDates = true;
                }
                if (trailer.flags & kRevFlagFinderFlags) {
                    finderFlags = (UInt16)((trailer.flags >> 16) & ~(kHasBeenInited | kIsOnDesk));
                    haveFinderFlags = true;
                }
                if (trailer.flags & kRevFlagTrailer)
                    size -= sizeof(RevTrailer);
            }
            SFileSetFilePointer(file, 0, NULL, FILE_BEGIN);
        }

        err = FSpCreate(target, creator, fileType, smSystemScript);
        if (err == noErr || err == dupFNErr) {
            FSpGetFInfo(target, &finderInfo);
            finderInfo.fdLocation.v = iconLocation.v - kIconLocationBias;
            finderInfo.fdLocation.h = iconLocation.h - kIconLocationBias;
            finderInfo.fdFlags &= ~kHasBeenInited;
            FSpSetFInfo(target, &finderInfo);

            if (resourceFork) {
                // The data fork went first: keep the dates it was given.
                // Bug kept: the FSpOpenRF result is not tested; the test below reads the
                // PBGetCatInfoSync result, and a failed open makes the first FSWrite fail.
                FSpOpenRF(target, fsRdWrPerm, &refNum);
                BlockMoveData(target->name, name, target->name[0] + 1);
                pb.hFileInfo.ioNamePtr = name;
                pb.hFileInfo.ioVRefNum = target->vRefNum;
                pb.hFileInfo.ioDirID = target->parID;
                pb.hFileInfo.ioFDirIndex = 0;
                err = PBGetCatInfoSync(&pb);
                creationDate = pb.hFileInfo.ioFlCrDat;
                modificationDate = pb.hFileInfo.ioFlMdDat;
                haveDates = true;
            } else {
                err = FSpOpenDF(target, fsRdWrPerm, &refNum);
            }

            if (err == noErr) {
                result = TRUE;
                while (done < size) {
                    count = 0;
                    count = (size - done > kCopyChunkSize) ? (uint32_t)kCopyChunkSize : size - done;
                    result = SFileReadFile(file, buffer, count, &count, NULL);
                    if (!result)
                        break;
                    written = (SInt32)count;
                    if (FSWrite(refNum, &written, buffer) != noErr || (uint32_t)written != count) {
                        result = FALSE;
                        break;
                    }
                    done += written;
                    g_InstallBytesDone += written;
                    if (!g_InstallCancelled)
                        UpdateProgress(g_InstallBytesDone, g_InstallBytesTotal, g_ProgressStatus);
                    YieldToThinThread(0);
                    if (g_InstallCancelled) {
                        result = FALSE;
                        break;
                    }
                }
                if (result)
                    SetEOF(refNum, (SInt32)done);
            }
        }
    }





















































































    if (buffer != NULL)
        SMemFree(buffer, __FILE__, __LINE__, 0);
    if (file != NULL)
        SFileCloseFile(file);
    if (refNum != 0)
        FSClose(refNum);

    if (result) {
        BlockMoveData(target->name, name, target->name[0] + 1);
        pb.hFileInfo.ioNamePtr = name;
        pb.hFileInfo.ioVRefNum = target->vRefNum;
        pb.hFileInfo.ioDirID = target->parID;
        pb.hFileInfo.ioFDirIndex = 0;
        if (PBGetCatInfoSync(&pb) == noErr) {
            if (creator != 0)
                pb.hFileInfo.ioFlFndrInfo.fdCreator = creator;
            if (fileType != 0)
                pb.hFileInfo.ioFlFndrInfo.fdType = fileType;
            if (haveFinderFlags)
                pb.hFileInfo.ioFlFndrInfo.fdFlags = finderFlags;
            if (!haveDates) {
                // One GetDateTime per install for every file without its own dates. Function-local
                // static at 1001af0c; its initialisation guard byte is 1001af08.
                static UInt32 s_InstallTime = 0;
                if (s_InstallTime == 0)
                    GetDateTime(&s_InstallTime);
                creationDate = s_InstallTime;
                modificationDate = s_InstallTime;
            }
            pb.hFileInfo.ioFlCrDat = creationDate;
            pb.hFileInfo.ioFlMdDat = modificationDate;
            pb.hFileInfo.ioFlBkDat = modificationDate;
            pb.hFileInfo.ioDirID = target->parID;
            PBSetCatInfoSync(&pb);
        }
    }
    return result;
}

enum {
    kTypeUnknown            = 0x3F3F3F3F,   // '????'
    kTypeApplication        = 0x4150504C,   // 'APPL'
    kTypeBundle             = 0x424E444C,   // 'BNDL'
    kTypeFileRef            = 0x46524546,   // 'FREF'
    kTypeIconList           = 0x49434E23,   // 'ICN#'
    kTypeVersion            = 0x76657273,   // 'vers'
    kCreatorSimpleText      = 0x74747874,   // 'ttxt'
    kTypeText               = 0x54455854    // 'TEXT'
};

// STR# 1000 indices used here.
enum {
    kStrConfirmOverwrite    = 22,
    kStrFileError           = 23,
    kStrFolderError         = 24,
    kStrResolveFileError    = 25,
    kStrResolveFolderError  = 26,
    kStrFolderInfoError     = 27,
    kStrNotAFolder          = 28,
    kStrTomeError           = 29,
    kStrMissingArchive      = 30,
    kStrInstalling          = 38,
    kStrInstallingSystem    = 39,
    kStrTempFolderName      = 40,
    kStrLogFileName         = 41,
    kStrLogHeader           = 42,
    kStrInsertDisc          = 48
};

// InstallThreadProc's parameter (RunInstallWithProgress builds it on its stack).
struct InstallThreadParams {
/*0x00*/ const FSSpec *aliasFolder;     // where the 0x40 records get an alias
/*0x04*/ const char *ownerName;
/*0x08*/ const char *cdKey;
/*0x0c*/ UInt32 mask;
};

// RegisterAppInDesktopDB: the icon families it adds per file type.
struct DesktopIconType {
/*0x00*/ ResType resType;
/*0x04*/ UInt8 iconType;                // DTPBRec.ioIconType
};                                      // 8

// 1.00 Mac: 1000388c
static OSErr GetFileDates(const FSSpec *spec, UInt32 *creationDate, UInt32 *modificationDate, UInt32 *backupDate)
{
    CInfoPBRec pb = {};
    Str63 name;
    OSErr err;

    BlockMoveData(spec->name, name, spec->name[0] + 1);
    pb.hFileInfo.ioNamePtr = name;
    pb.hFileInfo.ioVRefNum = spec->vRefNum;
    pb.hFileInfo.ioDirID = spec->parID;
    pb.hFileInfo.ioFDirIndex = 0;
    err = PBGetCatInfoSync(&pb);
    *creationDate = pb.hFileInfo.ioFlCrDat;
    *modificationDate = pb.hFileInfo.ioFlMdDat;
    *backupDate = pb.hFileInfo.ioFlBkDat;
    return err;
}

// 1.00 Mac: 10003964
// 1 when ours is newer (creation date first, then modification date), -1 when older, else 0.
static SInt32 CompareFileDates(const FSSpec *ours, const FSSpec *theirs)
{
    SInt32 result = 0;
    UInt32 ourCreated, ourModified, ourBackup;
    UInt32 theirCreated, theirModified, theirBackup;
    OSErr ourErr;
    OSErr theirErr;

    ourErr = GetFileDates(ours, &ourCreated, &ourModified, &ourBackup);
    theirErr = GetFileDates(theirs, &theirCreated, &theirModified, &theirBackup);
    if (ourErr == noErr && theirErr == noErr) {
        if (ourCreated > theirCreated)
            result = 1;
        else if (ourCreated < theirCreated)
            result = -1;
        else if (ourModified > theirModified)
            result = 1;
        else if (ourModified < theirModified)
            result = -1;
    }
    return result;
}

// 1.00 Mac: 10003a20
// 'vers' 1 of both files, then the dates when the versions tie or either is missing.
static SInt32 CompareFileVersions(const FSSpec *ours, const FSSpec *theirs)
{
    SInt32 result = 0;
    SInt16 savedResFile;
    SInt16 ourResFile;
    SInt16 theirResFile;
    Handle ourVersion;
    Handle theirVersion;

    savedResFile = CurResFile();
    ourResFile = FSpOpenResFile(ours, fsRdPerm);
    theirResFile = FSpOpenResFile(theirs, fsRdPerm);
    if (ourResFile != -1 && theirResFile != -1) {
        UseResFile(ourResFile);
        ourVersion = Get1Resource(kTypeVersion, 1);
        UseResFile(theirResFile);
        theirVersion = Get1Resource(kTypeVersion, 1);
        if (ourVersion != NULL && theirVersion != NULL)
            result = CompareVersRecords((const NumVersion *)*ourVersion, (const NumVersion *)*theirVersion);
        if (ourVersion != NULL)
            ReleaseResource(ourVersion);
        if (theirVersion != NULL)
            ReleaseResource(theirVersion);
    }
    if (ourResFile != -1)
        CloseResFile(ourResFile);
    if (theirResFile != -1)
        CloseResFile(theirResFile);
    UseResFile(savedResFile);
    if (result == 0)
        result = CompareFileDates(ours, theirs);
    return result;
}

// 1.00 Mac: 10003b80
// The directory ID of spec (or its file number) and whether it is a folder.
static OSErr GetCatDirID(const FSSpec *spec, SInt32 *dirID, Boolean *isDirectory)
{
    CInfoPBRec pb;
    Str63 name;
    OSErr err;

    BlockMoveData(spec->name, name, spec->name[0] + 1);
    pb.hFileInfo.ioNamePtr = name;
    pb.hFileInfo.ioFDirIndex = 0;
    pb.hFileInfo.ioVRefNum = spec->vRefNum;
    pb.hFileInfo.ioDirID = spec->parID;
    err = PBGetCatInfoSync(&pb);
    if (err == noErr) {
        *isDirectory = (pb.hFileInfo.ioFlAttrib & ioDirMask) != 0;
        *dirID = pb.hFileInfo.ioDirID;
    }
    return err;
}

// 1.00 Mac: 10003c2c
// Moves item into the Trash of its volume; movedTo (optional) receives its new spec.
static OSErr MoveToTrash(const FSSpec *item, FSSpec *movedTo)
{
    SInt16 trashVRefNum;
    SInt32 trashDirID;
    FSSpec trash;
    OSErr err;

    if ((err = FindFolder(item->vRefNum, kTrashFolderType, kCreateFolder, &trashVRefNum, &trashDirID)) == noErr
        && (err = FSMakeFSSpec(trashVRefNum, trashDirID, (ConstStr255Param)"", &trash)) == noErr
        && (err = FSpCatMove(item, &trash)) == noErr && movedTo != NULL
        && (err = FSMakeFSSpec(trashVRefNum, trashDirID, item->name, &trash)) == noErr)
        *movedTo = trash;
    return err;
}

// 1.00 Mac: 10003d20
// Creates the install folder (recorded for rollback) or accepts an existing folder of that name.
static OSErr CreateInstallFolder(const FSSpec *folder, SInt32 *dirID)
{
    SInt32 newDirID;
    Boolean isDirectory;
    char name[64];
    OSErr err;

    err = FSpDirCreate(folder, smSystemScript, &newDirID);
    if (err == noErr) {
        g_CreatedDirs[g_CreatedDirCount++] = *folder;
    } else if (err == dupFNErr) {
        err = GetCatDirID(folder, &newDirID, &isDirectory);
        if (err == noErr && !isDirectory)
            err = dupFNErr;
    }
    if (err == noErr)
        *dirID = newDirID;
    if (err != noErr) {
        BlockMoveData(folder->name + 1, name, folder->name[0]);
        name[folder->name[0]] = 0;
        ShowOSErrorAlert(err, kStrFolderError, name);
        return err;
    }
    return err;
}

// 1.00 Mac: 10003e50
// A new folder in the Temporary Items folder of vRefNum named STR 40, then "STR 40 1".."STR 40 99".
// Bug kept: the tens digit is written only from 11 on (`> 10`), so attempt 10 is named "... 0".
// Bug kept: when all 100 names exist the last FSMakeFSSpec result, noErr, is returned with folder
// and dirID untouched.
static OSErr CreateTempStagingFolder(SInt16 vRefNum, FSSpec *folder, SInt32 *dirID)
{
    SInt16 tempVRefNum;
    SInt32 tempDirID;
    Str255 name;
    FSSpec spec;
    SInt32 i;
    OSErr err;

    err = FindFolder(vRefNum, kTemporaryFolderType, kCreateFolder, &tempVRefNum, &tempDirID);
    if (err == noErr) {
        for (i = 0; i <= 99; i++) {
            GetIndString(name, kInstallerStringsID, kStrTempFolderName);
            if (i > 0) {
                name[++name[0]] = ' ';
                if (i > 10)
                    name[++name[0]] = (unsigned char)('0' + i / 10);
                name[++name[0]] = (unsigned char)('0' + i % 10);
            }
            err = FSMakeFSSpec(tempVRefNum, tempDirID, name, &spec);
            if (err == fnfErr) {
                err = FSpDirCreate(&spec, smSystemScript, &tempDirID);
                if (err == noErr) {
                    *folder = spec;
                    *dirID = tempDirID;
                }
                break;
            }
        }
    }
    return err;
}

// 1.00 Mac: 10003fd0
// Moves a staged system file into Extensions or Control Panels. An item of the same name stays
// unless ours is newer (CompareFileVersions); then the old one goes to the Trash. A file that is
// not newer is deleted. Returns whether ours was moved in.
// Bug kept: when the Trash already holds an item of that name, it is deleted and the old file is
// trashed again into `inTrash`, but `trashed` - never written on that path - is what is deleted.
static Boolean MoveToSystemFolder(FSSpec *item, Boolean isExtension)
{
    Boolean moved = false;
    OSType folderType;
    SInt16 vRefNum;
    SInt32 dirID;
    SInt16 trashVRefNum;
    SInt32 trashDirID;
    FSSpec folder;
    FSSpec existing;
    FSSpec trashed;
    FSSpec inTrash;
    OSErr err;

    if (isExtension)
        folderType = kExtensionFolderType;
    else
        folderType = kControlPanelFolderType;
    if (FindFolder(item->vRefNum, folderType, kCreateFolder, &vRefNum, &dirID) != noErr)
        return moved;
    if (FSMakeFSSpec(vRefNum, dirID, (ConstStr255Param)"", &folder) != noErr)
        return moved;
    err = FSMakeFSSpec(vRefNum, dirID, item->name, &existing);
    if (err != noErr && err != fnfErr)
        return moved;

    if (err == fnfErr) {
        if (FSpCatMove(item, &folder) == noErr) {
            item->parID = dirID;
            moved = true;
        }
    } else if (CompareFileVersions(item, &existing) > 0) {
        err = MoveToTrash(&existing, &trashed);
        if (err == dupFNErr) {
            if ((err = FindFolder(kOnSystemDisk, kTrashFolderType, kCreateFolder, &trashVRefNum, &trashDirID)) == noErr
                && (err = FSMakeFSSpec(trashVRefNum, trashDirID, existing.name, &inTrash)) == noErr
                && (err = FSpDelete(&inTrash)) == noErr)
                err = MoveToTrash(&existing, &inTrash);
        }
        if (err == noErr) {
            FSpDelete(&trashed);
            if (FSpCatMove(item, &folder) == noErr) {
                item->parID = dirID;
                moved = true;
            }
        }
    } else {
        FSpDelete(item);
    }
    return moved;
}

// 1.00 Mac: 100041a8
// Moves file into the folder whose directory ID is folder->parID.
static OSErr MoveFileIntoFolder(const FSSpec *file, const FSSpec *folder)
{
    FSSpec destination;
    OSErr err;

    if ((err = FSMakeFSSpec(folder->vRefNum, folder->parID, (ConstStr255Param)"", &destination)) == noErr)
        err = FSpCatMove(file, &destination);
    return err;
}

// 1.00 Mac: 10004204
// Copies one open fork to another through buffer, uncached, with progress after every chunk.
// *wroteSome is set when a write failed after writing part of a chunk.
static OSErr CopyForkData(SInt16 sourceRefNum, SInt16 destRefNum, Boolean *wroteSome, void *buffer,
                          SInt32 bufferSize)
{
    ParamBlockRec source;
    ParamBlockRec dest;
    OSErr readErr;
    OSErr writeErr;
    OSErr err;

    if (buffer == NULL || bufferSize == 0)
        return paramErr;

    source.ioParam.ioRefNum = sourceRefNum;
    dest.ioParam.ioRefNum = destRefNum;
    if ((err = PBGetEOFSync(&source)) != noErr)
        return err;
    dest.ioParam.ioMisc = source.ioParam.ioMisc;
    if ((err = PBSetEOFSync(&dest)) != noErr)
        return err;

    source.ioParam.ioPosMode = fsFromStart;
    source.ioParam.ioPosOffset = 0;
    if ((readErr = PBSetFPosSync(&source)) != noErr)
        return readErr;
    dest.ioParam.ioPosMode = fsFromStart;
    dest.ioParam.ioPosOffset = 0;
    if ((writeErr = PBSetFPosSync(&dest)) != noErr)
        return writeErr;

    source.ioParam.ioBuffer = (Ptr)buffer;
    source.ioParam.ioPosMode = fsAtMark | kNoCacheMask;
    source.ioParam.ioReqCount = bufferSize;
    dest.ioParam.ioBuffer = (Ptr)buffer;
    dest.ioParam.ioPosMode = fsAtMark | kNoCacheMask;
    while (readErr == noErr && writeErr == noErr) {
        readErr = PBReadSync(&source);
        dest.ioParam.ioReqCount = source.ioParam.ioActCount;
        writeErr = PBWriteSync(&dest);
        if (writeErr != noErr && dest.ioParam.ioActCount > 0)
            *wroteSome = true;
        g_InstallBytesDone += dest.ioParam.ioActCount;
        UpdateProgress(g_InstallBytesDone, g_InstallBytesTotal, NULL);
        YieldToThinThread(0);
        if (g_InstallCancelled)
            return userCanceledErr;
    }
    if (writeErr != noErr)
        return writeErr;
    if (readErr != eofErr)
        return readErr;
    return noErr;
}






























































































































































































































































// 1.00 Mac: 100043b8
// Both forks, then the Finder info (with the table's icon location) of source onto target.
// Bug kept: when the buffer cannot be allocated nothing is copied and noErr is returned.
static OSErr CopyFileBothForks(const FSSpec *source, const FSSpec *target, Point iconLocation)
{
    OSErr err = noErr;
    Boolean wroteSome = false;
    SInt16 sourceRefNum = -1;
    SInt16 targetRefNum = -1;
    CInfoPBRec pb = {};
    Str63 name;
    void *buffer;

    buffer = SMemAlloc(kCopyChunkSize, __FILE__, __LINE__, 0x10000000);
    if (buffer == NULL)
        goto done;

    if ((err = FSpOpenDF(source, fsRdPerm, &sourceRefNum)) != noErr)
        goto done;
    if ((err = FSpOpenDF(target, fsRdWrPerm, &targetRefNum)) != noErr)
        goto done;
    if ((err = CopyForkData(sourceRefNum, targetRefNum, &wroteSome, buffer, kCopyChunkSize)) != noErr)
        goto done;
    err = FSClose(sourceRefNum);
    sourceRefNum = -1;
    if (err != noErr)
        goto done;
    err = FSClose(targetRefNum);
    targetRefNum = -1;
    if (err != noErr)
        goto done;

    if ((err = FSpOpenRF(source, fsRdPerm, &sourceRefNum)) != noErr)
        goto done;
    if ((err = FSpOpenRF(target, fsRdWrPerm, &targetRefNum)) != noErr)
        goto done;
    if ((err = CopyForkData(sourceRefNum, targetRefNum, &wroteSome, buffer, kCopyChunkSize)) != noErr)
        goto done;
    err = FSClose(sourceRefNum);
    sourceRefNum = -1;
    if (err != noErr)
        goto done;
    err = FSClose(targetRefNum);
    targetRefNum = -1;
    if (err != noErr)
        goto done;

    BlockMoveData(source->name, name, source->name[0] + 1);
    pb.hFileInfo.ioNamePtr = name;
    pb.hFileInfo.ioFDirIndex = 0;
    pb.hFileInfo.ioVRefNum = source->vRefNum;
    pb.hFileInfo.ioDirID = source->parID;
    if ((err = PBGetCatInfoSync(&pb)) != noErr)
        goto done;
    pb.hFileInfo.ioFlFndrInfo.fdLocation.v = iconLocation.v - kIconLocationBias;
    pb.hFileInfo.ioFlFndrInfo.fdLocation.h = iconLocation.h - kIconLocationBias;
    pb.hFileInfo.ioFlFndrInfo.fdFlags &= ~kHasBeenInited;
    BlockMoveData(target->name, name, target->name[0] + 1);
    pb.hFileInfo.ioNamePtr = name;
    pb.hFileInfo.ioFDirIndex = 0;
    pb.hFileInfo.ioVRefNum = target->vRefNum;
    pb.hFileInfo.ioDirID = target->parID;
    err = PBSetCatInfoSync(&pb);

done:
    if (sourceRefNum != -1)
        FSClose(sourceRefNum);
    if (targetRefNum != -1)
        FSClose(targetRefNum);















































    if (buffer != NULL)
        SMemFree(buffer, __FILE__, __LINE__, 0);
    return err;
}

// The strncpy below copies a component without its terminator and terminates it itself; GCC
// warns about that at -O2.
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wstringop-truncation"
#endif
// 1.00 Mac: 10004690
// Walks the '\\'-separated path below (vRefNum, dirID), creating missing folders (recorded for
// rollback), and makes target from the last component, or from fileName when that is not empty.
// A "DF. "/"RF. " prefix (first two characters case-insensitive) is stripped and reported.
static OSErr ResolveInstallTarget(SInt16 vRefNum, SInt32 dirID, const char *path, const char *fileName,
                                  FSSpec *target, Boolean *exists, Boolean *resourceFork, Boolean *dataFork)
{
    OSErr err;
    const char *start;
    SInt32 length;
    Boolean isDirectory;
    FSSpec folder;
    char component[256];
    Str255 folderName;
    Str255 name;
    char dataPrefix[] = "DF. ";
    char resourcePrefix[] = "RF. ";
    char prefix[4];

    *exists = false;
    *resourceFork = false;
    *dataFork = false;
    do {
        while (*path == '\\')
            path++;
        start = path;
        path = strchr(path, '\\');
        if (path != NULL)
            length = path - start;
        else
            length = strlen(start);
        strncpy(component, start, length);
        component[length] = 0;

        if (path != NULL) {
            BlockMoveData(start, folderName + 1, length);
            folderName[0] = (unsigned char)length;
            err = FSMakeFSSpec(vRefNum, dirID, folderName, &folder);
            if (err != noErr && err != fnfErr) {
                ShowOSErrorAlert(err, kStrResolveFolderError, component);
                return err;
            }
            if (err == fnfErr) {
                err = FSpDirCreate(&folder, smSystemScript, &dirID);
                if (err != noErr) {
                    ShowOSErrorAlert(err, kStrFolderError, component);
                    return err;
                }
                g_CreatedDirs[g_CreatedDirCount++] = folder;
            } else {
                err = GetCatDirID(&folder, &dirID, &isDirectory);
                if (!isDirectory && err == noErr) {
                    ShowOSErrorAlert(err, kStrNotAFolder, component);
                    return dupFNErr;
                }
                if (err != noErr) {
                    ShowOSErrorAlert(err, kStrFolderInfoError, component);
                    return err;
                }
            }
        } else {
            if (*fileName != 0) {
                start = fileName;
                length = strlen(fileName);
            }
            if (length > 3) {
                // MSL's toupper is a macro over __upper_map; here it is the library call.
                prefix[0] = (char)toupper(start[0]);
                prefix[1] = (char)toupper(start[1]);
                prefix[2] = start[2];
                prefix[3] = ' ';
                if (*(SInt32 *)prefix == *(SInt32 *)dataPrefix) {
                    *dataFork = true;
                    start += 3;
                    length -= 3;
                } else if (*(SInt32 *)prefix == *(SInt32 *)resourcePrefix) {
                    *resourceFork = true;
                    start += 3;
                    length -= 3;
                }
            }
            BlockMoveData(start, name + 1, length);
            name[0] = (unsigned char)length;
            err = FSMakeFSSpec(vRefNum, dirID, name, target);
            if (err != noErr && err != fnfErr) {
                ShowOSErrorAlert(err, kStrResolveFileError, component);
                return err;
            }
            *exists = err == noErr;
            err = noErr;
            break;
        }
    } while (path != NULL);
    return err;
}
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic pop
#endif

// 1.00 Mac: 10004a04
// Creates spec ('????'/'????', or keeps it) and sets the fork's length to size, or grows it by
// size (grow: an archive that gets members). This is where a full disk shows (STR 23, dskFulErr).
static OSErr PreallocateFile(const FSSpec *spec, SInt32 size, Boolean grow, Boolean resourceFork, Boolean *created,
                             Point iconLocation)
{
    SInt16 refNum = 0;
    SInt32 length;
    FInfo finderInfo;
    char name[64];
    OSErr err;

    err = FSpCreate(spec, kTypeUnknown, kTypeUnknown, smSystemScript);
    if (err != noErr && err != dupFNErr)
        goto done;
    FSpGetFInfo(spec, &finderInfo);
    finderInfo.fdLocation.v = iconLocation.v - kIconLocationBias;
    finderInfo.fdLocation.h = iconLocation.h - kIconLocationBias;
    finderInfo.fdFlags &= ~kHasBeenInited;
    FSpSetFInfo(spec, &finderInfo);
    *created = err == noErr;

    if (resourceFork) {
        FSpCreateResFile(spec, kTypeUnknown, kTypeUnknown, smSystemScript);
        err = ResError();
        if (err != noErr && err != dupFNErr)
            goto done;
        if ((err = FSpOpenRF(spec, fsWrPerm, &refNum)) != noErr)
            goto done;
    } else {
        if ((err = FSpOpenDF(spec, fsWrPerm, &refNum)) != noErr)
            goto done;
    }
    if (grow) {
        if ((err = GetEOF(refNum, &length)) != noErr)
            goto done;
        length += size;
    } else {
        length = size;
    }
    err = SetEOF(refNum, length);

done:
    if (err != noErr) {
        BlockMoveData(spec->name + 1, name, spec->name[0]);
        name[spec->name[0]] = 0;
        ShowOSErrorAlert(err, kStrFileError, name);
    }
    if (refNum != 0)
        FSClose(refNum);
    return err;
}

// 1.00 Mac: 10004be8
// For an application: when the desktop database of its volume has no APPL entry for its creator,
// adds every icon family of its bundle (ICN#, icl4, icl8, ics#, ics4, ics8 per FREF file type).
// Bug kept: the parent-folder and name match of the APPL entry (EqualString) is computed and
// ignored, so any entry for the creator, wherever it points, counts as registered.
// Bug kept: of the six icon handles per file type only the last is disposed; the five others
// (detached) leak.
static void RegisterAppInDesktopDB(const FSSpec *app)
{
    FInfo finderInfo;
    SInt16 refNum;
    Handle bundle;
    Handle resource;
    Boolean hasIcon[32];
    SInt16 iconResID[32];
    SInt16 fileRefResID[32];
    Ptr p;
    SInt16 typeCount;
    SInt16 i;
    SInt16 j;
    SInt16 count;
    OSType type;
    SInt16 localID;
    SInt16 resID;
    DTPBRec pb;
    Str255 appName;
    SInt16 index;
    Boolean found;
    OSErr err;
    UInt32 localIndex;
    UInt32 k;
    OSType fileType;

    if (FSpGetFInfo(app, &finderInfo) != noErr || finderInfo.fdType != kTypeApplication)
        return;
    refNum = FSpOpenResFile(app, fsRdPerm);
    if (refNum == -1)
        return;
    bundle = Get1IndResource(kTypeBundle, 1);
    if (bundle == NULL) {
        CloseResFile(refNum);
        return;
    }
    DetachResource(bundle);

    // BNDL: signature, ID, type count - 1, then per type the type, its count - 1 and
    // (local ID, resource ID) pairs.
    ZeroMemory(hasIcon, sizeof(hasIcon));
    ZeroMemory(iconResID, sizeof(iconResID));
    ZeroMemory(fileRefResID, sizeof(fileRefResID));
    typeCount = *(SInt16 *)(*bundle + 6);
    p = *bundle + 8;
    for (i = 0; i <= typeCount; i++) {
        type = *(OSType *)p;
        count = *(SInt16 *)(p + 4);
        p += 6;
        for (j = 0; j <= count; j++) {
            localID = *(SInt16 *)p;
            resID = *(SInt16 *)(p + 2);
            p += 4;
            if (type == kTypeIconList) {
                iconResID[localID] = resID;
                hasIcon[localID] = 1;
            } else if (type == kTypeFileRef) {
                fileRefResID[localID] = resID;
            }
        }
    }
    DisposeHandle(bundle);

    ZeroMemory(&pb, sizeof(pb));
    pb.ioVRefNum = app->vRefNum;
    pb.ioNamePtr = NULL;
    if (PBDTGetPath(&pb) == noErr && pb.ioDTRefNum != 0) {
        found = false;
        index = 1;
        do {
            pb.ioIndex = index;
            pb.ioFileCreator = finderInfo.fdCreator;
            pb.ioNamePtr = appName;
            err = PBDTGetAPPLSync(&pb);
            if (err == noErr) {
                found = true;
                if (pb.ioAPPLParID == app->parID)
                    EqualString(appName, app->name, true, true);
            }
            index++;
        } while (err == noErr);

        if (!found) {
            pb.ioNamePtr = NULL;
            pb.ioAPPLParID = 0;
            pb.ioIndex = 0;
            for (localIndex = 0; localIndex < 32; localIndex++) {
                if (!hasIcon[localIndex])
                    continue;
                resource = Get1Resource(kTypeFileRef, fileRefResID[localIndex]);
                if (resource == NULL)
                    continue;
                fileType = **(OSType **)resource;
                ReleaseResource(resource);
                DesktopIconType iconTypes[6] = {
                    { 0x49434E23, 1 },              // 'ICN#' kLargeIcon
                    { 0x69636C34, 2 },              // 'icl4' kLarge4BitIcon
                    { 0x69636C38, 3 },              // 'icl8' kLarge8BitIcon
                    { 0x69637323, 4 },              // 'ics#' kSmallIcon
                    { 0x69637334, 5 },              // 'ics4' kSmall4BitIcon
                    { 0x69637338, 6 }               // 'ics8' kSmall8BitIcon
                };
                for (k = 0; k < 6; k++) {
                    resource = Get1Resource(iconTypes[k].resType, iconResID[localIndex]);
                    if (resource == NULL)
                        continue;
                    DetachResource(resource);
                    HLock(resource);
                    pb.ioTagInfo = 0;
                    pb.ioDTBuffer = *resource;
                    pb.ioDTReqCount = GetHandleSize(resource);
                    pb.ioIconType = iconTypes[k].iconType;
                    pb.ioFileCreator = finderInfo.fdCreator;
                    pb.ioFileType = fileType;
                    PBDTAddIconSync(&pb);
                }
                DisposeHandle(resource);
            }
        }
    }
    CloseResFile(refNum);
}

// 1.00 Mac: 10004f90
// Appends length bytes (and a return when addReturn) to text at *offset, which advances.
static OSErr AppendToHandle(const void *data, SInt32 length, Boolean addReturn, Handle text, SInt32 *offset)
{
    SInt32 position = *offset;
    Ptr p;
    OSErr err;

    SetHandleSize(text, position + length + (addReturn ? 1 : 0));
    if ((err = MemError()) != noErr)
        return err;
    HLock(text);
    p = *text;
    BlockMoveData(data, p + position, length);
    position += length;
    if (addReturn)
        p[position++] = '\r';
    *offset = position;
    HUnlock(text);
    return noErr;
}

// 1.00 Mac: 1000505c
// Appends to the SimpleText file STR 41 in installFolder: its name, date and time, STR 42, then
// the full path of every created file (control panels, then extensions, then the rest).
static void WriteInstallLog(const FSSpec *installFolder)
{
    Handle text = NULL;
    SInt16 refNum = 0;
    SInt32 length = 0;
    Str255 logName;
    Str255 header;
    Str255 line;
    Str255 time;
    UInt32 now;
    SInt32 dirID;
    Boolean isDirectory;
    FSSpec logSpec;
    SInt32 pass;
    UInt32 systemMask;
    UInt32 i;
    InstallFileEntry *entry;
    short pathLength;
    Handle path;
    OSErr err;
    ConstStr255Param separator = (const unsigned char *)"\x04    ";
    ConstStr255Param lineEnd = (const unsigned char *)"\x02\r\r";

    GetIndString(logName, kInstallerStringsID, kStrLogFileName);
    GetIndString(header, kInstallerStringsID, kStrLogHeader);
    if (GetCatDirID(installFolder, &dirID, &isDirectory) != noErr || !isDirectory)
        goto done;
    err = FSMakeFSSpec(installFolder->vRefNum, dirID, logName, &logSpec);
    if (err != noErr && err != fnfErr)
        goto done;
    err = FSpCreate(&logSpec, kCreatorSimpleText, kTypeText, smSystemScript);
    if (err != noErr && err != dupFNErr)
        goto done;
    if (FSpOpenDF(&logSpec, fsWrPerm, &refNum) != noErr)
        goto done;
    SetFPos(refNum, fsFromLEOF, 0);
    text = NewHandle(1);
    if (text == NULL)
        goto done;

    if (AppendToHandle(logName + 1, logName[0], true, text, &length) != noErr)
        goto done;
    GetDateTime(&now);
    IUDateString((SInt32)now, abbrevDate, line);
    BlockMoveData(separator + 1, line + line[0] + 1, separator[0]);
    line[0] += separator[0];
    IUTimeString((SInt32)now, true, time);
    BlockMoveData(time + 1, line + line[0] + 1, time[0]);
    line[0] += time[0];
    BlockMoveData(lineEnd + 1, line + line[0] + 1, lineEnd[0]);
    line[0] += lineEnd[0];
    if (AppendToHandle(line + 1, line[0], false, text, &length) != noErr)
        goto done;
    if (AppendToHandle(header + 1, header[0], false, text, &length) != noErr)
        goto done;

    for (pass = 1; pass <= 3; pass++) {
        switch (pass) {
        case 1:
            systemMask = kInstallControlPanel;
            break;
        case 2:
            systemMask = kInstallExtension;
            break;
        case 3:
            systemMask = 0;
            break;
        }
        for (i = 0; i < kInstallFileCount; i++) {
            entry = &g_InstallFiles[i];
            if ((entry->flags & (kInstallControlPanel | kInstallExtension)) != systemMask)
                continue;
            if (!(entry->state & kInstallStateCreated) || (entry->state & kInstallStateResFork))
                continue;
            path = NULL;
            if (FSpGetFullPath(&entry->target, &pathLength, &path) != noErr)
                break;
            HLock(path);
            // Bug kept: on an append failure the path handle leaks.
            if (AppendToHandle(*path, pathLength, true, text, &length) != noErr)
                break;
            if (path != NULL)
                DisposeHandle(path);
        }
    }
    AppendToHandle("\r\r", 2, true, text, &length);
    HLock(text);
    FSWrite(refNum, &length, *text);

done:
    if (text != NULL)
        DisposeHandle(text);
    if (refNum != 0)
        FSClose(refNum);
}

// 1.00 Mac: 100053f0
void InitInstallState(void)
{
    ResetInstallState();
}

// 1.00 Mac: 10005410
SInt32 ComputeInstallSize(const char *ownerName, const char *cdKey, UInt32 mask)
{
    SInt32 total = 0;
    UInt32 i;
    InstallFileEntry *entry;
    UInt32 flags;
    char source[256];

    for (i = 0; i < kInstallFileCount; i++) {
        entry = &g_InstallFiles[i];
        flags = entry->flags;
        if (!(mask & flags))
            continue;
        source[0] = 0;
        if (*entry->volumeName != 0) {
            strcpy(source, entry->volumeName);
            strcat(source, "\\");
        }
        strcat(source, entry->source);
        if (entry->fixedSize > 0)
            total += entry->fixedSize;
        else if (flags & kInstallCDKey)
            total += EncodedSize(strlen(cdKey) + 1);
        else if (flags & kInstallOwnerName)
            total += EncodedSize(strlen(ownerName) + 1);
        else if (flags & kInstallEncryptedMember)
            total += GetMpqFileEncryptedSize(source);
        else if (flags & kInstallFromTome)
            total += GetMpqFileSize(source);
        else
            total += GetSourceFileSize(source);
    }
    return total;
}

// GCC sees the uninitialised copy of the bug kept below at -O2.
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmaybe-uninitialized"
#endif
// 1.00 Mac: 10005538
// The disk-space check: resolves every target of mask and pre-allocates it at its final size
// before anything is copied. Asks once before overwriting (Cancel: userCanceledErr).
OSErr ReserveInstallFiles(const FSSpec *installFolder, const char *ownerName, const char *cdKey, UInt32 mask,
                          Boolean *usedInstallFolder)
{
    OSErr err = noErr;
    Boolean confirmed = false;
    SInt32 installDirID = 0;
    UInt32 i;
    InstallFileEntry *entry;
    UInt32 flags;
    UInt32 intoArchive;
    SInt32 size;
    SInt16 vRefNum;
    SInt32 dirID;
    OSErr tempErr;
    FSSpec tempFolder;
    SInt32 tempDirID;
    FSSpec target;
    FSSpec parent;
    Boolean archiveExists;
    Boolean exists;
    Boolean resourceFork;
    Boolean dataFork;
    Boolean created;
    char source[256];
    char destination[256];

    *usedInstallFolder = false;
    for (i = 0; i < kInstallFileCount; i++) {
        entry = &g_InstallFiles[i];
        flags = entry->flags;
        if (!(mask & flags))
            continue;
        source[0] = 0;
        if (*entry->volumeName != 0) {
            strcpy(source, entry->volumeName);
            strcat(source, "\\");
        }
        strcat(source, entry->source);

        intoArchive = flags & kInstallIntoArchive;
        if (intoArchive) {
            if (installDirID == 0) {
                if ((err = CreateInstallFolder(installFolder, &installDirID)) != noErr)
                    return err;
                *usedInstallFolder = true;
            }
            err = ResolveInstallTarget(installFolder->vRefNum, installDirID, entry->destination, "", &target,
                                       &archiveExists, &resourceFork, &dataFork);
            if (err != noErr)
                return err;
            if (!archiveExists) {
                ShowOSErrorAlert(fnfErr, kStrMissingArchive, entry->destination);
                return -1;
            }
        }

        if (flags & kInstallDiscChange) {
            entry->target = target;
            entry->state &= ~kInstallStateCreated;
            entry->state &= ~kInstallStateResFork;
            entry->state &= ~kInstallStateDataFork;
            continue;
        }

        if (flags & (kInstallCDKey | kInstallOwnerName | kInstallEncryptedMember)) {
            if (flags & kInstallCDKey)
                size = EncodedSize(strlen(cdKey) + 1);
            else if (flags & kInstallOwnerName)
                size = EncodedSize(strlen(ownerName) + 1);
            else
                size = GetMpqFileEncryptedSize(source);
            resourceFork = false;
            err = PreallocateFile(&target, size, true, resourceFork, &created, entry->iconLocation);
            entry->target = target;
            entry->state = (entry->state & ~kInstallStateCreated) | (created ? kInstallStateCreated : 0);
            entry->state = (entry->state & ~kInstallStateResFork) | (resourceFork ? kInstallStateResFork : 0);
            entry->state &= ~kInstallStateDataFork;
            if (err != noErr)
                return err;
            continue;
        }

        if (flags & kInstallFromTome)
            size = GetMpqFileSize(source);
        else
            size = GetSourceFileSize(source);
        if (intoArchive) {
            resourceFork = false;
            err = PreallocateFile(&target, size, true, resourceFork, &created, entry->iconLocation);
            entry->target = target;
            entry->state = (entry->state & ~kInstallStateCreated) | (created ? kInstallStateCreated : 0);
            entry->state = (entry->state & ~kInstallStateResFork) | (resourceFork ? kInstallStateResFork : 0);
            entry->state &= ~kInstallStateDataFork;
            if (err != noErr)
                return err;
            continue;
        }

        // System files are staged in a temporary folder on the system disk; everything else goes
        // below the install folder.
        vRefNum = 0;
        dirID = 0;
        if (flags & (kInstallControlPanel | kInstallExtension)) {
            tempErr = noErr;
            if (g_TempFolder.name[0] == 0) {
                // Bug kept: see CreateTempStagingFolder - with all 100 names taken it returns noErr
                // and tempFolder/tempDirID are copied uninitialised.
                tempErr = CreateTempStagingFolder(kOnSystemDisk, &tempFolder, &tempDirID);
                if (tempErr == noErr) {
                    g_TempFolder = tempFolder;
                    g_TempFolderDirID = tempDirID;
                }
            }
            if (tempErr == noErr) {
                vRefNum = g_TempFolder.vRefNum;
                dirID = g_TempFolderDirID;
            }
        }
        if (vRefNum == 0 && dirID == 0) {
            if (installDirID == 0) {
                if ((err = CreateInstallFolder(installFolder, &installDirID)) != noErr)
                    return err;
                *usedInstallFolder = true;
            }
            vRefNum = installFolder->vRefNum;
            dirID = installDirID;
        }

        strcpy(destination, entry->destination);
        strcat(destination, "\\");
        strcat(destination, entry->source);
        err = ResolveInstallTarget(vRefNum, dirID, destination, entry->fileName, &target, &exists, &resourceFork,
                                   &dataFork);
        if (err != noErr)
            return err;

        if (flags & kInstallReplaceParent) {
            if (FSMakeFSSpec(target.vRefNum, target.parID, (ConstStr255Param)"", &parent) == noErr) {
                err = FSMakeFSSpec(parent.vRefNum, parent.parID, target.name, &parent);
                if (err == noErr || err == fnfErr) {
                    exists = err == noErr;
                    target = parent;
                }
            }
        }

        if (exists && !confirmed && !resourceFork) {
            if (ShowConfirmAlert(-1, 0, kStrConfirmOverwrite))
                confirmed = true;
            else
                return userCanceledErr;
        }
        err = PreallocateFile(&target, size, false, resourceFork, &created, entry->iconLocation);
        // A data fork (or plain file) is ours from now on, also when it replaced an existing one.
        if (!resourceFork)
            created = true;
        entry->target = target;
        entry->state = (entry->state & ~kInstallStateCreated) | (created ? kInstallStateCreated : 0);
        entry->state = (entry->state & ~kInstallStateResFork) | (resourceFork ? kInstallStateResFork : 0);
        entry->state = (entry->state & ~kInstallStateDataFork) | (dataFork ? kInstallStateDataFork : 0);
        if (err != noErr)
            return err;
    }
    return err;
}
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic pop
#endif

// 1.00 Mac: 10005b1c
// The copy thread (thin thread, transition vector 1001b028). param: InstallThreadParams.
// Bug kept: the target archive is tested against NULL, but the Mac MPQCreateArchive returns
// MPQAPI_INVALID_HARCHIVE ((HARCHIVE)-1) on failure, so the missing-archive alert never shows and
// the add then fails on the bad handle.
void InstallThreadProc(void *param)
{
    const InstallThreadParams *params = (const InstallThreadParams *)param;
    const FSSpec *aliasFolder = params->aliasFolder;
    const char *ownerName = params->ownerName;
    const char *cdKey = params->cdKey;
    UInt32 mask = params->mask;
    BOOL result = FALSE;
    UInt32 i;
    InstallFileEntry *entry;
    FSSpec *target;
    UInt32 flags;
    const char *member;
    HARCHIVE archive;
    UInt32 intoArchive;
    char archivePath[256];
    char discFormat[256];
    char format[256];
    char fileName[32];
    char source[256];
    SInt32 aliasDirID;
    Boolean isDirectory;
    FSSpec alias;
    FInfo finderInfo;
    OSErr err;

    for (i = 0; i < kInstallFileCount; i++) {
        entry = &g_InstallFiles[i];
        target = &entry->target;
        flags = entry->flags;
        archive = NULL;
        member = entry->source;
        if (g_InstallCancelled) {
            result = FALSE;
            break;
        }
        if (!(mask & flags))
            continue;

        if (flags & kInstallDiscChange) {
            CloseInstallerArchives();
            if (!FindInstallDisc(entry->volumeName, false)) {
                GetIndString((StringPtr)discFormat, kInstallerStringsID, kStrInsertDisc);
                p2cstr((StringPtr)discFormat);
                g_ProgressStatus[0] = (unsigned char)sprintf((char *)g_ProgressStatus + 1, discFormat, entry->fileName);
                UpdateProgress(g_InstallBytesDone, g_InstallBytesTotal, g_ProgressStatus);
                if (!EnsureInstallDiscInserted(entry->volumeName, entry->fileName)) {
                    result = FALSE;
                    break;
                }
            }
            OpenInstallerArchives(entry->volumeName, entry->destination, member);
            continue;
        }

        source[0] = 0;
        if (*entry->volumeName != 0) {
            strcpy(source, entry->volumeName);
            strcat(source, "\\");
        }
        strcat(source, member);

        intoArchive = flags & kInstallIntoArchive;
        if (intoArchive) {
            MakeFilepath(archivePath, target->name, target->vRefNum, target->parID, 0, 0);
            archive = MPQCreateArchive(archivePath, MPQAPI_ARCHIVE_OPEN_EXISTING, 16);
            if (archive == NULL) {
                BlockMoveData(target->name + 1, archivePath, target->name[0]);
                archivePath[target->name[0]] = 0;
                ShowOSErrorAlert(fnfErr, kStrMissingArchive, archivePath);
                result = FALSE;
                break;
            }
        }

        GetIndString((StringPtr)format, kInstallerStringsID,
                     (flags & (kInstallControlPanel | kInstallExtension)) ? kStrInstallingSystem : kStrInstalling);
        p2cstr((StringPtr)format);
        BlockMoveData(target->name + 1, fileName, target->name[0]);
        fileName[target->name[0]] = 0;
        g_ProgressStatus[0] = (unsigned char)sprintf((char *)g_ProgressStatus + 1, format, fileName);
        if (!g_InstallCancelled)
            UpdateProgress(g_InstallBytesDone, g_InstallBytesTotal, g_ProgressStatus);

        if (flags & kInstallCDKey)
            result = AddEncryptedStringToMpq(archive, cdKey, strlen(cdKey), member);
        else if (flags & kInstallOwnerName)
            result = AddEncryptedStringToMpq(archive, ownerName, strlen(ownerName), member);
        else if (flags & kInstallEncryptedMember)
            result = AddEncryptedFileToMpq(archive, source, member, cdKey);
        else if (intoArchive)
            result = CopyMpqFileToMpq(archive, source, member, (flags & kInstallArchiveRaw) != 0);
        else if (!(flags & kInstallFromTome))
            result = CopySourceFile(source, target, entry->iconLocation);
        else
            result = ExtractMpqFileToFork(source, target, entry->iconLocation, entry->creator, entry->fileType,
                                          (entry->state & kInstallStateResFork) != 0,
                                          (entry->state & kInstallStateDataFork) != 0);

        if (archive != NULL)
            MPQCloseArchive(archive, NULL);
        if (!g_InstallCancelled)
            UpdateProgress(g_InstallBytesDone, g_InstallBytesTotal, g_ProgressStatus);
        if (!result) {
            if (!g_InstallCancelled)
                ShowOSErrorAlert(0, (flags & kInstallFromTome) ? kStrTomeError : kStrFileError, source);
            break;
        }

        if (flags & kInstallRegisterApp) {
            RegisterAppInDesktopDB(target);
            if (GetCatDirID(aliasFolder, &aliasDirID, &isDirectory) == noErr && isDirectory) {
                err = FSMakeFSSpec(target->vRefNum, aliasDirID, target->name, &alias);
                if (err == noErr) {
                    err = FSpGetFInfo(&alias, &finderInfo);
                    if (err == noErr && (finderInfo.fdFlags & kIsAlias))
                        err = FSpDelete(&alias);
                } else if (err == fnfErr) {
                    err = noErr;
                }
                if (err == noErr && MakeAliasFileToTarget(&alias, target) == noErr)
                    g_CreatedAliases[g_CreatedAliasCount++] = alias;
            }
        }
    }

    g_InstallThreadRunning = FALSE;
    g_InstallResult = result;
    if (!g_InstallCancelled)
        SignalProgressDone();
}

// 1.00 Mac: 10005ff0
BOOL RunInstallWithProgress(const FSSpec *aliasFolder, const char *ownerName, const char *cdKey, UInt32 mask)
{
    InstallThreadParams params;
    HANDLE thread;

    g_InstallBytesTotal = ComputeInstallSize(ownerName, cdKey, mask);
    g_InstallBytesDone = 0;
    g_ProgressStatus[0] = 0;
    g_InstallCancelled = FALSE;
    g_InstallThreadRunning = TRUE;
    OpenProgressDialog();
    params.aliasFolder = aliasFolder;
    params.ownerName = ownerName;
    params.cdKey = cdKey;
    params.mask = mask;
    thread = NewThinThread(InstallThreadProc, 0, &params, 0x8000, 0, 0x80);
    g_InstallCancelled = RunProgressDialog();
    CloseProgressDialog();
    while (g_InstallThreadRunning)
        YieldToThinThread(0);
    g_InstallCancelled = FALSE;
    DeleteThinThread(thread);
    return g_InstallResult;
}

// 1.00 Mac: 100060ec
// Moves the staged system files into place, puts a file over its final location (unused in 1.00),
// removes the staging folders, touches the Control Panels folder after a control panel went in,
// writes the log into logFolder (optional) and resets. The mask is not used.
void CommitInstall(UInt32, const FSSpec *logFolder, Boolean *needsRestart)
{
    Boolean controlPanelInstalled = false;
    UInt32 i;
    InstallFileEntry *entry;
    UInt8 state;
    UInt32 flags;
    Boolean moved;
    FInfo finderInfo;
    SInt16 vRefNum;
    SInt32 dirID;
    CInfoPBRec pb;
    Str255 name;
    UInt32 now;
    OSErr err;

    *needsRestart = false;
    SetBusyCursor();
    for (i = 0; i < kInstallFileCount; i++) {
        entry = &g_InstallFiles[i];
        state = entry->state;
        flags = entry->flags;
        if (!(state & kInstallStateCreated))
            continue;
        if ((flags & (kInstallControlPanel | kInstallExtension)) && !(state & kInstallStateResFork)) {
            moved = MoveToSystemFolder(&entry->target, (flags & kInstallExtension) != 0);
            entry->state = (entry->state & ~kInstallStateCreated) | (moved ? kInstallStateCreated : 0);
            if (moved && (flags & kInstallNeedsRestart))
                *needsRestart = true;
            if (moved && (flags & kInstallControlPanel))
                controlPanelInstalled = true;
        } else if (entry->finalLocation.name[0] != 0 && !(entry->state & kInstallStateResFork)) {
            err = FSpGetFInfo(&entry->finalLocation, &finderInfo);
            if (err == noErr) {
                if ((err = FSpDelete(&entry->finalLocation)) != noErr)
                    err = MoveToTrash(&entry->finalLocation, NULL);
            } else if (err == fnfErr) {
                err = noErr;
            }
            if (err == noErr) {
                MoveFileIntoFolder(&entry->target, &entry->finalLocation);
                entry->target = entry->finalLocation;
                entry->finalLocation.name[0] = 0;
                entry->finalLocation.vRefNum = 0;
                entry->finalLocation.parID = 0;
            }
        }
    }
    SetCursor(&qd.arrow);

    if (g_TempFolder.name[0] != 0)
        FSpDelete(&g_TempFolder);
    if (g_TempFolder2.name[0] != 0)
        FSpDelete(&g_TempFolder2);

    if (controlPanelInstalled) {
        FindFolder(kOnSystemDisk, kControlPanelFolderType, kCreateFolder, &vRefNum, &dirID);
        pb.dirInfo.ioNamePtr = name;
        name[0] = 0;
        pb.dirInfo.ioVRefNum = vRefNum;
        pb.dirInfo.ioFDirIndex = -1;
        pb.dirInfo.ioDrDirID = dirID;
        if (PBGetCatInfoSync(&pb) == noErr) {
            GetDateTime(&now);
            pb.dirInfo.ioDrMdDat = now;
            pb.dirInfo.ioFDirIndex = -1;
            pb.dirInfo.ioDrDirID = pb.dirInfo.ioDrParID;
            PBSetCatInfoSync(&pb);
        }
    }

    if (logFolder != NULL)
        WriteInstallLog(logFolder);
    ResetInstallState();
}

// 1.00 Mac: 10006360
// Deletes every created file, alias and folder (each list newest first) and the staging folders.
void RollbackInstall(void)
{
    UInt32 i;

    for (i = 0; i < kInstallFileCount; i++) {
        if (g_InstallFiles[i].state & kInstallStateCreated)
            FSpDelete(&g_InstallFiles[i].target);
    }
    while (g_CreatedAliasCount > 0)
        FSpDelete(&g_CreatedAliases[--g_CreatedAliasCount]);
    while (g_CreatedDirCount > 0)
        FSpDelete(&g_CreatedDirs[--g_CreatedDirCount]);
    if (g_TempFolder.name[0] != 0)
        FSpDelete(&g_TempFolder);
    if (g_TempFolder2.name[0] != 0)
        FSpDelete(&g_TempFolder2);
    ResetInstallState();
}

// 1.00 Mac: 10006450
// Orders two 'vers' NumVersions: major, minor/bug, stage, then the non-release revision, where a
// final-stage (0x80) revision of 0 counts as -1. 1 when ours is newer, -1 when older, else 0.
SInt32 CompareVersRecords(const NumVersion *ours, const NumVersion *theirs)
{
    SInt32 ourRevision;
    SInt32 theirRevision;

    if (ours->majorRev > theirs->majorRev)
        return 1;
    if (ours->majorRev < theirs->majorRev)
        return -1;
    if (ours->minorAndBugRev > theirs->minorAndBugRev)
        return 1;
    if (ours->minorAndBugRev < theirs->minorAndBugRev)
        return -1;
    if (ours->stage > theirs->stage)
        return 1;
    if (ours->stage < theirs->stage)
        return -1;
    ourRevision = ours->nonRelRev;
    theirRevision = theirs->nonRelRev;
    if (ours->stage == 0x80) {
        if (ourRevision == 0)
            ourRevision = -1;
        if (theirRevision == 0)
            theirRevision = -1;
    }
    if (ourRevision > theirRevision)
        return 1;
    if (ourRevision < theirRevision)
        return -1;
    return 0;
}
