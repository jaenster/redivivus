// Win32Posix: the macOS menu bar of the game (Win32Mac: the MENU resource the Carbon build
// installs through Win32_Menus.cpp).
//
// SDL puts up its own menus when the application has none; they are replaced here by the
// game's: the application menu (About, Command Key as Control, Hide, Quit) and the Window menu
// (Minimize, Full Screen). A chosen item becomes a command for UserMac.cpp, queued as an SDL
// event and run on the game's thread at its next pump.
//
// A key equivalent (Cmd-Q, Cmd-H, Cmd-M, Cmd-F, Ctrl-Cmd-F) reaches the game's key handling
// too: SDL reads every key event from the queue before AppKit offers it to the menu bar.
// UserMac.cpp runs the command from the key and keeps the key from the game, so the item does
// nothing when the event that chose it is that key; a click on the item runs it.
//
// Objective-C with ARC, AppKit only: no Win32 surface here (Win32PosixMac.h is plain C).
#if !defined(_WIN32) && D2_BACKEND_POSIX && D2_OS_MAC && !D2_OS_IOS

#import <AppKit/AppKit.h>

#include <stdio.h>
#include <string.h>

#include "Source/StormMac/Win32Posix/Win32PosixMac.h"

static bool s_bChoosing;  // a scripted choice of an item: run it whatever the current event is

@interface Win32PosixMenuTarget : NSObject
- (void)chooseCommand:(NSMenuItem*)pItem;
- (void)about:(NSMenuItem*)pItem;
@end

@implementation Win32PosixMenuTarget
- (void)chooseCommand:(NSMenuItem*)pItem {
    NSEvent* pEvent = [NSApp currentEvent];
    if (!s_bChoosing && pEvent && pEvent.type == NSEventTypeKeyDown) {
        return;  // the key's own handling runs it (UserMac.cpp)
    }
    Win32Posix_MacMenuCommand((int)pItem.tag);
}

- (void)about:(NSMenuItem*)pItem {
    (void)pItem;
    [NSApp activateIgnoringOtherApps:YES];
    [NSApp orderFrontStandardAboutPanel:nil];
}
@end

static Win32PosixMenuTarget* s_pTarget;
static NSMenuItem* s_pCmdAsCtrlItem;
static NSMenuItem* s_pFullscreenItem;
static NSMenuItem* s_pFullscreenAltItem;

static NSString* AppName() {
    NSString* pName = [[NSBundle mainBundle] objectForInfoDictionaryKey:@"CFBundleName"];
    if (![pName isKindOfClass:[NSString class]] || pName.length == 0) {
        pName = [[NSProcessInfo processInfo] processName];
    }
    return pName;
}

static NSMenuItem* AddCommand(NSMenu* pMenu, NSString* pTitle, int nCommand, NSString* pKey,
                              NSEventModifierFlags nModifiers) {
    NSMenuItem* pItem = [pMenu addItemWithTitle:pTitle action:@selector(chooseCommand:) keyEquivalent:pKey];
    pItem.target = s_pTarget;
    pItem.tag = nCommand;
    pItem.keyEquivalentModifierMask = nModifiers;
    return pItem;
}

void Win32Posix_MacInstallMenus(void) {
    if (!NSApp || s_pTarget) {
        return;
    }
    s_pTarget = [[Win32PosixMenuTarget alloc] init];
    NSString* pName = AppName();
    NSMenu* pMainMenu = [[NSMenu alloc] initWithTitle:@""];

    NSMenu* pAppMenu = [[NSMenu alloc] initWithTitle:pName];
    NSMenuItem* pAbout = [pAppMenu addItemWithTitle:[@"About " stringByAppendingString:pName]
                                             action:@selector(about:)
                                      keyEquivalent:@""];
    pAbout.target = s_pTarget;
    [pAppMenu addItem:[NSMenuItem separatorItem]];
    s_pCmdAsCtrlItem = AddCommand(pAppMenu, @"Command Key as Control", kMacCommandCmdAsCtrl, @"", 0);
    [pAppMenu addItem:[NSMenuItem separatorItem]];
    AddCommand(pAppMenu, [@"Hide " stringByAppendingString:pName], kMacCommandHide, @"h",
               NSEventModifierFlagCommand);
    [pAppMenu addItem:[NSMenuItem separatorItem]];
    AddCommand(pAppMenu, [@"Quit " stringByAppendingString:pName], kMacCommandQuit, @"q",
               NSEventModifierFlagCommand);
    NSMenuItem* pAppItem = [[NSMenuItem alloc] initWithTitle:@"" action:nil keyEquivalent:@""];
    pAppItem.submenu = pAppMenu;
    [pMainMenu addItem:pAppItem];

    NSMenu* pWindowMenu = [[NSMenu alloc] initWithTitle:@"Window"];
    AddCommand(pWindowMenu, @"Minimize", kMacCommandMinimise, @"m", NSEventModifierFlagCommand);
    s_pFullscreenItem = AddCommand(pWindowMenu, @"Enter Full Screen", kMacCommandFullscreen, @"f",
                                   NSEventModifierFlagCommand);
    // Shown in its place while Control is held: the system's own shortcut for full screen.
    s_pFullscreenAltItem = AddCommand(pWindowMenu, @"Enter Full Screen", kMacCommandFullscreen, @"f",
                                      NSEventModifierFlagControl | NSEventModifierFlagCommand);
    s_pFullscreenAltItem.alternate = YES;
    NSMenuItem* pWindowItem = [[NSMenuItem alloc] initWithTitle:@"Window" action:nil keyEquivalent:@""];
    pWindowItem.submenu = pWindowMenu;
    [pMainMenu addItem:pWindowItem];

    NSApp.mainMenu = pMainMenu;
    NSApp.windowsMenu = pWindowMenu;
}

void Win32Posix_MacShowSettings(int bCmdAsCtrl, int bFullscreen) {
    s_pCmdAsCtrlItem.state = bCmdAsCtrl ? NSControlStateValueOn : NSControlStateValueOff;
    NSString* pTitle = bFullscreen ? @"Exit Full Screen" : @"Enter Full Screen";
    s_pFullscreenItem.title = pTitle;
    s_pFullscreenAltItem.title = pTitle;
}

void Win32Posix_MacHideApp(void) {
    [NSApp hide:nil];
}

static NSMenuItem* FindItem(NSMenu* pMenu, NSString* pTitle) {
    for (NSMenuItem* pItem in pMenu.itemArray) {
        if ([pItem.title isEqualToString:pTitle] && !pItem.isAlternate) {
            return pItem;
        }
        if (pItem.submenu) {
            NSMenuItem* pFound = FindItem(pItem.submenu, pTitle);
            if (pFound) {
                return pFound;
            }
        }
    }
    return nil;
}

int Win32Posix_MacChooseMenuItem(const char* szTitle) {
    NSMenuItem* pItem = FindItem(NSApp.mainMenu, [NSString stringWithUTF8String:szTitle]);
    if (!pItem || !pItem.menu) {
        return 0;
    }
    s_bChoosing = true;
    [pItem.menu performActionForItemAtIndex:[pItem.menu indexOfItem:pItem]];
    s_bChoosing = false;
    return 1;
}

// macOS virtual key codes (Events.h, kVK_ANSI_*) of the letters.
static const unsigned short s_anLetterKeyCodes[26] = {
    0, 11, 8, 2, 14, 3, 5, 4, 34, 38, 40, 37, 46, 45, 31, 35, 12, 15, 1, 17, 32, 9, 13, 7, 16, 6,
};

struct MacModifier {
    const char* szName;
    unsigned short nKeyCode;
    NSEventModifierFlags nFlags;  // the device-independent flag and the left key's own bit
};

static const MacModifier s_aModifiers[] = {
    {"ctrl", 59, NSEventModifierFlagControl | 0x01},
    {"shift", 56, NSEventModifierFlagShift | 0x02},
    {"cmd", 55, NSEventModifierFlagCommand | 0x08},
    {"opt", 58, NSEventModifierFlagOption | 0x20},
};

static void PostKeyEvent(NSEventType nType, NSEventModifierFlags nFlags, NSString* pChars, unsigned short nKeyCode) {
    NSWindow* pWindow = NSApp.keyWindow ?: NSApp.mainWindow ?: NSApp.orderedWindows.firstObject;
    NSEvent* pEvent = [NSEvent keyEventWithType:nType
                                       location:NSZeroPoint
                                  modifierFlags:nFlags
                                      timestamp:[[NSProcessInfo processInfo] systemUptime]
                                   windowNumber:pWindow ? pWindow.windowNumber : 0
                                        context:nil
                                     characters:pChars
                    charactersIgnoringModifiers:pChars
                                      isARepeat:NO
                                        keyCode:nKeyCode];
    if (pEvent) {
        [NSApp postEvent:pEvent atStart:NO];
    }
}

int Win32Posix_MacPostKey(const char* szSpec) {
    const MacModifier* apHeld[4];
    int nHeld = 0;
    NSEventModifierFlags nFlags = 0;
    char cLetter = 0;
    char szCopy[64];
    strlcpy(szCopy, szSpec, sizeof(szCopy));
    for (char* szPart = strtok(szCopy, "+"); szPart; szPart = strtok(nullptr, "+")) {
        const MacModifier* pModifier = nullptr;
        for (const MacModifier& tModifier : s_aModifiers) {
            if (strcasecmp(szPart, tModifier.szName) == 0) {
                pModifier = &tModifier;
            }
        }
        if (pModifier && nHeld < 4) {
            apHeld[nHeld++] = pModifier;
        } else if (strlen(szPart) == 1 && ((szPart[0] | 0x20) >= 'a' && (szPart[0] | 0x20) <= 'z')) {
            cLetter = (char)(szPart[0] | 0x20);
        } else {
            return 0;
        }
    }
    if (!cLetter) {
        return 0;
    }
    for (int i = 0; i < nHeld; i++) {
        nFlags |= apHeld[i]->nFlags;
        PostKeyEvent(NSEventTypeFlagsChanged, nFlags, @"", apHeld[i]->nKeyCode);
    }
    NSString* pChars = [NSString stringWithFormat:@"%c", cLetter];
    unsigned short nKeyCode = s_anLetterKeyCodes[cLetter - 'a'];
    PostKeyEvent(NSEventTypeKeyDown, nFlags, pChars, nKeyCode);
    PostKeyEvent(NSEventTypeKeyUp, nFlags, pChars, nKeyCode);
    for (int i = nHeld - 1; i >= 0; i--) {
        nFlags &= ~apHeld[i]->nFlags;
        PostKeyEvent(NSEventTypeFlagsChanged, nFlags, @"", apHeld[i]->nKeyCode);
    }
    // An application in the background has no key window: AppKit gives its keys to no one.
    fprintf(stderr, "Win32Posix: script: %s posted, the application is %s\n", szSpec,
            NSApp.isActive ? "active" : "in the background");
    return 1;
}

#endif  // !defined(_WIN32) && D2_BACKEND_POSIX && D2_OS_MAC && !D2_OS_IOS
