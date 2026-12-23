// Win32Posix: what the UIKit unit (IosMain.mm) gives the C++ units, as Win32PosixMac.h is for the
// AppKit one. Plain C types only: the Objective-C side reads no Win32 surface.
#pragma once

#if !defined(_WIN32) && D2_BACKEND_POSIX && D2_OS_IOS

#ifdef __cplusplus
extern "C" {
#endif

// Asks iOS for the seconds a save takes after the application left the screen, and gives them
// back. Beginning twice or ending with none begun does nothing.
void Win32Posix_IosBeginBackgroundTask(void);
void Win32Posix_IosEndBackgroundTask(void);
// Keeps a file out of the device's iCloud and computer backups: the MPQs are the player's own
// copy of two gigabytes that never change. The saves stay in.
void Win32Posix_IosKeepOutOfBackup(const char* szPosixPath);

#ifdef __cplusplus
}
#endif

#endif  // !defined(_WIN32) && D2_BACKEND_POSIX && D2_OS_IOS
