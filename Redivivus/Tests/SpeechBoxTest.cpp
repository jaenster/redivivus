// The scrolling box of an NPC's speech (Source/D2Client/UI/Text.cpp) under each value of Sound Options' NPC Speech row
// (Source/D2Client/UI/EscMenu.cpp SliderApplyNpcSpeech): 0 Audio Only, 1 Text Only, 2 Audio and Text. The box and its
// lines are drawn for 1 and 2; for 0 the speech runs its time and ends with nothing drawn.
//
// d2_speech_box_test links the game's libraries and answers the draw calls, the string table, the player and the
// registry itself (the link takes the first definition), so it needs no window, no archives and no settings.
#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "3rdparty/doctest/doctest.h"

#include "Source/D2Client/D2Client.h"
#include "Source/D2Client/Engine/Gfx.h"
#include "Source/D2Client/Message.h"
#include "Source/D2Client/UI/EscMenu.h"
#include "Source/D2Client/UI/Text.h"
#include "Source/D2Client/UI/ui.h"
#include "Source/D2Client/Unit/Player.h"
#include "Source/D2Lang/StrTable/strtable.h"
#include "Source/D2Win/Src/D2WinFont.h"
#include "Source/Storm/Source/SReg.h"

#include <windows.h>

#include <algorithm>
#include <string>
#include <vector>

// The game's C++ static initialisers (Redivivus/d2_static_init.cpp), named so the linker takes them in.
extern "C" void D2RunCppStaticInitializers();
[[gnu::used]] static void (*const s_pfnStaticInitializers)() = D2RunCppStaticInitializers;

namespace {

struct BoxDraws {
    int nBackgrounds = 0;
    int nFrames = 0;
    std::vector<std::u16string> aLines;
};
BoxDraws g_tBox;

// An id with no sound of its own, so the box waits for no sound to start.
constexpr uint16_t kStringId = 1;
// A rate far over the shipped ones, so the speech scrolls through in a moment.
const std::u16string kSpeech = u"400\nStay a while\nand listen, friend.\nThe tale is long.\n";
const std::vector<std::u16string> kLines = {u"Stay a while", u"and listen, friend.", u"The tale is long."};

// A unit the player's getter answers.
alignas(16) uint8_t g_aPlayer[0x400] = {};

} // namespace

namespace D2Win::Src::D2WinFont {

void __fastcall D2WinFontDrawText(uint16_t * wszText, int32_t, int32_t, int32_t, BOOL) {
    g_tBox.aLines.push_back((const char16_t *)wszText);
}

void __fastcall DrawVerticalCroppedText(uint16_t * wszText, int32_t, uint32_t, int32_t, int32_t, int32_t) {
    g_tBox.aLines.push_back((const char16_t *)wszText);
}

int32_t __fastcall SetAndReturnLastFont(int32_t) {
    return 1;
}

int32_t __fastcall DrawText0(uint16_t *) {
    return 0;
}

uint32_t __stdcall GetCurrentFontHeight() {
    return 16;
}

} // namespace D2Win::Src::D2WinFont

namespace D2Client::Engine::Gfx {

void __fastcall DrawSolidRectExBySize(int32_t, int32_t, int32_t, int32_t, uint8_t, DRAWMODE) {
    g_tBox.nBackgrounds++;
}

} // namespace D2Client::Engine::Gfx

namespace D2Client::UI::ui {

void __fastcall DrawDirectRectFrame(RECT *) {
    g_tBox.nFrames++;
}

} // namespace D2Client::UI::ui

namespace D2Client::_Message {

void __fastcall RegisterEventHandlerBatch(HWND, D2UIFlagInitStrc *, int32_t) {}

void __fastcall UnregisterEventHandlerBatch(HWND, D2UIFlagInitStrc *, int32_t) {}

} // namespace D2Client::_Message

namespace D2Client::UNIT::Player {

uint32_t __stdcall IsPlayerDead() {
    return 0;
}

::UNIT * __stdcall GetPlayerUnitUI() {
    return (::UNIT *)g_aPlayer;
}

} // namespace D2Client::UNIT::Player

namespace D2Lang::StrTable::strtable {

uint16_t * __fastcall StrGetStringByIndex(uint16_t) {
    return (uint16_t *)kSpeech.data();
}

} // namespace D2Lang::StrTable::strtable

// The settings stay as they are: nothing here writes the registry.
namespace Storm::Source::SReg {

BOOL __stdcall SRegSaveValue(char *, LPCSTR, int32_t, int32_t) {
    return 1;
}

} // namespace Storm::Source::SReg

namespace {

int g_nCompleted;

int __fastcall OnComplete(void *, uint32_t, int) {
    g_nCompleted++;
    return 0;
}

struct Seen {
    bool bEnded = false;
    int nCompleted = 0;
    BoxDraws tDraws;
};

// Sets the option as a click on its row does, opens the speech and draws frames until it ends.
Seen Speak(uint32_t nOption) {
    using namespace D2Client::UI;
    D2EscMenuItemStrc tRow = {};
    tRow.nImageIndex = nOption;
    EscMenu::SliderApplyNpcSpeech(&tRow, nullptr);

    g_tBox = {};
    g_nCompleted = 0;
    Text::ShowNpcDialog(nullptr, kStringId, 0);
    Text::SetScrollCompleteCallback(OnComplete, nullptr);
    CHECK(Text::IsScrollingTextActive());

    TVIEWDATA tView = {};
    const DWORD dwStart = GetTickCount();
    while (Text::IsScrollingTextActive() && GetTickCount() - dwStart < 20000) {
        Text::DrawMessageLogAndOverhead(&tView);
        Sleep(5);
    }
    Seen tSeen;
    tSeen.bEnded = !Text::IsScrollingTextActive();
    tSeen.nCompleted = g_nCompleted;
    tSeen.tDraws = g_tBox;
    Text::SetScrollCompleteCallback(nullptr, nullptr);
    Text::CloseNpcDialog();
    return tSeen;
}

bool Drawn(const Seen & t, const std::u16string & sLine) {
    return std::find(t.tDraws.aLines.begin(), t.tDraws.aLines.end(), sLine) != t.tDraws.aLines.end();
}

} // namespace

TEST_CASE("npc speech box: Text Only and Audio and Text draw the box and every line") {
    for (uint32_t nOption : {1u, 2u}) {
        CAPTURE(nOption);
        const Seen t = Speak(nOption);
        CHECK(t.bEnded);
        CHECK(t.nCompleted == 1);
        CHECK(t.tDraws.nBackgrounds > 0);
        CHECK(t.tDraws.nFrames == t.tDraws.nBackgrounds);
        for (const std::u16string & sLine : kLines) {
            CHECK(Drawn(t, sLine));
        }
        for (const std::u16string & sLine : t.tDraws.aLines) {
            CHECK(std::find(kLines.begin(), kLines.end(), sLine) != kLines.end());
        }
    }
}

TEST_CASE("npc speech box: Audio Only draws nothing, and the speech still ends") {
    const Seen t = Speak(0);
    CHECK(t.bEnded);
    CHECK(t.nCompleted == 1);
    CHECK(t.tDraws.nBackgrounds == 0);
    CHECK(t.tDraws.nFrames == 0);
    CHECK(t.tDraws.aLines.empty());
}

TEST_CASE("npc speech box: the text is back with the next speech after Audio Only") {
    Speak(0);
    const Seen t = Speak(2);
    CHECK(t.tDraws.nBackgrounds > 0);
    CHECK(Drawn(t, kLines[0]));
}
