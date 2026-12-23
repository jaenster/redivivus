// Win32Posix: the iOS process entry and the few UIKit calls the layer makes (Win32PosixIos.h).
//
// UIKit owns main and the run loop: SDL_RunApp starts the application and calls the game's own
// main (Source/Game/Main.cpp, named D2_GameMain by cmake/ios-bundle.cmake) from its delegate.
// The game keeps its loop; SDL runs UIKit's from the event pump.
//
// Objective-C with ARC, UIKit only: no Win32 surface here.
#if !defined(_WIN32) && D2_BACKEND_POSIX && D2_OS_IOS

#define SDL_MAIN_HANDLED
#import <SDL3/SDL_main.h>
#import <UIKit/UIKit.h>
#include <stdlib.h>

#include "Source/StormMac/Win32Posix/Win32PosixIos.h"

int D2_GameMain(int argc, char** argv);

// SDL leaves the application running, with a black screen, when the main it calls returns. The
// game's return is the end of the program, as it is on a desktop.
static int SDLCALL RunGame(int argc, char** argv) {
    exit(D2_GameMain(argc, argv));
}

int main(int argc, char** argv) {
    return SDL_RunApp(argc, argv, RunGame, nullptr);
}

static UIBackgroundTaskIdentifier s_nTask = UIBackgroundTaskInvalid;

void Win32Posix_IosBeginBackgroundTask(void) {
    if (s_nTask != UIBackgroundTaskInvalid) {
        return;
    }
    s_nTask = [UIApplication.sharedApplication beginBackgroundTaskWithName:@"Save" expirationHandler:^{
        Win32Posix_IosEndBackgroundTask();
    }];
}

void Win32Posix_IosEndBackgroundTask(void) {
    if (s_nTask != UIBackgroundTaskInvalid) {
        [UIApplication.sharedApplication endBackgroundTask:s_nTask];
        s_nTask = UIBackgroundTaskInvalid;
    }
}

void Win32Posix_IosKeepOutOfBackup(const char* szPosixPath) {
    NSURL* pUrl = [NSURL fileURLWithPath:@(szPosixPath)];
    NSError* pError = nil;
    if (![pUrl setResourceValue:@YES forKey:NSURLIsExcludedFromBackupKey error:&pError]) {
        NSLog(@"Win32Posix: %s stays in the backup: %@", szPosixPath, pError.localizedDescription);
    }
}

#endif  // !defined(_WIN32) && D2_BACKEND_POSIX && D2_OS_IOS
