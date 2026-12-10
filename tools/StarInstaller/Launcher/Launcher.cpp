// Launcher.cpp (ours): the "Diablo II Installer" application on the 1.00 disc. Its data fork is a
// 3296-byte PEF (code 0x10000000-0x1000097f, data/TOC at 0x10000980) whose only own function is
// main below; the rest is the Metrowerks runtime (__start, __register_fragment, global
// destruction, exit) and the cross-TOC glue for its 34 InterfaceLib imports, none of it rebuilt.
//
// The file name is ours: the launcher has no strings at all (only OSType immediates), so nothing
// names its source file.
//
// What it does: if a copy of the installer is already running (a process with the launcher's own
// name, other than itself), bring it to the front and quit. Otherwise write the resources 'Fork'
// (by index 1 and 2, ids 0 and 1) out as the data and resource forks of a new application with the
// launcher's own name in "Cleanup At Startup" on the system disk, creator 'D2In', and launch it. The
// copy is the real installer (installer PEF + Storm in the data fork, its resources in the
// resource fork); the Finder deletes it at the next startup. Any failure shows DLOG 5100 ("The
// installer cannot start up.") and quits.
//
// The launcher defines its own QuickDraw globals (in the original the runtime provides `qd`, at data
// offset 0x520); the installer instead imports them from Storm.
#include "MacToolbox.h"

#define kLauncherErrorDialogID  5100
#define kForkResourceType       0x466F726B          // 'Fork'
#define kInstallerCreator       0x4432496E          // 'D2In'
#define kApplicationFileType    0x4150504C          // 'APPL'

QDGlobals qd;

// The original is `void main(void)` in effect: it sets no return value. C++ requires int, so this
// returns 0.
// Note: on the failure path neither the open forks nor the resource handles are released; the
// process exits right after.
// 1.00 Launcher: 1000001c
int main(void)
{
    ProcessSerialNumber currentPSN = {0, kCurrentProcess};
    ProcessInfoRec currentInfo = {sizeof(ProcessInfoRec), NULL, {0, 0}, 0, 0, 0, NULL, 0, 0, {0, 0}, 0, 0, NULL};
    FSSpec launcherSpec = {0, 0, {0}};
    ProcessSerialNumber psn;
    ProcessInfoRec info;
    Str31 processName;
    Boolean sameProcess;
    SInt16 vRefNum;
    SInt32 dirID;
    FSSpec copySpec;
    SInt16 refNums[2];
    Handle fork;
    SInt32 size;
    SInt32 count;
    SInt16 i;
    LaunchParamBlockRec launch;
    DialogPtr dialog;
    DialogItemIndex itemHit;

    MaxApplZone();
    MoreMasters();
    MoreMasters();
    MoreMasters();
    InitGraf(&qd.thePort);
    InitFonts();
    InitWindows();
    InitMenus();
    TEInit();
    InitDialogs(NULL);
    InitCursor();

    // The initializer images are at data+0xcc (PSN), +0xd4 (info) and +0x110 (FSSpec); the compiler
    // stores processInfoLength and processAppSpec separately.
    currentInfo.processInfoLength = sizeof(ProcessInfoRec);
    currentInfo.processAppSpec = &launcherSpec;
    if (GetProcessInformation(&currentPSN, &currentInfo) != noErr)
        goto fail;

    {
        // Initializer images at data+0x158 (PSN) and +0x160 (info).
        ProcessSerialNumber nextPSN = {0, kNoProcess};
        ProcessInfoRec nextInfo = {sizeof(ProcessInfoRec), NULL, {0, 0}, 0, 0, 0, NULL, 0, 0, {0, 0}, 0, 0, NULL};

        psn = nextPSN;
        info = nextInfo;
    }
    info.processInfoLength = sizeof(ProcessInfoRec);
    info.processName = processName;
    while (GetNextProcess(&psn) == noErr && GetProcessInformation(&psn, &info) == noErr &&
           SameProcess(&currentPSN, &psn, &sameProcess) == noErr) {
        if (sameProcess)
            continue;
        if (EqualString(processName, launcherSpec.name, false, true)) {
            SetFrontProcess(&psn);
            ExitToShell();
        }
    }

    if (FindFolder(kOnSystemDisk, kChewableItemsFolderType, kCreateFolder, &vRefNum, &dirID) != noErr)
        goto fail;
    FSMakeFSSpec(vRefNum, dirID, launcherSpec.name, &copySpec);
    FSpDelete(&copySpec);
    if (FSpCreate(&copySpec, kInstallerCreator, kApplicationFileType, smSystemScript) != noErr)
        goto fail;
    FSpCreateResFile(&copySpec, kInstallerCreator, kApplicationFileType, smSystemScript);
    if (ResError() != noErr)
        goto fail;
    if (FSpOpenDF(&copySpec, fsWrPerm, &refNums[0]) != noErr)
        goto fail;
    if (FSpOpenRF(&copySpec, fsWrPerm, &refNums[1]) != noErr)
        goto fail;

    // 'Fork' index 1 (id 0) becomes the data fork, index 2 (id 1) the resource fork.
    for (i = 0; i < 2; i++) {
        fork = GetIndResource(kForkResourceType, i + 1);
        if (fork == NULL)
            goto fail;
        HLock(fork);
        size = GetResourceSizeOnDisk(fork);
        count = size;
        if (ResError() != noErr)
            goto fail;
        if (FSWrite(refNums[i], &count, *fork) != noErr)
            goto fail;
        if (size != count)
            goto fail;
        FSClose(refNums[i]);
    }

    launch.launchBlockID = extendedBlock;
    launch.launchEPBLength = extendedBlockLen;
    launch.launchFileFlags = 0;
    launch.launchControlFlags = launchContinue | launchNoFileFlags;
    launch.launchAppSpec = &copySpec;
    launch.launchAppParameters = NULL;
    if (LaunchApplication(&launch) == noErr)
        return 0;

fail:
    dialog = GetNewDialog(kLauncherErrorDialogID, NULL, (WindowPtr)-1);
    SetDialogDefaultItem(dialog, 1);
    ShowWindow(dialog);
    ModalDialog(NULL, &itemHit);
    DisposeDialog(dialog);
    return 0;
}
