// ProgressDialog.cpp (name ours): the install progress dialog (DLOG 3001), 0x10006508-0x1000695f,
// 7 functions in address order. No __FILE__ attests the unit (it allocates nothing). In 1.00 it
// follows StarInstallerFiles.cpp directly; it is a unit of its own because the LoD 1.07 installer,
// a rebuild that emits each unit in reverse and closes it with a per-unit __sinit stub, has these
// functions as one reversed run (ProgressDialogFilter .. SignalProgressDone) bounded by the Files
// unit's __sinit at 1000654c and its own __sinit at 10006dac. The functions and globals keep the
// same order in both builds.
//
// The install thread reports through UpdateProgress (bytes done and total, scaled by 64 KB for the
// 16-bit progress control, and the status line) and ends the dialog with SignalProgressDone; the
// filter then reports item 4 on the next null or update event. Item 1 is Cancel.
//
// Pascal strings are written as (const unsigned char *) literals; this unit has none.
#include "StarInstaller.h"

enum {
    kProgressDialogID       = 3001,
    kProgressCancelItem     = 1,
    kProgressStatusItem     = 2,            // static text
    kProgressBarItem        = 3,            // progress control
    kProgressDoneItem       = 4             // reported by the filter once the install has finished
};

// 1.00 Mac: 1001af34
static Boolean g_ProgressFinished;
// 1.00 Mac: 1001af38
// Stored, never read.
static UInt32 g_ProgressBytesDone;
// 1.00 Mac: 1001af3c
// Stored, never read.
static UInt32 g_ProgressBytesTotal;
// 1.00 Mac: 1001af40
static GrafPtr g_ProgressSavedPort;
// 1.00 Mac: 1001af44
static DialogPtr g_ProgressDialog;
// 1.00 Mac: 1001d250
// The status line last shown, so an unchanged one is not redrawn.
static Str255 g_ProgressLastStatus;

// 1.00 Mac: 10006508
// The arrow inside the window, the busy cursor outside it. Once the install has finished, a null
// or update event that ModalEventFilter left alone ends the dialog with item 4.
pascal Boolean ProgressDialogFilter(DialogPtr theDialog, EventRecord *theEvent, DialogItemIndex *itemHit)
{
    Boolean handled;
    Point where;
    GrafPtr savedPort;

    where = theEvent->where;
    GetPort(&savedPort);
    SetPort(theDialog);
    GlobalToLocal(&where);
    SetPort(savedPort);
    if (PtInRect(where, &theDialog->portRect))
        SetCursor(&qd.arrow);
    else
        SetBusyCursor();
    handled = ModalEventFilter(theDialog, theEvent, itemHit);
    if (!handled && g_ProgressFinished && (theEvent->what == nullEvent || theEvent->what == updateEvt)) {
        *itemHit = kProgressDoneItem;
        handled = true;
    }
    return handled;
}

// 1.00 Mac: 100065f4
void OpenProgressDialog(void)
{
    DialogPtr dialog;

    g_ProgressLastStatus[0] = 0;
    g_ProgressBytesTotal = 1;
    g_ProgressBytesDone = 0;
    g_ProgressFinished = false;
    GetPort(&g_ProgressSavedPort);
    dialog = GetNewDialog(kProgressDialogID, NULL, (WindowPtr)-1);
    SetPort(dialog);
    SetDialogCancelItem(dialog, kProgressCancelItem);
    ShowWindow(dialog);
    DrawDialog(dialog);
    g_ProgressDialog = dialog;
}

// 1.00 Mac: 1000668c
void RedrawProgressDialog(const EventRecord *event)
{
    if (event != NULL && event->what == updateEvt && (DialogPtr)(uintptr_t)event->message == g_ProgressDialog) {
        BeginUpdate(g_ProgressDialog);
        UpdateDialog(g_ProgressDialog, g_ProgressDialog->visRgn);
        EndUpdate(g_ProgressDialog);
    }
}

// 1.00 Mac: 100066f4
// Runs the dialog until Cancel, the end of the install or a fatal I/O error (which also sets
// g_Quit). Returns whether the install was cancelled.
Boolean RunProgressDialog(void)
{
    Boolean cancelled;
    Boolean finished;
    ModalFilterUPP filter;
    DialogItemIndex itemHit;
    ModalMenuState menus;

    BeginModalMenus(g_ProgressDialog, &menus, false);
    filter = (ModalFilterUPP)NewRoutineDescriptor((ProcPtr)(void (*)(void))ProgressDialogFilter,
                                                  uppModalFilterProcInfo, kPowerPCISA);
    do {
        RunMovableModalDialog(g_ProgressDialog, &menus, filter, &itemHit);
        cancelled = itemHit == kProgressCancelItem;
        finished = itemHit == kProgressDoneItem;
        if (!CheckIoError(false)) {
            g_Quit = true;
            cancelled = true;
        }
    } while (!cancelled && !finished);
    DisposeRoutineDescriptor(filter);
    EndModalMenus(g_ProgressDialog, &menus);
    return cancelled;
}

// 1.00 Mac: 100067d4
void CloseProgressDialog(void)
{
    DisposeDialog(g_ProgressDialog);
    g_ProgressDialog = NULL;
    SetPort(g_ProgressSavedPort);
    g_ProgressSavedPort = NULL;
    SetCursor(&qd.arrow);
}

// 1.00 Mac: 1000682c
// The bar shows bytesDone of bytesTotal in units of 64 KB (the control range is 16-bit). status
// (optional) replaces the text of item 2 when it differs from the last one shown.
void UpdateProgress(UInt32 bytesDone, UInt32 bytesTotal, ConstStr255Param status)
{
    GrafPtr savedPort;
    ControlHandle bar;
    ControlHandle text;

    GetPort(&savedPort);
    SetPort(g_ProgressDialog);
    g_ProgressBytesDone = bytesDone;
    g_ProgressBytesTotal = bytesTotal;
    GetDialogItemAsControl(g_ProgressDialog, kProgressBarItem, &bar);
    SetControlMinimum(bar, 0);
    SetControlValue(bar, (SInt16)(bytesDone >> 16));
    SetControlMaximum(bar, (SInt16)(bytesTotal >> 16));
    if (status != NULL && !EqualString(status, g_ProgressLastStatus, true, true)) {
        GetDialogItemAsControl(g_ProgressDialog, kProgressStatusItem, &text);
        SetStaticTextControlText(text, status, true);
        BlockMoveData(status, g_ProgressLastStatus, status[0] + 1);
    }
    SetPort(savedPort);
}

// 1.00 Mac: 10006954
void SignalProgressDone(void)
{
    g_ProgressFinished = true;
}
