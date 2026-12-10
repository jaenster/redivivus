// Ours, not original: the two calls WinMain makes into the gem crash logger.
//
// DIIUnin.exe links Blizzard's gem library (X:\dev\gem\source\Errlog.cpp, Imagesym.cpp,
// Version.cpp; 0x4041a0-0x405860 in the 1.00 build). It is library code and is not reconstructed.
// The 1.00 initialiser (0x4053d0, __stdcall, one argument, WinMain passes 0) reads the Storm
// registry values "Internal" and "GemUseImageHelp" into two flags; the shutdown (0x405430) frees
// the logger's state. Neither changes what the uninstaller does, so both are empty here. The names
// are ours: the library's own are not in the binary.
#pragma once

void __stdcall GemInitialize(int flags);
void GemShutdown();

// INSTALL.EXE 0x41acd0: sets gem's crash filter as the unhandled-exception filter of the calling
// thread. The crash logger is not carried, so this does nothing. The name is ours.
void GemInstallExceptionFilter();
