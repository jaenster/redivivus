// main.cpp (ours): WinMain and the command line. 2003 BNUpdate 0x4059d0-0x405ba0, between launch.cpp
// and mainwnd.cpp; its strings (" -", "DstData", "SrcData", "-l", "-q") follow launch.cpp's. Nothing
// in the binary names the unit.
//
// The Prepatch starts BNUpdate without arguments and leaves everything in the registry
// (Software\Battle.net\Patch); the switches are for running it by hand:
//
//   -q          quiet: no windows or dialogs, errors only logged, no log file written
//   -l          the archives it writes keep their "(listfile)" (MPQ create flag 0x80)
//   -p<list>    saved as Patch\Patches before the run (a multi-string of one entry)
//   -s<list>    saved as Patch\SrcData
//   -d<path>    saved as Patch\DstData
//   -r<path>    saved as Patch\Launcher
//
// -q and -l are found anywhere in the command line, in any case. -p -s -d -r match "-x" at the start
// or " -x" anywhere (this case only); the value runs to the next " -" and loses trailing blanks.
#include <ctype.h>
#include "bnupdate/bnupdate.h"
#include <commctrl.h>

// s_inf (common.h): 2003 BNUpdate: 0x405b80 (initialiser), 0x430de8

BOOL g_quiet;                                                   // 2003 BNUpdate: 0x430dec
DWORD g_archiveFlags;                                           // 2003 BNUpdate: 0x430df0

// 2003 BNUpdate: 0x4059d0
BOOL IsQuiet() {
    return g_quiet;
}

// Saves the value of switch `option` under Patch\`valuename` as a multi-string, when the switch is
// on the command line.
// 2003 BNUpdate: 0x4059e0
static void SaveArgument(const char *cmdline, char option, const char *valuename) {
    char pattern[4] = " -?";
    char buffer[MAX_PATH];
    const char *value;

    if (cmdline[0] == '-' && cmdline[1] == option)
        value = cmdline + 2;
    else {
        pattern[2] = option;
        value = SStrStr(cmdline, pattern);
        if (!value)
            return;
        value += 3;
    }
    if (!value)
        return;
    // Bug kept: the copy is not bounded by the buffer, so a value of MAX_PATH characters or more
    // overruns the stack.
    SStrCopy(buffer, value, 0x7fffffff);
    char *next = (char *)SStrStr(buffer, " -");
    if (next)
        *next = 0;
    // Bug kept: no lower bound - an empty value tests the byte before the buffer.
    char *end = buffer + SStrLen(buffer);
    while (isspace(end[-1]))
        --end;
    end[0] = 0;
    end[1] = 0;
    // Straight to Storm, not through registry.cpp's RegSaveData: a failure is not logged.
    SRegSaveData("Patch", valuename, PATCH_REGFLAGS_MULTISZ, buffer, SStrLen(buffer) + 2);
}

// One instance only: a second one brings the first one's window to the front and exits. Always
// returns 0.
// 2003 BNUpdate: 0x405ac0
int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR cmdline, int) {
    InitCommonControls();
    SetErrorMode(SEM_FAILCRITICALERRORS);
    SFileSetIoErrorMode(0, NULL);
    if (!CheckOtherInstance(GetMainWndClassName(), GetUpdateInstanceEventName(), NULL)) {
        g_quiet = SStrStrI(cmdline, "-q") != NULL;
        g_archiveFlags = SStrStrI(cmdline, "-l") ? 0x80 : 0;
        SaveArgument(cmdline, 'p', "Patches");
        SaveArgument(cmdline, 's', "SrcData");
        SaveArgument(cmdline, 'd', "DstData");
        SaveArgument(cmdline, 'r', "Launcher");
        RunPatch();
    }
    SFileDestroy();
    SErrDestroy();
    SMemDestroy();
    return 0;
}

// Open questions
// - none
