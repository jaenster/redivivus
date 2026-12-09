// D2VideoTest's imports from Fog, Storm and D2Hell, bound to the tree's 1.14d modules.
// Reconstructed from the 1.13d D2VidTst.exe (Blizzard's D2VideoTest project); not part
// of the 1.14d byte match; not linked into Game.exe.
//
// The 1.13 program imports these by ordinal:
//
// |Import|1.13 use|Bound to|Matches|
// |-|-|-|-|
// |Fog 10019|InitErrorMgr(ECX "D2VideoTest", EDX null, bLog 1)|Fog::Src::ErrorManager::ERRORMANAGER_InitErrorManager|ABI yes (__fastcall, 2 regs + 1 stack); 1.14d ignores ECX and names the project "Diablo II"|
// |Fog 10022|the system-info block|Fog::Source::SFile::SFILE_GetGlobalPointer|layout yes; the OS numbering differs, see D2VT_FOG_OS_NT4|
// |Fog 10029|printf-style trace to the log|Fog::Src::LogManager::LOGFILE_WriteStringToFile|yes (cdecl, varargs); takes char *|
// |Fog gdwBitMasks, gdwInvBitMasks|1<<n and ~(1<<n)|Fog::BitBuffer::gadwBitMasks, gadwInvBitMasks|yes|
// |Storm 266/267/269/253/252|open d2data.mpq, read data\local\use|Storm::Source::SFile::SFileOpenArchive/OpenFile/ReadFile/CloseFile/CloseArchive|yes|
// |Storm 401/403/501|operator new/delete, SStrCopy in the CRT glue|Storm::Source::SMem, Storm::Source::SSTR|yes|
// |D2Hell Fault (own copy)|the RegisterClassA failure box|D2Hell::FAULT_ShowFormattedErrorWithArgs|the caption: 1.13 "D2VIDTST.EXE", the tree's "Diablo 2.EXE"|
//
// Open questions:
// - Fog 10019 in 1.13 takes the project name in ECX and prints it in the log's banner
//   ("D2VideoTest running under Windows XP"); the 1.14d body ignores it, so the rebuilt
//   program's banner reads "Diablo II running under ...". Both write D2<yymmdd>.txt
//   beside the executable. Not fixable from this module without changing Fog.
// - The tree's Fog, Storm and D2Hell need the static initialisers 1.13d ran in each
//   DLL's CRT; LinkShims.cpp runs them.

#pragma once

#include "Source/Fog/Fog.h"
#include "Source/Storm/Storm.h"
#include "Source/D2Hell/D2Hell.h"

namespace D2VideoTest {

// Fog 10022's eOSType for Windows NT 4. The 1.13 Fog numbers the systems Win95 1, 98 2,
// ME 3, NT4 4, 2000 5, XP 6, later 7, and the program tests "== 4". The tree's 1.14d
// Fog numbers them 9x 0, NT4 1, 2000 2, XP 3, later 4, so the same test reads 1 here.
// Under the 1.14d numbering a literal 4 would take every system after XP for NT 4.
constexpr uint32_t D2VT_FOG_OS_NT4 = 1;

} // namespace D2VideoTest

// Fog 10029. A macro only to hand string literals to the tree's char * parameter.
#define D2VT_TRACE(szFormat, ...) \
    Fog::Src::LogManager::LOGFILE_WriteStringToFile(const_cast<char *>(szFormat), ##__VA_ARGS__)
