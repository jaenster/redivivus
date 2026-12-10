// CDKey.cpp (name ours): the CD-key check and the CD-key dialog (DLOG 2100, "Diablo II CD-Key").
// 0x1000b068-0x1000c153, 13 functions. No __FILE__ and no string literal attests the unit (it
// allocates nothing and references no literals); it is placed by contiguity and by its data (the
// key alphabet at 0x1001d5ec and the dialog's saved texts). The counterpart is
// tools/DiabInst/Source/UserDlg.cpp, whose names the key check keeps: the same alphabet table, the
// base-24 pair decode, the checksum h = 3; h += digit ^ (h << 1), the (i + 7) & 15 shuffle, the
// mask 0x13ac9741 and the product codes 6 and 7.
//
// Where the Mac code differs:
// - One function, CheckNameAndCDKey, does what CheckName, CheckCDKey and DecodeCDKey do on Windows.
//   It reports a failure as indexes into STR# 2199 (title, message) plus the number the message's
//   %d takes, and the dialog shows the alert. There is no per-character letter/digit loop, the
//   six-digit value is never decoded, and a wrong product reuses the invalid-key message.
// - The fields are Dialog Manager items (4 the name, 5-8 the key groups). CDKeyDialogFilter limits
//   the name to 31 printable characters, and HandleKeyFieldKeyDown upper-cases key characters,
//   moves to the next group on the fifth character or '-', and on backspace in an empty group
//   moves back to the previous one. The groups are joined without the Windows length check.
// - The texts are kept for the next time only when the dialog is confirmed with a valid key.
// - MSL's inline ctype (toupper, tolower, isprint through __upper_map, __lower_map, __ctype_map)
//   stands where the binary has no call.
#include "StarInstaller.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// The alert text is formatted with MSL's sprintf; the macOS SDK marks it deprecated.
#if defined(__clang__)
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#endif

#define kCDKeyDialogID          2100
#define kCDKeyStringsID         2199    // STR#: titles and messages of the key check

// DLOG 2100's items.
enum {
    kCDKeyOKItem = 1,
    kCDKeyCancelItem = 2,
    kCDKeyHelpItem = 3,                 // the balloon-help control (CNTL 30021)
    kCDKeyNameItem = 4,
    kCDKeyGroup1Item = 5,
    kCDKeyGroup2Item = 6,
    kCDKeyGroup3Item = 7,
    kCDKeyGroup4Item = 8
};

#define CDKEY_NAME_MAX          31
#define CDKEY_GROUP_LEN         4
#define CDKEY_LEN               16

// FilterDialogFieldText's character classes.
enum {
    kFieldPrintable = 1,                // 0x20..0x7e
    kFieldDigits = 2                    // '0'..'9'
};

// The CD-key alphabet: each of "246789BCDEFGHJKMNPRTVWXZ" (either case) maps to 0-23, everything
// else to -1. Byte-identical to the Windows table.
// 1.00 Mac: 1001d5ec
static const signed char s_KeyMap[256] = {
    -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
    -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
    -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
    -1, -1, 0x00, -1, 0x01, -1, 0x02, 0x03, 0x04, 0x05, -1, -1, -1, -1, -1, -1,
    -1, -1, 0x06, 0x07, 0x08, 0x09, 0x0a, 0x0b, 0x0c, -1, 0x0d, 0x0e, -1, 0x0f, 0x10, -1,
    0x11, -1, 0x12, -1, 0x13, -1, 0x14, 0x15, 0x16, -1, 0x17, -1, -1, -1, -1, -1,
    -1, -1, 0x06, 0x07, 0x08, 0x09, 0x0a, 0x0b, 0x0c, -1, 0x0d, 0x0e, -1, 0x0f, 0x10, -1,
    0x11, -1, 0x12, -1, 0x13, -1, 0x14, 0x15, 0x16, -1, 0x17, -1, -1, -1, -1, -1,
    -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
    -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
    -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
    -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
    -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
    -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
    -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
    -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
};

// The dialog's texts (Pascal strings), filled in again when it next opens.
// 1.00 Mac: 1001d6f4
static Str255 g_CDKeyName;
// 1.00 Mac: 1001d7f4
static unsigned char g_CDKeyGroup1[16];
// 1.00 Mac: 1001d804
static unsigned char g_CDKeyGroup2[16];
// 1.00 Mac: 1001d814
static unsigned char g_CDKeyGroup3[16];
// 1.00 Mac: 1001d824
static unsigned char g_CDKeyGroup4[16];

// 1.00 Mac: 1000b068
char HexChar(int value) {
    value &= 0xf;
    if ((unsigned)value < 10)
        return (char)(value + '0');
    return (char)(value + ('A' - 10));
}

// A hex digit's value; any other character gives a value outside 0-15.
// 1.00 Mac: 1000b088
int HexValue(char c) {
    c = (char)tolower(c);
    if (c >= 'a')
        return c - ('a' - 10);
    return c - '0';
}

// 1.00 Mac: 1000b0c4
int KeyCharValue(int c) {
    return s_KeyMap[c & 0xff];
}

// 1.00 Mac: 1000b0d8
BOOL IsKeyAlphabet(LPCSTR key) {
    while (*key) {
        if ((unsigned)KeyCharValue(*key++) > 23)
            return FALSE;
    }
    return TRUE;
}

// Turns each pair of key characters (a base-24 number) into two hex digits in place; a pair worth
// 256 or more loses 256 and sets its bit (pair 0 = bit 0) in *check.
// 1.00 Mac: 1000b130
void DecodeKey(LPSTR key, DWORD *check) {
    *check = 0;
    DWORD bit = 1;
    for (DWORD i = 0; i < CDKEY_LEN; i += 2) {
        LPSTR pair = key + i;
        DWORD value = KeyCharValue(pair[0]) * 24 + KeyCharValue(pair[1]);
        if (value >= 0x100) {
            value -= 0x100;
            *check |= bit;
        }
        pair[0] = HexChar(value >> 4);
        pair[1] = HexChar(value & 0xf);
        bit <<= 1;
    }
}

// The owner's name must be 1-31 characters without '"'; the key 16 characters of the alphabet
// whose decoded checksum matches and whose product code (the first two digits after the shuffle
// and the mask) is 6 or 7. On failure *titleIndex and *messageIndex are STR# 2199 indexes and
// *messageArg the number for message 6's %d.
// unsure: the four failure paths share one tail in the binary; written as a goto.
// 1.00 Mac: 1000b1cc
Boolean CheckNameAndCDKey(const char *name, const char *key, int *titleIndex, int *messageIndex, int *messageArg) {
    char decoded[0x14];
    DWORD check;
    char productdigits[3];
    int title;
    int message;

    int length = strlen(name);
    if (length <= 0) {
        title = 4;
        message = 5;
        goto fail;
    }
    if (length > CDKEY_NAME_MAX) {
        title = 4;
        message = 6;
        goto fail;
    }
    if (strchr(name, '"')) {
        title = 4;
        message = 7;
        goto fail;
    }

    if (strlen(key) != CDKEY_LEN) {
        title = 1;
        message = 3;
        goto fail;
    }
    strcpy(decoded, key);
    if (!IsKeyAlphabet(decoded)) {
        title = 1;
        message = 2;
        goto fail;
    }
    DecodeKey(decoded, &check);
    {
        DWORD sum = 3;
        for (int i = 0; i < CDKEY_LEN; i++)
            sum += HexValue(decoded[i]) ^ (sum << 1);
        if ((sum & 0xff) != check) {
            title = 1;
            message = 2;
            goto fail;
        }
    }

    for (int i = CDKEY_LEN - 1; i >= 0; i--) {
        int other = (i + 7) % CDKEY_LEN;
        char c = decoded[i];
        decoded[i] = decoded[other];
        decoded[other] = c;
    }
    {
        DWORD mask = 0x13ac9741;
        for (int i = CDKEY_LEN - 1; i >= 0; i--) {
            decoded[i] = (char)toupper(decoded[i]);
            if (decoded[i] <= '7') {
                decoded[i] ^= (char)(mask & 7);
                mask >>= 3;
            }
            else if (decoded[i] < 'A')
                decoded[i] ^= (char)(i & 1);
        }
    }
    SStrCopy(productdigits, decoded, 3);
    {
        DWORD product = (DWORD)strtol(productdigits, NULL, 16);
        DWORD validProducts[2] = { 6, 7 };      // initialiser at data 0x1001d6ec
        BOOL valid = FALSE;
        for (int i = 0; i < 2; i++) {
            if (product == validProducts[i]) {
                valid = TRUE;
                break;
            }
        }
        if (!valid) {
            title = 1;
            message = 2;
            goto fail;
        }
    }
    return true;

fail:
    *titleIndex = title;
    *messageIndex = message;
    *messageArg = CDKEY_NAME_MAX + 1;
    return false;
}

// An edit-text item's text as a C string of at most bufferSize - 1 characters; any other item
// gives "". Returns the length.
// 1.00 Mac: 1000b534
static int GetDialogItemCString(DialogPtr theDialog, DialogItemIndex itemNo, char *buffer, int bufferSize) {
    DialogItemType itemType;
    Rect itemRect;
    Handle itemHandle;
    Str255 text;

    GetDialogItem(theDialog, itemNo, &itemType, &itemHandle, &itemRect);
    text[0] = 0;
    if (itemType == kEditTextDialogItem)
        GetDialogItemText(itemHandle, text);
    int length = text[0];
    if (length > bufferSize - 1)
        length = bufferSize - 1;
    BlockMoveData(text + 1, buffer, length);
    buffer[length] = 0;
    return length;
}

// The name, and the four key groups joined. Bug kept: the key buffer's size is not checked; the
// groups are filtered to 4 characters each, so the caller's 17 bytes are enough.
// 1.00 Mac: 1000b5d8
static void GetNameAndKeyText(DialogPtr theDialog, char *name, char *key) {
    char group4[5];
    char group3[5];
    char group2[5];
    char group1[5];

    GetDialogItemCString(theDialog, kCDKeyNameItem, name, 0x100);
    GetDialogItemCString(theDialog, kCDKeyGroup1Item, group1, sizeof(group1));
    GetDialogItemCString(theDialog, kCDKeyGroup2Item, group2, sizeof(group2));
    GetDialogItemCString(theDialog, kCDKeyGroup3Item, group3, sizeof(group3));
    GetDialogItemCString(theDialog, kCDKeyGroup4Item, group4, sizeof(group4));
    strcpy(key, group1);
    strcat(key, group2);
    strcat(key, group3);
    strcat(key, group4);
}

// Removes the characters outside `charClass` from an edit-text item and cuts it to maxLength;
// the item is rewritten only when that changed it.
// 1.00 Mac: 1000b69c
static void FilterDialogFieldText(DialogPtr theDialog, DialogItemIndex itemNo, int maxLength, int charClass) {
    DialogItemType itemType;
    Handle itemHandle;
    Rect itemRect;
    Str255 text;
    Str255 filtered;

    GetDialogItem(theDialog, itemNo, &itemType, &itemHandle, &itemRect);
    GetDialogItemText(itemHandle, text);
    int count = 0;
    for (int i = 1; i <= text[0]; i++) {
        char c = (char)text[i];
        if (charClass == kFieldDigits && (c < '0' || c > '9'))
            continue;
        if (charClass == kFieldPrintable && (c < ' ' || c > '~'))
            continue;
        filtered[++count] = (unsigned char)c;
    }
    filtered[0] = (unsigned char)count;
    if (filtered[0] > maxLength)
        filtered[0] = (unsigned char)maxLength;
    if (!EqualString(text, filtered, true, true))
        SetDialogItemText(itemHandle, filtered);
}

// A key-down in key group itemNo (5-8). Letters are upper-cased in the event. '-' and a letter or
// digit typed into a full group move to the next group (an empty next group receives the
// character); in the last group, or when the next is not empty, it beeps. Backspace deletes the
// selection or the character before the caret, and in a group left empty moves to the end of the
// previous group. Other printable characters beep. Returns true when the event is consumed.
// 1.00 Mac: 1000b7a0
static Boolean HandleKeyFieldKeyDown(DialogPtr theDialog, DialogItemIndex itemNo, EventRecord *theEvent) {
    Boolean handled = false;
    char key = (char)(theEvent->message & charCodeMask);

    if (key >= 'a' && key <= 'z') {
        key -= 'a' - 'A';
        theEvent->message = (theEvent->message & ~charCodeMask) | (UInt32)(SInt32)key;
    }
    if (key == '-') {
        DialogItemType itemType;
        Handle itemHandle;
        Rect itemRect;
        Str255 text;

        GetDialogItem(theDialog, itemNo, &itemType, &itemHandle, &itemRect);
        GetDialogItemText(itemHandle, text);
        if (itemNo == kCDKeyGroup1Item && text[0] >= CDKEY_GROUP_LEN) {
            SelectDialogItemText(theDialog, kCDKeyGroup2Item, 0, 0x7fff);
            handled = true;
        }
        else if (itemNo == kCDKeyGroup2Item && text[0] >= CDKEY_GROUP_LEN) {
            SelectDialogItemText(theDialog, kCDKeyGroup3Item, 0, 0x7fff);
            handled = true;
        }
        else if (itemNo == kCDKeyGroup3Item && text[0] >= CDKEY_GROUP_LEN) {
            SelectDialogItemText(theDialog, kCDKeyGroup4Item, 0, 0x7fff);
            handled = true;
        }
        else {
            SysBeep(10);
            handled = true;
        }
    }
    else if (key == kBackspaceCharCode) {
        TEHandle textH = ((DialogPeek)theDialog)->textH;
        Boolean deletedSelection = false;
        if ((*textH)->teLength > 0) {
            if ((*textH)->selEnd == (*textH)->selStart)
                (*textH)->selStart = (*textH)->selStart - 1;
            else
                deletedSelection = true;
            TEDelete(textH);
        }
        if (!deletedSelection && itemNo > kCDKeyGroup1Item && (*textH)->teLength == 0)
            SelectDialogItemText(theDialog, itemNo - 1, 0x7fff, 0x7fff);
        handled = true;
    }
    else if ((key >= '0' && key <= '9') || (key >= 'A' && key <= 'Z') || (key >= 'a' && key <= 'z')) {
        DialogItemType itemType;
        Handle itemHandle;
        Rect itemRect;
        Str255 text;

        DialogDelete(theDialog);
        GetDialogItem(theDialog, itemNo, &itemType, &itemHandle, &itemRect);
        GetDialogItemText(itemHandle, text);
        if (itemNo == kCDKeyGroup1Item && text[0] >= CDKEY_GROUP_LEN) {
            GetDialogItem(theDialog, kCDKeyGroup2Item, &itemType, &itemHandle, &itemRect);
            GetDialogItemText(itemHandle, text);
            if (text[0] == 0) {
                text[0] = 1;
                text[1] = (unsigned char)key;
                SetDialogItemText(itemHandle, text);
                SelectDialogItemText(theDialog, kCDKeyGroup2Item, 1, 1);
                handled = true;
            }
            else {
                SysBeep(10);
                handled = true;
            }
        }
        else if (itemNo == kCDKeyGroup2Item && text[0] >= CDKEY_GROUP_LEN) {
            GetDialogItem(theDialog, kCDKeyGroup3Item, &itemType, &itemHandle, &itemRect);
            GetDialogItemText(itemHandle, text);
            if (text[0] == 0) {
                text[0] = 1;
                text[1] = (unsigned char)key;
                SetDialogItemText(itemHandle, text);
                SelectDialogItemText(theDialog, kCDKeyGroup3Item, 1, 1);
                handled = true;
            }
            else {
                SysBeep(10);
                handled = true;
            }
        }
        else if (itemNo == kCDKeyGroup3Item && text[0] >= CDKEY_GROUP_LEN) {
            GetDialogItem(theDialog, kCDKeyGroup4Item, &itemType, &itemHandle, &itemRect);
            GetDialogItemText(itemHandle, text);
            if (text[0] == 0) {
                text[0] = 1;
                text[1] = (unsigned char)key;
                SetDialogItemText(itemHandle, text);
                SelectDialogItemText(theDialog, kCDKeyGroup4Item, 1, 1);
                handled = true;
            }
            else {
                SysBeep(10);
                handled = true;
            }
        }
        else if (itemNo == kCDKeyGroup4Item && text[0] >= CDKEY_GROUP_LEN) {
            SysBeep(10);
            handled = true;
        }
    }
    else if (isprint((unsigned char)key)) {
        SysBeep(10);
        handled = true;
    }
    return handled;
}

// The dialog's filter: the shared modal filter first, then key-downs (not with Command) in the
// key groups go to HandleKeyFieldKeyDown and the name refuses unprintable characters and a 32nd
// character with a beep. Every call re-filters all five fields.
// 1.00 Mac: 1000bc34
pascal Boolean CDKeyDialogFilter(DialogPtr theDialog, EventRecord *theEvent, DialogItemIndex *itemHit) {
    Boolean handled = false;

    if (ModalEventFilter(theDialog, theEvent, itemHit))
        handled = true;
    else if ((theEvent->what == keyDown || theEvent->what == autoKey) && !(theEvent->modifiers & cmdKey)) {
        DialogPeek peek = (DialogPeek)theDialog;
        DialogItemIndex focus = (peek->editField < 0) ? -1 : peek->editField + 1;
        if (focus >= kCDKeyGroup1Item && focus <= kCDKeyGroup4Item)
            handled = HandleKeyFieldKeyDown(theDialog, focus, theEvent);
        else if (focus == kCDKeyNameItem) {
            DialogItemType itemType;
            Handle itemHandle;
            Rect itemRect;
            Str255 text;

            GetDialogItem(theDialog, kCDKeyNameItem, &itemType, &itemHandle, &itemRect);
            GetDialogItemText(itemHandle, text);
            char key = (char)(theEvent->message & charCodeMask);
            if (key != kBackspaceCharCode && !(key >= kLeftArrowCharCode && key <= kDownArrowCharCode) &&
                key != kEscapeCharCode && key != kTabCharCode && key != kEnterCharCode && key != kReturnCharCode) {
                if (text[0] >= CDKEY_NAME_MAX) {
                    theEvent->what = nullEvent;
                    handled = true;
                    SysBeep(15);
                }
                else if (key < ' ' || key >= kDeleteCharCode) {
                    theEvent->what = nullEvent;
                    handled = true;
                    SysBeep(15);
                }
            }
        }
    }
    FilterDialogFieldText(theDialog, kCDKeyGroup1Item, CDKEY_GROUP_LEN, kFieldPrintable);
    FilterDialogFieldText(theDialog, kCDKeyGroup2Item, CDKEY_GROUP_LEN, kFieldPrintable);
    FilterDialogFieldText(theDialog, kCDKeyGroup3Item, CDKEY_GROUP_LEN, kFieldPrintable);
    FilterDialogFieldText(theDialog, kCDKeyGroup4Item, CDKEY_GROUP_LEN, kFieldPrintable);
    FilterDialogFieldText(theDialog, kCDKeyNameItem, CDKEY_NAME_MAX, kFieldPrintable);
    return handled;
}

// Puts a saved text into an edit-text item and selects all of it.
// 1.00 Mac: 1000be1c
static void InitEditTextItem(DialogPtr theDialog, DialogItemIndex itemNo, ConstStr255Param text) {
    ControlHandle control;

    GetDialogItemAsControl(theDialog, itemNo, &control);
    SetEditTextControlText(control, text, true);
    SetEditTextSelection(control, 0, 0x7fff);
}

// DLOG 2100 until a valid name and key are confirmed (true; ownerName and cdKey hold them) or the
// dialog is cancelled or the installer quits (false). An invalid entry shows the check's alert
// and keeps the dialog open.
// Bug kept: the saved texts are read back with GetDialogItemString, which takes a Str255, into
// 16-byte buffers; the filter keeps the groups at 4 characters, so it does not overflow.
// 1.00 Mac: 1000be70
Boolean RunCDKeyDialog(char *ownerName, char *cdKey) {
    GrafPtr savedPort;
    ModalMenuState menus;
    DialogItemIndex itemHit;
    int titleIndex;
    int messageIndex;
    int messageArg;
    Str255 title;
    Str255 format;
    char message[256];
    Boolean result = false;
    Boolean balloonsOn = false;

    GetPort(&savedPort);
    DialogPtr dialog = GetNewDialog(kCDKeyDialogID, NULL, (WindowPtr)-1);
    SetCursor(&qd.arrow);
    SetDialogTracksCursor(dialog, true);
    SetDialogDefaultItem(dialog, kCDKeyOKItem);
    SetDialogCancelItem(dialog, kCDKeyCancelItem);
    InitEditTextItem(dialog, kCDKeyGroup1Item, g_CDKeyGroup1);
    InitEditTextItem(dialog, kCDKeyGroup2Item, g_CDKeyGroup2);
    InitEditTextItem(dialog, kCDKeyGroup3Item, g_CDKeyGroup3);
    InitEditTextItem(dialog, kCDKeyGroup4Item, g_CDKeyGroup4);
    InitEditTextItem(dialog, kCDKeyNameItem, g_CDKeyName);
    ShowWindow(dialog);
    SetPort(dialog);
    ModalFilterUPP filter = NewRoutineDescriptor((ProcPtr)(void (*)(void))CDKeyDialogFilter, uppModalFilterProcInfo,
                                                 kPowerPCISA);
    BeginModalMenus(dialog, &menus, false);

    Boolean done = false;
    do {
        RunMovableModalDialog(dialog, &menus, filter, &itemHit);
        // The cases are in the binary's block order: Help, OK, then Cancel and quit sharing one body.
        switch (itemHit) {
        case kCDKeyHelpItem:
            if (ToggleBalloonHelp())
                balloonsOn = true;
            break;
        case kCDKeyOKItem:
            GetNameAndKeyText(dialog, ownerName, cdKey);
            if (CheckNameAndCDKey(ownerName, cdKey, &titleIndex, &messageIndex, &messageArg)) {
                result = true;
                done = true;
            }
            else {
                GetIndString(title, kCDKeyStringsID, (SInt16)titleIndex);
                GetIndString(format, kCDKeyStringsID, (SInt16)messageIndex);
                p2cstr(format);
                sprintf(message, (char *)format, messageArg);
                c2pstr(message);
                ShowAlert(title, (StringPtr)message, kAlertNoteAlert, false);
            }
            break;
        case kCDKeyCancelItem:
        case kQuitItem:
            done = true;
            break;
        }
    } while (!done);

    if (balloonsOn)
        DisableBalloonHelp();
    if (result) {
        GetDialogItemString(dialog, kCDKeyNameItem, g_CDKeyName);
        GetDialogItemString(dialog, kCDKeyGroup1Item, g_CDKeyGroup1);
        GetDialogItemString(dialog, kCDKeyGroup2Item, g_CDKeyGroup2);
        GetDialogItemString(dialog, kCDKeyGroup3Item, g_CDKeyGroup3);
        GetDialogItemString(dialog, kCDKeyGroup4Item, g_CDKeyGroup4);
    }
    EndModalMenus(dialog, &menus);
    DisposeRoutineDescriptor(filter);
    DisposeDialog(dialog);
    SetPort(savedPort);
    return result;
}
