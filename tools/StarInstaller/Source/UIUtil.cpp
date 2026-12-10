// UIUtil.cpp (name ours): 0x10000480-0x1000071f, six small Toolbox helpers - the cached system
// cursors and the Help Manager's balloons. The file name is not attested (no string literals, no
// SMemAlloc/SMemFree); it is named for what it holds. Its globals (0x1001b11e-0x1001b22f) sit in
// the initialised data just before StarInstallerFiles.cpp's install table, which places the unit
// here in link order.
#include "StarInstaller.h"

// 1.00 Mac: 1001b11e
static Boolean g_CursorsLoaded;
// System cursor 1 (I-beam).
// 1.00 Mac: 1001b120
static Cursor g_IBeamCursor;
// System cursor 4 (watch).
// 1.00 Mac: 1001b164
static Cursor g_WatchCursor;
// System cursor 2 (cross).
// 1.00 Mac: 1001b1a8
static Cursor g_CrossCursor;
// System cursor 3 (plus).
// 1.00 Mac: 1001b1ec
static Cursor g_PlusCursor;

// Copies system cursor `cursorID` into `cursor`, then releases its 'CURS' resource (fetched again
// with ResLoad off, so only a resource already in memory is touched).
// 1.00 Mac: 10000480
static void LoadCursorRecord(SInt16 cursorID, Cursor *cursor) {
    *cursor = **GetCursor(cursorID);
    Boolean resLoad = LMGetResLoad();
    SetResLoad(false);
    Handle resource = GetResource(0x43555253 /* 'CURS' */, cursorID);
    if (resource)
        ReleaseResource(resource);
    if (resLoad)
        SetResLoad(true);
}

// 1.00 Mac: 1000053c
static void InitCursors(void) {
    LoadCursorRecord(4, &g_WatchCursor);
    LoadCursorRecord(1, &g_IBeamCursor);
    LoadCursorRecord(2, &g_CrossCursor);
    LoadCursorRecord(3, &g_PlusCursor);
    g_CursorsLoaded = true;
}

// 1.00 Mac: 1000059c
void SetBusyCursor(void) {
    if (!g_CursorsLoaded)
        InitCursors();
    SetCursor(&g_WatchCursor);
}

// 1.00 Mac: 100005e0
static Boolean HasBalloonHelp(void) {
    Boolean present = false;
    SInt32 response;
    if (Gestalt(gestaltHelpMgrAttr, &response) == noErr && (response & (1 << gestaltHelpMgrPresent)))
        present = true;
    return present;
}

// Turns balloon help off, removing a balloon on screen first.
// 1.00 Mac: 10000638
void DisableBalloonHelp(void) {
    if (HasBalloonHelp() && HMGetBalloons()) {
        if (HMIsBalloon())
            HMRemoveBalloon();
        HMSetBalloons(false);
    }
}

// Turns balloons off when they are on, else on; true when they were turned on.
// 1.00 Mac: 10000694
Boolean ToggleBalloonHelp(void) {
    Boolean turnedOn = false;
    if (HasBalloonHelp()) {
        if (HMGetBalloons()) {
            if (HMIsBalloon())
                HMRemoveBalloon();
            HMSetBalloons(false);
        } else {
            turnedOn = HMSetBalloons(true) == noErr;
        }
    }
    return turnedOn;
}
