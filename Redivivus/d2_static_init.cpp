// Run the game's own C++ static initialisers, in the order the binary lists them.
//
// MSVC emits a table of parameterless constructors and _initterm walks it before
// WinMain. Diablo II's table is 66 entries at 006cc618. Only four had been recovered
// as functions, so nothing ran the other 62 and the reconstruction met zeroed state
// on the first lock it touched.
//
// Two of them sat in the excluded _Wrappers namespace and were skipped here on the
// reasoning that they were the CRT's job. That was wrong. 006ca740 was called
// CRT_InitExceptionHandler but initialises the log message queue -
// gLogMessageQueueTail = &gLogMessageQueueTail, an empty circular list - and without
// it EnqueueFormattedLogMessage reads address 4. Both are now in their real
// namespaces and all 66 run.
//
// Order is the table's, not address order - see docs/data/cpp-static-init-order.tsv.
// Run from a prioritised constructor rather than by editing the generated WinMain,
// after Redivivus/d2_trace.cpp at 150 so a fault inside one of these still logs.

#if defined(_WIN32)
#include <windows.h>
#endif

#include "Source/globals/globals.h"
#include "Redivivus/d2_trace.h"
#include "Source/Bnclient/SRP/SRP.h"
#include "Source/Fog/Src/LogManager.h"
#include "Source/Storm/Source/SSystem.h"
#include "3rdparty/crashy/crashyRoot.h"
#include "Source/D2Multi/Src/ChatDlg.h"
#include "Source/D2Hell/D2HellRoot.h"
#include "Source/Bnclient/BnDownload.h"
#include "Source/Bnclient/BnSend.h"
#include "Source/Bnclient/Bnet.h"
#include "Source/Bnclient/Cache.h"
#include "Source/D2CMP/Src/CelCmp.h"
#include "Source/D2Client/ClientModeInGame.h"
#include "Source/D2Client/UI/Chat.h"
#include "Source/D2Client/UI/CmdTbl.h"
#include "Source/D2Client/UI/Inv.h"
#include "Source/D2Client/UI/QuestLog.h"
#include "Source/D2Client/UI/Text.h"
#include "Source/D2Client/UI/Trade.h"
#include "Source/D2Client/UI/npcmenu.h"
#include "Source/D2Client/UI/ui.h"
#include "Source/D2Client/UI/ShowItems.h"
#include "Source/D2Client/Unit/Monster.h"
#include "Source/D2Common/Drlg/Preset.h"
#include "Source/D2Game/Game/Server.h"
#include "Source/D2Game/Game/Task.h"
#include "Source/D2Game/Objects/Objects.h"
#include "Source/D2Game/Unit/SUnit.h"
#include "Source/D2Launch/Src/CharSel.h"
#include "Source/D2Win/Src/D2WinFont.h"
#include "Source/D2gfx/Src/D2GFX.h"
#include "Source/Storm/Source/SCMD.h"
#include "Source/Storm/Source/SComp.h"
#include "Source/Storm/Source/SEVT.h"
#include "Source/Storm/Source/SErr.h"
#include "Source/Storm/Source/SFile.h"
#include "Source/Storm/WindowHandle.h"

#ifdef _MSC_VER
// Visual C++ has no constructor attribute. The same function goes into the CRT's
// own initialiser table instead: _initterm walks .CRT$XCA..XCZ before WinMain,
// and .CRT$XCU is the group the compiler gives a TU's dynamic initialisers.
extern "C" void D2RunCppStaticInitializers();
#pragma section(".CRT$XCU", read)
extern "C" __declspec(allocate(".CRT$XCU")) void (__cdecl* const gpfnD2RunCppStaticInitializers)(void) =
    D2RunCppStaticInitializers;
extern "C" void D2RunCppStaticInitializers() {
#else
extern "C" __attribute__((constructor(200))) void D2RunCppStaticInitializers() {
#endif
    D2Trace("staticinit[00] 006ca700");
    Fog::Src::LogManager::StaticInit_gLogMessageQueueCS();
    D2Trace("staticinit[01] 006ca720");
    Fog::Src::LogManager::StaticInit_gLogFileCS();
    // [02] 006ca740 is the compiler's dynamic initializer of the LogList gLogMessageQueueHead
    // (Fog/Src/LogManager.cpp): the object's own constructor, run with that TU's initializers.
    D2Trace("staticinit[03] 006ca7b0");
    Storm::Source::SFile::StaticInit_gMpqArchiveList();
    D2Trace("staticinit[04] 006ca7d0");
    Storm::Source::SFile::StaticInit_gSFileAsyncReqQueue();
    D2Trace("staticinit[05] 006ca7f0");
    Storm::Source::SFile::StaticInit_CriticalSection_00779068();
    D2Trace("staticinit[06] 006ca810");
    Storm::Source::SFile::StaticInit_gSFileOpenFileList();
    D2Trace("staticinit[07] 006ca830");
    Storm::Source::SFile::StaticInit_gSFileAudioStreamList();
    D2Trace("staticinit[08] 006ca850");
    Storm::Source::SFile::StaticInit_gSFileStreamRecordList();
    D2Trace("staticinit[09] 006ca870");
    Storm::Source::SFile::StaticInit_CriticalSection_00779080();
    D2Trace("staticinit[10] 006ca890");
    Storm::Source::SSystem::StaticInit_6ca890();
    D2Trace("staticinit[11] 006ca8a0");
    Storm::Source::SErr::StaticInit_gStormErrorCallbackList();
    D2Trace("staticinit[12] 006ca8c0");
    Storm::Source::SComp::StaticInit_CriticalSection_00779214();
    D2Trace("staticinit[13] 006ca8e0");
    Storm::WindowHandle::StaticInit_gWndTrackingList();
    D2Trace("staticinit[14] 006ca900");
    Storm::Source::SEVT::StaticInit_gSevtBreakCmdList();
    D2Trace("staticinit[15] 006ca920");
    Storm::Source::SEVT::StaticInit_CriticalSection_0077930c();
    D2Trace("staticinit[16] 006ca940");
    D2Launch::CharSel::StaticInit_pBetaRealmNames();
    D2Trace("staticinit[17] 006ca960");
    D2Multi::ChatDlg::StaticInit_6ca960();
    D2Trace("staticinit[18] 006ca980");
    D2Multi::ChatDlg::StaticInit_gbChatLobbyInitialize();
    D2Trace("staticinit[19] 006ca9a0");
    D2Client::ClientModeInGame::StaticInit_gpszCmdLineCaptionStr();
    D2Trace("staticinit[20] 006ca9b0");
    D2Client::ClientModeInGame::StaticInit_gpszDiabloIICaptionCopy();
    // [21] 006ca9c0 is the compiler's dynamic initializer of the game table gQServerGameState
    // (D2Client/ClientModeInGame.cpp): the object's own constructor, run with that TU's initializers.
    D2Trace("staticinit[22] 006caa10");
    D2Client::UI::ui::StaticInit_6caa10();
    D2Trace("staticinit[23] 006caa30");
    D2Client::UI::ui::StaticInit_gU16ImmunityStringBuffer1();
    D2Trace("staticinit[24] 006caa50");
    D2Client::UI::ui::StaticInit_gU16ImmunityStringBuffer2();
    D2Trace("staticinit[25] 006caa70");
    D2Client::UI::ui::StaticInit_gnMonsterHealthBarValue();
    D2Trace("staticinit[26] 006caa90");
    D2Client::UI::ui::StaticInit_WindowSizeX();
    D2Trace("staticinit[27] 006caaa0");
    D2Client::UI::ui::StaticInit_WindowSizeY();
    D2Trace("staticinit[28] 006caab0");
    D2Client::UI::CmdTbl::StaticInit_6caab0();
    D2Trace("staticinit[29] 006caad0");
    D2Client::UI::CmdTbl::StaticInit_gwKeyNameBuffer();
    D2Trace("staticinit[30] 006caaf0");
    D2Client::UI::Chat::StaticInit_gwszChatInputText();
    D2Trace("staticinit[31] 006cab10");
    D2Client::UI::Chat::StaticInit_gaChatHistoryBuffer();
    D2Trace("staticinit[32] 006cab30");
    D2Client::UI::Chat::StaticInit_gwcIMECompositionString();
    D2Trace("staticinit[33] 006cab90");
    D2Client::UI::Chat::StaticInit_gwcImeCompositionBuffer();
    D2Trace("staticinit[34] 006cabf0");
    D2Client::UI::Inv::StaticInit_gpInvRecipeScrollImage();
    D2Trace("staticinit[35] 006cac10");
    D2Client::UI::Text::StaticInit_gnTextBoxExclusionX();
    D2Trace("staticinit[36] 006cac30");
    D2Client::UI::QuestLog::StaticInit_gaQuestLogPanelRects();
    D2Trace("staticinit[37] 006cacd0");
    D2Client::UI::QuestLog::StaticInit_gQuestLog();
    D2Trace("staticinit[38] 006cace0");
    D2Client::UI::ui::StaticInit_gnUICtrlConfigScrollPosition();
    D2Trace("staticinit[39] 006cad00");
    D2Client::UNIT::Monster::StaticInit_gnMonsterUniqueNameBuffer();
    D2Trace("staticinit[40] 006cad10");
    D2Client::UI::npcmenu::StaticInit_gNpcMenuConfirmDialogStrings();
    D2Trace("staticinit[41] 006cad80");
    D2Client::UI::Trade::StaticInit_gwszTradePartnerName();
    D2Trace("staticinit[42] 006cadb0");
    D2Client::UI::ShowItems::StaticInit_gaGroundItemLabels();
    D2Trace("staticinit[43] 006cade0");
    D2Client::UI::ShowItems::StaticInit_6cade0();
    D2Trace("staticinit[44] 006cadf0");
    D2gfx::D2GFX::StaticInit_gpszWindowClassName();
    D2Trace("staticinit[45] 006cae00");
    D2gfx::D2GFX::StaticInit_szWindowClassName();
    D2Trace("staticinit[46] 006cae10");
    D2gfx::D2GFX::StaticInit_gpszWindowTitle();
    D2Trace("staticinit[47] 006cae20");
    D2Win::Src::D2WinFont::StaticInit_DisplayedTooltip();
    D2Trace("staticinit[48] 006cae40");
    D2Win::Src::D2WinFont::StaticInit_gwFontHeightDefault();
    D2Trace("staticinit[49] 006cae50");
    D2Win::Src::D2WinFont::StaticInit_gnFontTableCharWidthCache();
    D2Trace("staticinit[50] 006cae5f");
    // Renamed in Ghidra once the 12-byte list head at 0072fa14 was identified as the
    // fault-handler list (server v892). This file is hand-written, so the new name has
    // to be carried across by hand.
    D2Hell::StaticInit_gFaultHandlerList();
    D2Trace("staticinit[51] 006cae80");
    Bnclient::Bnet::StaticInit_6cae80();
    D2Trace("staticinit[52] 006caea0");
    Bnclient::Cache::StaticInit_CriticalSection_00881894();
    D2Trace("staticinit[53] 006caec0");
    Bnclient::BnSend::StaticInit_gpBNetNewsCache();
    D2Trace("staticinit[54] 006caed0");
    Bnclient::BnDownload::StaticInit_CriticalSection_00881f64();
    D2Trace("staticinit[55] 006caef0");
    Bnclient::SRP::SRP_GlobalInit();
    D2Trace("staticinit[56] 006caf10");
    D2Game::GAME::Server::StaticInit_Frames_TimeBetweenFrames();
    D2Trace("staticinit[57] 006caf30");
    D2Game::Objects::StaticInit_gaObjectSpawnOffsetTables();
    D2Trace("staticinit[58] 006caf60");
    D2Game::UNIT::SUnit::StaticInit_gnSeedCounter();
    D2Trace("staticinit[59] 006caf70");
    D2Game::GAME::Task::StaticInit_CriticalSection_0088caa8();
    D2Trace("staticinit[60] 006caf90");
    D2Game::GAME::Task::StaticInit_aTaskQueueCriticalSections();
    // [61] 006cafc0 is the compiler's dynamic initializer of the cel-list cache gCelCmpCacheHandler
    // (D2CMP/Src/CelCmp.cpp): the object's own constructor, run with that TU's initializers.
    D2Trace("staticinit[62] 006cb010");
    D2Common::Drlg::Preset::StaticInit_CriticalSection_0096d610();
    D2Trace("staticinit[63] 006cb030");
    Storm::Source::StaticInit_gStormCmdListBackslash();
    D2Trace("staticinit[64] 006cb050");
    Storm::Source::StaticInit_gStormCmdListSlash();
    D2Trace("staticinit[65] 006ca6f0");
    Fog::_3rdparty::crashy::SetCurrentThreadId();
    D2Trace("staticinit all done");
}
