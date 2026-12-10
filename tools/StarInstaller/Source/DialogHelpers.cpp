// DialogHelpers.cpp (name ours): 0x1000ac0c-0x1000b067, the menu and dialog-item helpers every
// installer dialog uses: the menu bar's state around a movable-modal dialog, and check boxes and
// enabled state of dialog items. The unit has no string literals and no globals, so nothing in the
// 1.00 binary separates it from StarInstaller.cpp before it; the boundary comes from the Lord of
// Destruction 1.07 installer, where StarInstaller.cpp's code ends at its static initialiser and these
// helpers follow it as code of their own.
//
// SetControlActive and EnableControl are file-local: TextDialog.cpp carries copies with the same
// bodies (0x100071e0, 0x10007304).
#include "StarInstaller.h"

static void EnableControl(ControlHandle control, Boolean enable);

// Disables the Apple, File and Edit menus for a movable-modal dialog, remembering which were
// enabled, and fills the Edit-menu item numbers DlgUtil.cpp's menu handling uses. enableFile
// governs the File menu: when set, the menu and its Quit item stay enabled.
// 1.00 Mac: 1000ac0c
void BeginModalMenus(DialogPtr theDialog, ModalMenuState *menus, Boolean enableFile) {
    menus->appleMenuID = 0x80;
    menus->appleItemsKept = 2;
    menus->editMenuID = 0x82;
    menus->undoItem = 1;
    menus->cutItem = 3;
    menus->copyItem = 4;
    menus->pasteItem = 5;
    menus->clearItem = 6;
    menus->selectAllItem = 8;
    menus->enabledMenus = 0;

    MenuHandle menu = GetMenuHandle(128);
    if (menu) {
        if ((**menu).enableFlags & 1)
            menus->enabledMenus |= 1;
        DisableItem(menu, 0);
    }
    menu = GetMenuHandle(129);
    if (menu) {
        if ((**menu).enableFlags & 1)
            menus->enabledMenus |= 2;
        if (enableFile) {
            EnableItem(menu, 0);
            EnableItem(menu, 1);
        } else {
            DisableItem(menu, 0);
        }
    }
    menu = GetMenuHandle(130);
    if (menu) {
        if ((**menu).enableFlags & 1)
            menus->enabledMenus |= 4;
        DisableItem(menu, 0);
    }
    DrawMenuBar();
    menus->enableFile = enableFile;
    ModalBeginMenus(theDialog, menus);
}

// Restores the menus after the dialog.
// Bug kept: each test is written `|=` where `&` was meant, so it always passes and sets the bit:
// all three menus (and the File menu's item 1) end up enabled whatever their state before.
// 1.00 Mac: 1000ada0
void EndModalMenus(DialogPtr theDialog, ModalMenuState *menus) {
    ModalEndMenus(theDialog, menus);
    MenuHandle menu = GetMenuHandle(128);
    if (menu) {
        if ((menus->enabledMenus |= 1) != 0)
            EnableItem(menu, 0);
    }
    menu = GetMenuHandle(129);
    if (menu) {
        if ((menus->enabledMenus |= 2) != 0) {
            EnableItem(menu, 0);
            EnableItem(menu, 1);
        } else {
            DisableItem(menu, 0);
        }
    }
    menu = GetMenuHandle(130);
    if (menu) {
        if ((menus->enabledMenus |= 4) != 0)
            EnableItem(menu, 0);
    }
    DrawMenuBar();
}

// 1.00 Mac: 1000aea0
Handle GetDialogItemHandle(DialogPtr theDialog, DialogItemIndex itemNo) {
    DialogItemType itemType;
    Handle item;
    Rect box;
    GetDialogItem(theDialog, itemNo, &itemType, &item, &box);
    return item;
}

// 1.00 Mac: 1000aed4
void SetCheckBox(DialogPtr theDialog, DialogItemIndex itemNo, Boolean checked) {
    ControlHandle control = (ControlHandle)GetDialogItemHandle(theDialog, itemNo);
    SetControlMaximum(control, 1);
    SetControlValue(control, checked);
}

// 1.00 Mac: 1000af28
Boolean GetCheckBox(DialogPtr theDialog, DialogItemIndex itemNo) {
    return (Boolean)GetControlValue((ControlHandle)GetDialogItemHandle(theDialog, itemNo));
}

// Sets or clears the item's itemDisable bit and, for a control item, its highlighting.
// 1.00 Mac: 1000af54
void EnableDialogItem(DialogPtr theDialog, DialogItemIndex itemNo, Boolean enable) {
    DialogItemType itemType;
    Handle item;
    Rect box;
    GetDialogItem(theDialog, itemNo, &itemType, &item, &box);
    if (enable)
        itemType &= ~itemDisable;
    else
        itemType |= itemDisable;
    SetDialogItem(theDialog, itemNo, itemType, item, &box);
    if (itemType & ctrlItem)
        EnableControl((ControlHandle)item, enable);
}

// 1.00 Mac: 1000b000
static void SetControlActive(ControlHandle control, Boolean active) {
    if (control) {
        if (active)
            HiliteControl(control, 0);
        else
            HiliteControl(control, 255);
    }
}

// 1.00 Mac: 1000b048
static void EnableControl(ControlHandle control, Boolean enable) {
    SetControlActive(control, enable);
}
