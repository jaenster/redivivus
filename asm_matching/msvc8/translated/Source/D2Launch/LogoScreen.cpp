// The launcher's logo screen: UIMenuMainMenuWithoutMenuButWithDiabloLogo, the
// Diablo logo without the menu buttons, which MainMenus and the Battle.net
// dialogs build their own forms on. Its own object in Game.exe,
// 0043c4f0..0043c529, after Launcher's code and before SaveFile's (whose time()
// copy starts at 0043c530). Its .data is a language-name copy alone (0070cc50),
// between Launcher's data (from its copy at 0070cc10 to 0070cc4f) and
// SaveFile's copy (0070cc8c); it has no .bss. The Mac build keeps the function
// away from Launcher's code too: its twin (002cbd6b) follows the save-file code
// and its static initializer (002cbd10). No string names the file.

#include "Source/D2Launch/Launcher.h"
#include "Source/D2Launch/Src/MainMenus.h"
#include "Source/D2Launch/D2Launch.globals.h"
#include "Source/D2Headers/d2_platform.h"

#define DEFAULT_SECURITY_COOKIE 0xBB40E64E

namespace D2Launch { namespace Launcher {

void __stdcall UIMenuMainMenuWithoutMenuButWithDiabloLogo() {
    MainMenus::FormsFreeLists();
    MainMenus::FormsCreateAnyFormFromListExEx(8);
    MainMenus::FormsCreateAnyFormFromListExEx(6);
    MainMenus::FormsCreateAnyFormFromListExEx(7);
    MainMenus::SetPaletteForDraw(CharSel::gaFrontEndPaletteFiles[2], CharSel::gaFrontEndPaletteFiles[3]);
    MainMenus::AdjustFormsForKorean();
}

}} // namespace D2Launch::Launcher
