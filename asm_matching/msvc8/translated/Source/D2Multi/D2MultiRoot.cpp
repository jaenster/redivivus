// D2Multi's interface: the app-mode pair that Game's mode table
// (sModStateFunc, 00706554) holds for the multiplayer mode, and two small
// helpers that nothing calls. Its own object in Game.exe, 0043cbe0..0043cc2f,
// ahead of ChatDlg's run. Its .data is a language-name copy (0070ccd8) and
// gpfnMultiplayerAppModeRun (0070cd14); ChatDlg's own copy follows at
// 0070cd18. Its .bss, gbChatRoomListUIActive (0077ad68), lies before
// ChatDlg's (from 0077ad70). The Mac build keeps the pair out of ChatDlg's
// file too, after ComCallback (002d7874). D2LaunchRoot.cpp and
// ClientModeInGame.cpp hold the same pair for the launcher and the client.

#include "Source/D2Multi/Src/ChatDlg.h"
#include "Source/D2Client/D2IniConfigStrc.h"
#include "Source/D2Multi/OOGUtilities.h"
#include "Source/Fog/Fog.h"
#include "Source/D2Headers/d2_platform.h"

#define DEFAULT_SECURITY_COOKIE 0xBB40E64E

namespace D2Multi { namespace ChatDlg {

// App mode multiplayer init: stash module handle and return pointer to AppModeMultiplayerReturnAppModeCaller.
fnAppModeRun * (__fastcall AppModeMultiplayerInit)(HMODULE hModule) {
    // Static local variables (originally global data)
    static fnAppModeRun gpfnMultiplayerAppModeRun = &D2Multi::OOGUtilities::AppModeMultiplayerReturnAppModeCaller; D2_STATIC_GUARD(gpfnMultiplayerAppModeRun, "D2Multi::ChatDlg::AppModeMultiplayerInit::gpfnMultiplayerAppModeRun");
    static HMODULE gbChatRoomListUIActive; D2_STATIC_GUARD_BSS(gbChatRoomListUIActive, "D2Multi::ChatDlg::AppModeMultiplayerInit::gbChatRoomListUIActive");

    gbChatRoomListUIActive = hModule;
    return &gpfnMultiplayerAppModeRun;
}

// Multiplayer app mode shutdown (no-op).
void __stdcall AppModeMultiplayerShutdown() {

}

void __fastcall LauncherStringManipUtility(char * szText, char cSeparator, int32_t bFindLast) {
    if (bFindLast) {
      Storm::Source::SSTR::SStrChrR(szText, cSeparator);
      return;
    }

    Storm::Source::SSTR::SStrChr(szText, cSeparator);
}

int __fastcall Unknown1(int nFlags) {
    return nFlags & 4;
}

}} // namespace D2Multi::ChatDlg
