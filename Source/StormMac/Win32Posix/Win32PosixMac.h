// Win32Posix: what the Cocoa unit (MacMenu.mm) and the C++ units say to each other. Plain C
// types only: the Objective-C side reads no Win32 surface (its BOOL is not Windows'), and the
// C++ side reads no AppKit.
#pragma once

#if !defined(_WIN32) && D2_BACKEND_POSIX && D2_OS_MAC && !D2_OS_IOS

// The commands of the menu bar and of their Command-key shortcuts (UserMac.cpp runs them).
enum {
    kMacCommandQuit = 1,       // Cmd-Q: the main window is asked to close, as Alt-F4 does
    kMacCommandHide = 2,       // Cmd-H
    kMacCommandMinimise = 3,   // Cmd-M
    kMacCommandFullscreen = 4, // Cmd-F, Ctrl-Cmd-F: windowed and full screen in turn
    kMacCommandCmdAsCtrl = 5,  // Command acts as the game's Ctrl, or as itself
};

#ifdef __cplusplus
extern "C" {
#endif

// MacMenu.mm: the application menu (About, Command as Control, Hide, Quit) and the Window menu
// (Minimise, Full Screen) in place of SDL's own; called once SDL's video is up.
void Win32Posix_MacInstallMenus(void);
// The check mark of the menu items that show a setting.
void Win32Posix_MacShowSettings(int bCmdAsCtrl, int bFullscreen);
// Hides the application, as its menu's Hide does.
void Win32Posix_MacHideApp(void);
// For a scripted run: chooses the menu item with this title, as a click does; false when no
// item has it.
int Win32Posix_MacChooseMenuItem(const char* szTitle);
// For a scripted run: posts a key with its modifiers ("cmd+f", "ctrl+cmd+f", "cmd+q") to the
// application's own event queue, so it takes the path a key from the keyboard takes (SDL's key
// events and the menu bar's key equivalents both); false when the text names no key.
int Win32Posix_MacPostKey(const char* szSpec);

// UserMac.cpp: a menu item was chosen. Queued as an SDL event and run on the next pump.
void Win32Posix_MacMenuCommand(int nCommand);

#ifdef __cplusplus
}
#endif

#endif  // !defined(_WIN32) && D2_BACKEND_POSIX && D2_OS_MAC && !D2_OS_IOS
