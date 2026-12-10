// DlgUtil.cpp (name ours; the unit has no strings of its own but "\r\r" and no __FILE__):
// 0x1000f490-0x10010a23. Dialog helpers shared by every installer dialog: the Appearance
// control-data setters, dialog item text and values, the alert that uses StandardAlert when the
// Appearance Manager is there and Storm's FPMessageBox when it is not, and the movable-modal
// dialog loop with its menu handling (Apple menu desk accessories, Edit menu commands on the
// dialog's edit field).
//
// Structure: AlertAppearance, AlertFallback, IsEditMenuCommandEnabled, DoModalMenuCommand,
// ModalHandleEvent, ModalDisableMenus, ModalAdjustEditMenu, ModalRestoreMenus and
// MovableModalDialog are only called from inside the unit and are file-local; each sits before its
// first caller, so all are in address order.
#include "StarInstaller.h"

#include <string.h>

// The keyboard focus item of a dialog: its edit field, 1-based, or -1 when there is none.
#define DialogFocusItem(dialog) \
    ((((DialogPeek)(dialog))->editField < 0) ? -1 : ((DialogPeek)(dialog))->editField + 1)

// Edit-menu state bits kept in ModalMenuState.editFlags.
enum {
    kModalAppleItemsMask    = 0x3FFF,   // the Apple menu's enableFlags before the dialog
    kModalCanPaste          = 0x4000,   // the scrap holds TEXT
    kModalEditMenuEnabled   = 0x8000    // the Edit menu title is enabled
};

// 1.00 Mac: 1000f490
OSErr SetEditTextControlText(ControlHandle control, ConstStr255Param text, Boolean draw)
{
    OSErr err;

    if (control == NULL)
        return paramErr;
    err = SetControlData(control, 0, kControlEditTextTextTag, text[0], (Ptr)(text + 1));
    if (err == noErr && draw)
        Draw1Control(control);
    return err;
}

// 1.00 Mac: 1000f518
// paramErr for a NULL control, else SetControlData's result.
OSErr SetEditTextSelection(ControlHandle control, SInt16 selStart, SInt16 selEnd)
{
    ControlEditTextSelectionRec selection;
    OSErr err;

    if (control == NULL)
        return paramErr;
    selection.selStart = selStart;
    selection.selEnd = selEnd;
    err = SetControlData(control, 0, kControlEditTextSelectionTag, sizeof(selection), (Ptr)&selection);
    if (err == noErr)
        Draw1Control(control);
    return err;
}

// 1.00 Mac: 1000f594
OSErr SetStaticTextControlText(ControlHandle control, ConstStr255Param text, Boolean draw)
{
    OSErr err;

    if (control == NULL)
        return paramErr;
    err = SetControlData(control, 0, kControlStaticTextTextTag, text[0], (Ptr)(text + 1));
    if (err == noErr && draw)
        Draw1Control(control);
    return err;
}

// 1.00 Mac: 1000f61c
// Text items give their text, controls their title; other items leave text as it is.
void GetDialogItemString(DialogPtr theDialog, DialogItemIndex itemNo, Str255 text)
{
    DialogItemType type;
    Handle item;
    Rect box;

    GetDialogItem(theDialog, itemNo, &type, &item, &box);
    type &= ~itemDisable;
    if (type == statText || type == editText)
        GetDialogItemText(item, text);
    else if (type & ctrlItem)
        GetControlTitle((ControlHandle)item, text);
}

// 1.00 Mac: 1000f6a4
void DisableDialogItem(DialogPtr theDialog, DialogItemIndex itemNo)
{
    DialogItemType type;
    Handle item;
    Rect box;

    GetDialogItem(theDialog, itemNo, &type, &item, &box);
    type |= itemDisable;
    SetDialogItem(theDialog, itemNo, type, item, &box);
    if (type & ctrlItem)
        HiliteControl((ControlHandle)item, 255);
}

// 1.00 Mac: 1000f730
SInt16 GetDialogItemValue(DialogPtr theDialog, DialogItemIndex itemNo)
{
    SInt16 value;
    DialogItemType type;
    Handle item;
    Rect box;

    value = 0;
    GetDialogItem(theDialog, itemNo, &type, &item, &box);
    if (type & ctrlItem)
        value = GetControlValue((ControlHandle)item);
    return value;
}

// 1.00 Mac: 1000f78c
void SetDialogItemValue(DialogPtr theDialog, DialogItemIndex itemNo, SInt16 value)
{
    DialogItemType type;
    Handle item;
    Rect box;

    GetDialogItem(theDialog, itemNo, &type, &item, &box);
    if (type & ctrlItem)
        SetControlValue((ControlHandle)item, value);
}

// 1.00 Mac: 1000f7e4
// alertType: 1 stop, 2 caution, 3 note, anything else plain. Returns 1 (OK), 2 (Cancel), or -1 when
// StandardAlert failed.
// Bug kept: a showCancel other than 0 or 1 leaves the button fields of params unset.
static SInt32 AlertAppearance(ConstStr255Param title, ConstStr255Param message, SInt16 alertType, Boolean showCancel)
{
    SInt32 result;
    WindowPtr front;
    ControlHandle root;
    ConstStr255Param error;
    ConstStr255Param explanation;
    AlertStdAlertParamRec params;
    AlertType type;
    SInt16 itemHit;

    result = -1;
    front = FrontWindow();
    if (front != NULL) {
        HiliteWindow(front, false);
        if (GetRootControl(front, &root) == noErr && root != NULL)
            DeactivateControl(root);
    }

    if (title == NULL || title[0] == 0) {
        error = message;
        explanation = NULL;
    } else {
        error = title;
        explanation = message;
    }

    switch (showCancel) {
    case 0:
        params.defaultText = kAlertDefaultOKText;
        params.cancelText = NULL;
        params.otherText = NULL;
        params.defaultButton = kAlertStdAlertOKButton;
        params.cancelButton = 0;
        break;
    case 1:
        params.defaultText = kAlertDefaultOKText;
        params.cancelText = kAlertDefaultCancelText;
        params.otherText = NULL;
        params.defaultButton = kAlertStdAlertOKButton;
        params.cancelButton = kAlertStdAlertCancelButton;
        break;
    }

    switch (alertType) {
    case 1:
        type = kAlertStopAlert;
        break;
    case 2:
        type = kAlertCautionAlert;
        break;
    case 3:
        type = kAlertNoteAlert;
        break;
    default:
        type = kAlertPlainAlert;
        break;
    }

    params.movable = false;
    params.helpButton = false;
    params.filterProc = NULL;
    params.position = kWindowAlertPositionParentWindowScreen;
    if (StandardAlert(type, error, explanation, &params, &itemHit) == noErr) {
        switch (itemHit) {
        case kAlertStdAlertOKButton:
            result = 1;
            break;
        case kAlertStdAlertCancelButton:
            result = 2;
            break;
        }
    }
    return result;
}

// 1.00 Mac: 1000f990
// Without Appearance: title and message joined by a blank line in one Storm message box.
static SInt32 AlertFallback(ConstStr255Param title, ConstStr255Param message, SInt16 alertType, Boolean showCancel)
{
    SInt32 result;
    DWORD flags;
    char text[513];
    Str255 buffer;

    result = -1;
    flags = MB_OK;
    text[0] = 0;
    if (title != NULL && title[0] != 0) {
        BlockMoveData(title, buffer, sizeof(Str255));
        p2cstr(buffer);
        strcat(text, (const char *)buffer);
        strcat(text, "\r\r");
    }
    if (message != NULL && message[0] != 0) {
        BlockMoveData(message, buffer, sizeof(Str255));
        p2cstr(buffer);
        strcat(text, (const char *)buffer);
    }

    switch (showCancel) {
    case 1:
        flags |= MB_OKCANCEL;
        break;
    }

    switch (alertType) {
    case 1:
        flags |= MB_ICONHAND;
        break;
    case 2:
        flags |= MB_ICONEXCLAMATION;
        break;
    case 3:
        flags |= MB_ICONINFORMATION;
        break;
    }

    switch ((SInt16)FPMessageBox(text, NULL, flags)) {
    case IDOK:
        result = 1;
        break;
    case IDCANCEL:
        result = 2;
        break;
    }
    return result;
}

// 1.00 Mac: 1000fae4
// Appearance is used when Gestalt reports it and AppearanceLib (weak-imported; GetRootControl is
// the probe) resolved. The answer is computed once.
Boolean IsAppearancePresent(void)
{
    // A function-local static with a guard byte (1001afc4) in front of its value (1001afc8).
    static SInt32 s_AppearancePresent = -1;
    SInt32 response;

    if (s_AppearancePresent == -1) {
        s_AppearancePresent = (Gestalt(gestaltAppearanceAttr, &response) == noErr &&
                               (response & (1 << gestaltAppearanceExists)) != 0);
        if ((uintptr_t)GetRootControl == (uintptr_t)kUnresolvedCFragSymbolAddress)
            s_AppearancePresent = false;
        if (s_AppearancePresent != 0)
            RegisterAppearanceClient();
    }
    return (Boolean)s_AppearancePresent;
}

// 1.00 Mac: 1000fb90
SInt32 ShowAlert(ConstStr255Param title, ConstStr255Param message, SInt16 alertType, Boolean showCancel)
{
    Boolean useAppearance;
    SInt32 result;

    useAppearance = IsAppearancePresent();
    if (useAppearance) {
        result = AlertAppearance(title, message, alertType, showCancel);
        if (result < 0)
            useAppearance = false;
    }
    if (!useAppearance)
        result = AlertFallback(title, message, alertType, showCancel);
    return result;
}

// 1.00 Mac: 1000fc18
// For a command key: whether the Edit menu command applies to the dialog's edit field.
static Boolean IsEditMenuCommandEnabled(DialogPtr theDialog, ModalMenuState *menus, SInt32 menuResult)
{
    Boolean enabled;
    SInt16 menuID;
    SInt16 item;
    MenuHandle menu;
    TEHandle te;

    enabled = false;
    menuID = (SInt16)(menuResult >> 16);
    item = (SInt16)menuResult;
    if (menuID != 0 && menuID == menus->editMenuID && item > 0) {
        menu = GetMenuHandle(menus->editMenuID);
        if (menu != NULL && ((*menu)->enableFlags & 1) && DialogFocusItem(theDialog) > 0) {
            if (item == menus->cutItem || item == menus->copyItem || item == menus->clearItem) {
                te = ((DialogPeek)theDialog)->textH;
                if ((*te)->selEnd != (*te)->selStart)
                    enabled = true;
            } else if (item == menus->pasteItem) {
                if (menus->editFlags & kModalCanPaste)
                    enabled = true;
            } else if (item == menus->selectAllItem) {
                if ((*((DialogPeek)theDialog)->textH)->teLength > 0)
                    enabled = true;
            }
        }
    }
    return enabled;
}

// 1.00 Mac: 1000fd5c
// Apple menu items past the kept ones open desk accessories; Edit menu commands go to the dialog's
// edit field, which is then reported as hit. Undo is not handled.
static Boolean DoModalMenuCommand(DialogPtr theDialog, ModalMenuState *menus, SInt32 menuResult,
                                  DialogItemIndex *itemHit)
{
    DialogItemIndex hit;
    SInt16 menuID;
    SInt16 item;
    MenuHandle menu;
    Str255 name;

    hit = 0;
    menuID = (SInt16)(menuResult >> 16);
    item = (SInt16)menuResult;
    if (menuID == menus->appleMenuID) {
        menu = GetMenuHandle(menus->appleMenuID);
        if (menu != NULL && item > menus->appleItemsKept) {
            GetMenuItemText(menu, item, name);
            OpenDeskAcc(name);
        }
    } else if (menuID == menus->editMenuID) {
        menu = GetMenuHandle(menus->editMenuID);
        if (menu != NULL) {
            if (item == menus->cutItem) {
                DialogCut(theDialog);
                ZeroScrap();
                TEToScrap();
                hit = DialogFocusItem(theDialog);
            } else if (item == menus->copyItem) {
                DialogCopy(theDialog);
                ZeroScrap();
                TEToScrap();
                hit = DialogFocusItem(theDialog);
            } else if (item == menus->pasteItem) {
                TEFromScrap();
                DialogPaste(theDialog);
                hit = DialogFocusItem(theDialog);
            } else if (item == menus->clearItem) {
                DialogDelete(theDialog);
                hit = DialogFocusItem(theDialog);
            } else if (item == menus->selectAllItem) {
                if (DialogFocusItem(theDialog) > 0) {
                    SelectDialogItemText(theDialog, DialogFocusItem(theDialog), 0, 0x7fff);
                    hit = DialogFocusItem(theDialog);
                }
            }
        }
    }
    if (itemHit != NULL)
        *itemHit = hit;
    return false;
}

// 1.00 Mac: 1000ffa0
// The events the dialog itself does not take. Returns true when the event was used up.
static Boolean ModalHandleEvent(DialogPtr theDialog, ModalMenuState *menus, MODALMENUPROC menuProc,
                                EventRecord *theEvent, DialogItemIndex *itemHit)
{
    Boolean handled;
    WindowPtr window;
    GrafPtr savePort;
    SInt32 menuResult;
    UInt32 ticks;
    // Initializer at 1001afcc.
    Point where = {120, 120};

    handled = false;
    switch (theEvent->what) {
    case mouseDown:
        switch (FindWindow(theEvent->where, &window)) {
        case inDrag:
            if (window == theDialog)
                DragWindow(window, theEvent->where, &(*GetGrayRgn())->rgnBBox);
            else
                SysBeep(10);
            handled = true;
            break;
        case inSysWindow:
            GetPort(&savePort);
            SystemClick(theEvent, window);
            SetPort(savePort);
            handled = true;
            break;
        case inMenuBar:
            menuResult = MenuSelect(theEvent->where);
            if (menuResult & 0xFFFF0000) {
                if (menuProc != NULL)
                    handled = menuProc(theDialog, menus, menuResult, itemHit);
                if (!handled)
                    DoModalMenuCommand(theDialog, menus, menuResult, itemHit);
                HiliteMenu(0);
            }
            handled = true;
            break;
        case inContent:
            if (window != theDialog) {
                SysBeep(10);
                handled = true;
            }
            break;
        default:
            SysBeep(10);
            handled = true;
            break;
        }
        break;
    case keyDown:
        if (theEvent->modifiers & cmdKey) {
            menuResult = MenuKey((CharParameter)(theEvent->message & charCodeMask));
            if (menuResult & 0xFFFF0000) {
                ticks = TickCount();
                if (menuProc != NULL)
                    handled = menuProc(theDialog, menus, menuResult, itemHit);
                if (!handled && IsEditMenuCommandEnabled(theDialog, menus, menuResult))
                    DoModalMenuCommand(theDialog, menus, menuResult, itemHit);
                // Keeps the menu title highlighted for at least 8 ticks.
                ticks = 8 - (TickCount() - ticks);
                Delay(ticks, &ticks);
                HiliteMenu(0);
            }
            handled = true;
        }
        break;
    case updateEvt:
        window = (WindowPtr)(uintptr_t)theEvent->message;
        if (window != theDialog) {
            GetPort(&savePort);
            SetPort(window);
            BeginUpdate(window);
            EndUpdate(window);
            SetPort(savePort);
            handled = true;
        }
        break;
    case diskEvt:
        if ((SInt16)(theEvent->message >> 16) != noErr) {
            DILoad();
            DIBadMount(where, theEvent->message);
            DIUnload();
            handled = true;
        }
        break;
    case kHighLevelEvent:
        AEProcessAppleEvent(theEvent);
        handled = true;
        break;
    }
    return handled;
}

// 1.00 Mac: 100102c4
// Saves and disables the Apple menu's first items and the whole Edit menu (at most 32 items).
static void ModalDisableMenus(DialogPtr theDialog, ModalMenuState *menus)
{
    MenuHandle menu;
    SInt16 lastItem;
    SInt16 i;

    (void)theDialog;
    menus->savedEditEnableFlags = 0;
    if (menus->appleMenuID > 0) {
        menu = GetMenuHandle(menus->appleMenuID);
        if (menu != NULL) {
            menus->editFlags |= (*menu)->enableFlags & kModalAppleItemsMask;
            EnableItem(menu, 0);
            lastItem = ((UInt32)(SInt32)menus->appleItemsKept > 14) ? 14 : menus->appleItemsKept;
            for (i = 1; i <= lastItem; i++)
                DisableItem(menu, i);
        }
    }
    if (menus->editMenuID > 0) {
        menu = GetMenuHandle(menus->editMenuID);
        if (menu != NULL) {
            menus->savedEditEnableFlags = (*menu)->enableFlags;
            lastItem = CountMItems(menu);
            if ((UInt32)(SInt32)lastItem > 32)
                lastItem = 32;
            for (i = 0; i <= lastItem; i++)
                DisableItem(menu, i);
        }
    }
    DrawMenuBar();
}

// 1.00 Mac: 10010408
// Enables Cut/Copy/Clear for a selection, Paste for TEXT on the scrap (looked at only when
// checkScrap), Select All for a non-empty field, and the menu title when any of them is on.
static void ModalAdjustEditMenu(DialogPtr theDialog, ModalMenuState *menus, Boolean checkScrap)
{
    MenuHandle menu;
    Boolean anyEnabled;
    Boolean hasText;
    Boolean hasSelection;
    UInt16 canPaste;
    TEPtr te;
    SInt32 offset;
    Boolean menuEnabled;

    if (menus->editMenuID <= 0)
        return;
    menu = GetMenuHandle(menus->editMenuID);
    if (menu == NULL)
        return;

    anyEnabled = false;
    if (DialogFocusItem(theDialog) > 0) {
        te = *((DialogPeek)theDialog)->textH;
        hasText = te->teLength > 0;
        hasSelection = te->selStart != te->selEnd;

        if (menus->cutItem > 0) {
            if (hasSelection) {
                EnableItem(menu, menus->cutItem);
                anyEnabled = true;
            } else {
                DisableItem(menu, menus->cutItem);
            }
        }
        if (menus->copyItem > 0) {
            if (hasSelection) {
                EnableItem(menu, menus->copyItem);
                anyEnabled = true;
            } else {
                DisableItem(menu, menus->copyItem);
            }
        }
        if (menus->pasteItem > 0) {
            canPaste = menus->editFlags & kModalCanPaste;
            if (checkScrap) {
                canPaste = 0;
                if (GetScrap(NULL, 0x54455854 /* 'TEXT' */, &offset) > 0)
                    canPaste = kModalCanPaste;
                menus->editFlags &= ~kModalCanPaste;
                menus->editFlags |= canPaste;
            }
            if (canPaste) {
                EnableItem(menu, menus->pasteItem);
                anyEnabled = true;
            } else {
                DisableItem(menu, menus->pasteItem);
            }
        }
        if (menus->clearItem > 0) {
            if (hasSelection) {
                EnableItem(menu, menus->clearItem);
                anyEnabled = true;
            } else {
                DisableItem(menu, menus->clearItem);
            }
        }
        if (menus->selectAllItem > 0) {
            if (hasText) {
                EnableItem(menu, menus->selectAllItem);
                anyEnabled = true;
            } else {
                DisableItem(menu, menus->selectAllItem);
            }
        }
    }

    menuEnabled = (menus->editFlags & kModalEditMenuEnabled) != 0;
    if (anyEnabled && !menuEnabled) {
        EnableItem(menu, 0);
        menus->editFlags |= kModalEditMenuEnabled;
        DrawMenuBar();
    } else if (!anyEnabled && menuEnabled) {
        DisableItem(menu, 0);
        menus->editFlags &= ~kModalEditMenuEnabled;
        DrawMenuBar();
    }
}

// 1.00 Mac: 100106b0
// Enables again what ModalDisableMenus found enabled (the Apple menu from item 0 on).
static void ModalRestoreMenus(DialogPtr theDialog, ModalMenuState *menus)
{
    MenuHandle menu;
    SInt16 lastItem;
    SInt16 i;
    UInt32 flags;

    if (theDialog == NULL || menus == NULL)
        return;
    if (menus->appleMenuID > 0) {
        menu = GetMenuHandle(menus->appleMenuID);
        if (menu != NULL) {
            lastItem = ((UInt32)(SInt32)menus->appleItemsKept > 14) ? 14 : menus->appleItemsKept;
            flags = menus->editFlags & kModalAppleItemsMask;
            for (i = 0; i <= lastItem; i++) {
                if (flags & (1u << i))
                    EnableItem(menu, i);
            }
        }
    }
    if (menus->editMenuID > 0) {
        menu = GetMenuHandle(menus->editMenuID);
        if (menu != NULL) {
            lastItem = CountMItems(menu);
            if ((UInt32)(SInt32)lastItem > 32)
                lastItem = 32;
            flags = menus->savedEditEnableFlags;
            for (i = 0; i <= lastItem; i++) {
                if (flags & (1u << i))
                    EnableItem(menu, i);
            }
        }
    }
    DrawMenuBar();
}

// 1.00 Mac: 100107e8
void ModalBeginMenus(DialogPtr theDialog, ModalMenuState *menus)
{
    if (theDialog != NULL && menus != NULL) {
        menus->editFlags = 0;
        menus->savedEditEnableFlags = 0;
        ModalDisableMenus(theDialog, menus);
        ModalAdjustEditMenu(theDialog, menus, true);
    }
}

// 1.00 Mac: 10010850
void ModalEndMenus(DialogPtr theDialog, ModalMenuState *menus)
{
    if (theDialog != NULL && menus != NULL)
        ModalRestoreMenus(theDialog, menus);
}

// 1.00 Mac: 10010880
// A ModalDialog for movable dialogs: each event goes to filter, then StdFilterProc, then
// ModalHandleEvent, then DialogSelect, until an item is hit.
static void MovableModalDialog(DialogPtr theDialog, ModalMenuState *menus, ModalFilterUPP filter,
                               DialogItemIndex *itemHit, MODALIDLEPROC idleProc, MODALMENUPROC menuProc)
{
    GrafPtr savePort;
    EventRecord event;
    DialogPtr whichDialog;
    DialogItemIndex hit;
    Boolean handled;
    Boolean gotEvent;

    if (itemHit == NULL)
        return;
    *itemHit = 0;
    if (theDialog == NULL || menus == NULL)
        return;
    GetPort(&savePort);
    SetPort(theDialog);
    hit = 0;
    do {
        handled = false;
        gotEvent = WaitNextEvent(everyEvent, &event, 0, NULL);
        ModalAdjustEditMenu(theDialog, menus, gotEvent);
        if (idleProc != NULL)
            idleProc(theDialog, menus);
        if (filter != NULL)
            handled = (Boolean)CallUniversalProc(filter, uppModalFilterProcInfo, theDialog, &event, &hit);
        if (!handled)
            handled = StdFilterProc(theDialog, &event, &hit);
        if (!handled)
            handled = ModalHandleEvent(theDialog, menus, menuProc, &event, &hit);
        if (!handled && IsDialogEvent(&event))
            DialogSelect(&event, &whichDialog, &hit);
    } while (hit == 0);
    *itemHit = hit;
    SetPort(savePort);
}

// 1.00 Mac: 100109fc
void RunMovableModalDialog(DialogPtr theDialog, ModalMenuState *menus, ModalFilterUPP filter,
                           DialogItemIndex *itemHit)
{
    MovableModalDialog(theDialog, menus, filter, itemHit, NULL, NULL);
}
