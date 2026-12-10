// prepatch.h (ours): the Prepatch stub v2.70 (Sep 9 2003) in front of the classic D2Patch_110..114d
// executables, and with PREPATCH_LOD in front of the LODPatch_110..114d ones (patchreg.cpp),
// C:\Src\Battle.net\Patcher\Prepatch\. The stub opens its own exe as an archive, runs
// prepatch.lst (extract BNUpdate.exe and Patch.txt, execute BNUpdate), writes the Patch registry key
// BNUpdate reads and starts the collected command lines. Four units in link order: main.cpp (ours),
// prepatch.cpp (attested, lines 277 and 511), patchreg.cpp (ours), resultdlg.cpp (ours); then the
// common units (common/common.h). Function names are ours.
//
// Include root: tools/Battle.net/Patcher.
#pragma once
#include <windows.h>
#include "compat/storm.h"
#include "common/common.h"
#include "common/stpl.h"

#define IDD_PREPATCH_FAILED     0x71

// One prepatch.lst command (.rdata 0x41c24c): Delete, Extract, Execute, Backup, MustExist.
struct PREPATCHCOMMAND {
    const char *name;
    BOOL (*proc)(char *args);
};

// One entry of the registry table (patchreg.cpp, .data 0x41f790, 8 entries). The value name is last:
// WritePatchRegistry walks the table by it and stops at a 0 name.
struct PATCHFILES {
    char regvalue[32];          // 0x000 value under the product key that holds the directory ("InstallPath")
    char files[256];            // 0x020 ';'-separated file names in that directory
    const char *valuename;      // 0x120 Patch\<valuename> ("SrcData", "DstData", "Launcher")
};
static_assert(sizeof(PATCHFILES) == 0x124, "PATCHFILES");

// ---------------------------------------------------------------------------------------------
// main.cpp (ours)
// ---------------------------------------------------------------------------------------------
// WinMain 0x401060 is the only entry; nothing else is called from another unit.

// ---------------------------------------------------------------------------------------------
// prepatch.cpp (attested, lines 277 and 511)
// ---------------------------------------------------------------------------------------------
extern HSARCHIVE g_archive;                                     // 2003 Prepatch: 0x423528
extern TSGrowableArray<char> g_commands;                        // 2003 Prepatch: 0x42352c
extern const char *g_targetDir;                                 // 2003 Prepatch: 0x42353c
BOOL RunPrepatchScripts(const char *archives, const char *targetdir); // 2003 Prepatch: 0x401d80

// ---------------------------------------------------------------------------------------------
// patchreg.cpp (ours)
// ---------------------------------------------------------------------------------------------
extern PATCHFILES g_patchFiles[8];                              // 2003 Prepatch: 0x41f790
const char *GetProductName();                                   // 2003 Prepatch: 0x4023d0
BOOL GetGameInstallPath(char *buffer, unsigned buffersize);     // 2003 Prepatch: 0x4023e0
BOOL WritePatchRegistry(const char *patches);                   // 2003 Prepatch: 0x402430

// ---------------------------------------------------------------------------------------------
// resultdlg.cpp (ours). LayoutResultDialog 0x402770 is the same code as BNUpdate result.cpp's.
// ---------------------------------------------------------------------------------------------
void ShowResultDialogEx(HWND owner, WORD templateid, const char *text); // 2003 Prepatch: 0x4026a0
