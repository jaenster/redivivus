// redivivus_client_test: the client's own code run without a window or the game's files. The engine's libraries are
// linked in, and the few calls a case must not make are answered here (the link takes these definitions first).
//
// The case: how long the game's rain and snow take (Source/D2Client/Game/Env.cpp), 1.14d's times in ticks. The player
// here stands in no room, so no area's own settings come in.
#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "3rdparty/doctest/doctest.h"

#include "Source/D2Client/D2Client.globals.h"
#include "Source/D2Client/Game/Env.h"
#include "Source/D2Client/Game/Env.data.h"
#include "Source/D2Common/D2UnitStrc.h"
#include "Source/D2Win/DC6.h"

namespace D2Client::Core::Archive {

// The splashes' pictures: their frames are counted, so version 6 and no frames.
DC6 * __fastcall ImageLoadWeatherDC6ToPointer(char *, uint32_t * pnSize, BOOL) {
    static DC6 s_image = {};
    s_image.nVersion = 6;
    *pnSize = sizeof(s_image);
    return &s_image;
}

} // namespace D2Client::Core::Archive

namespace Rain = D2Client::Draw::Weather;

namespace {

struct Range {
    int nLeast, nUnder;
};

// The ticks each state took over fifteen showers in nLevel, against its range.
void WalkShowers(uint32_t nLevel, const Range (&aRange)[4])
{
    Rain::PrepareWeatherOverlay((eD2LevelId)nLevel);
    D2SeedStrc seed = {};
    seed.nSeedLow = 12345 + nLevel;
    seed.nSeedHigh = 666;
    int nState = -1, nTicks = 0, nDone = 0;
    // the first state seen may have begun before
    for (int i = 0; i < 4000000 && nDone < 60; i++) {
        Rain::UpdateTransition(&seed);
        if (gnWeatherCurrentTransitionState == nState) {
            nTicks++;
            continue;
        }
        if (nState >= 0 && nDone++ > 0) {
            CAPTURE(nLevel);
            CAPTURE(nState);
            CHECK(nTicks >= aRange[nState].nLeast);
            CHECK(nTicks < aRange[nState].nUnder);
        }
        nState = gnWeatherCurrentTransitionState;
        nTicks = 1;
    }
    CHECK(nDone == 60);
}

} // namespace

TEST_CASE("rain clock: the dry spell, the rise, the full rain and the fading last as long as in 1.14d")
{
    static ::UNIT s_player;
    ::UNIT *& pPlayer = D2Client::UNIT::CUnit::pPlayerUnit;
    ::UNIT * pOld = pPlayer;
    pPlayer = &s_player;
    // Blood Moor; Kurast Bazaar and the Frigid Highlands, where the least full rain is three times as long
    WalkShowers(2, {{7500, 15000}, {250, 500}, {3000, 6000}, {125, 175}});
    WalkShowers(80, {{7500, 15000}, {250, 500}, {9000, 12000}, {125, 175}});
    WalkShowers(111, {{7500, 15000}, {250, 500}, {9000, 12000}, {125, 175}});
    pPlayer = pOld;
}
