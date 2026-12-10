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
void StaticInitGMpqArchiveList();
void StaticInitGSFileAsyncReqQueue();
void StaticInitSFileCriticalSection();
void StaticInitGSFileOpenFileList();
void StaticInitGSFileAudioStreamList();
void StaticInitGSFileStreamRecordList();
void StaticInitLzwCriticalSection();
}
namespace Storm::Source::SSystem {
void __stdcall StaticInitSSystem();
}
namespace Storm::Source::SErr {
void StaticInitGStormErrorCallbackList();
}
namespace Storm::Source::SComp {
void StaticInitSCompCriticalSection();
}
namespace Storm::WindowHandle {
void StaticInitGWndTrackingList();
}
namespace Storm::Source::SEVT {
void StaticInitGSevtBreakCmdList();
void StaticInitSEvtCriticalSection();
}
namespace D2Hell {
void StaticInit_gFaultHandlerList();
}
namespace Storm::Source {
void StaticInitGStormCmdListBackslash();
void StaticInitGStormCmdListSlash();
}
namespace Fog::_3rdparty::crashy {
void __stdcall SetCurrentThreadId();
}

// The entries of the 1.14d initialiser table (006cc618) that belong to the linked
// modules, in the table's order, as Redivivus/d2_static_init.cpp lists them.
extern "C" __attribute__((constructor(200))) void D2VideoTestRunStaticInitializers() {
    Fog::Src::LogManager::StaticInit_gLogMessageQueueCS();
    Fog::Src::LogManager::StaticInit_gLogFileCS();
    Storm::Source::SFile::StaticInitGMpqArchiveList();
    Storm::Source::SFile::StaticInitGSFileAsyncReqQueue();
    Storm::Source::SFile::StaticInitSFileCriticalSection();
    Storm::Source::SFile::StaticInitGSFileOpenFileList();
    Storm::Source::SFile::StaticInitGSFileAudioStreamList();
    Storm::Source::SFile::StaticInitGSFileStreamRecordList();
    Storm::Source::SFile::StaticInitLzwCriticalSection();
    Storm::Source::SSystem::StaticInitSSystem();
    Storm::Source::SErr::StaticInitGStormErrorCallbackList();
    Storm::Source::SComp::StaticInitSCompCriticalSection();
    Storm::WindowHandle::StaticInitGWndTrackingList();
    Storm::Source::SEVT::StaticInitGSevtBreakCmdList();
    Storm::Source::SEVT::StaticInitSEvtCriticalSection();
    D2Hell::StaticInit_gFaultHandlerList();
    Storm::Source::StaticInitGStormCmdListBackslash();
    Storm::Source::StaticInitGStormCmdListSlash();
    Fog::_3rdparty::crashy::SetCurrentThreadId();
}
