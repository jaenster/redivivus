// D2VideoTest LinkShims.cpp: what the tree's libraries expect from the program that
// links them. Not Blizzard code and not part of D2VidTst.exe.
//
// D2VidTst.exe imported Fog and Storm; the 1.13d Fault code it carries is linked in
// statically, as here. In the tree those libraries are the 1.14d ones, folded into
// Game.exe, and two things they need came from Game.exe:
// - Game.exe's global operator new, Game::Main::MISC_OperatorNewShim, which D2Hell's
//   operator new[] and WinTrust helpers allocate through. Linking Game's library for
//   it would bring a second WinMain, so the program supplies the same body.
// - Game.exe's C++ static initialisers. In 1.13d each DLL's CRT ran its own when it
//   loaded; folded into Game.exe they are entries of Game.exe's table, which
//   Redivivus/d2_static_init.cpp runs for the game. That list runs every module's, so
//   this program runs those of the modules it links (Fog, Storm, D2Hell, crashy), in
//   the same order. Without them Storm's SFile lock is a zeroed critical section and
//   the first SFileOpenArchive waits on it for ever.
//
// Open questions:
// - None: this file exists only to close the link and start the libraries.

#include <cstdint>

#include "Source/D2VideoTest/D2VideoTestImports.h"

namespace Game::Main {

void * MISC_OperatorNewShim(uint32_t nSize);

// The body of Game::Main::MISC_OperatorNewShim (1.14d Game.exe 00405410).
void * MISC_OperatorNewShim(uint32_t nSize) {
    return Storm::Source::SMem::SMemAlloc(nSize, const_cast<char *>("new"), (uint32_t)-1, 0);
}

} // namespace Game::Main

// The initialisers, declared here because their headers are internal to their modules.
namespace Fog::Src::LogManager {
void StaticInit_gLogMessageQueueCS();
void StaticInit_gLogFileCS();
}
namespace Storm::Source::SFile {
void StaticInit_gMpqArchiveList();
void StaticInit_gSFileAsyncReqQueue();
void StaticInit_CriticalSection_00779068();
void StaticInit_gSFileOpenFileList();
void StaticInit_gSFileAudioStreamList();
void StaticInit_gSFileStreamRecordList();
void StaticInit_CriticalSection_00779080();
}
namespace Storm::Source::SSystem {
void __stdcall StaticInit_6ca890();
}
namespace Storm::Source::SErr {
void StaticInit_gStormErrorCallbackList();
}
namespace Storm::Source::SComp {
void StaticInit_CriticalSection_00779214();
}
namespace Storm::WindowHandle {
void StaticInit_gWndTrackingList();
}
namespace Storm::Source::SEVT {
void StaticInit_gSevtBreakCmdList();
void StaticInit_CriticalSection_0077930c();
}
namespace D2Hell {
void StaticInit_gFaultHandlerList();
}
namespace Storm::Source {
void StaticInit_gStormCmdListBackslash();
void StaticInit_gStormCmdListSlash();
}
namespace Fog::_3rdparty::crashy {
void __stdcall SetCurrentThreadId();
}

// The entries of the 1.14d initialiser table (006cc618) that belong to the linked
// modules, in the table's order, as Redivivus/d2_static_init.cpp lists them.
extern "C" __attribute__((constructor(200))) void D2VideoTestRunStaticInitializers() {
    Fog::Src::LogManager::StaticInit_gLogMessageQueueCS();
    Fog::Src::LogManager::StaticInit_gLogFileCS();
    Storm::Source::SFile::StaticInit_gMpqArchiveList();
    Storm::Source::SFile::StaticInit_gSFileAsyncReqQueue();
    Storm::Source::SFile::StaticInit_CriticalSection_00779068();
    Storm::Source::SFile::StaticInit_gSFileOpenFileList();
    Storm::Source::SFile::StaticInit_gSFileAudioStreamList();
    Storm::Source::SFile::StaticInit_gSFileStreamRecordList();
    Storm::Source::SFile::StaticInit_CriticalSection_00779080();
    Storm::Source::SSystem::StaticInit_6ca890();
    Storm::Source::SErr::StaticInit_gStormErrorCallbackList();
    Storm::Source::SComp::StaticInit_CriticalSection_00779214();
    Storm::WindowHandle::StaticInit_gWndTrackingList();
    Storm::Source::SEVT::StaticInit_gSevtBreakCmdList();
    Storm::Source::SEVT::StaticInit_CriticalSection_0077930c();
    D2Hell::StaticInit_gFaultHandlerList();
    Storm::Source::StaticInit_gStormCmdListBackslash();
    Storm::Source::StaticInit_gStormCmdListSlash();
    Fog::_3rdparty::crashy::SetCurrentThreadId();
}
