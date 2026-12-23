// Redivivus' own code, not recovered from any Blizzard binary.
//
// Server-to-client senders that need only a client (cases of redivivus_engine_test, engine_test.h):
// each queues one packet on a capture client and the case compares every byte with the layout the
// 1.14d client reads. Sizes are docs/packets.md's S->C table (the client parser's
// NET_D2GS_CLIENT_INCOMING_SIZE); field offsets are the client handlers' reads listed per opcode in
// docs/packets/scmd-world.md, scmd-items-ui.md and gap.md. None needs the tables.
#include "Source/D2Client/D2ClientStrc.h"
#include "Source/D2Game/Game/Clients.h"
#include "Source/D2Game/Game/SCmd.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <string.h>

#include <vector>

namespace D2GameScmdSimpleTest {
namespace {

namespace SCmd = D2Game::GAME::SCmd;

// A client with no game; the queued bytes land in its one free packet list.
struct Capture {
    D2ClientStrc sClient;
    D2PacketListStrc sList;

    Capture() { Reset(); }

    void Reset() {
        memset(&sClient, 0, sizeof(sClient));
        memset(&sList, 0, sizeof(sList));
        sClient.pEmpty = &sList;
    }

    // The bytes queued since the last Take, then an empty queue again.
    std::vector<uint8_t> Take() {
        std::vector<uint8_t> a((const uint8_t *)sList.pBytes, (const uint8_t *)sList.pBytes + sList.nSize);
        Reset();
        return a;
    }
};

// Little-endian packet bytes, built independently of the engine's packet structs.
struct Bytes {
    std::vector<uint8_t> a;
    Bytes & u8(uint32_t v) {
        a.push_back((uint8_t)v);
        return *this;
    }
    Bytes & u16(uint32_t v) { return u8(v).u8(v >> 8); }
    Bytes & u32(uint32_t v) { return u16(v).u16(v >> 16); }
    Bytes & str(const char * s, size_t nField) {
        for (size_t i = 0; i < nField; i++) {
            u8(i < strlen(s) ? (uint8_t)s[i] : 0);
        }
        return *this;
    }
};

// LSB-first bit writer: the order the client's bit-buffer reader takes fields out of 0x18/0x95/0x96.
struct Bits {
    std::vector<uint8_t> a;
    uint32_t nBit = 0;
    Bits & put(uint32_t v, int n) {
        for (int i = 0; i < n; i++, nBit++) {
            if (nBit / 8 >= a.size()) {
                a.push_back(0);
            }
            if ((v >> i) & 1) {
                a[nBit / 8] |= (uint8_t)(1 << (nBit % 8));
            }
        }
        return *this;
    }
};

}  // namespace
}  // namespace D2GameScmdSimpleTest

using namespace D2GameScmdSimpleTest;

TEST_CASE("d2game scmd: one-byte state commands are their opcode alone") {
    Capture c;
    // 0x00 GAMEINITDONE, 0x02 ACTINITDONE, 0x04 STARTACT, 0x05 ENDACT, 0x06 ENDGAME: size 1.
    for (uint8_t nId : {0x00, 0x02, 0x04, 0x05, 0x06}) {
        SCmd::SendStateCommand(&c.sClient, nId);
        CHECK(c.Take() == std::vector<uint8_t>{nId});
    }
    // 0x97 WEAPONSWAP, size 1.
    SCmd::SendWeaponSwitch(&c.sClient);
    CHECK(c.Take() == std::vector<uint8_t>{0x97});
}

TEST_CASE("d2game scmd: 0x03 new act packs act, map seed, area and automap") {
    Capture c;
    // 0x03 NEWACT, 12: act u8 @1, map seed u32 @2, area u16 @6, automap u32 @8 (SCmdNewAct 0045c8e0).
    SCmd::SendNewAct(&c.sClient, 0x03, 2, 0x11223344, 0x55667788, 0x0102);
    CHECK(c.Take() == Bytes().u8(0x03).u8(2).u32(0x11223344).u16(0x0102).u32(0x55667788).a);
}

TEST_CASE("d2game scmd: 0x0B unit control and other byte-int commands are six bytes") {
    Capture c;
    // D2GSPacketSrv_CMD_BYTE_INT: opcode, u8, u32 (0x0B UNITCTRL is 6 bytes).
    SCmd::SendCmdByteInt(&c.sClient, 0x0b, 0x01, 0x0a0b0c0d);
    CHECK(c.Take() == Bytes().u8(0x0b).u8(1).u32(0x0a0b0c0d).a);
    SCmd::SendCmdByteInt(&c.sClient, 0x0b, 0x1ff, -1);  // the byte argument keeps its low byte
    CHECK(c.Take() == Bytes().u8(0x0b).u8(0xff).u32(0xffffffff).a);
}

TEST_CASE("d2game scmd: 0x5F portal flags is opcode and dword") {
    Capture c;
    SCmd::SendPortalFlags(&c.sClient, 0x5f, 0xdeadbeef);
    CHECK(c.Take() == Bytes().u8(0x5f).u32(0xdeadbeef).a);
}

TEST_CASE("d2game scmd: unit change packets 0x0C to 0x10") {
    Capture c;
    // 0x0C, 9: type @1, guid @2, message @6, hit class @7, hp% @8.
    SCmd::SendUnitChange(&c.sClient, 0x0c, 1, 0x12345678, 0x0a, 0x0b, 0x80);
    CHECK(c.Take() == Bytes().u8(0x0c).u8(1).u32(0x12345678).u8(0x0a).u8(0x0b).u8(0x80).a);
    // 0x0E, 12: type, guid, message, targetable u8 @7, mode u32 @8.
    SCmd::SendUnitChangeID(&c.sClient, 0x0e, 2, 0x01020304, 3, 1, 0x00000015);
    CHECK(c.Take() == Bytes().u8(0x0e).u8(2).u32(0x01020304).u8(3).u8(1).u32(0x15).a);
    // 0x0D, 13: type, guid, message, x u16 @7, y u16 @9, hit class @11, hp% @12.
    SCmd::SendUnitChangeXY(&c.sClient, 0x0d, 0, 7, 1, 0x1388, 0x1389, 0x20, 0x40);
    CHECK(c.Take() == Bytes().u8(0x0d).u8(0).u32(7).u8(1).u16(0x1388).u16(0x1389).u8(0x20).u8(0x40).a);
    // 0x10, 16: type, guid, message, target type @7, target guid @8, x @12, y @14.
    SCmd::SendUnitChangeIDPos(&c.sClient, 0x10, 0, 9, 2, 1, 0xa0b0c0d0, 100, 200);
    CHECK(c.Take() == Bytes().u8(0x10).u8(0).u32(9).u8(2).u8(1).u32(0xa0b0c0d0).u16(100).u16(200).a);
    // 0x0F, 16: type, guid, message, x @7, y @9, hit class @11, x2 @12, y2 @14.
    SCmd::SendUnitChangeXYPos(&c.sClient, 0x0f, 1, 0x55, 0x17, 10, 20, 3, 30, 40);
    CHECK(c.Take() == Bytes().u8(0x0f).u8(1).u32(0x55).u8(0x17).u16(10).u16(20).u8(3).u16(30).u16(40).a);
}

TEST_CASE("d2game scmd: monster packets without a path 0x69 to 0x6D") {
    Capture c;
    // 0x6A, 12: guid @1, extra @5, target type @6, target guid @7, hp% @11 (D2GSReceiveNpcStateToEntity 0045cef0).
    SCmd::SendUnitChangeMonsterIDNoPath(&c.sClient, 0x6a, 0x11111111, 4, 0, 0x22222222, 0x7f);
    CHECK(c.Take() == Bytes().u8(0x6a).u32(0x11111111).u8(4).u8(0).u32(0x22222222).u8(0x7f).a);
    // 0x69, 12: guid @1, state @5, x @6, y @8, two bytes @10 (gap.md).
    SCmd::SendUnitChangeMonsterXYNoPath(&c.sClient, 0x69, 0x33, 0x0c, 0x1000, 0x2000, 0x40, 0x05);
    CHECK(c.Take() == Bytes().u8(0x69).u32(0x33).u8(0x0c).u16(0x1000).u16(0x2000).u8(0x40).u8(0x05).a);
    // 0x6C, 16: guid @1, attack @5, target type @6, target guid @7, byte @11, x @12, y @14.
    SCmd::SendUnitChangeMonsterIDPosition(&c.sClient, 0x6c, 0x44, 1, 0, 0x55, 9, 300, 400);
    CHECK(c.Take() == Bytes().u8(0x6c).u32(0x44).u8(1).u8(0).u32(0x55).u8(9).u16(300).u16(400).a);
    // 0x6B, 16: guid @1, action @5, x @6, y @8, two bytes @10, x2 @12, y2 @14.
    SCmd::SendUnitChangeMonsterXYPosition(&c.sClient, 0x6b, 0x66, 2, 1, 2, 3, 4, 5, 6);
    CHECK(c.Take() == Bytes().u8(0x6b).u32(0x66).u8(2).u16(1).u16(2).u8(3).u8(4).u16(5).u16(6).a);
    // 0x6D, 10: guid @1, x @5, y @7, hp% @9; the opcode is fixed.
    SCmd::SendUnitChangeMonsterNeutral(&c.sClient, 0x77, 0x1234, 0x5678, 0x80);
    CHECK(c.Take() == Bytes().u8(0x6d).u32(0x77).u16(0x1234).u16(0x5678).u8(0x80).a);
}

TEST_CASE("d2game scmd: 0x15 warp, 0x07/0x08 rooms, 0x09 new unit, 0x0A remove unit") {
    Capture c;
    // 0x15 WARP_XY, 11: type @1, guid @2, x @6, y @8, flag @10 (SCmdWarpXY 0045d160).
    SCmd::SendWarpXY(&c.sClient, 0x15, 0, 0xcafe, 0x13ec, 0x13f0, 1);
    CHECK(c.Take() == Bytes().u8(0x15).u8(0).u32(0xcafe).u16(0x13ec).u16(0x13f0).u8(1).a);
    // 0x07 NEWROOM / 0x08 REMOVEROOM, 6: tile x u16 @1, tile y u16 @3, level u8 @5 (the public D2GS
    // layout of 0x07/0x08; SCmdNewRoom 0045cab0 passes them on as AddRoomData(act, level, x, y)).
    SCmd::SendMapReveal(&c.sClient, 0x101, 0x0203, 0x0405);  // the level id keeps its low byte
    CHECK(c.Take() == Bytes().u8(0x07).u16(0x0203).u16(0x0405).u8(0x01).a);
    SCmd::SendRemoveRoom(&c.sClient, 4, 10, 11);
    CHECK(c.Take() == Bytes().u8(0x08).u16(10).u16(11).u8(4).a);
    // 0x09 NEWUNIT, 11: type @1, guid @2, class u8 @6, x @7, y @9.
    SCmd::SendNewUnit(&c.sClient, 0x09, 5, 0x99, 0x3b, 0x100, 0x200);
    CHECK(c.Take() == Bytes().u8(0x09).u8(5).u32(0x99).u8(0x3b).u16(0x100).u16(0x200).a);
    // 0x0A REMOVEUNIT, 6: type @1, guid @2; missiles (type 3) are never sent.
    SCmd::SendRemoveUnit(&c.sClient, 0x0a, UNIT_MONSTER, 0x42);
    CHECK(c.Take() == Bytes().u8(0x0a).u8(1).u32(0x42).a);
    SCmd::SendRemoveUnit(&c.sClient, 0x0a, UNIT_MISSILE, 0x42);
    CHECK(c.Take().empty());
}

TEST_CASE("d2game scmd: experience picks 0x1A, 0x1B or 0x1C by the delta") {
    Capture c;
    // 0x1A/0x1B carry the delta (u8/u16); 0x1C carries the absolute experience (scmd-world.md).
    SCmd::SendExperience(&c.sClient, 1000, 1000 - 0xfe);
    CHECK(c.Take() == Bytes().u8(0x1a).u8(0xfe).a);
    SCmd::SendExperience(&c.sClient, 1000, 1000 - 0xff);
    CHECK(c.Take() == Bytes().u8(0x1b).u16(0xff).a);
    SCmd::SendExperience(&c.sClient, 0x20000, 0x20000 - 0xfffe);
    CHECK(c.Take() == Bytes().u8(0x1b).u16(0xfffe).a);
    SCmd::SendExperience(&c.sClient, 0x20000, 0x20000 - 0xffff);
    CHECK(c.Take() == Bytes().u8(0x1c).u32(0x20000).a);
}

TEST_CASE("d2game scmd: control stats pick 0x1D, 0x1E or 0x1F by the value") {
    Capture c;
    // 0x1D/0x1E/0x1F STATCHANGE_CONTROL_BYTE/WORD/DWORD: 3/4/6 bytes, stat u8 @1, value @2.
    SCmd::SendSetAttribute(&c.sClient, 0x0c, 0xfe);
    CHECK(c.Take() == Bytes().u8(0x1d).u8(0x0c).u8(0xfe).a);
    SCmd::SendSetAttribute(&c.sClient, 0x0c, 0xff);
    CHECK(c.Take() == Bytes().u8(0x1e).u8(0x0c).u16(0xff).a);
    SCmd::SendSetAttribute(&c.sClient, 0x0c, 0xfffe);
    CHECK(c.Take() == Bytes().u8(0x1e).u8(0x0c).u16(0xfffe).a);
    SCmd::SendSetAttribute(&c.sClient, 0xfe, 0xffff);
    CHECK(c.Take() == Bytes().u8(0x1f).u8(0xfe).u32(0xffff).a);
}

TEST_CASE("d2game scmd: gold uses 0x19 for a small gain and the gold stat otherwise") {
    Capture c;
    // 0x19 carries a gain of 1..254; anything else is stat 14 (gold) through 0x1D/0x1E/0x1F.
    SCmd::SendStatChangeControlGoldByteDelta(&c.sClient, 101, 100);
    CHECK(c.Take() == Bytes().u8(0x19).u8(1).a);
    SCmd::SendStatChangeControlGoldByteDelta(&c.sClient, 354, 100);
    CHECK(c.Take() == Bytes().u8(0x19).u8(254).a);
    SCmd::SendStatChangeControlGoldByteDelta(&c.sClient, 100, 100);
    CHECK(c.Take() == Bytes().u8(0x1d).u8(14).u8(100).a);
    SCmd::SendStatChangeControlGoldByteDelta(&c.sClient, 50, 100);
    CHECK(c.Take() == Bytes().u8(0x1d).u8(14).u8(50).a);
    SCmd::SendStatChangeControlGoldByteDelta(&c.sClient, 1000, 100);
    CHECK(c.Take() == Bytes().u8(0x1e).u8(14).u16(1000).a);
    SCmd::SendStatChangeControlGoldByteDelta(&c.sClient, 2500000, 0);
    CHECK(c.Take() == Bytes().u8(0x1f).u8(14).u32(2500000).a);
}

TEST_CASE("d2game scmd: skill packets 0xA3, 0xAB, 0xA5, 0x20, 0x23, 0x93") {
    Capture c;
    // 0xA3 PROGRESSIVE_SKILL, 24: byte @1, skill u16 @2, level u16 @4, caster type u8 @6, u32 @7,
    // target type u8 @11, three u32 @12.
    SCmd::SendProgressiveSkill(&c.sClient, 1, 0x0102, 0x0304, 0, 0x11, 1, 0x22, 0x33, 0x44);
    CHECK(c.Take() == Bytes().u8(0xa3).u8(1).u16(0x0102).u16(0x0304).u8(0).u32(0x11).u8(1).u32(0x22).u32(0x33).u32(0x44).a);
    // 0xAB HEALTH_UPDATE, 7: type @1, guid @2, hp% @6.
    SCmd::SendHealthUpdate(&c.sClient, 1, 0xabcdef01, 0x40);
    CHECK(c.Take() == Bytes().u8(0xab).u8(1).u32(0xabcdef01).u8(0x40).a);
    // 0xA5 FORCESTOPSKILL, 8: type @1, guid @2, skill u16 @6.
    SCmd::SendForceStopSkill(&c.sClient, 0, 0x10, 0x0036);
    CHECK(c.Take() == Bytes().u8(0xa5).u8(0).u32(0x10).u16(0x36).a);
    // 0x20 STATCHANGE_PLAYER, 10: guid @1, stat u8 @5, value u32 @6.
    SCmd::SendStatChangePlayer(&c.sClient, 0x20, 0x77, 0x0c, 0x01020304);
    CHECK(c.Take() == Bytes().u8(0x20).u32(0x77).u8(0x0c).u32(0x01020304).a);
    // 0x23 SETSKILL, 13: type @1, guid @2, hand @6, skill u16 @7, owner guid @9.
    SCmd::SendSetSkill(&c.sClient, 0, 0x99, 1, 0x24, 0xffffffff);
    CHECK(c.Take() == Bytes().u8(0x23).u8(0).u32(0x99).u8(1).u16(0x24).u32(0xffffffff).a);
    // 0x93 SKILLTABBONUS, 8: guid @1, delta @5, element @6, page @7; page 4 (all) unless one is chosen.
    SCmd::SendSkillTabBonusDelta(&c.sClient, 0x55, -1, 3, 1, 2);
    CHECK(c.Take() == Bytes().u8(0x93).u32(0x55).u8(0xff).u8(3).u8(2).a);
    SCmd::SendSkillTabBonusDelta(&c.sClient, 0x55, 2, 0, 0, 2);
    CHECK(c.Take() == Bytes().u8(0x93).u32(0x55).u8(2).u8(0).u8(4).a);
}

TEST_CASE("d2game scmd: bit-packed life, mana and stamina 0x18, 0x95 and 0x96") {
    Capture c;
    // 0x18, 15 bytes: life 15, mana 15, stamina 15, life% 7, mana% 7, x 16, y 16, dx 8, dy 8 bits.
    SCmd::SendPlayerCommonStatChangeBig(&c.sClient, 0x1234, 0x0567, 0x7fff, 100, 50, 0x13ec, 0x13f0, 3, 0xfd);
    Bits b18;
    b18.put(0x18, 8).put(0x1234, 15).put(0x0567, 15).put(0x7fff, 15).put(100, 7).put(50, 7).put(0x13ec, 16).put(0x13f0, 16).put(3, 8).put(0xfd, 8);
    std::vector<uint8_t> a18 = c.Take();
    CHECK(a18.size() == 15);
    CHECK(a18 == b18.a);
    // 0x95, 13 bytes: life, mana, stamina 15 bits each, x, y 16, dx, dy 8.
    SCmd::SendPlayerCommonStatChangeMedium(&c.sClient, 40 << 8 & 0x7fff, 35, 74, 5000, 5001, 1, 2);
    Bits b95;
    b95.put(0x95, 8).put(40 << 8 & 0x7fff, 15).put(35, 15).put(74, 15).put(5000, 16).put(5001, 16).put(1, 8).put(2, 8);
    std::vector<uint8_t> a95 = c.Take();
    CHECK(a95.size() == 13);
    CHECK(a95 == b95.a);
    // 0x96, 9 bytes: stamina 15, x, y 16, dx, dy 8.
    SCmd::SendPlayerCommonStatChangeSmall(&c.sClient, 0x4321, 0xffff, 0, 0x80, 0x7f);
    Bits b96;
    b96.put(0x96, 8).put(0x4321, 15).put(0xffff, 16).put(0, 16).put(0x80, 8).put(0x7f, 8);
    std::vector<uint8_t> a96 = c.Take();
    CHECK(a96.size() == 9);
    CHECK(a96 == b96.a);
}

TEST_CASE("d2game scmd: party, trade and roster packets 0x5C, 0x77, 0x79, 0x7A, 0x81, 0x8B, 0x8E") {
    Capture c;
    // 0x5C REMOVECLIENT, 5: guid @1.
    SCmd::SendRemoveClient(&c.sClient, 0x01020304);
    CHECK(c.Take() == Bytes().u8(0x5c).u32(0x01020304).a);
    // 0x77 TRADEREQUEST, 2.
    SCmd::SendTradeRequest(&c.sClient, 0x0c);
    CHECK(c.Take() == Bytes().u8(0x77).u8(0x0c).a);
    // 0x79 TRADEGOLD, 6: owner u8 @1, gold u32 @2.
    SCmd::SendTradeGold(&c.sClient, 123456, 1);
    CHECK(c.Take() == Bytes().u8(0x79).u8(1).u32(123456).a);
    // 0x7A UPDATEPET, 13: action @1, pet type @2, class u16 @3, owner guid @5, pet guid @9.
    SCmd::SendUpdatePet(&c.sClient, 1, 7, 0x10, 0x20, 0x0123);
    CHECK(c.Take() == Bytes().u8(0x7a).u8(1).u8(7).u16(0x0123).u32(0x20).u32(0x10).a);
    // 0x81 ASSIGNMERC, 20: byte @1, merc name u16 @2, owner guid @4, merc guid @8, two seeds @12, @16.
    SCmd::SendUpdatePetParams(&c.sClient, 1, 7, 0x11, 0x22, 0x0333, 0x44, 0x55);
    CHECK(c.Take() == Bytes().u8(0x81).u8(7).u16(0x0333).u32(0x22).u32(0x11).u32(0x44).u32(0x55).a);
    // 0x8B PLAYERBUTTON, 6: guid @1, state @5.
    SCmd::SendPlayerRelationship(&c.sClient, 0xaabbccdd, 2);
    CHECK(c.Take() == Bytes().u8(0x8b).u32(0xaabbccdd).u8(2).a);
    // 0x8E LINKDEADBODY, 10: assign @1, owner guid @2, corpse guid @6.
    SCmd::SendCorpseAssign(&c.sClient, 0x10, 0x20, true);
    CHECK(c.Take() == Bytes().u8(0x8e).u8(1).u32(0x10).u32(0x20).a);
    // 0x74 ASSIGNPLAYERTOCORPSE, 10: assign @1, player guid @2, corpse guid @6; a missing unit is -1.
    SCmd::SendSynchDeadBody(&c.sClient, nullptr, nullptr, 1);
    CHECK(c.Take() == Bytes().u8(0x74).u8(1).u32(0xffffffff).u32(0xffffffff).a);
}

TEST_CASE("d2game scmd: misc fixed packets 0x11, 0x57, 0x61, 0x65, 0x7B, 0x98, 0x9B, 0xA4, 0xA7, 0xA9") {
    Capture c;
    // 0x11 UNIT_DOOVERLAY, 8: type @1, guid @2, overlay u16 @6.
    SCmd::SendUnitDoOverlay(&c.sClient, 1, 0x1234, 0x00a1);
    CHECK(c.Take() == Bytes().u8(0x11).u8(1).u32(0x1234).u16(0xa1).a);
    // 0x57 CHANGEMONSTERUNIT, 14: guid @1, kind u8 @5, name seed u16 @6, three mods u16 @8, @10, @12.
    SCmd::SendChangeMonsterUnit(&c.sClient, 0x42, 1, 0x0102, 0x0304, 0x0506, 0x0708);
    CHECK(c.Take() == Bytes().u8(0x57).u32(0x42).u8(1).u16(0x0102).u16(0x0304).u16(0x0506).u16(0x0708).a);
    // 0x61 VIDEOPLAY, 2.
    SCmd::SendCanGoToAct(&c.sClient, 3);
    CHECK(c.Take() == Bytes().u8(0x61).u8(3).a);
    // 0x65 SCOREUPDATE, 7: guid @1, kills u16 @5.
    SCmd::SendScoreUpdate(&c.sClient, 0x99, 0x1234);
    CHECK(c.Take() == Bytes().u8(0x65).u32(0x99).u16(0x1234).a);
    // 0x7B SYNCHOTKEYS, 8: slot @1, skill u16 @2 (12 bits, 0x8000 = left hand), item u32 @4.
    SCmd::SendSyncHotkeys(&c.sClient, 5, 0x36, 1, 0xffffffff);
    CHECK(c.Take() == Bytes().u8(0x7b).u8(5).u16(0x8036).u32(0xffffffff).a);
    SCmd::SendSyncHotkeys(&c.sClient, 15, 0x1fff, 0, 0x12);  // only the low 12 skill bits travel
    CHECK(c.Take() == Bytes().u8(0x7b).u8(15).u16(0x0fff).u32(0x12).a);
    // 0x98 SETSPAWNERMONSTER, 7: guid @1, class u16 @5.
    SCmd::SendSetSpawnerMonster(&c.sClient, 0x11, 0x2a);
    CHECK(c.Take() == Bytes().u8(0x98).u32(0x11).u16(0x2a).a);
    // 0x9B MERCREVIVECOST, 7: merc name u16 @1, cost u32 @3.
    SCmd::SendMercReviveCost(&c.sClient, 0x0fa0, 15000);
    CHECK(c.Take() == Bytes().u8(0x9b).u16(0x0fa0).u32(15000).a);
    // 0xA4 PRELOAD_MONSTER, 3: class u16 @1.
    SCmd::SendPreloadMonster(&c.sClient, 0x01a2);
    CHECK(c.Take() == Bytes().u8(0xa4).u16(0x01a2).a);
    // 0xA7 / 0xA9 UNITSTATE_ON_EX / OFF_EX, 7: type @1, guid @2, state u8 @6.
    SCmd::SendUnitStateOnEx(&c.sClient, 1, 0x50, 0x10b);
    CHECK(c.Take() == Bytes().u8(0xa7).u8(1).u32(0x50).u8(0x0b).a);
    SCmd::SendUnitStateOffEx(&c.sClient, 0, 0x51, 0x20);
    CHECK(c.Take() == Bytes().u8(0xa9).u8(0).u32(0x51).u8(0x20).a);
}

TEST_CASE("d2game scmd: 0x8F pong is the opcode and 32 zero bytes") {
    Capture c;
    // 0x8F PONG, 33 bytes; the server sends no payload (the send tick is not echoed).
    SCmd::SendHeartbeatPing(&c.sClient, 0x12345678);
    std::vector<uint8_t> a = c.Take();
    REQUIRE(a.size() == 33);
    CHECK(a[0] == 0x8f);
    for (size_t i = 1; i < a.size(); i++) {
        CHECK(a[i] == 0);
    }
}

TEST_CASE("d2game scmd: item packets with no unit carry type 6 and guid -1") {
    Capture c;
    // 0x42 DESTROYHANDITEM, 6: type @1, guid @2; no unit is NUM_UNITTYPE (6) and -1.
    SCmd::SendDestroyHandItem(&c.sClient, nullptr);
    CHECK(c.Take() == Bytes().u8(0x42).u8(6).u32(0xffffffff).a);
    // 0x47 ITEMUPDATEMODIFIERS, 11: type @1, byte @2, guid @3, then zeros.
    SCmd::SendItemUpdateModifiers(&c.sClient, nullptr);
    CHECK(c.Take() == Bytes().u8(0x47).u8(6).u8(0).u32(0xffffffff).u32(0).a);
    // 0x48 ITEMUPDATEREQUIREMENTSMET, 11: as 0x47 with the action byte @2.
    SCmd::SendItemUpdateRequirementsMet(&c.sClient, nullptr, 3);
    CHECK(c.Take() == Bytes().u8(0x48).u8(6).u8(3).u32(0xffffffff).u32(0).a);
    // 0x40 ITEMSETFLAG, 13: guid @1, flag u32 @5, set u32 @9.
    SCmd::SendItemSetFlag(&c.sClient, nullptr, (eD2ItemFlag)0x10, 1);
    CHECK(c.Take() == Bytes().u8(0x40).u32(0xffffffff).u32(0x10).u32(1).a);
    // 0x3F SETSPELLICON, 8: slot @1, guid @2, skill u16 @6; slot 0xff when the unit's guid is meant.
    SCmd::SendSetSpellIcon(&c.sClient, nullptr, 4, 0, 0, 0xdc);
    CHECK(c.Take() == Bytes().u8(0x3f).u8(4).u32(0).u16(0xdc).a);
    SCmd::SendSetSpellIcon(&c.sClient, nullptr, 4, 1, 0, 0xdd);
    CHECK(c.Take() == Bytes().u8(0x3f).u8(0xff).u32(0).u16(0xdd).a);
    // 0x7D SETITEMSTATE, 18: owner type @1, owner guid @2, item guid @6, state @10, broken flag @14.
    SCmd::SendSetItemBroken(&c.sClient, nullptr, nullptr, 0x100, 1);
    CHECK(c.Take() == Bytes().u8(0x7d).u8(6).u32(0xffffffff).u32(0xffffffff).u32(0x100).u32(1).a);
}

TEST_CASE("d2game scmd: 0x4D skill at a point and the 0x9A item form") {
    Capture c;
    // 0x4D SKILL_XY, 17: type @1, guid @2, skill u32 @6, level @10, x @11, y @13, u16 @15.
    SCmd::SendSkillXY(&c.sClient, 0, 0x10, 5000, 5001, 0x36, 0, 3, 0);
    CHECK(c.Take() == Bytes().u8(0x4d).u8(0).u32(0x10).u32(0x36).u8(3).u16(5000).u16(5001).u16(0).a);
    SCmd::SendSkillXY(&c.sClient, 1, 0x11, 1, 2, 0x37, 0x99, 1, 1);
    CHECK(c.Take() == Bytes().u8(0x9a).u8(1).u32(0x11).u32(0x37).u8(1).u16(1).u16(2).u16(0x99).a);
}

TEST_CASE("d2game scmd: pass-through senders queue the caller's packet unchanged") {
    Capture c;
    uint8_t aIn[0x67];
    for (size_t i = 0; i < sizeof(aIn); i++) {
        aIn[i] = (uint8_t)(0x30 + i);
    }
    struct Case {
        size_t nSize;
        uint8_t nOpcode;
    };
    // Each copies its fixed size (docs/packets.md): 0x5D 6, 0x2C 8, 0x4E 7, 0x58 7, 0x8A 6, 0x78 21,
    // 0x89 2, 0x53 10, 0x29 97, 0x5E 38, 0x52 42, 0x91 26, 0x73 32, 0x27 40, 0x5A 40.
    auto Run = [&](size_t nSize, uint8_t nOpcode, auto fnSend) {
        aIn[0] = nOpcode;
        fnSend(aIn);
        std::vector<uint8_t> a = c.Take();
        INFO("opcode " << (int)nOpcode);
        CHECK(a == std::vector<uint8_t>(aIn, aIn + nSize));
    };
    Run(6, 0x5d, [&](uint8_t * p) { SCmd::SendQuestState(&c.sClient, (D2SCmdQuestAlertStrc *)p); });
    Run(8, 0x2c, [&](uint8_t * p) { SCmd::SendPlaySound(&c.sClient, (D2SCmdPlaySoundStrc *)p); });
    Run(7, 0x4e, [&](uint8_t * p) { SCmd::SendAddToMercenaryList(&c.sClient, (D2SCmdAddToMercenaryListStrc *)p); });
    Run(7, 0x58, [&](uint8_t * p) { SCmd::SendItemAccept(&c.sClient, (D2SCmdItemAcceptStrc *)p); });
    Run(6, 0x8a, [&](uint8_t * p) { SCmd::SendNpcWantsInteract(&c.sClient, (D2SCmdNpcHailStartStrc *)p); });
    Run(21, 0x78, [&](uint8_t * p) { SCmd::SendTradeName(&c.sClient, (D2SCmdTradeNameStrc *)p); });
    Run(2, 0x89, [&](uint8_t * p) { SCmd::SendQuestEventTrigger(&c.sClient, (D2SCmdQuestEventTriggerStrc *)p); });
    Run(10, 0x53, [&](uint8_t * p) { SCmd::SendActTimeOfDay(&c.sClient, (D2SCmdActTimeOfDayStrc *)p); });
    Run(97, 0x29, [&](uint8_t * p) { SCmd::SendGameQuestRecord(&c.sClient, p); });
    Run(38, 0x5e, [&](uint8_t * p) { SCmd::SendQuestPickS(&c.sClient, (D2SCmdQuestPicksStrc *)p); });
    Run(42, 0x52, [&](uint8_t * p) { SCmd::SendPlayerQuestLog(&c.sClient, p); });
    Run(26, 0x91, [&](uint8_t * p) { SCmd::SendWelcomeBack(&c.sClient, (D2SCmdWelcomeBackStrc *)p); });
    Run(32, 0x73, [&](uint8_t * p) { SCmd::SendMissileData(&c.sClient, (D2SCmdCreateMissileStrc *)p); });
    Run(40, 0x27, [&](uint8_t * p) { SCmd::SendNpcInfo(&c.sClient, (D2SCmdPresetTalkStrc *)p); });
    Run(3, 0x54, [&](uint8_t * p) { SCmd::QueueThreeBytePacket(&c.sClient, p); });
    // 0x50 QUESTDATA, 15 bytes copied from the caller's packet.
    Run(15, 0x50, [&](uint8_t * p) { SCmd::SendQuestSpecial(&c.sClient, (D2SCmdQuestDataStrc *)p); });
    // 0x63 WAYPOINTMENU, 21 bytes.
    Run(21, 0x63, [&](uint8_t * p) { SCmd::SendWaypointList(&c.sClient, (D2SCmdWaypointListStrc *)p); });
    // 0x5A SYSTEMMSG, 40 bytes; its first name must be a terminated string of under 16.
    memset(aIn + 8, 0, 16);
    memcpy(aIn + 8, "Name", 4);
    Run(40, 0x5a, [&](uint8_t * p) { SCmd::SendSystemMsg(&c.sClient, (D2SCmdSystemMsgStrc *)p); });
}

TEST_CASE("d2game scmd: 0x26 chat is the header, the name and the message, each terminated") {
    Capture c;
    // 0x26 CHATSTART: 10-byte header (type, language, subtype, guid u32, colour, subcolour), then
    // name + NUL and message + NUL (docs: size 10 + strlen(name)+1 + strlen(msg)+1).
    std::vector<uint8_t> aIn(0x1a + 256, 0);
    aIn[0] = 0x26;
    aIn[1] = 1;
    aIn[2] = 0;
    aIn[3] = 2;
    aIn[4] = 0x78;
    aIn[5] = 0x56;
    aIn[6] = 0x34;
    aIn[7] = 0x12;
    aIn[8] = 5;
    aIn[9] = 6;
    memcpy(&aIn[0x0a], "Bob", 3);
    memcpy(&aIn[0x1a], "hello there", 11);
    SCmd::SendChatStart(&c.sClient, (D2SCmdChatStartStrc *)aIn.data());
    Bytes e;
    e.u8(0x26).u8(1).u8(0).u8(2).u32(0x12345678).u8(5).u8(6);
    for (const char * s = "Bob"; *s; s++) {
        e.u8(*s);
    }
    e.u8(0);
    for (const char * s = "hello there"; *s; s++) {
        e.u8(*s);
    }
    e.u8(0);
    CHECK(c.Take() == e.a);
}

TEST_CASE("d2game scmd: 0x59 new player unit carries guid, class, name and position") {
    ENGINE_TEST_REQUIRE_DATA();  // looks the guid up in the client's game
    Capture c;
    c.sClient.pGame = EngineTest::SharedGame();
    REQUIRE(c.sClient.pGame != nullptr);
    // 0x59 NEWPLAYERUNIT, 26: guid @1, class @5, name[16] @6, x @22, y @24 (SCmdNewPlayerUnit 0045e4c0).
    char szName[16] = "Somebody";
    SCmd::SendAssignPlayer(&c.sClient, 0x7ffffff0, 3, szName, 5100, 5200);
    CHECK(c.Take() == Bytes().u8(0x59).u32(0x7ffffff0).u8(3).str("Somebody", 16).u16(5100).u16(5200).a);
}

TEST_CASE("d2game scmd: 0x01 new game reports difficulty, arena flags, expansion and ladder") {
    ENGINE_TEST_REQUIRE_DATA();
    ::SGAMEDATA * pGame = EngineTest::SharedGame();
    REQUIRE(pGame != nullptr);
    Capture c;
    // 0x01 NEWGAME, 8: difficulty @1, arena flags u32 @2, expansion @6, ladder @7. The shared game is
    // normal (0), expansion, not ladder; its arena flags carry the expansion bit 0x100000.
    SCmd::SendNewGame(&c.sClient, 0x01, pGame);
    std::vector<uint8_t> a = c.Take();
    REQUIRE(a.size() == 8);
    CHECK(a[0] == 0x01);
    CHECK(a[1] == 0);
    const uint32_t nArenaFlags = a[2] | a[3] << 8 | a[4] << 16 | (uint32_t)a[5] << 24;
    CHECK((nArenaFlags & 0x100000) != 0);
    CHECK(a[6] == 1);
    CHECK(a[7] == 0);
}
