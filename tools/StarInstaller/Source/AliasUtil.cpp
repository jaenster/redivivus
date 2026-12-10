// AliasUtil.cpp (ours): writing a Finder alias file. 1.00 Mac 0x10008578-0x100088ab; the two
// functions here are 0x100085f8 and 0x100087e8.
//
// The file name is ours: the code has no strings and no data, so nothing names or places it except
// contiguity. In LoD 1.07 the counterparts of these functions lie outside StarInstallerOptions.cpp,
// so they are a unit of their own. It starts with library glue that is not rebuilt (below).
//
// Both functions are reconstructed as the installer's own code. They follow the documented Alias
// Manager idiom for alias files (an 'alis' 0 resource in a new resource file, the kIsAlias Finder
// flag, the folder and application alias types); nothing in the binary decides whether they are
// Blizzard's or adapted sample code.
//
// Only MakeAliasFileToTarget is called from outside (by InstallThreadProc for records with
// kInstallRegisterApp).
#include "StarInstaller.h"

// The file types CreateAliasFile maps to alias types.
#define kFolderFileType         0x666F6C64          // 'fold'
#define kApplicationFileType    0x4150504C          // 'APPL'

// 0x10008578 PBXGetVolInfoSyncGlue (MoreFiles-style glue, compat/Libraries.h) sits here, at the start
// of the unit; it is library code and not rebuilt.

// Creates aliasFile as an alias file holding a copy of `alias` as 'alis' 0. A folder's or an
// application's type becomes the matching alias type. On failure the resource file is closed and
// the new file deleted.
// Bug kept: when AddResource fails, the duplicated alias handle is not disposed. A failing
// CloseResFile leaves refNum set, so the cleanup closes the file a second time.
// 1.00 Mac: 100085f8
static OSErr CreateAliasFile(const FSSpec *aliasFile, OSType creator, OSType fileType, AliasHandle alias)
{
    SInt16 refNum = -1;
    Boolean created = false;
    AliasHandle copy;
    FInfo finderInfo;
    OSErr err;

    if (aliasFile == NULL || alias == NULL)
        return paramErr;
    switch (fileType) {
    case kFolderFileType:
        fileType = kContainerFolderAliasType;
        break;
    case kApplicationFileType:
        fileType = kApplicationAliasType;
        break;
    }
    FSpCreateResFile(aliasFile, creator, fileType, smSystemScript);
    err = ResError();
    if (err != noErr)
        goto bail;
    created = true;
    refNum = FSpOpenResFile(aliasFile, fsRdWrPerm);
    err = ResError();
    if (refNum == -1 || err != noErr) {
        if (err == noErr)
            err = -1;
        goto bail;
    }
    copy = alias;
    err = HandToHand((Handle *)&copy);
    if (err != noErr || copy == NULL || copy == alias) {
        if (err == noErr)
            err = memFullErr;
        goto bail;
    }
    AddResource((Handle)copy, rAliasType, 0, aliasFile->name);
    err = ResError();
    if (err != noErr)
        goto bail;
    CloseResFile(refNum);
    err = ResError();
    if (err != noErr)
        goto bail;
    err = FSpGetFInfo(aliasFile, &finderInfo);
    if (err != noErr)
        goto bail;
    finderInfo.fdFlags |= kIsAlias;
    err = FSpSetFInfo(aliasFile, &finderInfo);
    if (err == noErr)
        return err;

bail:
    if (refNum != -1)
        CloseResFile(refNum);
    if (created)
        FSpDelete(aliasFile);
    return err;
}

// Creates aliasFile as an alias to target, with target's creator and (alias) type.
// 1.00 Mac: 100087e8
OSErr MakeAliasFileToTarget(const FSSpec *aliasFile, const FSSpec *target)
{
    AliasHandle alias = NULL;
    FInfo finderInfo;
    OSErr err;

    if (aliasFile == NULL || target == NULL)
        return paramErr;
    err = FSpGetFInfo(target, &finderInfo);
    if (err == noErr) {
        err = NewAlias(NULL, target, &alias);
        if (err == noErr)
            err = CreateAliasFile(aliasFile, finderInfo.fdCreator, finderInfo.fdType, alias);
    }
    if (alias != NULL)
        DisposeHandle((Handle)alias);
    return err;
}
