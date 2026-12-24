// Redivivus' own code, not recovered from any Blizzard binary.
//
// The unit message queue (D2Game Unit/SUnitMsg.cpp QueueUnitStat, QueueUnitStatChange,
// QueueUseSkillOnPoint, PlayerSendHoverTextToClient) as one frame's room update sends it to a client
// (Level SendAdjacentRoomUpdates -> Unit/Item.cpp PacketUpdateForClient -> UnitQueuePacketSend).
#include "Redivivus/Server/test/engine/d2game_units4/u4_world.h"

#include "Source/D2Common/Chat/Chat.h"
#include "Source/D2Game/Game/SCmd.h"
#include "Source/D2Game/Unit/SUnitMsg.h"
#include "Source/D2Headers/D2OriginalModes.h"

#include <string.h>

using namespace d2game_units;
using namespace units4;

namespace units4_msg {

namespace Msg = D2Game::UNIT::SUnitMsg;

constexpr int kFallen = 19;  // monstats.txt row 19, fallen1

// A player in the Rogue Encampment and a monster spawned two subtiles beside it, in its room.
struct Setup {
    TestPlayer tP;
    UnitScope tScope;
    UNIT * pMon = nullptr;
    Setup(const char * szName, uint32_t nSeed) : tP(1, szName) {
        if (!tP.Ok()) {
            return;
        }
        ResetSeed(nSeed);
        POINT tAt;
        D2Common::Units::GetCoords(tP.pUnit, &tAt);
        ROOM * pRoom = D2Common::Units::UnitGetRoom(tP.pUnit);
        for (int d = 2; d < 8 && !pMon; d++) {
            pMon = D2Game::Monsters::Spawn::SpawnMonster(tP.pGame, pRoom, kFallen, tAt.x + d, tAt.y, MMODE_NEUTRAL);
        }
    }
};

}  // namespace units4_msg

using namespace units4_msg;

TEST_CASE("units4: QueueUnitStat sends the 0x9e, 0x9f or 0xa0 stat packet by the value's width") {
    UNITS_TEST_REQUIRE_WORLD();
    Setup s("U4QStat", 0x4401);
    REQUIRE(s.tP.Ok());
    REQUIRE(s.pMon != nullptr);
    // The new monster's first update is its init (0xac add monster), sent before its messages.
    FlushRoomUpdates(s.tP);

    // SendMercAttribute 0053bee0: below 0xff a byte (0x9e, 7 bytes), below 0xffff a word (0x9f, 8),
    // else a dword (0xa0, 10); [id][stat][guid][value].
    Msg::QueueUnitStat(s.pMon, 12, 0x42);
    Msg::QueueUnitStat(s.pMon, 13, 0x1234);
    Msg::QueueUnitStat(s.pMon, 14, 0x123456);
    REQUIRE(s.pMon->pMsgFirst != nullptr);
    std::vector<uint8_t> a = FlushRoomUpdates(s.tP);
    // The end-of-frame clean-up frees the queue.
    CHECK(s.pMon->pMsgFirst == nullptr);
    std::vector<std::vector<uint8_t>> p9e = PacketsOf(a, 0x9e);
    std::vector<std::vector<uint8_t>> p9f = PacketsOf(a, 0x9f);
    std::vector<std::vector<uint8_t>> pa0 = PacketsOf(a, 0xa0);
    REQUIRE(p9e.size() == 1);
    REQUIRE(p9f.size() == 1);
    REQUIRE(pa0.size() == 1);
    REQUIRE(p9e[0].size() == 7);
    CHECK(p9e[0][1] == 12);
    CHECK(ReadU32(&p9e[0][2]) == s.pMon->dwId);
    CHECK(p9e[0][6] == 0x42);
    REQUIRE(p9f[0].size() == 8);
    CHECK(p9f[0][1] == 13);
    CHECK(ReadU16(&p9f[0][6]) == 0x1234);
    REQUIRE(pa0[0].size() == 10);
    CHECK(pa0[0][1] == 14);
    CHECK(ReadU32(&pa0[0][6]) == 0x123456u);
}

TEST_CASE("units4: QueueUnitStatChange skips an unchanged value and sends the change as a delta") {
    UNITS_TEST_REQUIRE_WORLD();
    Setup s("U4QDelta", 0x4402);
    REQUIRE(s.tP.Ok());
    REQUIRE(s.pMon != nullptr);
    FlushRoomUpdates(s.tP);

    // 00571960: equal old and new values queue nothing.
    Msg::QueueUnitStatChange(s.pMon, 13, 500, 500);
    CHECK(s.pMon->pMsgFirst == nullptr);

    // SendMercExperience 0053bfd0 sends new - old: below 0xff as 0xa1 (byte), below 0xffff as
    // 0xa2 (word); a larger delta goes out as 0xa0 carrying the OLD value (nValue32 = nMercGUID,
    // the fourth argument), as the asm writes it.
    Msg::QueueUnitStatChange(s.pMon, 13, 100, 130);
    Msg::QueueUnitStatChange(s.pMon, 13, 100, 1100);
    Msg::QueueUnitStatChange(s.pMon, 13, 100, 0x200000);
    std::vector<uint8_t> a = FlushRoomUpdates(s.tP);
    std::vector<std::vector<uint8_t>> pa1 = PacketsOf(a, 0xa1);
    std::vector<std::vector<uint8_t>> pa2 = PacketsOf(a, 0xa2);
    std::vector<std::vector<uint8_t>> pa0 = PacketsOf(a, 0xa0);
    REQUIRE(pa1.size() == 1);
    REQUIRE(pa2.size() == 1);
    REQUIRE(pa0.size() == 1);
    REQUIRE(pa1[0].size() == 7);
    CHECK(pa1[0][1] == 13);
    CHECK(ReadU32(&pa1[0][2]) == s.pMon->dwId);
    CHECK(pa1[0][6] == 30);
    REQUIRE(pa2[0].size() == 8);
    CHECK(ReadU16(&pa2[0][6]) == 1000);
    REQUIRE(pa0[0].size() == 10);
    CHECK(ReadU32(&pa0[0][6]) == 100u);
}

TEST_CASE("units4: QueueUseSkillOnPoint goes out as the 0x9a skill-on-point packet") {
    UNITS_TEST_REQUIRE_WORLD();
    Setup s("U4QSkill", 0x4403);
    REQUIRE(s.tP.Ok());
    REQUIRE(s.pMon != nullptr);
    FlushRoomUpdates(s.tP);

    // 00571840 queues opcode 0x9a; the drain calls SendSkillXY with modifier 1 (opcode 0x9a, 17 bytes):
    // [id][unit type][guid][skill dword][level][x][y][unused = the last argument].
    Msg::QueueUseSkillOnPoint(s.pMon, 0x31, 7, 0x1111, 0x2222, 3);
    std::vector<uint8_t> a = FlushRoomUpdates(s.tP);
    std::vector<std::vector<uint8_t>> p = PacketsOf(a, 0x9a);
    REQUIRE(p.size() == 1);
    REQUIRE(p[0].size() == 0x11);
    CHECK(p[0][1] == UNIT_MONSTER);
    CHECK(ReadU32(&p[0][2]) == s.pMon->dwId);
    CHECK(ReadU32(&p[0][6]) == 0x31u);
    CHECK(p[0][10] == 7);
    CHECK(ReadU16(&p[0][11]) == 0x1111);
    CHECK(ReadU16(&p[0][13]) == 0x2222);
    CHECK(ReadU16(&p[0][15]) == 3);
}

TEST_CASE("units4: hover text goes out as a 0x26 overhead message, no text as the 0x76 clear") {
    UNITS_TEST_REQUIRE_WORLD();
    Setup s("U4Hover", 0x4404);
    REQUIRE(s.tP.Ok());
    REQUIRE(s.pMon != nullptr);
    FlushRoomUpdates(s.tP);

    // 00571620 without text: SendCmdByteInt(0x76, type, guid), 6 bytes.
    s.tP.Drain();
    Msg::PlayerSendHoverTextToClient(s.pMon, s.tP.pClient);
    std::vector<uint8_t> a = s.tP.Drain();
    REQUIRE(a.size() == 6);
    CHECK(a[0] == 0x76);
    CHECK(a[1] == UNIT_MONSTER);
    CHECK(ReadU32(&a[2]) == s.pMon->dwId);
    // A null unit sends type NUM_UNITTYPE (6) and GUID -1.
    Msg::PlayerSendHoverTextToClient(nullptr, s.tP.pClient);
    a = s.tP.Drain();
    REQUIRE(a.size() == 6);
    CHECK(a[1] == 6);
    CHECK(ReadU32(&a[2]) == 0xffffffffu);

    // With text: message type 5, the unit's type and GUID, an empty name, then the text
    // (SendChatStart 0053...: size = 10 + name + 1 + text + 1).
    char szText[] = "Fresh meat";
    s.pMon->pHoverText = D2Common::Chat::Alloc(s.pMon->pMemory, szText, s.tP.pGame->dwGameFrame + 100);
    REQUIRE(s.pMon->pHoverText != nullptr);
    Msg::PlayerSendHoverTextToClient(s.pMon, s.tP.pClient);
    a = s.tP.Drain();
    D2Common::Chat::Free(s.pMon->pMemory, s.pMon->pHoverText);
    s.pMon->pHoverText = nullptr;
    REQUIRE(a.size() == 10 + 1 + strlen(szText) + 1);
    CHECK(a[0] == 0x26);
    CHECK(a[1] == 5);
    CHECK(a[3] == UNIT_MONSTER);
    CHECK(ReadU32(&a[4]) == s.pMon->dwId);
    CHECK(a[10] == 0);
    CHECK(memcmp(&a[11], szText, strlen(szText) + 1) == 0);
}
