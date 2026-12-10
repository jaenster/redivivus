// TextDialog.cpp (name ours; the unit has no __FILE__ string, it never calls SMemAlloc):
// 0x10006960-0x10007487. The scrolling TEXT/styl dialog that shows the license (DLOG 1000) and
// the read-me (DLOG 1001): item 1 and 2 are the buttons, item 3 the scroll bar, item 4 the
// TextEdit user item, item 5 the (hidden) Save button.
//
// Structure:
// - GetItemHandle, EnableScrollBar and SetScrollBarActive have the same bodies as DialogHelpers.cpp's
//   GetDialogItemHandle, EnableControl and SetControlActive (0x1000aea0, 0x1000b048, 0x1000b000).
//   Each unit carries its own copy, so they are file-local here.
// - The unit ends where LaunchURL.cpp (0x10007488) starts.
#include "StarInstaller.h"

// The dialog's arguments, built on RunTextDialog's stack (12 bytes).
struct TextDialogParams {
/*0x00*/ SInt16 dialogID;
/*0x02*/ SInt16 textID;                 // TEXT and styl resource ID, when text is NULL
/*0x04*/ Handle text;
/*0x08*/ Boolean showSaveButton;
/*0x0a*/ SInt16 scrollValue;            // out: the scroll bar's value when it was last hit
};
typedef struct TextDialogParams TextDialogParams;

// Pixels one scroll-bar step moves the text.
#define kTextLineHeight     11

// Dialog items.
enum {
    kTextItemFirstButton    = 1,
    kTextItemSecondButton   = 2,
    kTextItemScrollBar      = 3,
    kTextItemText           = 4,
    kTextItemSave           = 5
};

static Boolean RunScrollingTextDialog(TextDialogParams *params);
static void GetDialogItemRect(Rect *rect, DialogPtr theDialog, DialogItemIndex itemNo);
static void SetupScrollBar(DialogPtr theDialog, DialogItemIndex itemNo, SInt16 value, SInt16 minimum,
                           SInt16 maximum, SInt16 pageSize);
static void SetDialogItemProc(DialogPtr theDialog, DialogItemIndex itemNo, UserItemUPP proc);
static void GetScrollBarValue(DialogPtr theDialog, DialogItemIndex itemNo, SInt16 *value);
static Boolean HandleScrollBarMouseDown(DialogPtr theDialog, EventRecord *theEvent, DialogItemIndex itemNo,
                                        SCROLLBARPROC proc, DialogItemIndex *itemHit);
static Handle GetItemHandle(DialogPtr theDialog, DialogItemIndex itemNo);
static void EnableScrollBar(ControlHandle control, Boolean enable);
static void TrackScrollBar(ControlHandle control, ControlPartCode part, Point where, SCROLLBARPROC proc);
static void SetScrollBarActive(ControlHandle control, Boolean active);
static void StepScrollBar(ControlHandle control, ControlPartCode part);

// The caller's filter, called first by TextDialogFilter.
// 1.00 Mac: 1001af48
static ModalFilterProcPtr g_TextDialogFilter;
// The dialog's TextEdit record (user item 4).
// 1.00 Mac: 1001af4c
static TEHandle g_TextDialogTE;

// 1.00 Mac: 10006960
Boolean RunTextDialog(SInt16 dialogID, ModalFilterProcPtr filter, SInt16 textID, Handle text, Boolean showSaveButton)
{
    TextDialogParams params;

    params.dialogID = dialogID;
    params.textID = textID;
    params.text = text;
    params.showSaveButton = showSaveButton;
    g_TextDialogFilter = filter;
    return RunScrollingTextDialog(&params);
}

// 1.00 Mac: 10006998
// Bug kept: when the dialog does not load, the user-item routine descriptor is not disposed.
// Bug kept: when neither a handle nor a TEXT resource is there, no TextEdit record is made and
// TEGetHeight is handed NULL.
static Boolean RunScrollingTextDialog(TextDialogParams *params)
{
    UserItemUPP drawProc;
    ModalFilterUPP filterProc;
    GrafPtr savePort;
    DialogPtr dialog;
    Rect destRect;
    Rect viewRect;
    Handle text;
    Handle style;
    SInt32 textHeight;
    SInt32 viewHeight;
    SInt32 maxScroll;
    ModalMenuState menus;
    DialogItemIndex itemHit;
    Boolean done;
    Boolean result;

    drawProc = NewRoutineDescriptor((ProcPtr)(void (*)(void))DrawTextUserItem, uppUserItemProcInfo, kPowerPCISA);
    GetPort(&savePort);
    InitCursor();
    dialog = GetNewDialog(params->dialogID, NULL, (WindowPtr)-1);
    if (dialog == NULL)
        return false;
    SetPort(dialog);
    filterProc = NewRoutineDescriptor((ProcPtr)(void (*)(void))TextDialogFilter, uppModalFilterProcInfo, kPowerPCISA);

    GetDialogItemRect(&destRect, dialog, kTextItemText);
    InsetRect(&destRect, 2, 2);
    viewRect = destRect;

    if (!params->showSaveButton)
        HideDialogItem(dialog, kTextItemSave);

    if (params->text != NULL) {
        text = params->text;
        style = NULL;
    } else {
        text = GetResource(0x54455854 /* 'TEXT' */, params->textID);
        if (text != NULL) {
            LoadResource(text);
            DetachResource(text);
        }
        style = GetResource(0x7374796c /* 'styl' */, params->textID);
        if (style != NULL) {
            // Bug kept: loads the TEXT handle again instead of the styl one (harmless: GetResource
            // has already loaded it).
            LoadResource(text);
            DetachResource(style);
        }
    }

    if (text != NULL) {
        HLock(text);
        if (style != NULL) {
            HLock(style);
            g_TextDialogTE = TEStyleNew(&destRect, &viewRect);
            TEActivate(g_TextDialogTE);
            TEStyleInsert(*text, GetHandleSize(text), (StScrpHandle)style, g_TextDialogTE);
        } else {
            g_TextDialogTE = TENew(&destRect, &viewRect);
            (*g_TextDialogTE)->txFont = 1;
            (*g_TextDialogTE)->txSize = 12;
            TEActivate(g_TextDialogTE);
            TEInsert(*text, GetHandleSize(text), g_TextDialogTE);
        }
    }
    if (text != NULL)
        DisposeHandle(text);
    if (style != NULL)
        DisposeHandle(style);

    textHeight = TEGetHeight(0x7fff, 0, g_TextDialogTE);
    viewHeight = destRect.bottom - destRect.top;
    maxScroll = textHeight - viewHeight;
    if (maxScroll < 0)
        maxScroll = 0;
    SetupScrollBar(dialog, kTextItemScrollBar, 0, 0, (SInt16)((maxScroll + (kTextLineHeight - 1)) / kTextLineHeight),
                   (SInt16)(viewHeight / kTextLineHeight));
    SetDialogItemProc(dialog, kTextItemText, drawProc);
    ShowWindow(dialog);
    SetDialogDefaultItem(dialog, kTextItemFirstButton);

    done = false;
    BeginModalMenus(dialog, &menus, false);
    while (!done) {
        RunMovableModalDialog(dialog, &menus, filterProc, &itemHit);
        switch (itemHit) {
        case kTextItemFirstButton:
        case kQuitItem:         // from ModalEventFilter, the filter the callers pass
            result = false;
            done = true;
            break;
        case kTextItemSecondButton:
            result = true;
            done = true;
            break;
        case kTextItemScrollBar:
            GetScrollBarValue(dialog, kTextItemScrollBar, &params->scrollValue);
            break;
        }
    }

    TEDeactivate(g_TextDialogTE);
    TEDispose(g_TextDialogTE);
    g_TextDialogTE = NULL;
    EndModalMenus(dialog, &menus);
    DisposeRoutineDescriptor(filterProc);
    DisposeRoutineDescriptor(drawProc);
    DisposeDialog(dialog);
    SetPort(savePort);
    return result;
}

// 1.00 Mac: 10006d84
void ScrollTextAction(SInt16 newValue, SInt16 oldValue)
{
    TEScroll(0, (oldValue - newValue) * kTextLineHeight, g_TextDialogTE);
}

// 1.00 Mac: 10006db8
pascal void DrawTextUserItem(DialogPtr theDialog, DialogItemIndex itemNo)
{
    Rect rect;

    GetDialogItemRect(&rect, theDialog, itemNo);
    FrameRect(&rect);
    TEUpdate(&(*g_TextDialogTE)->viewRect, g_TextDialogTE);
}

// 1.00 Mac: 10006e08
// Page up and page down scroll by the scroll bar's page size (its reference value).
pascal Boolean TextDialogFilter(DialogPtr theDialog, EventRecord *theEvent, DialogItemIndex *itemHit)
{
    Boolean handled;
    ControlHandle scrollBar;
    SInt16 oldValue;
    SInt16 newValue;
    SInt16 pageSize;
    SInt16 delta;

    handled = false;
    if (g_TextDialogFilter != NULL && g_TextDialogFilter(theDialog, theEvent, itemHit))
        handled = true;
    if (!handled)
        handled = HandleScrollBarMouseDown(theDialog, theEvent, kTextItemScrollBar, ScrollTextAction, itemHit);
    if (!handled && (theEvent->what == keyDown || theEvent->what == autoKey)) {
        scrollBar = (ControlHandle)GetItemHandle(theDialog, kTextItemScrollBar);
        oldValue = GetControlValue(scrollBar);
        pageSize = (SInt16)GetControlReference(scrollBar);
        delta = 0;
        switch ((UInt8)theEvent->message) {
        case 0x0b:      // page up
            delta = -pageSize;
            break;
        case 0x0c:      // page down
            delta = pageSize;
            break;
        }
        if (delta != 0) {
            SetControlValue(scrollBar, oldValue + delta);
            newValue = GetControlValue(scrollBar);
            if (newValue != oldValue)
                ScrollTextAction(newValue, oldValue);
        }
    }
    return handled;
}

// 1.00 Mac: 10006f5c
static void GetDialogItemRect(Rect *rect, DialogPtr theDialog, DialogItemIndex itemNo)
{
    DialogItemType type;
    Handle item;
    Rect box;

    GetDialogItem(theDialog, itemNo, &type, &item, &box);
    *rect = box;
}

// 1.00 Mac: 10006fb0
// The page size goes into the control's reference value. The bar is active only when it has a range.
static void SetupScrollBar(DialogPtr theDialog, DialogItemIndex itemNo, SInt16 value, SInt16 minimum,
                           SInt16 maximum, SInt16 pageSize)
{
    ControlHandle control;

    control = (ControlHandle)GetItemHandle(theDialog, itemNo);
    SetControlMinimum(control, minimum);
    SetControlMaximum(control, maximum);
    SetControlValue(control, value);
    SetControlReference(control, pageSize);
    EnableScrollBar(control, minimum < maximum);
}

// 1.00 Mac: 1000704c
static void SetDialogItemProc(DialogPtr theDialog, DialogItemIndex itemNo, UserItemUPP proc)
{
    DialogItemType type;
    Handle item;
    Rect box;

    GetDialogItem(theDialog, itemNo, &type, &item, &box);
    SetDialogItem(theDialog, itemNo, type, (Handle)proc, &box);
}

// 1.00 Mac: 100070bc
static void GetScrollBarValue(DialogPtr theDialog, DialogItemIndex itemNo, SInt16 *value)
{
    *value = GetControlValue((ControlHandle)GetItemHandle(theDialog, itemNo));
}

// 1.00 Mac: 100070f4
// A mouseDown on scroll-bar item itemNo is tracked here; the dialog then sees itemNo as hit.
static Boolean HandleScrollBarMouseDown(DialogPtr theDialog, EventRecord *theEvent, DialogItemIndex itemNo,
                                        SCROLLBARPROC proc, DialogItemIndex *itemHit)
{
    Boolean handled;
    Point where;
    ControlHandle control;
    ControlPartCode part;

    handled = false;
    if (theEvent->what == mouseDown) {
        where = theEvent->where;
        GlobalToLocal(&where);
        if (itemNo == FindDialogItem(theDialog, where) + 1) {
            part = FindControl(where, theDialog, &control);
            if (part != 0) {
                TrackScrollBar(control, part, where, proc);
                *itemHit = itemNo;
                handled = true;
            }
        }
    }
    return handled;
}

// 1.00 Mac: 100071ac
static Handle GetItemHandle(DialogPtr theDialog, DialogItemIndex itemNo)
{
    DialogItemType type;
    Handle item;
    Rect box;

    GetDialogItem(theDialog, itemNo, &type, &item, &box);
    return item;
}

// 1.00 Mac: 100071e0
static void EnableScrollBar(ControlHandle control, Boolean enable)
{
    SetScrollBarActive(control, enable);
}

// 1.00 Mac: 10007200
// The thumb reports once, after tracking. The arrows and the page areas step through
// ScrollBarActionProc, which finds proc in the control's action field.
static void TrackScrollBar(ControlHandle control, ControlPartCode part, Point where, SCROLLBARPROC proc)
{
    SInt16 oldValue;
    ControlActionUPP actionProc;

    if (part == kControlIndicatorPart) {
        oldValue = GetControlValue(control);
        TrackControl(control, where, NULL);
        if (proc != NULL)
            proc(GetControlValue(control), oldValue);
    } else if (proc == NULL) {
        StepScrollBar(control, TrackControl(control, where, NULL));
    } else {
        (*control)->contrlAction = (ControlActionUPP)proc;
        actionProc = NewRoutineDescriptor((ProcPtr)(void (*)(void))ScrollBarActionProc, uppControlActionProcInfo,
                                          kPowerPCISA);
        TrackControl(control, where, actionProc);
        DisposeRoutineDescriptor(actionProc);
    }
}

// 1.00 Mac: 10007304
static void SetScrollBarActive(ControlHandle control, Boolean active)
{
    if (control != NULL) {
        if (active)
            HiliteControl(control, 0);
        else
            HiliteControl(control, 255);
    }
}

// 1.00 Mac: 1000734c
static void StepScrollBar(ControlHandle control, ControlPartCode part)
{
    SInt16 pageSize;
    SInt16 delta;

    pageSize = (SInt16)GetControlReference(control);
    switch (part) {
    case kControlUpButtonPart:
        delta = -1;
        break;
    case kControlDownButtonPart:
        delta = 1;
        break;
    case kControlPageUpPart:
        delta = -pageSize;
        break;
    case kControlPageDownPart:
        delta = pageSize;
        break;
    default:
        delta = 0;
        break;
    }
    if (delta != 0)
        SetControlValue(control, GetControlValue(control) + delta);
}

// 1.00 Mac: 10007404
pascal void ScrollBarActionProc(ControlHandle theControl, ControlPartCode partCode)
{
    SInt16 oldValue;
    SInt16 newValue;

    oldValue = GetControlValue(theControl);
    StepScrollBar(theControl, partCode);
    newValue = GetControlValue(theControl);
    if (newValue != oldValue)
        ((SCROLLBARPROC)(*theControl)->contrlAction)(newValue, oldValue);
}
