// StarInstallerPage.cpp: the installer's main window and its pages.
// 1.00 Mac 0x1000cfc4-0x1000e777, 22 functions. The file name is attested: the binary passes the
// string "StarInstallerPage.cpp" to SMemAlloc/SMemFree at lines 254, 260 (FontFileLoadCallback),
// 754 and 796 (PageLoadBackground), and the statements below sit on those lines.
//
// The window ('cwin' 3000) is 592x432. Its background is SetupDat\Images\Install.pcx from
// InstallerResources.mpq, a 600x440 picture whose 4-pixel border is cropped, kept in a GWorld with
// the picture's palette. Every redraw copies that background into a second (offscreen) GWorld,
// draws the page's text into it with the text engine (Font.cpp) and copies the result into the
// window with one CopyBits.
//
// A page is a 'STR#' resource named by a four-character code ('Main', 'Optn', 'Cont', 'ISel',
// 'Cash', 'Tech', 'Upgr': STR# 2000-2006); PageGoto finds it by name. Each string of the list is
// one item, plain text mixed with tags:
//   <POS x,y>   where the text that follows is drawn
//   <CLK page>  clicking goes to that page; the code 'Quit' ends the installer
//   <URL text>  clicking opens the URL through Internet Config
//   <APP path>  clicking launches that application
//   <INS n>     clicking runs install type n
//   <REQ n>     the item exists only if n shares a bit with the install state (kInstalled*)
//   <ESC>       the Escape key activates the item
//   <HOT>       the next character is the item's key (drawn in the hover colour)
//   <BIG> <MED> <SML>  font32, font16x, font16
//   <BLU> <YEL>        colour codes 2 and 3 (only while the item is not highlighted)
// A tag is recognised by the three characters after '<', read as one big-endian word (the code
// reads a 32-bit word at the '<' and masks off the first byte); the same holds for the <CLK> page
// code and for the page name PageGoto stores: this code relies on the PowerPC's byte order.
// Item text is drawn in colour code 3, 4 while the mouse is over a clickable item, 7 while the
// button is also down.
//
// Pascal strings are written as (ConstStr255Param)"\x0bName..." literals: a length byte escape,
// then the characters.
#include "StarInstaller.h"

#include <ctype.h>
#include <string.h>

static void PageGoto(OSType page);

// The item the mouse is over: -1 none, -2 right after a page change.
// 1.00 Mac: 1001af90
SInt32 g_HoverItem = -1;
// kInstalled*; <REQ n> is tested against it.
// 1.00 Mac: 1001af98
SInt32 g_InstallState;
// 1.00 Mac: 1001af9c
SInt32 g_PageItemCount;
// The current page's STR# id.
// 1.00 Mac: 1001afa0
SInt32 g_PageResID;
// 1.00 Mac: 1001afa4
Boolean g_MouseWasDown;
// Install.pcx's palette.
// 1.00 Mac: 1001afa8
CTabHandle g_BackgroundCTab;
// 1.00 Mac: 1001afac
GWorldPtr g_BackgroundGWorld;
// 1.00 Mac: 1001afb0
GWorldPtr g_OffscreenGWorld;
// 1.00 Mac: 1001afb4
WindowPtr g_InstallerWindow;
// 1.00 Mac: 1001d880
PageItem g_PageItems[kPageItemCount];
// <SML>
// 1.00 Mac: 100203f0
FontHeader *g_Font16;
// <MED>, the default
// 1.00 Mac: 100203f4
FontHeader *g_Font16x;
// <BIG>
// 1.00 Mac: 100203f8
FontHeader *g_Font32;













































































































































































// The text engine's file loader: reads the whole member of the open MPQs into an SMemAlloc block.
// A short read frees the block and fails with *size 0.
// 1.00 Mac: 1000cfc4
void *FontFileLoadCallback(const char *filename, UInt32 *size) {
    HSFILE file = NULL;
    if (!SFileOpenFile(filename, &file))
        return NULL;
    UInt32 fileSize = SFileGetFileSize(file, NULL);
    void *data = SMemAlloc(fileSize, __FILE__, __LINE__, 0);
    UInt32 bytesRead;
    if (!SFileReadFile(file, data, fileSize, &bytesRead, NULL)
        || bytesRead != fileSize) {

        fileSize = 0;
        SMemFree(data, __FILE__, __LINE__, 0);
        data = NULL;
    }
    SFileCloseFile(file);
    *size = fileSize;
    return data;
}

// Passes no file name or line, unlike every other SMemFree in the installer.
// 1.00 Mac: 1000d0c0
void FontFileFreeCallback(void *data) {
    SMemFree(data, NULL, 0, 0);
}

// 1.00 Mac: 1000d0f0
static void PageSetTextColor(UInt8 color) {
    TextSetColor(color);
}

// 0 = font16 (<SML>), 1 = font16x (<MED>), 2 = font32 (<BIG>).
// 1.00 Mac: 1000d110
static void PageSelectFont(SInt32 size) {
    switch (size) {
    case 0:
        TextSetFont(g_Font16);
        break;
    case 1:
        TextSetFont(g_Font16x);
        break;
    case 2:
        TextSetFont(g_Font32);
        break;
    }
}

// The width of the character at *text, which moves past it.
// 1.00 Mac: 1000d178
static UInt32 PageCharAdvance(const char **text) {
    UInt32 width = TextGetCharWidth(**text);
    (*text)++;
    return width;
}

// 1.00 Mac: 1000d1b8
static UInt8 PageGetFontHeight(void) {
    return g_TextFontHeight;
}

// Draws the character at *text at (*x, *y) and moves both on.
// 1.00 Mac: 1000d1c4
static void PageDrawChar(const char **text, SInt32 *x, SInt32 *y) {
    char single[2] = { 0, 0 };
    single[0] = **text;
    TextDrawInRect(*x, *y, single);
    *x += PageCharAdvance(text);
}

// The GWorld's pixels, bytes per row, width and height; any out-parameter may be NULL.
// 1.00 Mac: 1000d230
static Ptr GetGWorldBits(GWorldPtr world, SInt32 *rowBytes, SInt32 *width, SInt32 *height) {
    PixMapHandle pixMap = GetGWorldPixMap(world);
    Ptr bits = GetPixBaseAddr(pixMap);
    if (rowBytes != NULL)
        *rowBytes = (**pixMap).rowBytes & 0x3fff;
    if (width != NULL)
        *width = (**pixMap).bounds.right - (**pixMap).bounds.left;
    if (height != NULL)
        *height = (**pixMap).bounds.bottom - (**pixMap).bounds.top;
    return bits;
}

// Reads the decimal digits at *text, which moves past them. No sign, no overflow check.
// 1.00 Mac: 1000d2dc
static SInt32 ParseDecimal(const char **text) {
    SInt32 value = 0;
    while (isdigit((UInt8)**text))
        value = value * 10 + *(*text)++ - '0';
    return value;
}

// Does what clicking item index does: <CLK>, else <URL>, else <APP>, else <INS>.
// 1.00 Mac: 1000d324
static void PageActivateButton(SInt32 index) {
    if (index < 0 || index >= g_PageItemCount)
        return;
    PageItem *item = &g_PageItems[index];
    if (item->disabled || !item->clickable)
        return;
    if (item->clickPage != 0) {
        PlaySound("SetupDat\\Audio\\ClickItem.wav");
        PageGoto(item->clickPage);
    }
    else if (item->url[0] != 0) {
        PlaySound("SetupDat\\Audio\\ClickBattleNet.wav");
        LaunchURLWithInternetConfig(g_PageItems[index].url, strlen(g_PageItems[index].url), NULL, NULL);
    }
    else if (item->appPath[0] != 0)
        LaunchApplicationByName(g_PageItems[index].appPath);
    else if (item->installType != 0)
        RunInstall(item->installType);
}

// The enabled item whose rect holds where (local coordinates), or -1. Also -1 while the
// installer window is not in front or the installer is not the front process.
// 1.00 Mac: 1000d420
static SInt32 PageHitTestButton(Point where) {
    if (FrontWindow() != g_InstallerWindow)
        return -1;
    ProcessSerialNumber current = { 0, kCurrentProcess };
    ProcessSerialNumber front;
    GetFrontProcess(&front);
    Boolean same = false;
    SameProcess(&current, &front, &same);
    if (!same)
        return -1;
    PageItem *item = g_PageItems;
    for (SInt32 index = 0; index < g_PageItemCount; index++, item++) {
        if (!item->disabled && PtInRect(where, &item->bounds))
            return index;
    }
    return -1;
}

// Parses STR# resID into g_PageItems. Each item's hit rect starts as {432, 592, 0, 0} and grows
// to take in every <POS> point and the text measured from it.
// Bug kept: <SML> selects font16x here (PageDraw draws it with font16), so small text gets a hit
// rect measured with the medium font.
// Bug kept: text before the first <POS> of an item is measured from the previous item's last
// position (x and y are not reset per item; for the first item they are not initialised at all).
// 1.00 Mac: 1000d50c
static void PageLoad(SInt16 resID) {
    PageItem *item = g_PageItems;
    Boolean hotKeyNext = false;
    SInt32 x = 0;                                           // unsure: never set before the first <POS> in the original
    SInt32 y = 0;
    SInt32 lineBottom;
    Str255 text;
    char *start;
    const char *end;
    const char *cursor;
    SInt32 index;

    g_PageResID = resID;
    memset(g_PageItems, 0, sizeof(g_PageItems));
    start = (char *)&text[1];
    for (index = 0;; index++, item++) {
        GetIndString(text, (SInt16)g_PageResID, (SInt16)(index + 1));
        if (text[0] == 0)
            break;
        PageSelectFont(1);
        cursor = start;
        item->bounds.left = 0x250;
        end = cursor + text[0];
        item->bounds.top = 0x1b0;
        while (cursor < end) {
            if (*cursor == '<') {
                UInt32 tag = *(const UInt32 *)cursor & 0x00ffffff;
                cursor += 4;
                switch (tag) {
                case 0x524551: {                            // 'REQ'
                    cursor++;
                    SInt32 required = ParseDecimal(&cursor);
                    item->disabled |= (g_InstallState & required) != 0 ? 0 : 1;
                    break;
                }
                case 0x484f54:                              // 'HOT'
                    hotKeyNext = true;
                    break;
                case 0x455343:                              // 'ESC'
                    item->escapeItem = 1;
                    break;
                case 0x504f53:                              // 'POS'
                    cursor++;
                    x = ParseDecimal(&cursor);
                    item->bounds.left = (SInt16)(x < item->bounds.left ? x : item->bounds.left);
                    item->bounds.right = (SInt16)(x > item->bounds.right ? x : item->bounds.right);
                    cursor++;
                    y = ParseDecimal(&cursor);
                    item->bounds.top = (SInt16)(y < item->bounds.top ? y : item->bounds.top);
                    lineBottom = y + PageGetFontHeight();
                    item->bounds.bottom = (SInt16)(lineBottom > item->bounds.bottom ? lineBottom : item->bounds.bottom);
                    break;
                case 0x494e53:                              // 'INS'
                    item->clickable = 1;
                    cursor++;
                    item->installType = ParseDecimal(&cursor);
                    break;
                case 0x424947:                              // 'BIG'
                    PageSelectFont(2);
                    break;
                case 0x4d4544:                              // 'MED'
                    PageSelectFont(1);
                    break;
                case 0x534d4c:                              // 'SML'
                    PageSelectFont(1);
                    break;
                case 0x434c4b:                              // 'CLK'
                    item->clickable = 1;
                    cursor++;
                    item->clickPage = *(const OSType *)cursor;
                    break;
                case 0x55524c: {                            // 'URL'
                    item->clickable = 1;
                    SInt32 length = 0;
                    cursor++;
                    while (cursor < end && *cursor != '>')
                        item->url[length++] = *cursor++;
                    break;
                }
                case 0x415050: {                            // 'APP'
                    item->clickable = 1;
                    SInt32 length = 0;
                    cursor++;
                    while (cursor < end && *cursor != '>')
                        item->appPath[length++] = *cursor++;
                    break;
                }
                }
                while (cursor < end && *cursor != '>')
                    cursor++;
                cursor++;
            }
            else {
                if (hotKeyNext) {
                    hotKeyNext = false;
                    item->hotKey = (char)toupper(*cursor);
                }
                x += PageCharAdvance(&cursor);
                item->bounds.right = (SInt16)(x > item->bounds.right ? x : item->bounds.right);
                lineBottom = y + PageGetFontHeight();
                item->bounds.bottom = (SInt16)(lineBottom > item->bounds.bottom ? lineBottom : item->bounds.bottom);
            }
        }
    }
    g_PageItemCount = index;
}

// Redraws the window: the background, then every enabled item's text, composed offscreen.
// 1.00 Mac: 1000d978
static void PageDraw(void) {
    Boolean hotKeyNext = false;
    CGrafPtr savedPort;
    GDHandle savedDevice;
    SInt32 rowBytes;
    SInt32 width;
    SInt32 height;
    Str255 text;
    const char *cursor;
    const char *end;
    PageItem *item;
    SInt32 index;

    GetGWorld(&savedPort, &savedDevice);
    SetGWorld(g_OffscreenGWorld, NULL);
    CopyBits(&((GrafPtr)g_BackgroundGWorld)->portBits, &((GrafPtr)g_OffscreenGWorld)->portBits,
             &g_BackgroundGWorld->portRect, &g_OffscreenGWorld->portRect, srcCopy, NULL);
    Ptr bits = GetGWorldBits(g_OffscreenGWorld, &rowBytes, &width, &height);
    TextSetSurface((UInt8 *)bits, (SInt16)rowBytes, (SInt16)height);
    for (index = 0, item = g_PageItems; index < g_PageItemCount; index++, item++) {
        Boolean highlighted = false;
        SInt32 x = 0;
        SInt32 y = 0;
        if (item->disabled)
            continue;
        GetIndString(text, (SInt16)g_PageResID, (SInt16)(index + 1));
        cursor = (const char *)&text[1];
        end = cursor + text[0];
        if (item->clickable && index == g_HoverItem)
            highlighted = true;
        UInt8 color = highlighted ? (g_MouseWasDown ? 7 : 4) : 3;
        PageSelectFont(1);
        PageSetTextColor(color);
        while (cursor < end) {
            if (*cursor == '<') {
                UInt32 tag = *(const UInt32 *)cursor & 0x00ffffff;
                cursor += 4;
                switch (tag) {
                case 0x504f53:                              // 'POS'
                    cursor++;
                    x = ParseDecimal(&cursor);
                    cursor++;
                    y = ParseDecimal(&cursor);
                    break;
                case 0x424947:                              // 'BIG'
                    PageSelectFont(2);
                    PageSetTextColor(color);
                    break;
                case 0x4d4544:                              // 'MED'
                    PageSelectFont(1);
                    PageSetTextColor(color);
                    break;
                case 0x534d4c:                              // 'SML'
                    PageSelectFont(0);
                    PageSetTextColor(color);
                    break;
                case 0x59454c:                              // 'YEL'
                    if (!highlighted) {
                        color = 3;
                        PageSetTextColor(3);
                    }
                    break;
                case 0x424c55:                              // 'BLU'
                    if (!highlighted) {
                        color = 2;
                        PageSetTextColor(2);
                    }
                    break;
                case 0x484f54:                              // 'HOT'
                    hotKeyNext = true;
                    break;
                }
                while (cursor < end && *cursor != '>')
                    cursor++;
                cursor++;
            }
            else if (!hotKeyNext)
                PageDrawChar(&cursor, &x, &y);
            else {
                PageSetTextColor(4);
                PageDrawChar(&cursor, &x, &y);
                PageSetTextColor(color);
                hotKeyNext = false;
            }
        }
    }
    SetGWorld(savedPort, savedDevice);
    SetPort(g_InstallerWindow);
    ForeColor(blackColor);
    BackColor(whiteColor);
    CopyBits(&((GrafPtr)g_OffscreenGWorld)->portBits, &g_InstallerWindow->portBits,
             &g_OffscreenGWorld->portRect, &g_InstallerWindow->portRect, srcCopy, NULL);
}



























































































































































// Loads Install.pcx into g_BackgroundGWorld (592x432, 8 bits, the picture's own colour table).
// 1.00 Mac: 1000dd00
static void PageLoadBackground(void) {
    UInt8 palette[256 * 4];
    UInt32 width = 600;
    UInt32 height = 440;
    UInt32 depth = 8;
    UInt8 *pixels = (UInt8 *)SMemAlloc(width * height, __FILE__, __LINE__, 0);
    SBmpLoadImage("SetupDat\\Images\\Install.pcx", palette, pixels, width * height, &width, &height, &depth);

    g_BackgroundCTab = (CTabHandle)NewHandleClear(0x808);
    HLock((Handle)g_BackgroundCTab);
    (**g_BackgroundCTab).ctSeed = GetCTSeed();
    (**g_BackgroundCTab).ctFlags = (SInt16)0xc000;
    (**g_BackgroundCTab).ctSize = 0xff;
    for (SInt32 i = 0; i < 256; i++) {
        (**g_BackgroundCTab).ctTable[i].value = (SInt16)i;
        (**g_BackgroundCTab).ctTable[i].rgb.red = (UInt16)(palette[i * 4 + 0] * 0x101);
        (**g_BackgroundCTab).ctTable[i].rgb.green = (UInt16)(palette[i * 4 + 1] * 0x101);
        (**g_BackgroundCTab).ctTable[i].rgb.blue = (UInt16)(palette[i * 4 + 2] * 0x101);
    }

    Rect bounds = { 0, 0, 432, 592 };
    NewGWorld(&g_BackgroundGWorld, (SInt16)depth, &bounds, g_BackgroundCTab, NULL, 0);

    PixMapHandle pixMap = GetGWorldPixMap(g_BackgroundGWorld);
    LockPixels(pixMap);
    Ptr dst = GetPixBaseAddr(pixMap);
    SInt32 rowBytes = (**pixMap).rowBytes & 0x3fff;

    // The picture is 600x440: skip its 4-pixel border.
    for (SInt32 row = 0; row < 432; row++)
        CopyMemory(dst + row * rowBytes, pixels + width * (row + 4) + 4, 592);
















    SMemFree(pixels, __FILE__, __LINE__, 0);
}

// Sets g_InstallState from the component folders that exist in the install folder's
// "Diablo II Files" folder, then shows the 'Main' page. No saved install location: state 0.
// 1.00 Mac: 1000e128
void PageDetectInstallState(void) {
    Str32 folders[5] = {
        "\x13" "Diablo II Game Data",
        "\x10" "Diablo II Sounds",
        "\x10" "Diablo II Speech",
        "\x12" "Diablo II Graphics",
        "\x10" "Diablo II Movies"
    };
    FSSpec installFolder;
    Str255 path;
    FSSpec spec;
    UInt32 found = 0;

    g_InstallState = kInstalledNone;
    if (LoadInstallLocation(&installFolder) == noErr) {
        ConstStr255Param colon = (ConstStr255Param)"\x01:";
        ConstStr255Param filesFolder = (ConstStr255Param)"\x11:Diablo II Files:";
        for (UInt32 i = 0; i < 5; i++) {
            UInt8 length;
            BlockMoveData(colon, path, colon[0] + 1);
            length = installFolder.name[0];
            BlockMoveData(&installFolder.name[1], &path[path[0] + 1], length);
            path[0] += length;
            length = filesFolder[0];
            BlockMoveData(&filesFolder[1], &path[path[0] + 1], length);
            path[0] += length;
            length = folders[i][0];
            BlockMoveData(&folders[i][1], &path[path[0] + 1], length);
            path[0] += length;
            if (FSMakeFSSpec(installFolder.vRefNum, installFolder.parID, path, &spec) == noErr)
                found |= 1 << i;
        }
        switch (found) {
        case 0x07:
            g_InstallState = kInstalledBase;
            break;
        case 0x0f:
            g_InstallState = kInstalledGraphics;
            break;
        case 0x1f:
            g_InstallState = kInstalledMovies;
            break;
        default:
            g_InstallState = kInstalledNone;
            break;
        }
    }
    PageGoto(0x4d61696e);                                   // 'Main'
}

// Shows the page whose STR# is named page; 'Quit' sets g_Quit instead.
// 1.00 Mac: 1000e2ec
static void PageGoto(OSType page) {
    unsigned char name[5] = { 4, 0, 0, 0, 0 };
    SInt16 id;
    ResType type;
    Str255 resName;

    g_HoverItem = -2;
    if (page == 0x51756974) {                               // 'Quit'
        g_Quit = true;
        return;
    }
    *(OSType *)&name[1] = page;
    Handle strings = GetNamedResource(0x53545223, name);    // 'STR#'
    if (strings == NULL || ResError() != noErr)
        return;
    GetResInfo(strings, &id, &type, resName);
    ReleaseResource(strings);
    PageLoad(id);
}

// Loads the fonts, sets up the text colour tables (code 2..7 = palette 0x0a.. upward, eight
// entries each), opens the window, loads the background and shows the first page.
// 1.00 Mac: 1000e3ac
void InstallerWindowCreate(void) {
    g_Font32 = FontLoad("SetupDat\\Font\\font32.fnt", FontFileLoadCallback);
    g_Font16x = FontLoad("SetupDat\\Font\\font16x.fnt", FontFileLoadCallback);
    g_Font16 = FontLoad("SetupDat\\Font\\font16.fnt", FontFileLoadCallback);
    // unsure: one loop over the 48 bytes or two nested loops; the code is unrolled by 8.
    for (SInt32 i = 0; i < 6 * 8; i++)
        g_TextColorTables[i / 8][i % 8] = (UInt8)(i + 0x0a);
    g_InstallerWindow = GetNewCWindow(3000, NULL, (WindowPtr)-1);
    ShowWindow(g_InstallerWindow);
    PageLoadBackground();
    NewGWorld(&g_OffscreenGWorld, 8, &g_BackgroundGWorld->portRect, g_BackgroundCTab, NULL, 0);
    LockPixels(GetGWorldPixMap(g_OffscreenGWorld));
    PageDetectInstallState();
}

// 1.00 Mac: 1000e4dc
void InstallerWindowClick(Point where) {
    SetPort(g_InstallerWindow);
    GlobalToLocal(&where);
    PageActivateButton(PageHitTestButton(where));
}

// The item whose <HOT> key is key (case-insensitive), or with Escape the first <ESC> item.
// 1.00 Mac: 1000e520
void InstallerWindowKey(char key) {
    char upper = (char)toupper(key);
    PageItem *item = g_PageItems;
    for (SInt32 index = 0; index < g_PageItemCount; index++, item++) {
        if (upper == item->hotKey) {
            PageActivateButton(index);
            return;
        }
        if (upper == 0x1b && item->escapeItem) {
            PageActivateButton(index);
            return;
        }
    }
}

// 1.00 Mac: 1000e5b8
void InstallerWindowUpdate(const EventRecord *event) {
    Point mouse;

    if (event != NULL && event->what == updateEvt) {
        if (event->message != (UInt32)(uintptr_t)g_InstallerWindow)
            return;
        BeginUpdate(g_InstallerWindow);
        EndUpdate(g_InstallerWindow);
    }
    SetPort(g_InstallerWindow);
    GetMouse(&mouse);
    g_HoverItem = PageHitTestButton(mouse);
    PageDraw();
}

// Tracks the mouse: plays HoverItem.wav on entering a clickable item, redraws when the item under
// the mouse or the button state changes.
// 1.00 Mac: 1000e638
void InstallerWindowIdle(void) {
    Point mouse;

    SetPort(g_InstallerWindow);
    GetMouse(&mouse);
    Boolean down = Button();
    SInt32 hit = PageHitTestButton(mouse);
    if (hit != g_HoverItem && hit >= 0 && g_PageItems[hit].clickable)
        PlaySound("SetupDat\\Audio\\HoverItem.wav");
    if (hit != g_HoverItem || down != g_MouseWasDown) {
        g_HoverItem = hit;
        g_MouseWasDown = down;
        PageDraw();
    }
}

// 1.00 Mac: 1000e6f0
void InstallerWindowDestroy(void) {
    DisposeWindow(g_InstallerWindow);
    DisposeGWorld(g_OffscreenGWorld);
    DisposeGWorld(g_BackgroundGWorld);
    DisposeHandle((Handle)g_BackgroundCTab);
    FontFree(g_Font32, FontFileFreeCallback);
    FontFree(g_Font16x, FontFileFreeCallback);
    FontFree(g_Font16, FontFileFreeCallback);
}
