// StarInstaller.cpp: 0x100088ac-0x1000ac0b, the installer's main unit. The file name is attested:
// "StarInstaller.cpp" (0x10019b85) is the __FILE__ LoadSoundFromArchive passes to SMemAlloc and
// SMemFree, with lines 269, 283, 295 and 296; each of those calls sits on that line here.
//
// What it holds, in address order:
// - the sounds: RIFF/WAVE parsing, four Sound Manager channels, the SetupDat\Audio\*.wav members
//   of InstallerResources.mpq preloaded into a list and played as compressed-format sound headers;
// - the system requirements (STR# 1000 3-7);
// - the install disc: finding the CD by volume name through Driver Gestalt, opening
//   "Support\Installer Resources" and "Support\Installer Tome" on it and the installer's own file as
//   MPQs, and the Insert CD dialog (DLOG 3007);
// - the install flow: RunInstall -> MiniReadMe (1001) -> Install Options (3002) -> space check ->
//   DoInstall -> License (1000) -> CD key (2100) -> the install engine -> SRegSaveData
//   "Diablo II Mac"/"Install Location" -> install log -> Finder -> Registration (3004) -> Install
//   Complete (3006, or 3005 when a restart is needed);
// - the menus, the event loop and main.
//
// The dialog and menu helpers that follow in the binary (0x1000ac0c-0x1000b067) are a unit of their
// own, DialogHelpers.cpp: in the Lord of Destruction 1.07 installer, StarInstaller.cpp's code ends
// at its static initialiser and those helpers come after it.
//
// The only Pascal string literal is the empty one (one zero byte at 0x10019c11), written as
// (ConstStr255Param)"". Four-character codes are written in hex with the characters in a comment.
#include "StarInstaller.h"
#include <stdio.h>
#include <string.h>

// LaunchApplicationByName formats with MSL's sprintf; the macOS SDK marks it deprecated.
#if defined(__clang__)
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#endif

// InsertDiscFilter's item when the disc is in. (ModalEventFilter's kQuitItem is in StarInstaller.h.)
enum {
    kItemDiscFound = -9876
};

// The RIFF chunk tags are compared as big-endian words (the original loads them with lwz); the
// macro reads them byte by byte so a little-endian host sees the same values.
#define RIFF_TAG(p) (((UInt32)(p)[0] << 24) | ((UInt32)(p)[1] << 16) | ((UInt32)(p)[2] << 8) | (UInt32)(p)[3])

// A preloaded .wav member (SMemAlloc 0x4c).
struct SoundNode {
/*0x00*/ char name[64];
/*0x40*/ void *data;
/*0x44*/ UInt32 size;
/*0x48*/ SoundNode *next;
};

// The WAVE 'fmt ' chunk as the original keeps it: Windows' WAVEFORMATEX, host byte order after
// ParseWaveFile.
#pragma pack(push, 2)
struct WaveFormat {
/*0x00*/ UInt16 formatTag;
/*0x02*/ UInt16 channels;
/*0x04*/ UInt32 samplesPerSec;
/*0x08*/ UInt32 avgBytesPerSec;
/*0x0c*/ UInt16 blockAlign;
/*0x0e*/ UInt16 bitsPerSample;
/*0x10*/ UInt16 extraSize;
};                                      // 0x12
// The 16 bytes of the chunk itself (PCMWAVEFORMAT).
struct WavePcmFormat {
    UInt16 formatTag;
    UInt16 channels;
    UInt32 samplesPerSec;
    UInt32 avgBytesPerSec;
    UInt16 blockAlign;
    UInt16 bitsPerSample;
};
#pragma pack(pop)

// The volume name EnsureInstallDiscInserted waits for.
// 1.00 Mac: 1001af78
static const char *g_InsertDiscVolume;
// InsertDiscFilter rescans the volumes when a null event comes 240 ticks after this. Nothing sets it.
// 1.00 Mac: 1001af7c
static UInt32 g_InsertDiscTicks;
// 1.00 Mac: 1001af80
static SoundNode *g_SoundList;
// The installer's own file, opened as an MPQ (priority 2000).
// 1.00 Mac: 1001af84
static HSARCHIVE g_AppArchive;
// Support\Installer Tome on the disc (priority 1500).
// 1.00 Mac: 1001af88
static HSARCHIVE g_TomeArchive;
// Support\Installer Resources on the disc (priority 1000).
// 1.00 Mac: 1001af8c
static HSARCHIVE g_ResourceArchive;
// 1.00 Mac: 1001d450
static SndChannelPtr g_SoundChannels[4];
// FindInstallDisc's last result and the disc it found.
// 1.00 Mac: 1002015c
static Boolean g_DiscFound;
// 1.00 Mac: 1002015e
static SInt16 g_DiscDrive;
// 1.00 Mac: 10020160
static SInt16 g_DiscDriverRefNum;
// 1.00 Mac: 10020162
static SInt16 g_DiscVRefNum;
// 1.00 Mac: 10020164
char g_SourcePath[260];
// 1.00 Mac: 10020268
Boolean g_Quit;

// Walks the chunks from `data` (*remaining bytes) to the one tagged `id`; returns its body and sets
// *size, or NULL. *remaining drops by every header and skipped body.
// 1.00 Mac: 100088ac
const UInt8 *FindRiffChunk(const UInt8 *data, UInt32 *remaining, UInt32 id, UInt32 *size) {
    for (;;) {
        if (*remaining < 8)
            return NULL;
        *remaining -= 8;
        UInt32 chunkSize = SwapLE32(*(const UInt32 *)(data + 4));
        UInt32 chunkId = RIFF_TAG(data);
        data += 8;
        if (chunkId == id) {
            *size = chunkSize;
            return data;
        }
        if (*remaining < chunkSize)
            return NULL;
        *remaining -= chunkSize;
        data += chunkSize;
    }
}

// Checks a RIFF/WAVE image of *size bytes, copies its 'fmt ' chunk to *format and returns the
// samples of its 'data' chunk, with their byte count in *size; NULL when the file is not usable.
// 1.00 Mac: 10008910
const UInt8 *ParseWaveFile(const UInt8 *data, UInt32 *size, WaveFormat *format) {
    UInt32 chunkSize = 0;
    if (*size < 12)
        return NULL;
    *size -= 12;
    if (RIFF_TAG(data) != 0x52494646 /* 'RIFF' */)
        return NULL;
    if (RIFF_TAG(data + 8) != 0x57415645 /* 'WAVE' */)
        return NULL;
    const UInt8 *chunk = FindRiffChunk(data + 12, size, 0x666D7420 /* 'fmt ' */, &chunkSize);
    if (!chunk)
        return NULL;
    if (chunkSize < 16)
        return NULL;
    if (*size < chunkSize)
        return NULL;
    *size -= chunkSize;
    data = chunk + chunkSize;
    *(WavePcmFormat *)format = *(const WavePcmFormat *)chunk;
    format->extraSize = 0;
    format->formatTag = SwapLE16(format->formatTag);
    format->channels = SwapLE16(format->channels);
    format->samplesPerSec = SwapLE32(format->samplesPerSec);
    format->avgBytesPerSec = SwapLE32(format->avgBytesPerSec);
    format->blockAlign = SwapLE16(format->blockAlign);
    format->bitsPerSample = SwapLE16(format->bitsPerSample);
    chunk = FindRiffChunk(data, size, 0x64617461 /* 'data' */, &chunkSize);
    if (!chunk)
        return NULL;
    if (*size < chunkSize)
        return NULL;
    *size = chunkSize;
    return chunk;
}

// Fades all four channels out over 20 ticks, then flushes and quiets each and restores its volume.
// 1.00 Mac: 10008ac8
void FadeOutAndStopSounds(void) {
    UInt32 startTicks = TickCount();
    UInt32 now = startTicks;
    SndCommand volume = {volumeCmd, 0, 0};
    while ((SInt32)(now - startTicks) <= 20) {
        volume.param2 = ((20 - (SInt32)(now - startTicks)) << 8) / 20;
        volume.param2 |= volume.param2 << 16;
        for (int i = 3; i >= 0; i--)
            SndDoImmediate(g_SoundChannels[i], &volume);
        now = TickCount();
    }
    for (UInt32 i = 0; i < 4; i++) {
        SndCommand flush = {flushCmd, 0, 0};
        SndCommand quiet = {quietCmd, 0, 0};
        SndDoImmediate(g_SoundChannels[i], &flush);
        SndDoImmediate(g_SoundChannels[i], &quiet);
        volume.param2 = 0x01000100;
        SndDoImmediate(g_SoundChannels[i], &volume);
    }
}









































































// Reads the MPQ member `name` whole into a new list node. NULL or "" does nothing.
// Bug kept: when SFileReadFile fails the file handle is never closed.
// 1.00 Mac: 10008c08
static void LoadSoundFromArchive(const char *name) {
    if (!name)
        return;
    if (!*name)
        return;
    SoundNode *node = (SoundNode *)SMemAlloc(sizeof(SoundNode), __FILE__, __LINE__, SMEM_FLAG_ZEROMEMORY);
    strcpy(node->name, name);

    HSFILE file;
    if (SFileOpenFile(name, &file)) {
        node->size = SFileGetFileSize(file, NULL);








        node->data = SMemAlloc(node->size, __FILE__, __LINE__, 0);
        if (SFileReadFile(file, node->data, node->size, NULL, NULL)) {
            SFileCloseFile(file);
            node->next = g_SoundList;
            g_SoundList = node;
            return;
        }
    }

    // The open or the read failed.


    if (node->data) SMemFree(node->data, __FILE__, __LINE__, 0);
    if (node) SMemFree(node, __FILE__, __LINE__, 0);
}

// Plays a preloaded sound on the first idle channel, only while the installer is the front process.
// GCC sees the uninitialised format of the bug below at -O2.
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmaybe-uninitialized"
#endif
// Bug kept: ParseWaveFile's result is not checked; an unusable file plays from NULL with an
// uninitialised format.
// Bug kept: the sample rate goes through FixRatio as a 16-bit value, so rates above 32767 Hz turn
// negative.
// 1.00 Mac: 10008d44
void PlaySound(const char *name) {
    if (!name)
        return;
    if (!*name)
        return;
    ProcessSerialNumber current = {0, kCurrentProcess};
    ProcessSerialNumber front;
    GetFrontProcess(&front);
    Boolean isFront = false;
    SameProcess(&current, &front, &isFront);
    if (!isFront)
        return;

    SoundNode *node;
    for (node = g_SoundList; node; node = node->next)
        if (strcmp(name, node->name) == 0)
            break;
    if (!node)
        return;

    UInt32 size = node->size;
    WaveFormat format;
    const UInt8 *samples = ParseWaveFile((const UInt8 *)node->data, &size, &format);
    CmpSoundHeader header = {};
    header.samplePtr = (Ptr)samples;
    header.numChannels = format.channels;
    header.sampleRate = FixRatio((SInt16)format.samplesPerSec, 1);
    header.loopStart = 0;
    header.loopEnd = 0;
    header.encode = cmpSH;
    header.baseFrequency = kMiddleC;
    header.numFrames = size / format.channels / (format.bitsPerSample / 8);
    header.format = format.bitsPerSample == 16 ? k16BitLittleEndianFormat : k8BitOffsetBinaryFormat;
    for (UInt32 i = 0; i < 4; i++) {
        SndCommand play = {bufferCmd, 0, 0};
        play.param2 = (SInt32)(intptr_t)&header;
        SCStatus status = {};
        SndChannelStatus(g_SoundChannels[i], sizeof(SCStatus), &status);
        if (!status.scChannelBusy) {
            SndDoCommand(g_SoundChannels[i], &play, true);
            return;
        }
    }
}
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic pop
#endif

// Opens the four sampled-sound channels and preloads the four installer sounds.
// unsure: the trailing call with NULL (which returns at once) is in the binary as written here.
// 1.00 Mac: 10008f84
static void InitSound(void) {
    for (UInt32 i = 0; i < 4; i++)
        SndNewChannel(&g_SoundChannels[i], sampledSynth, 0, NULL);
    LoadSoundFromArchive("SetupDat\\Audio\\StartSetup.wav");
    LoadSoundFromArchive("SetupDat\\Audio\\ClickItem.wav");
    LoadSoundFromArchive("SetupDat\\Audio\\ClickBattleNet.wav");
    LoadSoundFromArchive("SetupDat\\Audio\\HoverItem.wav");
    LoadSoundFromArchive(NULL);
}

// Mac OS 8.1, Color QuickDraw with deep GWorlds, the Thread Manager library, Sound Manager 3.1 and
// Display Manager 2.0. A failure shows message 2 with STR# 1000 item 3-7 naming what is missing.
// The tests of NewThread, SndSoundManagerVersion and DMGetDisplayMode against NULL are CFM
// weak-import checks: the import is NULL when its library is absent.
#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wtautological-pointer-compare"
#elif defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Waddress"
#endif
// 1.00 Mac: 1000901c
static Boolean CheckSystemRequirements(void) {
    Boolean ok = false;
    SInt16 reason;
    SInt32 response;
    Str255 message;

    if (Gestalt(gestaltSystemVersion, &response) != noErr || (response & 0xFFFF) < 0x0810) {
        reason = 3;
    } else if (Gestalt(gestaltQuickdrawFeatures, &response) != noErr || !(response & (1 << gestaltHasColor))
               || !(response & (1 << gestaltHasDeepGWorlds))) {
        reason = 4;
    } else if (Gestalt(gestaltThreadMgrAttr, &response) != noErr || !(response & (1 << gestaltThreadMgrPresent))
               || !(response & (1 << gestaltThreadsLibraryPresent)) || NewThread == NULL) {
        reason = 5;
    } else if (SndSoundManagerVersion == NULL) {
        reason = 6;
    } else {
        NumVersion soundVersion = SndSoundManagerVersion();
        if ((SInt16)((soundVersion.majorRev << 8) | soundVersion.minorAndBugRev) < 0x0310) {
            reason = 6;
        } else if (Gestalt(gestaltDisplayMgrAttr, &response) != noErr
                   || !(response & (1 << gestaltDisplayMgrPresent)) || DMGetDisplayMode == NULL) {
            reason = 7;
        } else if (Gestalt(gestaltDisplayMgrVers, &response) != noErr || response < 0x00020000) {
            reason = 7;
        } else {
            ok = true;
        }
    }
    if (!ok) {
        GetIndString(message, kInstallerStringsID, reason);
        p2cstr(message);
        ShowErrorAlert(-1, 1, 2, (char *)message);
    }
    return ok;
}
#if defined(__clang__)
#pragma clang diagnostic pop
#elif defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

// Gives the preferences file Storm keeps for the installer the creator 'Dbl2'.
// 1.00 Mac: 100091f8
static void SetPrefsFileCreator(void) {
    FSSpec spec;
    CInfoPBRec pb;
    if (GetApplicationPrefsFileFSSpec(&spec) == noErr) {
        pb.hFileInfo.ioNamePtr = spec.name;
        pb.hFileInfo.ioVRefNum = spec.vRefNum;
        pb.hFileInfo.ioDirID = spec.parID;
        pb.hFileInfo.ioFDirIndex = 0;
        if (PBGetCatInfoSync(&pb) == noErr && pb.hFileInfo.ioFlFndrInfo.fdCreator != 0x44626C32 /* 'Dbl2' */) {
            pb.hFileInfo.ioDirID = spec.parID;
            pb.hFileInfo.ioFlFndrInfo.fdCreator = 0x44626C32 /* 'Dbl2' */;
            PBSetCatInfoSync(&pb);
        }
    }
}

// Looks through the mounted volumes for a CD-ROM named volumeName. Found: its full path goes to
// g_SourcePath, its volume, driver and drive to the globals, and the result is true. Not found and
// ejectOtherDiscs: the first CD-ROM in a drive is ejected and unmounted.
// 1.00 Mac: 1000928c
Boolean FindInstallDisc(const char *volumeName, Boolean ejectOtherDiscs) {
    char wantedName[256];
    Str255 name;
    HParamBlockRec pb;
    SInt16 index = 0;

    strcpy(wantedName, volumeName);
    c2pstr(wantedName);
    for (;;) {
        pb.volumeParam.ioVolIndex = ++index;
        pb.volumeParam.ioNamePtr = name;
        pb.volumeParam.ioVRefNum = 0;
        g_DiscFound = false;
        if (PBHGetVInfoSync(&pb) != noErr)
            break;
        if (!EqualString(name, (ConstStr255Param)wantedName, false, false))
            continue;
        if (pb.volumeParam.ioVDrvInfo <= 0)
            continue;
        DCtlHandle driver = GetDCtlEntry(pb.volumeParam.ioVDRefNum);
        if (!driver)
            continue;
        if ((**driver).dCtlFlags & kmDriverGestaltEnableMask) {
            DriverGestaltParam status;
            status.csCode = kDriverGestaltCode;
            status.ioNamePtr = NULL;
            status.driverGestaltSelector = kdgDeviceType;
            status.ioCRefNum = pb.volumeParam.ioVDRefNum;
            status.ioVRefNum = pb.volumeParam.ioVDrvInfo;
            if (PBStatusSync((ParmBlkPtr)&status) == noErr && status.driverGestaltResponse == kdgCDType)
                g_DiscFound = true;
        }
        if (!g_DiscFound)
            continue;

        FSSpec root;
        Handle path;
        short pathLength;
        FSMakeFSSpec(pb.volumeParam.ioVRefNum, fsRtDirID, (ConstStr255Param)"", &root);
        path = NULL;
        if (FSpGetFullPath(&root, &pathLength, &path) == noErr) {
            if ((UInt32)pathLength < sizeof(g_SourcePath)) {
                BlockMove(*path, g_SourcePath, pathLength);
                g_SourcePath[pathLength] = 0;
            }
            DisposeHandle(path);
        }
        g_DiscVRefNum = pb.volumeParam.ioVRefNum;
        g_DiscDriverRefNum = pb.volumeParam.ioVDRefNum;
        g_DiscDrive = pb.volumeParam.ioVDrvInfo;
        return true;
    }

    if (ejectOtherDiscs) {
        index = 0;
        for (;;) {
            pb.volumeParam.ioVolIndex = ++index;
            pb.volumeParam.ioNamePtr = name;
            pb.volumeParam.ioVRefNum = 0;
            if (PBHGetVInfoSync(&pb) != noErr)
                break;
            if (pb.volumeParam.ioVDrvInfo <= 0)
                continue;
            DCtlHandle driver = GetDCtlEntry(pb.volumeParam.ioVDRefNum);
            if (!driver)
                continue;
            if (!((**driver).dCtlFlags & kmDriverGestaltEnableMask))
                continue;
            DriverGestaltParam status;
            status.csCode = kDriverGestaltCode;
            status.ioNamePtr = NULL;
            status.driverGestaltSelector = kdgDeviceType;
            status.ioCRefNum = pb.volumeParam.ioVDRefNum;
            status.ioVRefNum = pb.volumeParam.ioVDrvInfo;
            if (PBStatusSync((ParmBlkPtr)&status) != noErr)
                continue;
            if (status.driverGestaltResponse != kdgCDType)
                continue;
            ParamBlockRec eject;
            eject.volumeParam.ioVRefNum = pb.volumeParam.ioVRefNum;
            eject.volumeParam.ioNamePtr = NULL;
            if (PBEject(&eject) != noErr)
                continue;
            eject.volumeParam.ioVRefNum = pb.volumeParam.ioVRefNum;
            eject.volumeParam.ioNamePtr = NULL;
            if (PBUnmountVol(&eject) != noErr)
                continue;
            break;
        }
    }
    return false;
}

// Opens archivePath (relative to the disc's root) on the disc named volumeName as an MPQ.
// 1.00 Mac: 10009548
static HSARCHIVE OpenDiscArchive(const char *volumeName, const char *archivePath, UInt32 priority) {
    char fullPath[256];
    Str31 name;
    HSARCHIVE archive;
    if (FindInstallDisc(volumeName, false)) {
        SStrCopy((char *)name, archivePath, sizeof(name));
        c2pstr((char *)name);
        MakeFilepath(fullPath, name, g_DiscVRefNum, fsRtDirID, 0x3F3F3F3F /* '????' */, 0x3F3F3F3F /* '????' */);
        if (SFileOpenArchive(fullPath, priority, 0, &archive))
            return archive;
    }
    return NULL;
}

// Opens the disc's Resources MPQ (priority 1000), then its Tome (1500), then the installer's own
// file (2000). True when the Resources MPQ is open.
// Bug kept: the paths are copied before they are tested for NULL, and with no resourcesPath the
// result is never set (it returns whatever the register held). The Pascal copy of resourcesPath is
// never used.
#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wsometimes-uninitialized"
#pragma clang diagnostic ignored "-Wuninitialized"
#elif defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmaybe-uninitialized"
#pragma GCC diagnostic ignored "-Wuninitialized"
#endif
// 1.00 Mac: 10009600
Boolean OpenInstallerArchives(const char *volumeName, const char *resourcesPath, const char *tomePath) {
    Boolean ok;
    SInt16 discVRefNum;
    char tomeName[256];
    char resourcesName[256];
    char path[256];
    FSSpec appSpec;

    strcpy(resourcesName, resourcesPath);
    c2pstr(resourcesName);
    strcpy(tomeName, tomePath);
    c2pstr(tomeName);
    GetCurrentProcessInfo(NULL, &appSpec, NULL, NULL);
    SetBusyCursor();
    if (resourcesPath && *resourcesPath) {
        g_ResourceArchive = OpenDiscArchive(volumeName, resourcesPath, 1000);
        discVRefNum = g_DiscVRefNum;
        ok = g_ResourceArchive != NULL;
    }
    if (ok && tomePath && *tomePath) {
        MakeFilepath(path, (ConstStr255Param)tomeName, discVRefNum, fsRtDirID, 0, 0);
        SFileOpenArchive(path, 1500, 0, &g_TomeArchive);
    }
    MakeFilepath(path, appSpec.name, appSpec.vRefNum, appSpec.parID, 0, 0);
    SFileOpenArchive(path, 2000, 0, &g_AppArchive);
    SetCursor(&qd.arrow);
    return ok;
}
#if defined(__clang__)
#pragma clang diagnostic pop
#elif defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

// 1.00 Mac: 10009754
void CloseInstallerArchives(void) {
    FadeOutAndStopSounds();
    if (g_ResourceArchive)
        SFileCloseArchive(g_ResourceArchive);
    g_ResourceArchive = NULL;
    if (g_TomeArchive)
        SFileCloseArchive(g_TomeArchive);
    g_TomeArchive = NULL;
    if (g_AppArchive)
        SFileCloseArchive(g_AppArchive);
    g_AppArchive = NULL;
}

// The Insert CD dialog's filter: on a disk-inserted event, or a null event 240 ticks past
// g_InsertDiscTicks, looks for the disc (ejecting any other CD) and, if the installer is in front,
// ends the dialog with kItemDiscFound. Update events go to the installer and progress windows.
// Bug kept: g_InsertDiscTicks is never set, so once the machine has been up four seconds every null
// event rescans the volumes.
// 1.00 Mac: 100097c8
pascal Boolean InsertDiscFilter(DialogPtr /*theDialog*/, EventRecord *theEvent, DialogItemIndex *itemHit) {
    Boolean handled = false;
    LMSetSysEvtMask(LMGetSysEvtMask() | diskMask);
    Boolean discInserted = false;
    if (theEvent->what == diskEvt && (SInt16)(theEvent->message >> 16) == noErr)
        discInserted = true;
    Boolean pollDue = false;
    if (theEvent->what == nullEvent && theEvent->when > g_InsertDiscTicks + 240)
        pollDue = true;
    if (discInserted || pollDue) {
        if (FindInstallDisc(g_InsertDiscVolume, true)) {
            ProcessSerialNumber current;
            ProcessSerialNumber front;
            Boolean isFront;
            GetCurrentProcess(&current);
            GetFrontProcess(&front);
            SameProcess(&current, &front, &isFront);
            if (isFront) {
                *itemHit = kItemDiscFound;
                handled = true;
            }
        }
    }
    if (theEvent->what == updateEvt) {
        InstallerWindowUpdate(theEvent);
        RedrawProgressDialog(theEvent);
    }
    return handled;
}

// Returns at once if the disc is in (ejecting any other CD); else DLOG 3007 "Please insert the ^0"
// until it is (true) or the user cancels (false).
// 1.00 Mac: 100098f0
Boolean EnsureInstallDiscInserted(const char *volumeName, const char *discName) {
    char text[256];
    GrafPtr savedPort;
    ModalMenuState menus;
    DialogItemIndex itemHit;

    g_InsertDiscVolume = volumeName;
    if (FindInstallDisc(g_InsertDiscVolume, true))
        return true;
    strcpy(text, discName);
    c2pstr(text);
    ParamText((ConstStr255Param)text, (ConstStr255Param)"", (ConstStr255Param)"", (ConstStr255Param)"");
    DialogPtr dialog = GetNewDialog(3007, NULL, (WindowPtr)-1);
    GetPort(&savedPort);
    SetDialogDefaultItem(dialog, 0);
    SetDialogCancelItem(dialog, 1);
    ShowWindow(dialog);
    SetPort(dialog);
    ModalFilterUPP filter =
        NewRoutineDescriptor((ProcPtr)(void (*)(void))InsertDiscFilter, uppModalFilterProcInfo, kPowerPCISA);
    BeginModalMenus(dialog, &menus, false);
    do {
        RunMovableModalDialog(dialog, &menus, filter, &itemHit);
    } while (itemHit != kItemDiscFound && itemHit != 1);
    EndModalMenus(dialog, &menus);
    DisposeRoutineDescriptor(filter);
    DisposeDialog(dialog);
    SetPort(savedPort);
    return itemHit == kItemDiscFound;
}

// The filter every installer dialog uses or chains to: keeps the copy thread and Storm's sound
// running, redraws the installer window, and ends the dialog with kQuitItem once g_Quit is set.
// 1.00 Mac: 10009a60
pascal Boolean ModalEventFilter(DialogPtr /*theDialog*/, EventRecord *theEvent, DialogItemIndex *itemHit) {
    Boolean handled = false;
    YieldToThinThread(0);
    DirectSoundTickle(1000);
    if (theEvent->what == updateEvt)
        InstallerWindowUpdate(theEvent);
    if (g_Quit && theEvent->what == nullEvent) {
        *itemHit = kQuitItem;
        handled = true;
    }
    return handled;
}

// Stores an alias to the install folder under "Diablo II Mac"/"Install Location".
// 1.00 Mac: 10009af8
static void SaveInstallLocation(const FSSpec *installFolder) {
    AliasHandle alias;
    if (NewAlias(NULL, installFolder, &alias) == noErr && alias) {
        HLock((Handle)alias);
        SRegSaveData((char *)"Diablo II Mac", "Install Location", 0, (BYTE *)*alias, GetHandleSize((Handle)alias));
        DisposeHandle((Handle)alias);
    }
}

// DLOG/TEXT 1000, the license. True when the user agreed.
// 1.00 Mac: 10009b88
static Boolean ShowLicenseDialog(void) {
    return RunTextDialog(1000, ModalEventFilter, 1000, NULL, false) != 0;
}

// DLOG/TEXT 1001, the short read-me. True on OK.
// 1.00 Mac: 10009bd0
static Boolean ShowMiniReadMeDialog(void) {
    return RunTextDialog(1001, ModalEventFilter, 1001, NULL, false) != 0;
}

// DLOG 3004. On item 1 it opens the registration URL (STR# 1000 item 33) through Internet Config;
// if that fails it offers to copy the URL to the clipboard (title 14, message 15-17) and confirms
// the copy (18/19). Item 2 or kQuitItem close it without registering.
// 1.00 Mac: 10009c18
static void RunRegistrationDialog(void) {
    // A function-local static UPP with its guard (guard 0x1001af70, UPP 0x1001af74).
    static Boolean s_filterInit;
    static ModalFilterUPP s_filter;
    GrafPtr savedPort;
    ModalMenuState menus;
    DialogItemIndex itemHit;
    Str255 url;
    SInt16 messageIndex;

    if (!s_filterInit) {
        s_filter = NewRoutineDescriptor((ProcPtr)(void (*)(void))ModalEventFilter, uppModalFilterProcInfo, kPowerPCISA);
        s_filterInit = true;
    }
    GetPort(&savedPort);
    DialogPtr dialog = GetNewDialog(3004, NULL, (WindowPtr)-1);
    SetCursor(&qd.arrow);
    SetDialogDefaultItem(dialog, 1);
    ShowWindow(dialog);
    SetPort(dialog);
    BeginModalMenus(dialog, &menus, false);
    Boolean doRegister = false;
    Boolean done = false;
    do {
        RunMovableModalDialog(dialog, &menus, s_filter, &itemHit);
        switch (itemHit) {
        case 1:
            done = true;
            doRegister = true;
            break;
        case 2:
        case kQuitItem:
            done = true;
            break;
        }
    } while (!done);
    EndModalMenus(dialog, &menus);
    DisposeDialog(dialog);
    SetPort(savedPort);
    InstallerWindowUpdate(NULL);

    if (doRegister) {
        GetIndString(url, kInstallerStringsID, 33);
        switch (LaunchURLWithInternetConfig((const char *)&url[1], url[0], NULL, NULL)) {
        case 0:
            messageIndex = 0;
            break;
        case 2:
        case 3:
            messageIndex = 16;
            break;
        case 4:
            messageIndex = 17;
            break;
        default:
            messageIndex = 15;
            break;
        }
        if (messageIndex != 0 && ShowConfirmAlert(0, 14, messageIndex)) {
            if (ZeroScrap() == noErr && PutScrap(url[0], 0x54455854 /* 'TEXT' */, &url[1]) == noErr)
                ShowErrorAlert(0, 18, 19);
        }
    }
}

// Launches the application at `path`: relative to the installer's folder, else (after asking for the
// disc) on the volume "Diablo II Install". Sounds are stopped first; failure shows STR# 1000 item 10.
// 1.00 Mac: 10009e44
void LaunchApplicationByName(const char *path) {
    LaunchParamBlockRec launch = {};
    FSSpec appSpec;
    Str255 name;
    FSSpec target;
    OSErr err;

    GetCurrentProcessInfo(NULL, &appSpec, NULL, NULL);
    strcpy((char *)name, path);
    c2pstr((char *)name);
    err = FSMakeFSSpec(appSpec.vRefNum, appSpec.parID, name, &target);
    if (err != noErr) {
        if (!EnsureInstallDiscInserted("Diablo II Install", "Diablo II Install Disc"))
            return;
        name[0] = (char)sprintf((char *)&name[1], "Diablo II Install%s", path);
        err = FSMakeFSSpec(0, 0, name, &target);
    }
    if (err == noErr) {
        FadeOutAndStopSounds();
        launch.launchBlockID = extendedBlock;
        launch.launchEPBLength = extendedBlockLen;
        launch.launchControlFlags = launchContinue | launchNoFileFlags;
        launch.launchAppSpec = &target;
        err = LaunchApplication(&launch);
    }
    if (err != noErr)
        ShowErrorAlert(err, 0, 10, path);
}

// DLOG 3006 "Installation Complete", or 3005 when a restart is needed. Item 2 (3005's Restart)
// restarts through the Finder. True (quit the installer) for Restart or kQuitItem.
// 1.00 Mac: 10009fb4
static Boolean RunInstallCompleteDialog(Boolean needsRestart) {
    // A function-local static UPP with its guard (guard 0x1001af68, UPP 0x1001af6c).
    static Boolean s_filterInit;
    static ModalFilterUPP s_filter;
    GrafPtr savedPort;
    ModalMenuState menus;
    DialogItemIndex itemHit;

    if (!s_filterInit) {
        s_filter = NewRoutineDescriptor((ProcPtr)(void (*)(void))ModalEventFilter, uppModalFilterProcInfo, kPowerPCISA);
        s_filterInit = true;
    }
    Boolean result = false;
    Boolean restart = false;
    SInt16 dialogID = needsRestart ? 3005 : 3006;
    GetPort(&savedPort);
    DialogPtr dialog = GetNewDialog(dialogID, NULL, (WindowPtr)-1);
    SetCursor(&qd.arrow);
    SetDialogDefaultItem(dialog, 1);
    SetDialogCancelItem(dialog, 1);
    ShowWindow(dialog);
    SetPort(dialog);
    BeginModalMenus(dialog, &menus, false);
    Boolean done = false;
    do {
        RunMovableModalDialog(dialog, &menus, s_filter, &itemHit);
        switch (itemHit) {
        case kQuitItem:
            done = true;
            result = true;
            break;
        case 1:
            done = true;
            break;
        case 2:
            done = true;
            result = true;
            restart = true;
            break;
        }
    } while (!done);
    EndModalMenus(dialog, &menus);
    DisposeDialog(dialog);
    SetPort(savedPort);
    if (restart)
        FinderRestart();
    return result;
}

// Closes the folder's Finder window if open, flushes the volume and, if the folder exists, flushes
// again and selects it in the Finder.
// 1.00 Mac: 1000a158
static void OpenFolderInFinder(const FSSpec *folder) {
    AliasHandle alias = NULL;
    ParamBlockRec flush;
    CInfoPBRec info;

    if (NewAliasMinimal(folder, &alias) == noErr && alias) {
        FinderCloseWindow(alias);
        DisposeHandle((Handle)alias);
    }
    flush.volumeParam.ioVRefNum = folder->vRefNum;
    flush.volumeParam.ioNamePtr = NULL;
    PBFlushVolSync(&flush);
    ZeroMemory(&info, sizeof(info));
    info.hFileInfo.ioNamePtr = (StringPtr)folder->name;
    info.hFileInfo.ioVRefNum = folder->vRefNum;
    info.hFileInfo.ioDirID = folder->parID;
    info.hFileInfo.ioFDirIndex = 0;
    if (PBGetCatInfoSync(&info) == noErr) {
        flush.volumeParam.ioVRefNum = folder->vRefNum;
        flush.volumeParam.ioNamePtr = NULL;
        PBFlushVolSync(&flush);
        if (NewAliasMinimal(folder, &alias) == noErr && alias) {
            FinderOpenSelection(alias);
            DisposeHandle((Handle)alias);
        }
    }
}

// Runs an install whose options are chosen. A game install (mask bits 0x0E000000) first shows the
// license and the CD-key dialog and ends with the registration dialog. The alias the engine makes
// goes into the install folder when the engine used it, else onto the desktop; the log goes to
// "Installer Logs", else the desktop. Returns RunInstallCompleteDialog's answer (quit), false when
// anything was cancelled or failed; files already reserved are then rolled back.
// Bug kept: for the add-on installs (no license, no CD key) ownerName and cdKey are passed to the
// engine uninitialised.
// 1.00 Mac: 1000a268
static Boolean DoInstall(UInt32 mask, FSSpec *installFolder) {
    Boolean result = false;
    Boolean reserved = false;
    UInt32 gameMask = mask & kInstallTypeGameMask;
    FSSpec logFolder;
    FSSpec desktop;
    FSSpec aliasFolder;
    Boolean usedInstallFolder;
    char cdKey[256];
    char ownerName[256];
    Boolean needsRestart;
    OSErr err;

    if (gameMask) {
        if (!ShowLicenseDialog())
            goto failed;
        InstallerWindowUpdate(NULL);
        if (!RunCDKeyDialog(ownerName, cdKey))
            goto failed;
        InstallerWindowUpdate(NULL);
    }
    InitInstallState();
    reserved = true;
    if (ReserveInstallFiles(installFolder, ownerName, cdKey, mask, &usedInstallFolder) != noErr)
        goto failed;
    FindFolder(kOnSystemDisk, kDesktopFolderType, kCreateFolder, &desktop.vRefNum, &desktop.parID);
    FSMakeFSSpec(desktop.vRefNum, desktop.parID, (ConstStr255Param)"", &desktop);
    if (usedInstallFolder)
        aliasFolder = *installFolder;
    else
        aliasFolder = desktop;
    if (!RunInstallWithProgress(&aliasFolder, ownerName, cdKey, mask))
        goto failed;

    SaveInstallLocation(installFolder);
    PageDetectInstallState();
    InstallerWindowUpdate(NULL);
    PlaySound(NULL);
    err = FindFolder(kOnSystemDisk, kInstallerLogsFolderType, kCreateFolder, &logFolder.vRefNum, &logFolder.parID);
    if (err == noErr)
        err = FSMakeFSSpec(logFolder.vRefNum, logFolder.parID, (ConstStr255Param)"", &logFolder);
    if (err != noErr)
        logFolder = desktop;
    CommitInstall(mask, &logFolder, &needsRestart);
    if (usedInstallFolder)
        OpenFolderInFinder(installFolder);
    if (gameMask) {
        RunRegistrationDialog();
        InstallerWindowUpdate(NULL);
    }
    result = RunInstallCompleteDialog(needsRestart);
    InstallerWindowUpdate(NULL);
    return result;

failed:
    if (reserved)
        RollbackInstall();
    return result;
}

// Resolves the alias SaveInstallLocation stored.
// Bug kept: with nothing stored the result is never set (it returns whatever the register held).
#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wsometimes-uninitialized"
#pragma clang diagnostic ignored "-Wuninitialized"
#elif defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmaybe-uninitialized"
#pragma GCC diagnostic ignored "-Wuninitialized"
#endif
// 1.00 Mac: 1000a4c4
OSErr LoadInstallLocation(FSSpec *installFolder) {
    OSErr err;
    DWORD size;
    Boolean wasChanged;
    if (SRegLoadData((char *)"Diablo II Mac", (char *)"Install Location", 0, NULL, 0, &size) && size) {
        Handle alias = NewHandle(size);
        HLock(alias);
        SRegLoadData((char *)"Diablo II Mac", (char *)"Install Location", 0, (LPBYTE)*alias, size, NULL);
        err = ResolveAlias(NULL, (AliasHandle)alias, installFolder, &wasChanged);
        DisposeHandle(alias);
    }
    return err;
}
#if defined(__clang__)
#pragma clang diagnostic pop
#elif defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

// The page items' <INS n> install types to install-record masks (StarInstaller.h). 1-3 are the
// game (with DrawSprocket and InputSprocket); 4-6 are add-ons into the saved location.
// 1.00 Mac: 1000a59c
UInt32 InstallTypeToFlags(SInt32 installType) {
    UInt32 flags = 0;
    switch (installType) {
    case 1:
        flags = 0xC8000000;
        break;
    case 2:
        flags = 0xC4000000;
        break;
    case 3:
        flags = 0xC2000000;
        break;
    case 4:
        flags = 0x10000000;
        break;
    case 5:
        flags = 0x30000000;
        break;
    case 6:
        flags = 0x20000000;
        break;
    default:
        FatalError("Unknown install type");
        break;
    }
    return flags;
}

// A page button's install. A game install asks for the read-me and the options (folder
// "Diablo II Folder", STR# 1000 item 32, at the boot volume's root); an add-on uses the saved
// location. Then the free-space check (10 MB extra for a game install; message 12/13), then
// DoInstall, whose answer becomes g_Quit.
// 1.00 Mac: 1000a638
void RunInstall(SInt32 installType) {
    UInt32 flags;
    FSSpec installFolder;
    OSErr err;

    flags = InstallTypeToFlags(installType);
    if (flags & kInstallTypeGameMask) {
        err = FindFolder(kOnSystemDisk, kVolumeRootFolderType, kDontCreateFolder, &installFolder.vRefNum,
                         &installFolder.parID);
        if (err == noErr) {
            err = ShowMiniReadMeDialog() ? (OSErr)noErr : (OSErr)userCanceledErr;
            InstallerWindowUpdate(NULL);
        }
        if (err == noErr) {
            GetIndString(installFolder.name, kInstallerStringsID, 32);
            err = RunInstallOptionsDialog(&flags, &installFolder, &g_Quit) ? (OSErr)noErr : (OSErr)userCanceledErr;
            InstallerWindowUpdate(NULL);
        }
    } else {
        err = LoadInstallLocation(&installFolder);
    }
    if (err == noErr) {
        HParamBlockRec pb = {};
        pb.volumeParam.ioVRefNum = installFolder.vRefNum;
        err = PBHGetVInfoSync(&pb);
        if (err == noErr) {
            SInt32 freeBytes = (SInt32)(pb.volumeParam.ioVAlBlkSiz * pb.volumeParam.ioVFrBlk);
            SInt32 needed = ComputeInstallSize("*", "0000000000000000", flags);
            if (flags & kInstallTypeGameOption)
                needed += 0xA00000;
            if (needed > freeBytes) {
                ShowErrorAlert(0, 12, 13);
                err = userCanceledErr;
            }
        }
    }
    if (err == noErr)
        g_Quit = DoInstall(flags, &installFolder);
}

// Apple menu: any item but the first opens that desk accessory. File menu item 1 quits.
// Bug kept: the Apple menu is looked up as menu 1, which does not exist (it is 128), so the item
// text comes from a NULL menu.
// 1.00 Mac: 1000a7ec
static void DoMenuCommand(SInt32 menuResult) {
    SInt16 item = (SInt16)(menuResult & 0xFFFF);
    Str255 itemName;
    switch ((UInt32)menuResult >> 16) {
    case 128:
        if (item != 1) {
            GetMenuItemText(GetMenuHandle(1), item, itemName);
            OpenDeskAcc(itemName);
        }
        break;
    case 129:
        if (item == 1)
            g_Quit = true;
        break;
    }
    HiliteMenu(0);
}

// One WaitNextEvent. A click in the installer window acts on mouse-up.
// 1.00 Mac: 1000a888
static void HandleNextEvent(void) {
    WindowPtr window;
    EventRecord event;

    YieldToThinThread(0);
    WaitNextEvent(everyEvent, &event, 0, NULL);
    switch (event.what) {
    case mouseDown:
        switch (FindWindow(event.where, &window)) {
        case inSysWindow:
            SystemClick(&event, window);
            break;
        case inMenuBar:
            DoMenuCommand(MenuSelect(event.where));
            break;
        case inContent:
            break;
        case inDrag:
            DragWindow(window, event.where, &qd.screenBits.bounds);
            break;
        }
        break;
    case mouseUp:
        switch (FindWindow(event.where, &window)) {
        case inContent:
            InstallerWindowClick(event.where);
            break;
        }
        break;
    case keyDown:
        if (event.modifiers & cmdKey)
            DoMenuCommand(MenuKey((CharParameter)(event.message & charCodeMask)));
        else
            InstallerWindowKey((char)(event.message & charCodeMask));
        break;
    case updateEvt:
        InstallerWindowUpdate(&event);
        break;
    case osEvt:
        if ((event.message >> 24) == suspendResumeMessage && (event.message & resumeFlag))
            InitCursor();
        break;
    case kHighLevelEvent:
        AEProcessAppleEvent(&event);
        break;
    }
}

// Shows the installer window and plays StartSetup.wav, then runs events until g_Quit is set or a
// CD read error is pending.
// 1.00 Mac: 1000aa08
static void RunMainLoop(void) {
    SetPrefsFileCreator();
    InstallerWindowCreate();
    PlaySound("SetupDat\\Audio\\StartSetup.wav");
    Boolean done = false;
    do {
        HandleNextEvent();
        InstallerWindowIdle();
        if (g_Quit)
            done = true;
        if (!CheckIoError(true))
            done = true;
    } while (!done);
    InstallerWindowDestroy();
}

// MBAR 128 with the desk accessories in the Apple menu; its first item (About) disabled.
// 1.00 Mac: 1000aa88
static void InitMenuBar(void) {
    Handle menuBar = GetNewMBar(128);
    if (menuBar) {
        SetMenuBar(menuBar);
        DisposeHandle(menuBar);
        MenuHandle appleMenu = GetMenuHandle(128);
        if (appleMenu) {
            AppendResMenu(appleMenu, 0x44525652 /* 'DRVR' */);
            DisableItem(appleMenu, 1);
        }
        DrawMenuBar();
    }
}

// 1.00 Mac: 1000ab18
static void ShutdownSound(void) {
    FadeOutAndStopSounds();
}

// The archives come from the CD "Diablo II Install"; if they cannot be opened the user is asked
// for the disc once, and if they still cannot be opened (with the disc in) message 9 is shown.
// 1.00 Mac: 1000ab38
int main(void) {
    SetEventMask(everyEvent);
    InitMenuBar();
    InstallAppleEventHandlers();
    InstallIoErrorHandler();
    if (!CheckSystemRequirements())
        return 0;
    if (!OpenInstallerArchives("Diablo II Install", "Support\\Installer Resources", "Support\\Installer Tome")) {
        Boolean inserted = EnsureInstallDiscInserted("Diablo II Install", "Diablo II Install Disc");
        if (!OpenInstallerArchives("Diablo II Install", "Support\\Installer Resources", "Support\\Installer Tome")) {
            if (inserted)
                ShowErrorAlert(-2, 0, 9);
            return 0;
        }
    }
    InitSound();
    RunMainLoop();
    CloseInstallerArchives();
    ShutdownSound();
    return 0;
}
