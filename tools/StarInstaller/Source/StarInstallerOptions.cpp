// StarInstallerOptions.cpp: the file name is inferred from LoD 1.07, whose counterparts of these
// functions pass it as __FILE__ (lines 144 and 242); 1.00 calls neither SMemAlloc nor SMemFree here
// and passes no file name.
//
// The Install Options dialog (DLOG/DITL 3002, help 'hdlg' 3002) and its folder picker (Standard
// File's CustomPutFile with a hook and a filter). 1.00 Mac 0x100077ec-0x10008577, 7 functions.
// The literal pool is the unit's own block 0x10019aed-0x10019b84; its small data is
// 0x1001af50-0x1001af67 (the two globals below and two compiler double constants).
//
// The dialog shows the destination folder, the free space on its volume and the space the chosen
// options need, with three check boxes (Diablo II, InputSprocket, DrawSprocket). The three
// statText items' texts in the DITL are printf formats; the dialog reads them once and fills them
// in on every change. When the default destination exists already the user must pick a folder
// first ("--Select a folder--").
#include "StarInstaller.h"

#include <stdio.h>
#include <string.h>

// The texts are formatted with MSL's sprintf; the macOS SDK marks it deprecated.
#if defined(__APPLE__)
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#endif

#define kInstallOptionsDialogID 3002

// DITL 3002.
enum {
    kItemInstall            = 1,
    kItemCancel             = 2,
    kItemAvailableText      = 5,        // "%s available on volume."
    kItemSelectFolder       = 6,
    kItemInstallGame        = 7,
    kItemInstallInputSprocket = 8,
    kItemRequiredText       = 9,        // "This installation uses %s."
    kItemFolderText         = 12,       // "The folder "%s" %son the volume "%s""
    kItemInstallDrawSprocket = 13,
    kItemBalloonHelp        = 14
};

// STR# 1000 items.
#define kStrSelectFolderAlert   11      // "Please select the folder you would like to install into."
#define kStrNoSpaceTitle        12      // "There is not enough free space on the selected volume."
#define kStrNoSpaceMessage      13
#define kStrInParentFolder      34      // "in the folder "%s" "
#define kStrSelectAFolder       35      // "  --Select a folder--"
#define kStrPutFilePrompt       36      // "Install Diablo II into:"
#define kStrKilobytes           43      // "KB"
#define kStrMegabytes           44      // "MB"
#define kStrGigabytes           45      // "GB"

// What the dialog and UpdateInstallOptionsText share (on RunInstallOptionsDialog's stack).
struct InstallOptionsContext {
/*0x000*/ DialogPtr dialog;
/*0x004*/ FSSpec *installFolder;
/*0x008*/ UInt32 flags;                 // the options chosen so far (install-type mask)
/*0x00c*/ Boolean enoughSpace;
/*0x00d*/ Boolean folderUnselected;     // the default destination exists: a folder must be picked
/*0x00e*/ char folderFormat[128];       // item 12's text, as a C string
/*0x08e*/ char availableFormat[128];    // item 5's
/*0x10e*/ char requiredFormat[128];     // item 9's
};                                      // 0x18e
typedef struct InstallOptionsContext InstallOptionsContext;

static char *FormatKilobytes(SInt32 kilobytes, char *buffer);
static void UpdateInstallOptionsText(InstallOptionsContext *ctx);
static Boolean SelectInstallFolder(FSSpec *folder, Boolean *quit);

// CustomPutFile's `where`: (-1, -1) centres the dialog on the main screen.
// 1.00 Mac: 1001af50
static Point s_PutFileWhere = {-1, -1};

// Set by InstallOptionsFilter on activate and OS events; the dialog loop then recomputes the
// Install button's state.
// 1.00 Mac: 1001af54
static Boolean g_OptionsNeedRefresh = false;

// The disc is (re)mounted and the installer archives reopened first, since the install that follows
// reads from them. On Mac OS before 8.6 with USB present InputSprocket is not offered.
// Bug kept: GetDialogItemText can write up to 256 bytes into each of the 128-byte format buffers;
// the DITL texts are short enough.
// 1.00 Mac: 100077ec
Boolean RunInstallOptionsDialog(UInt32 *flags, FSSpec *installFolder, Boolean *quit)
{
    InstallOptionsContext ctx;
    ModalMenuState menus;
    GrafPtr savedPort;
    DialogPtr dialog;
    ModalFilterUPP filterUPP;
    FSSpec existing;
    SInt32 systemVersion;
    SInt32 usbAttributes;
    DialogItemIndex itemHit;
    UInt32 options;
    UInt32 gameOptions;
    Boolean result;
    Boolean done;
    Boolean balloonsOn = false;

    *quit = false;
    options = *flags;
    gameOptions = options & kInstallTypeGameOption;
    CloseInstallerArchives();
    EnsureInstallDiscInserted("Diablo II Install", "Diablo II Install Disc");
    OpenInstallerArchives("Diablo II Install", "Support\\Installer Resources", "Support\\Installer Tome");

    GetPort(&savedPort);
    dialog = GetNewDialog(kInstallOptionsDialogID, NULL, (WindowPtr)-1);
    SetPort(dialog);
    if (Gestalt(gestaltSystemVersion, &systemVersion) == noErr && systemVersion < 0x0860 &&
        Gestalt(gestaltUSBAttr, &usbAttributes) == noErr && (usbAttributes & (1 << gestaltUSBPresent))) {
        options &= ~kInstallTypeInputSprocket;
        DisableDialogItem(dialog, kItemInstallInputSprocket);
    }
    SetCursor(&qd.arrow);
    SetDialogDefaultItem(dialog, kItemInstall);
    SetDialogCancelItem(dialog, kItemCancel);
    SetCheckBox(dialog, kItemInstallGame, gameOptions != 0);
    SetCheckBox(dialog, kItemInstallDrawSprocket, (options & kInstallTypeDrawSprocket) != 0);
    SetCheckBox(dialog, kItemInstallInputSprocket, (options & kInstallTypeInputSprocket) != 0);

    ctx.dialog = dialog;
    ctx.installFolder = installFolder;
    ctx.flags = options;
    GetDialogItemText(GetDialogItemHandle(dialog, kItemFolderText), (StringPtr)ctx.folderFormat);
    GetDialogItemText(GetDialogItemHandle(dialog, kItemAvailableText), (StringPtr)ctx.availableFormat);
    GetDialogItemText(GetDialogItemHandle(dialog, kItemRequiredText), (StringPtr)ctx.requiredFormat);
    p2cstr((StringPtr)ctx.folderFormat);
    p2cstr((StringPtr)ctx.availableFormat);
    p2cstr((StringPtr)ctx.requiredFormat);
    ctx.folderUnselected = false;
    if (FSMakeFSSpec(installFolder->vRefNum, installFolder->parID, installFolder->name, &existing) == noErr)
        ctx.folderUnselected = true;
    EnableDialogItem(dialog, kItemInstall, options != 0);
    UpdateInstallOptionsText(&ctx);
    ShowWindow(dialog);

    filterUPP = NewRoutineDescriptor((ProcPtr)(void (*)(void))InstallOptionsFilter, uppModalFilterProcInfo,
                                     kPowerPCISA);
    BeginModalMenus(dialog, &menus, false);
    result = false;
    done = false;
    do {
        RunMovableModalDialog(dialog, &menus, filterUPP, &itemHit);
        EnableDialogItem(dialog, kItemFolderText, !ctx.folderUnselected);
        if (g_OptionsNeedRefresh) {
            EnableDialogItem(dialog, kItemInstall, options != 0);
            g_OptionsNeedRefresh = false;
        }
        switch (itemHit) {
        case kItemInstall:
            if (options == 0)
                break;
            if (ctx.folderUnselected && (options & gameOptions)) {
                ShowErrorAlert(0, 0, kStrSelectFolderAlert);
                break;
            }
            if (!ctx.enoughSpace) {
                ShowErrorAlert(0, kStrNoSpaceTitle, kStrNoSpaceMessage);
                break;
            }
            *flags = options;
            result = options != 0;
            done = true;
            break;

        case kItemCancel:
        case kQuitItem:
            done = true;
            break;

        case kItemSelectFolder:
            if (SelectInstallFolder(ctx.installFolder, quit))
                ctx.folderUnselected = false;
            if (*quit)
                done = true;
            else
                UpdateInstallOptionsText(&ctx);
            break;

        case kItemInstallGame:
        case kItemInstallInputSprocket:
        case kItemInstallDrawSprocket:
            SetDialogItemValue(dialog, itemHit, GetDialogItemValue(dialog, itemHit) == 0);
            options = 0;
            if (GetCheckBox(dialog, kItemInstallGame))
                options = gameOptions;
            if (GetCheckBox(dialog, kItemInstallInputSprocket))
                options |= kInstallTypeInputSprocket;
            if (GetCheckBox(dialog, kItemInstallDrawSprocket))
                options |= kInstallTypeDrawSprocket;
            ctx.flags = options;
            EnableDialogItem(dialog, kItemInstall, options != 0);
            UpdateInstallOptionsText(&ctx);
            break;

        case kItemBalloonHelp:
            if (ToggleBalloonHelp())
                balloonsOn = true;
            break;
        }
    } while (!done);

    if (balloonsOn)
        DisableBalloonHelp();
    EndModalMenus(dialog, &menus);
    DisposeRoutineDescriptor(filterUPP);
    DisposeDialog(dialog);
    SetPort(savedPort);
    return result;
}

// Chains to ModalEventFilter. An activate or OS event marks the dialog for a refresh; the next
// null or update event then returns item -1 so the dialog loop gets control and does it.
// 1.00 Mac: 10007cbc
pascal Boolean InstallOptionsFilter(DialogPtr theDialog, EventRecord *theEvent, DialogItemIndex *itemHit)
{
    Boolean handled = false;

    if (ModalEventFilter(theDialog, theEvent, itemHit))
        handled = true;
    if (theEvent->what == activateEvt || theEvent->what == osEvt) {
        g_OptionsNeedRefresh = true;
    } else if ((theEvent->what == nullEvent || theEvent->what == updateEvt) && g_OptionsNeedRefresh) {
        *itemHit = -1;
        handled = true;
    }
    return handled;
}

// "%d KB", "%d MB" or "%1.1f MB", ... with the unit from STR# 1000; returns buffer. A whole number
// of tenths prints without the decimal.
// 1.00 Mac: 10007d58
static char *FormatKilobytes(SInt32 kilobytes, char *buffer)
{
    Str255 units;
    SInt32 tenths;

    if (kilobytes < 1024) {
        GetIndString(units, kInstallerStringsID, kStrKilobytes);
        p2cstr(units);
        sprintf(buffer, "%d ", (int)kilobytes);
    } else if (kilobytes < 1024 * 1024) {
        GetIndString(units, kInstallerStringsID, kStrMegabytes);
        p2cstr(units);
        tenths = kilobytes * 10 / 1024;
        if (tenths % 10 == 0)
            sprintf(buffer, "%d ", (int)(tenths / 10));
        else
            sprintf(buffer, "%1.1f ", (float)tenths / 10.0);
    } else {
        GetIndString(units, kInstallerStringsID, kStrGigabytes);
        p2cstr(units);
        tenths = kilobytes / 1024 * 10 / 1024;
        if (tenths % 10 == 0)
            sprintf(buffer, "%d ", (int)(tenths / 10));
        else
            sprintf(buffer, "%1.1f ", (float)tenths / 10.0);
    }
    strcat(buffer, (char *)units);
    return buffer;
}

// Refills items 5, 9 and 12 and recomputes ctx->enoughSpace. The free space comes from
// PBXGetVolInfo when the file system supports volumes over 2 GB, else from the HFS block counts.
// The requirement is the size of the chosen records (with a placeholder owner name and key of the
// maximum lengths) plus 10 MB for a game install.
// 1.00 Mac: 10007f4c
static void UpdateInstallOptionsText(InstallOptionsContext *ctx)
{
    Str255 selectText;
    CInfoPBRec cpb;
    Str255 parentName;
    Str255 parentFormat;
    char sizeText[32];
    SInt32 fsAttributes;
    XVolumeParam vpb;
    char parentText[256];
    char folderName[256];
    Str255 volumeName;
    Str255 text;
    UInt32 availableKB;
    UInt32 requiredBytes;
    UInt32 requiredKB;

    vpb.ioVolIndex = 0;
    vpb.ioVRefNum = ctx->installFolder->vRefNum;
    vpb.ioNamePtr = volumeName;
    vpb.ioXVersion = 0;
    if (Gestalt(gestaltFSAttr, &fsAttributes) == noErr && (fsAttributes & (1 << gestaltFSSupports2TBVols))) {
        if (PBXGetVolInfoSyncGlue(&vpb) != noErr)
            availableKB = 0;
        else
            // unsure: the division is signed (__div2i), so the 64-bit count is read as signed.
            availableKB = (UInt32)((SInt64)vpb.ioVFreeBytes / 1024);
    } else {
        if (PBHGetVInfoSync((HParmBlkPtr)&vpb) == noErr)
            availableKB = vpb.ioVFrBlk * vpb.ioVAlBlkSiz / 1024;
        else
            availableKB = 0;
    }
    sprintf((char *)&text[1], ctx->availableFormat, FormatKilobytes(availableKB, sizeText));
    text[0] = (UInt8)strlen((char *)&text[1]);
    SetDialogItemText(GetDialogItemHandle(ctx->dialog, kItemAvailableText), text);

    requiredBytes = ComputeInstallSize("Name can be 31 characters long.", "0000000000000000", ctx->flags);
    if (ctx->flags & kInstallTypeGameOption)
        requiredBytes += 10 * 1024 * 1024;
    requiredKB = requiredBytes / 1024;
    sprintf((char *)&text[1], ctx->requiredFormat, FormatKilobytes(requiredKB, sizeText));
    text[0] = (UInt8)strlen((char *)&text[1]);
    SetDialogItemText(GetDialogItemHandle(ctx->dialog, kItemRequiredText), text);

    BlockMoveData(ctx->installFolder->name, folderName, ctx->installFolder->name[0] + 1);
    p2cstr(volumeName);
    p2cstr((StringPtr)folderName);
    if (ctx->installFolder->parID == fsRtDirID) {
        parentText[0] = '\0';
    } else {
        // Note: the result is not checked; on failure the parent name stays empty.
        cpb.dirInfo.ioNamePtr = parentName;
        parentName[0] = 0;
        cpb.dirInfo.ioVRefNum = ctx->installFolder->vRefNum;
        cpb.dirInfo.ioDrDirID = ctx->installFolder->parID;
        cpb.dirInfo.ioFDirIndex = -1;
        PBGetCatInfoSync(&cpb);
        p2cstr(parentName);
        GetIndString(parentFormat, kInstallerStringsID, kStrInParentFolder);
        p2cstr(parentFormat);
        sprintf(parentText, (char *)parentFormat, (char *)parentName);
    }
    sprintf((char *)&text[1], ctx->folderFormat, folderName, parentText, (char *)volumeName);
    text[0] = (UInt8)strlen((char *)&text[1]);
    if (!ctx->folderUnselected) {
        SetDialogItemText(GetDialogItemHandle(ctx->dialog, kItemFolderText), text);
    } else {
        GetIndString(selectText, kInstallerStringsID, kStrSelectAFolder);
        SetDialogItemText(GetDialogItemHandle(ctx->dialog, kItemFolderText), selectText);
    }
    ctx->enoughSpace = availableKB >= requiredKB;
    DrawDialog(ctx->dialog);
}

// Standard File's put dialog, opened on the current destination. The front window is unhilited
// (and, with Appearance, its root control deactivated) while the dialog is up. Afterwards the
// installer's own 'vers' 1 is loaded twice; if it cannot be, *quit is set. unsure: what this guards
// against (presumably losing the installer's resource file while the dialog was up).
// 1.00 Mac: 10008220
static Boolean SelectInstallFolder(FSSpec *folder, Boolean *quit)
{
    DlgHookYDUPP hookUPP;
    ModalFilterYDUPP filterUPP;
    StandardFileReply reply;
    Str255 prompt;
    Str255 defaultName;
    ControlHandle rootControl;
    WindowPtr front;
    Handle vers;

    *quit = false;
    hookUPP = NewRoutineDescriptor((ProcPtr)(void (*)(void))SelectFolderDlgHook, uppDlgHookYDProcInfo,
                                   kPowerPCISA);
    filterUPP = NewRoutineDescriptor((ProcPtr)(void (*)(void))SelectFolderFilter, uppModalFilterYDProcInfo,
                                     kPowerPCISA);
    reply.sfFile = *folder;
    GetIndString(prompt, kInstallerStringsID, kStrPutFilePrompt);
    BlockMoveData(folder->name, defaultName, folder->name[0] + 1);
    front = FrontWindow();
    if (front != NULL) {
        HiliteWindow(front, false);
        if (IsAppearancePresent() && GetRootControl(front, &rootControl) == noErr && rootControl != NULL)
            DeactivateControl(rootControl);
    }
    CustomPutFile(prompt, defaultName, &reply, 0, s_PutFileWhere, hookUPP, filterUPP, NULL, NULL, NULL);
    DisposeRoutineDescriptor(hookUPP);
    DisposeRoutineDescriptor(filterUPP);
    if (reply.sfGood)
        *folder = reply.sfFile;

    vers = GetResource(0x76657273, 1);                  // 'vers'
    if (vers != NULL) {
        ReleaseResource(vers);
        vers = GetResource(0x76657273, 1);
        if (vers != NULL)
            ReleaseResource(vers);
    }
    if (vers == NULL)
        *quit = true;
    return reply.sfGood != 0;
}

// On the first call to the main dialog, asks Standard File to select reply.sfFile, so the dialog
// opens on the current destination.
// 1.00 Mac: 10008448
pascal SInt16 SelectFolderDlgHook(SInt16 item, DialogPtr theDialog, void * /*yourDataPtr*/)
{
    if (GetWRefCon(theDialog) != sfMainDialogRefCon)
        return item;
    if (item == sfHookFirstCall)
        return sfHookChangeSelection;
    return item;
}

// Chains to ModalEventFilter, then redraws an update for the dialog itself.
// Bug kept: the window is compared with, and redrawn through, yourDataPtr instead of theDialog.
// SelectInstallFolder passes NULL for it, so the update branch never runs.
// 1.00 Mac: 100084a8
pascal Boolean SelectFolderFilter(DialogPtr theDialog, EventRecord *theEvent, SInt16 *itemHit, void *yourDataPtr)
{
    DialogPtr dialog = (DialogPtr)yourDataPtr;
    WindowPtr window;
    GrafPtr savedPort;

    if (ModalEventFilter(theDialog, theEvent, itemHit))
        return true;
    if (theEvent->what == updateEvt && (window = (WindowPtr)(uintptr_t)theEvent->message) == dialog) {
        GetPort(&savedPort);
        SetPort(window);
        BeginUpdate(window);
        UpdateDialog(dialog, dialog->visRgn);
        EndUpdate(window);
        SetPort(savedPort);
        *itemHit = -1;
        return true;
    }
    return false;
}
