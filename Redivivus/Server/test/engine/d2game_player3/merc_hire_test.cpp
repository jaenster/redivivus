// Redivivus' own code, not recovered from any Blizzard binary.
//
// The hire request (C->S 0x36, SUNITNPC ProcessMercHire) past the first hire: the refusals (Kashya
// below level 8 before Sisters' Burial Grounds, a name outside hireling.txt's range, a slot already
// taken, too little gold) and a second hire, which dismisses the first hireling through
// ResurrectHireling: the old unit is freed and a DRLG delete is queued on its room, which the frame
// loop's FreePendingDrlgDeletes (Clients) clears.
#include "Redivivus/Server/test/engine/d2game_players/player_fixture.h"
#include "Redivivus/Server/test/engine/d2game_players/quests_test_scope.h"
#include "Redivivus/Server/test/engine/d2game_items/npc_fixture.h"

#include "Source/D2Common/Collision.h"
#include "Source/D2Common/Drlg/D2DrlgActStrc.h"
#include "Source/D2Game/Game/Clients.h"
#include "Source/D2Game/Player/PlayerMsg.h"
#include "Source/D2Game/Player/PlayerPets.h"

#include <string.h>

#include <vector>

using namespace D2GamePlayersTest;

namespace player3_merc {

namespace QT = D2GamePlayersQuestTest;
namespace It = d2game_items;
namespace Pets = D2Game::PLAYER::PlayerPets;
namespace SX = D2Common::Stats::StatsEx;

constexpr uint32_t kKashya = 0x96;
constexpr int32_t kHireable = 7;  // PetType.txt "hireable"

int32_t Send(TestPlayer & tPlayer, const std::vector<uint8_t> & a) {
    std::vector<char> aBytes(a.begin(), a.end());
    return (int32_t)D2Game::PLAYER::PlayerMsg::HandleIncomingPacketAfterClientCheck(tPlayer.pGame, tPlayer.pUnit, aBytes.data(),
                                                                                    (uint32_t)aBytes.size());
}

void PutU32(std::vector<uint8_t> & a, uint32_t n) {
    for (int i = 0; i < 4; i++) {
        a.push_back((uint8_t)(n >> (8 * i)));
    }
}

std::vector<uint8_t> Pkt3(uint8_t nOp, uint32_t a, uint32_t b) {
    std::vector<uint8_t> v(1, nOp);
    PutU32(v, a);
    PutU32(v, b);
    return v;
}

// The result byte of the 0x2A answer ([0x2a][trade type][result]...), -1 when none.
int TxnResult(const std::vector<uint8_t> & aStream) {
    const std::vector<uint8_t> p = FindFramedPacket(aStream, 0x2a, 15);
    return p.empty() ? -1 : p[2];
}

std::vector<uint16_t> HireList(const std::vector<uint8_t> & aStream) {
    std::vector<uint16_t> a;
    for (const std::vector<uint8_t> & p : SplitPackets(aStream)) {
        if (p.size() == 7 && p[0] == 0x4e) {
            a.push_back(ReadU16(&p[1]));
        }
    }
    return a;
}

// Kashya talked to with her hire list open; her shared hire slots are put back on leaving, and the
// player's hirelings freed.
struct Kashya {
    TestPlayer & tPlayer;
    QT::ScopedNpc tNpc;
    D2MercForHire * pSlots = nullptr;
    std::vector<D2MercForHire> aSaved;
    std::vector<uint16_t> aList;
    uint32_t nNpc = 0;

    explicit Kashya(TestPlayer & t) : tPlayer(t), tNpc(t, kKashya) {
        if (!tNpc.Get()) {
            return;
        }
        int nIndex = 0;
        D2GameNpcStrc * pData = D2Game::UNIT::sunitproxy::GetGameNpcByUnit(tPlayer.pGame, tNpc.Get(), &nIndex);
        nNpc = UnitGetId(tNpc.Get());
        D2Game::Quests::QUESTS::OnPlayerJoinGame(tPlayer.pGame, tPlayer.pUnit, 0);
        if (Send(tPlayer, Pkt3(0x13, UNIT_MONSTER, nNpc)) != 0) {
            return;
        }
        tPlayer.Drain();
        std::vector<uint8_t> aMenu = Pkt3(0x38, 3, nNpc);
        PutU32(aMenu, 0);
        Send(tPlayer, aMenu);
        if (pData && pData->pHirelingSlots) {
            pSlots = pData->pHirelingSlots;
            aSaved.assign(pSlots, pSlots + 0x45);
        }
        aList = HireList(tPlayer.Drain());
    }
    ~Kashya() {
        for (int i = 0; i < 2; i++) {
            if (D2UnitStrc * pMerc = Pets::GetUnitPetByTypeId(tPlayer.pGame, tPlayer.pUnit, kHireable, i)) {
                ClearUnitCollision(pMerc);
            }
        }
        Pets::FreePets(tPlayer.pGame, tPlayer.pUnit);
        Pets::AllocPets(tPlayer.pGame, tPlayer.pUnit);
        if (tNpc.Get()) {
            It::NPC::CloseNpcInteraction(tPlayer.pGame, tPlayer.pUnit, tNpc.Get());
        }
        if (pSlots) {
            memcpy(pSlots, aSaved.data(), sizeof(D2MercForHire) * aSaved.size());
        }
    }
    Kashya(const Kashya &) = delete;
    Kashya & operator=(const Kashya &) = delete;

    int Hire(uint16_t nName) {
        Send(tPlayer, Pkt3(0x36, nNpc, nName));
        return TxnResult(tPlayer.Drain());
    }
};

void Prepare(TestPlayer & tPlayer, int32_t nLevel, int32_t nGold) {
    SX::SetUnitStat(tPlayer.pUnit, UNITSTAT_level, nLevel, 0);
    SX::SetUnitStat(tPlayer.pUnit, UNITSTAT_gold, nGold, 0);
    SX::SetUnitStat(tPlayer.pUnit, UNITSTAT_goldbank, 0, 0);
}

}  // namespace player3_merc

using namespace player3_merc;

TEST_CASE("player3: a hire is refused below level 8, outside the name range, for a taken slot and without gold") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(0, "P3HireNo");
    REQUIRE(tPlayer.Ok());
    Prepare(tPlayer, 30, 0);
    Kashya tKashya(tPlayer);
    REQUIRE(tKashya.pSlots != nullptr);
    REQUIRE(tKashya.aList.size() >= 1);
    const uint16_t nName = tKashya.aList[0];
    D2HirelingTxt * pTxt = D2Common::DATATBLS::MonsterTbls::GetHirelingEntry(1, kKashya, 0, nullptr);
    REQUIRE(pTxt != nullptr);
    const int nFirst = pTxt->nNameFirst;
    const int nLast = pTxt->nNameLast;
    // No gold: 0xc, nothing hired.
    CHECK(tKashya.Hire(nName) == 0xc);
    CHECK(Pets::GetUnitPetByTypeId(tPlayer.pGame, tPlayer.pUnit, kHireable, 0) == nullptr);
    // Outside hireling.txt NameFirst..NameLast: 9.
    SX::SetUnitStat(tPlayer.pUnit, UNITSTAT_gold, 100000, 0);
    CHECK(tKashya.Hire((uint16_t)(nLast + 1)) == 9);
    CHECK(tKashya.Hire((uint16_t)(nFirst - 1)) == 9);
    // Level 5 without Sisters' Burial Grounds completed: 0xb (Kashya only).
    SX::SetUnitStat(tPlayer.pUnit, UNITSTAT_level, 5, 0);
    CHECK(tKashya.Hire(nName) == 0xb);
    SX::SetUnitStat(tPlayer.pUnit, UNITSTAT_level, 30, 0);
    // The slot already taken: 9.
    const uint8_t nWasActive = (uint8_t)tKashya.pSlots[nName - nFirst].bActive;
    tKashya.pSlots[nName - nFirst].bActive = 1;
    CHECK(tKashya.Hire(nName) == 9);
    tKashya.pSlots[nName - nFirst].bActive = nWasActive;
    CHECK(SX::GetUnitStat(tPlayer.pUnit, UNITSTAT_gold, 0) == 100000);
    CHECK(Pets::GetUnitPetByTypeId(tPlayer.pGame, tPlayer.pUnit, kHireable, 0) == nullptr);
}

TEST_CASE("player3: a second hire dismisses the first hireling and queues its DRLG delete") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(0, "P3HireTwo");
    REQUIRE(tPlayer.Ok());
    Prepare(tPlayer, 30, 200000);
    Kashya tKashya(tPlayer);
    REQUIRE(tKashya.aList.size() >= 2);
    REQUIRE(tKashya.Hire(tKashya.aList[0]) == 5);
    D2UnitStrc * pFirst = Pets::GetUnitPetByTypeId(tPlayer.pGame, tPlayer.pUnit, kHireable, 0);
    REQUIRE(pFirst != nullptr);
    const uint32_t nFirstGuid = UnitGetId(pFirst);
    D2DrlgActStrc * pAct = D2Common::Units::UnitGetRoom(pFirst) ? tPlayer.pGame->pAct[0] : nullptr;
    REQUIRE(pAct != nullptr);
    D2Game::GAME::Clients::FreePendingDrlgDeletes(tPlayer.pGame);
    CHECK(pAct->bDrlgDeleteIsSet == 0);

    REQUIRE(tKashya.Hire(tKashya.aList[1]) == 5);
    D2UnitStrc * pSecond = Pets::GetUnitPetByTypeId(tPlayer.pGame, tPlayer.pUnit, kHireable, 0);
    REQUIRE(pSecond != nullptr);
    CHECK(UnitGetId(pSecond) != nFirstGuid);
    CHECK(D2Game::UNIT::SUnit::FindUnitFromTable(tPlayer.pGame, UNIT_MONSTER, nFirstGuid) == nullptr);
    // Exactly one hireling in the pet list.
    CHECK(Pets::GetUnitPetByTypeId(tPlayer.pGame, tPlayer.pUnit, kHireable, 1) == pSecond);
    // ResurrectHireling queued AllocDrlgDelete for the old unit; the frame loop clears it.
    CHECK(pAct->bDrlgDeleteIsSet != 0);
    D2Game::GAME::Clients::FreePendingDrlgDeletes(tPlayer.pGame);
    CHECK(pAct->bDrlgDeleteIsSet == 0);
}
