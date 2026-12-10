// FinderEvents.cpp (ours): Apple events to the Finder - close the install folder's window, open it
// with the installed items selected, restart. 1.00 Mac 0x1000c154-0x1000cb23, 14 functions.
//
// The unit and class names are ours: the unit calls neither SMemAlloc nor SMemFree, so no
// __FILE__ string names it, and it has no string literals. It is placed by contiguity (after the
// CD-key dialog, before MoreFiles' FSpGetFullPath at 0x1000cb24) and by its data block
// 0x1001d834-0x1001d87f, which holds only the initializer images of its local aggregates.
//
// TFinderEvent (declared in StarInstaller.h) is the only user class in the installer with code:
// no vtable; the destructor is the Metrowerks two-argument form (this, delete flag), emitted by the
// compiler from the destructor below and reached through transition vector 0x1001b088. Every
// caller keeps the object on the stack.
//
// Only FinderCloseWindow, FinderOpenSelection and FinderRestart are called from outside (by the
// install sequence in StarInstaller.cpp); the rest is file-local.
#include "StarInstaller.h"

// The Finder's process signatures. 'mfdr' is accepted as well. unsure: which Finder replacement
// uses it (At Ease's is the likely one).
#define kFinderSignature        0x4D414353          // 'MACS'
#define kAltFinderSignature     0x6D666472          // 'mfdr'

// The direct object MakeAliasDescHandle builds for SendFinderWindowEvent: a 12-byte header in front
// of a copy of the alias record. The handle is the alias size plus 12 bytes long.
#pragma pack(push, 2)
struct FinderAliasData {
/*0x00*/ SInt32 flags;                  // the caller's value; FinderCloseWindow passes 0. unsure: meaning
/*0x04*/ DescType descType;             // typeAlias
/*0x08*/ Size aliasSize;                // GetHandleSize of the alias
/*0x0c*/ AliasRecord alias;             // the alias record, aliasSize bytes in all
};                                      // 0x12 (+ the rest of the alias)
#pragma pack(pop)
typedef struct FinderAliasData FinderAliasData;

// Walks the process list for the Finder and returns its signature.
// Bug kept: when no process matches, GetNextProcess's procNotFound is turned into noErr and
// *signature stays 0, so TFinderEvent addresses its event to signature 0.
// 1.00 Mac: 1000c154
static OSErr FindFinderProcess(OSType *signature)
{
    // Initializer images: psn at 1001d834, info at 1001d83c (the compiler copies the image and
    // stores processAppSpec separately).
    ProcessSerialNumber psn = {0, kNoProcess};
    ProcessInfoRec info = {sizeof(ProcessInfoRec), NULL, {0, 0}, 0, 0, 0, NULL, 0, 0, {0, 0}, 0, 0, NULL};
    OSErr err;

    *signature = 0;
    for (;;) {
        err = GetNextProcess(&psn);
        if (err != noErr) {
            if (err == procNotFound)
                return noErr;
            return err;
        }
        err = GetProcessInformation(&psn, &info);
        if (err != noErr)
            return err;
        if (info.processSignature == kFinderSignature || info.processSignature == kAltFinderSignature)
            break;
    }
    *signature = info.processSignature;
    return err;
}

// 1.00 Mac: 1000c27c
OSErr TFinderEvent::Send()
{
    return m_err = AESend(&m_event, &m_reply, m_sendMode, kAENormalPriority, kAEDefaultTimeout, NULL, NULL);
}

// m_sendMode is set only when the event was created.
// 1.00 Mac: 1000c2c8
TFinderEvent::TFinderEvent(AEEventClass eventClass, AEEventID eventID)
{
    OSType finderSignature;
    AEAddressDesc target;
    OSErr err;

    m_event.descriptorType = typeNull;
    m_event.dataHandle = NULL;
    m_reply.descriptorType = typeNull;
    m_reply.dataHandle = NULL;
    if ((m_err = FindFinderProcess(&finderSignature)) != noErr)
        return;
    if ((m_err = AECreateDesc(typeApplSignature, &finderSignature, sizeof(finderSignature), &target)) != noErr)
        return;
    m_err = AECreateAppleEvent(eventClass, eventID, &target, kAutoGenerateReturnID, kAnyTransactionID,
                               &m_event);
    err = AEDisposeDesc(&target);
    if (m_err == noErr && (m_err = err) == noErr)
        m_sendMode = kAENoReply | kAEAlwaysInteract | kAECanSwitchLayer;
}

// 1.00 Mac: 1000c3b4
TFinderEvent::~TFinderEvent()
{
    if (m_event.dataHandle != NULL)
        m_err = AEDisposeDesc(&m_event);
    if (m_reply.dataHandle != NULL)
        m_err = AEDisposeDesc(&m_reply);
}

// A Finder event without parameters.
// 1.00 Mac: 1000c43c
static OSErr SendFinderEvent(AEEventID eventID)
{
    TFinderEvent event(kAEFinderEvents, eventID);
    OSErr err = event.m_err;

    if (err == noErr)
        err = event.Send();
    return err;
}

// Puts an alias to the folder that contains `alias`'s target into the event's direct object
// (an item on the desktop level, parID fsRtParID, stays as it is). The alias is duplicated first;
// the duplicate is disposed, the caller's alias is left alone.
// 1.00 Mac: 1000c49c
static OSErr PutParentFolderAliasParam(AppleEvent *event, AliasHandle alias)
{
    FSSpec *spec;
    AliasHandle parentAlias;
    Boolean wasChanged;
    Size size;
    OSErr err;

    spec = (FSSpec *)NewPtr(sizeof(FSSpec));
    err = MemError();
    if (err == noErr) {
        err = HandToHand((Handle *)&alias);
        if (err == noErr) {
            err = ResolveAlias(NULL, alias, spec, &wasChanged);
            if (err == noErr && spec->parID != fsRtParID)
                err = FSMakeFSSpec(spec->vRefNum, spec->parID, NULL, spec);
            if (err == noErr)
                err = NewAlias(NULL, spec, &parentAlias);
            if (err == noErr) {
                HLock((Handle)parentAlias);
                err = MemError();
                if (err == noErr) {
                    size = GetHandleSize((Handle)parentAlias);
                    err = MemError();
                    if (err == noErr)
                        err = AEPutParamPtr(event, keyDirectObject, typeAlias, *parentAlias, size);
                }
                DisposeHandle((Handle)parentAlias);
            }
            DisposeHandle((Handle)alias);
            if (err == noErr)
                err = MemError();
        }
        DisposePtr((Ptr)spec);
        if (err == noErr)
            err = MemError();
    }
    return err;
}

// Appends the alias to the list as a typeAlias item; the handle's lock state is restored.
// 1.00 Mac: 1000c64c
static OSErr PutAliasInList(AEDescList *list, AliasHandle alias)
{
    SInt8 state;
    Size size;
    OSErr err;

    state = HGetState((Handle)alias);
    err = MemError();
    if (err != noErr)
        return err;
    HLock((Handle)alias);
    err = MemError();
    if (err != noErr)
        return err;
    size = GetHandleSize((Handle)alias);
    err = MemError();
    if (err == noErr)
        err = AEPutPtr(list, 0, typeAlias, *alias, size);
    HSetState((Handle)alias, state);
    return err;
}

// A Finder event whose direct object is the item's folder and whose keySelection is a list
// holding the item.
// 1.00 Mac: 1000c718
static OSErr SendFinderSelectionEvent(AliasHandle item, AEEventID eventID)
{
    TFinderEvent event(kAEFinderEvents, eventID);
    OSErr err = event.m_err;

    if (err == noErr) {
        err = PutParentFolderAliasParam(&event.m_event, item);
        if (err == noErr) {
            // Initializer image at 1001d878.
            AEDescList selection = {typeNull, NULL};

            err = AECreateList(NULL, 0, false, &selection);
            if (err == noErr) {
                err = PutAliasInList(&selection, item);
                if (err == noErr) {
                    err = AEPutParamDesc(&event.m_event, keySelection, &selection);
                    if (err == noErr)
                        err = event.Send();
                }
                AEDisposeDesc(&selection);
            }
        }
    }
    return err;
}

// A Finder event whose direct object is the contents of `data`, of type descType.
// 1.00 Mac: 1000c81c
static OSErr SendFinderEventWithData(Handle data, AEEventID eventID, DescType descType)
{
    TFinderEvent event(kAEFinderEvents, eventID);
    OSErr err = event.m_err;
    SInt8 state;
    Size size;

    if (err == noErr) {
        state = HGetState(data);
        err = MemError();
        if (err == noErr) {
            HLock(data);
            err = MemError();
            if (err == noErr) {
                size = GetHandleSize(data);
                err = MemError();
                if (err == noErr) {
                    err = AEPutParamPtr(&event.m_event, keyDirectObject, descType, *data, size);
                    if (err == noErr)
                        err = event.Send();
                }
                HSetState(data, state);
                if (err == noErr)
                    err = MemError();
            }
        }
    }
    return err;
}

// Builds a FinderAliasData handle from the alias. The alias is copied in behind the header, then
// the header, whose last six bytes are the same alias record fields, is written over the front.
// 1.00 Mac: 1000c93c
static OSErr MakeAliasDescHandle(AliasHandle alias, Handle *descHandle, SInt32 flags)
{
    FinderAliasData header;
    FinderAliasData *desc;
    Size size;
    OSErr err;

    size = GetHandleSize((Handle)alias);
    err = MemError();
    if (err != noErr)
        return err;
    *descHandle = NewHandle(size + 12);
    err = MemError();
    if (err != noErr)
        return err;
    header.flags = flags;
    header.alias = **alias;
    header.descType = typeAlias;
    header.aliasSize = size;
    desc = *(FinderAliasData **)*descHandle;
    BlockMoveData(*alias, &desc->alias, size);
    *desc = header;
    return err;
}

// 1.00 Mac: 1000ca1c
static OSErr SendFinderWindowEvent(AliasHandle folder, AEEventID eventID, SInt32 flags)
{
    Handle descHandle = NULL;
    OSErr err;

    err = MakeAliasDescHandle(folder, &descHandle, flags);
    if (err == noErr) {
        err = SendFinderEventWithData(descHandle, eventID, typeFinderWindow);
        DisposeHandle(descHandle);
        if (err == noErr)
            err = MemError();
    }
    return err;
}

// 1.00 Mac: 1000caa8
OSErr FinderCloseWindow(AliasHandle folder)
{
    return SendFinderWindowEvent(folder, kAEClose, 0);
}

// 1.00 Mac: 1000cad4
OSErr FinderOpenSelection(AliasHandle item)
{
    return SendFinderSelectionEvent(item, kAEOpenSelection);
}

// 1.00 Mac: 1000cafc
OSErr FinderRestart(void)
{
    return SendFinderEvent(kAERestart);
}
