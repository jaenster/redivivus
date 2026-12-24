// Redivivus' own code, not recovered from any Blizzard binary.
//
// Server-to-client senders that read a player, its client or its items (cases of
// redivivus_engine_test): a TestPlayer (player_fixture.h) joins the shared game, the case drains the
// join traffic, calls one sender and compares the queued bytes with the layout the 1.14d client reads
// (sizes from docs/packets.md, offsets from docs/packets/scmd-*.md). Also the client record's own
// accessors in Clients.cpp, checked as round trips and against the client tables they maintain.
#include "Redivivus/Server/test/engine/d2game_players/player_fixture.h"

#include "Source/globals/globals.h"
#include "Source/D2Client/SCLIENT.h"
#include "Source/D2Client/Game/Game/SGAMEDATA.h"
#include "Source/D2Common/D2UnitStrc.h"
#include "Source/D2Common/Inventory/Inventory.h"
#include "Source/D2Common/Stats/StatsEx.h"
#include "Source/D2Common/Units/Units.h"
#include "Source/D2Game/Game/Clients.h"
#include "Source/D2Game/Game/SCmd.h"
#include "Source/D2Game/Unit/SUnit.h"
#include "Source/D2Headers/D2UnitAccess.h"
#include "Redivivus/Server/test/engine/engine_test.h"
#include "Source/D2Headers/D2OriginalLimits.h"

#include <string.h>

#include <vector>

namespace D2GameScmdPlayerTest {
namespace {

namespace SCmd = D2Game::GAME::SCmd;
namespace Clients = D2Game::GAME::Clients;
using D2GamePlayersTest::ReadU16;
using D2GamePlayersTest::ReadU32;
using D2GamePlayersTest::TestPlayer;

struct Bytes {
    std::vector<uint8_t> a;
    Bytes & u8(uint32_t v) {
        a.push_back((uint8_t)v);
        return *this;
    }
    Bytes & u16(uint32_t v) { return u8(v).u8(v >> 8); }
    Bytes & u32(uint32_t v) { return u16(v).u16(v >> 16); }
};

std::vector<UNIT *> Items(UNIT * pUnit) {
    std::vector<UNIT *> a;
    for (UNIT * p = D2Common::INVENTORY::Inventory::GetFirstItem(pUnit->pInventory); p; p = D2Common::INVENTORY::Inventory::GetNextItem(p)) {
        a.push_back(p);
    }
    return a;
}

}  // namespace
}  // namespace D2GameScmdPlayerTest

using namespace D2GameScmdPlayerTest;

TEST_CASE("d2game scmd: 0x94 all skills lists every skill the player has, three bytes each") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer t(1, "ScmdSkills");
    REQUIRE(t.Ok());
    t.Drain();
    SCmd::SendSetAllSkills(t.pClient, t.pUnit);
    const std::vector<uint8_t> a = t.Drain();
    // 0x94 SETALLSKILLS: count u8 @1, guid u32 @2, count x {skill u16, level u8}; the client sizes it
    // 3*(count+2) (docs/packets.md).
    REQUIRE(a.size() >= 6);
    CHECK(a[0] == 0x94);
    CHECK(a.size() == 3u * (a[1] + 2u));
    CHECK(ReadU32(&a[2]) == UnitGetId(t.pUnit));
    // Every character can Attack (skill 0) and Throw (2) from the start (Skills.txt, the class-less rows).
    bool bAttack = false;
    bool bThrow = false;
    for (size_t i = 6; i + 3 <= a.size(); i += 3) {
        bAttack = bAttack || ReadU16(&a[i]) == 0;
        bThrow = bThrow || ReadU16(&a[i]) == 2;
    }
    CHECK(bAttack);
    CHECK(bThrow);
}

TEST_CASE("d2game scmd: 0x5B player join names the player, its level and no party") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer t(3, "ScmdJoiner");
    REQUIRE(t.Ok());
    t.Drain();
    SCmd::SendPlayerJoin(t.pClient, t.pUnit, t.pClient);
    const std::vector<uint8_t> a = t.Drain();
    // 0x5B NEWCLIENT: length u16 @1, guid @3, class @7, name[16] @8, level u16 @0x18, party u16
    // @0x1A, guild flags u16 @0x20, guild tag and guild name as strings from 0x22. No guild: two empty
    // strings, so 0x24 bytes. No party is party id 0xffff.
    REQUIRE(a.size() >= 0x24);
    CHECK(a[0] == 0x5b);
    CHECK(ReadU16(&a[1]) == 0x24);
    CHECK(ReadU32(&a[3]) == UnitGetId(t.pUnit));
    CHECK(a[7] == 3);
    CHECK(strcmp((const char *)&a[8], "ScmdJoiner") == 0);
    CHECK(ReadU16(&a[0x18]) == 1);
    CHECK(ReadU16(&a[0x1a]) == 0xffff);
    CHECK(ReadU16(&a[0x20]) == 0);
    CHECK(a[0x22] == 0);
    CHECK(a[0x23] == 0);
}

TEST_CASE("d2game scmd: the 0x5B guild strings follow each other and set the length") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer t(0, "ScmdGuild");
    REQUIRE(t.Ok());
    char szTag[4] = "ABC";
    char szName[28] = "The Guild";
    Clients::SetGuildTag(t.pClient, szTag);
    Clients::SetGuildName(t.pClient, szName);
    Clients::SetGuildFlags(t.pClient, 0x0102);
    t.Drain();
    SCmd::SendPlayerJoin(t.pClient, t.pUnit, t.pClient);
    const std::vector<uint8_t> a = t.Drain();
    // 0x22 + "ABC\0" + "The Guild\0" = 0x22 + 4 + 10.
    REQUIRE(a.size() >= 0x30);
    CHECK(ReadU16(&a[1]) == 0x30);
    CHECK(ReadU16(&a[0x20]) == 0x0102);
    CHECK(memcmp(&a[0x22], "ABC\0The Guild\0", 14) == 0);
}

TEST_CASE("d2game scmd: roster, flags and party packets 0x75, 0x8C and 0x8D go to the unit's client") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer t(2, "ScmdRoster");
    REQUIRE(t.Ok());
    const uint32_t nGuid = UnitGetId(t.pUnit);
    t.Drain();
    // 0x75 UPDATEROSTER, 13: guid @1, party u16 @5, level u16 @7, flags u16 @9, partied u16 @11.
    SCmd::SendUpdateRoster(t.pUnit, t.pUnit);
    std::vector<uint8_t> a = t.Drain();
    REQUIRE(a.size() == 13);
    CHECK(a[0] == 0x75);
    CHECK(ReadU32(&a[1]) == nGuid);
    CHECK(ReadU16(&a[5]) == 0xffff);
    CHECK(ReadU16(&a[7]) == 1);
    // 0x8C PLAYERFLAGS, 11: guid @1, other guid @5, flags u16 @9.
    SCmd::SendPlayerFlags(t.pUnit, 0x11, 0x22, 0x0008);
    CHECK(t.Drain() == Bytes().u8(0x8c).u32(0x11).u32(0x22).u16(8).a);
    // 0x8D PLAYERPARTY, 7: guid @1, party u16 @5.
    SCmd::SendPlayerParty(t.pUnit, t.pUnit);
    CHECK(t.Drain() == Bytes().u8(0x8d).u32(nGuid).u16(0xffff).a);
    // The broadcast forms send the same packet to every player in the game, so to this one.
    SCmd::SendAssignPlayerToPartySender(t.pGame, t.pUnit);
    CHECK(t.Drain() == Bytes().u8(0x8d).u32(nGuid).u16(0xffff).a);
    SCmd::SendRelationshipUpdateSender(t.pGame, 0x33, 0x44, 0x0001);
    CHECK(t.Drain() == Bytes().u8(0x8c).u32(0x33).u32(0x44).u16(1).a);
    SCmd::SendCorpseAssignSender(t.pGame, 0x55, 0x66, true);
    CHECK(t.Drain() == Bytes().u8(0x8e).u8(1).u32(0x55).u32(0x66).a);
}

TEST_CASE("d2game scmd: merc stat packets 0x9E to 0xA2 pick their size from the value") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer t(4, "ScmdMercStat");
    REQUIRE(t.Ok());
    const uint32_t nGuid = UnitGetId(t.pUnit);
    t.Drain();
    // 0x9E/0x9F/0xA0 STATCHANGE_MONSTER: stat u8 @1, guid u32 @2, value u8/u16/u32 @6 (7/8/10 bytes).
    SCmd::SendMercAttribute(t.pClient, t.pUnit, 0x0c, 0xfe);
    CHECK(t.Drain() == Bytes().u8(0x9e).u8(0x0c).u32(nGuid).u8(0xfe).a);
    SCmd::SendMercAttribute(t.pClient, t.pUnit, 0x0c, 0xff);
    CHECK(t.Drain() == Bytes().u8(0x9f).u8(0x0c).u32(nGuid).u16(0xff).a);
    SCmd::SendMercAttribute(t.pClient, t.pUnit, 0x0d, 0x12345);
    CHECK(t.Drain() == Bytes().u8(0xa0).u8(0x0d).u32(nGuid).u32(0x12345).a);
    // 0xA1/0xA2: the experience gained (new - old) as u8/u16 (7/8 bytes); larger gains use 0xA0.
    SCmd::SendMercExperience(t.pClient, t.pUnit, 0x0d, 1000, 1000 + 0xfe);
    CHECK(t.Drain() == Bytes().u8(0xa1).u8(0x0d).u32(nGuid).u8(0xfe).a);
    SCmd::SendMercExperience(t.pClient, t.pUnit, 0x0d, 1000, 1000 + 0x1234);
    CHECK(t.Drain() == Bytes().u8(0xa2).u8(0x0d).u32(nGuid).u16(0x1234).a);
    SCmd::SendMercExperience(t.pClient, t.pUnit, 0x0d, 1000, 1000 + 0x10000);
    std::vector<uint8_t> a = t.Drain();
    REQUIRE(a.size() == 10);
    CHECK(a[0] == 0xa0);
    CHECK(ReadU32(&a[2]) == nGuid);
}

TEST_CASE("d2game scmd: skill level 0x21, item skill 0x22 and skill on a unit 0x4C") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer t(1, "ScmdSkillLvl");
    REQUIRE(t.Ok());
    const uint32_t nGuid = UnitGetId(t.pUnit);
    t.Drain();
    // 0x21 SETSKILLLEVEL, 12: type @1, remove @2, guid @3, skill u16 @7, base level @9, bonus @10.
    SCmd::SendSetSkillLevel(t.pClient, t.pUnit, 0x24, 3, 0);
    std::vector<uint8_t> a = t.Drain();
    REQUIRE(a.size() == 12);
    CHECK(a[0] == 0x21);
    CHECK(a[1] == 0);
    CHECK(a[2] == 0);
    CHECK(ReadU32(&a[3]) == nGuid);
    CHECK(ReadU16(&a[7]) == 0x24);
    CHECK(a[9] == 3);
    // 0x22 SETSKILLITEMREFS, 12: type @1, guid @3, skill @7, quantity @9, body flag @11 (0: the
    // player is not a dead body).
    SCmd::SendUpdateItemSkill(t.pClient, 0, (int32_t)nGuid, (eD2Skills)0xdc, 7);
    a = t.Drain();
    REQUIRE(a.size() == 12);
    CHECK(a[0] == 0x22);
    CHECK(ReadU32(&a[3]) == nGuid);
    CHECK(ReadU16(&a[7]) == 0xdc);
    CHECK(a[9] == 7);
    CHECK(a[11] == 0);
    // 0x4C SKILL_ID, 16: type @1, guid @2, skill u16 @6, level @8, target type @9, target guid @10,
    // u16 @14. An unknown target and a target in the player's own room both get the guid form.
    SCmd::SendUnitCastSkillTarget0x4DUnitCastSkillXY(t.pClient, 0, nGuid, 1, 0x7fff0000, 0x36, 0, 2, 0);
    CHECK(t.Drain() == Bytes().u8(0x4c).u8(0).u32(nGuid).u16(0x36).u8(2).u8(1).u32(0x7fff0000).u16(0).a);
    SCmd::SendUnitCastSkillTarget0x4DUnitCastSkillXY(t.pClient, 0, nGuid, 0, nGuid, 0x37, 5, 1, 1);
    CHECK(t.Drain() == Bytes().u8(0x99).u8(0).u32(nGuid).u16(0x37).u8(1).u8(0).u32(nGuid).u16(5).a);
}

TEST_CASE("d2game scmd: unit forms of the hand-item and modifier packets carry the player") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer t(5, "ScmdHand");
    REQUIRE(t.Ok());
    const uint32_t nGuid = UnitGetId(t.pUnit);
    t.Drain();
    SCmd::SendDestroyHandItem(t.pClient, t.pUnit);
    CHECK(t.Drain() == Bytes().u8(0x42).u8(0).u32(nGuid).a);
    SCmd::SendItemUpdateModifiers(t.pClient, t.pUnit);
    CHECK(t.Drain() == Bytes().u8(0x47).u8(0).u8(0).u32(nGuid).u32(0).a);
    SCmd::SendItemUpdateRequirementsMet(t.pClient, t.pUnit, 1);
    CHECK(t.Drain() == Bytes().u8(0x48).u8(0).u8(1).u32(nGuid).u32(0).a);
    SCmd::SendSetSpellIcon(t.pClient, t.pUnit, 3, 0, 0, 0xdc);
    CHECK(t.Drain() == Bytes().u8(0x3f).u8(3).u32(nGuid).u16(0xdc).a);
    SCmd::SendSetSpellIcon(t.pClient, t.pUnit, 3, 1, 0, 0xdc);
    CHECK(t.Drain() == Bytes().u8(0x3f).u8(0xff).u32(nGuid).u16(0xdc).a);
    SCmd::SendSynchDeadBody(t.pClient, t.pUnit, t.pUnit, 0);
    CHECK(t.Drain() == Bytes().u8(0x74).u8(0).u32(nGuid).u32(nGuid).a);
}

TEST_CASE("d2game scmd: item senders 0x9D and 0x9C head each starter item's bitstream") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer t(0, "ScmdItems");
    REQUIRE(t.Ok());
    const uint32_t nGuid = UnitGetId(t.pUnit);
    const std::vector<UNIT *> aItems = Items(t.pUnit);
    REQUIRE(!aItems.empty());
    t.Drain();
    // 0x9D ITEMUNITEX: action @1, length @2 (the whole packet), component @3, item guid @4, owner type
    // @8, owner guid @9, bitstream from 13. One packet per call for an item with nothing socketed.
    typedef void(__fastcall * UnitExSender)(SCLIENT *, UNIT *, UNIT *, eD2ItemFlag);
    struct UnitEx {
        UnitExSender fn;
        uint8_t nAction;
    };
    const UnitEx aUnitEx[] = {
        {SCmd::SendItemEquip, 6},          {SCmd::SendIndirectSwapBodyItem, 7}, {SCmd::SendItemUnequip, 8},
        {SCmd::SendItemSwapBodyItem, 9},   {SCmd::SendItemAutoUnequip, 0x11},   {SCmd::SendItemInSocket, 0x13},
        {SCmd::SendItemMoveToBodyLoc, 0x14}, {SCmd::SendUpdateItemPacket, 0x15}, {SCmd::SendItemCopyToCursor, 0x16},
        {SCmd::SendItemWeaponSwitch, 0x17},
    };
    for (UNIT * pItem : aItems) {
        const uint32_t nItemGuid = UnitGetId(pItem);
        for (const UnitEx & u : aUnitEx) {
            u.fn(t.pClient, t.pUnit, pItem, (eD2ItemFlag)0);
            const std::vector<uint8_t> a = t.Drain();
            INFO("action " << (int)u.nAction << " item " << nItemGuid);
            REQUIRE(a.size() > 13);
            CHECK(a[0] == 0x9d);
            CHECK(a[1] == u.nAction);
            CHECK(a[2] == a.size());
            CHECK(ReadU32(&a[4]) == nItemGuid);
            CHECK(a[8] == 0);
            CHECK(ReadU32(&a[9]) == nGuid);
        }
        // 0x9C ITEMEX: action @1, length @2, category @3, item guid @4, bitstream from 8. The same item
        // serialises to the same bitstream in both forms.
        SCmd::SendItemEquip(t.pClient, t.pUnit, pItem, (eD2ItemFlag)0);
        const std::vector<uint8_t> a9d = t.Drain();
        typedef void(__fastcall * ExSender)(SCLIENT *, UNIT *, UNIT *, eD2ItemFlag);
        struct Ex {
            ExSender fn;
            uint8_t nAction;
        };
        const Ex aEx[] = {
            {SCmd::SendItemDroppedToGround, 2}, {SCmd::SendItemOnGround, 3},     {SCmd::SendItemPutInContainer, 4},
            {SCmd::SendItemAddQuantity, 0x0a},  {SCmd::SendItemSwapInContainer, 0x0d}, {SCmd::SendItemPutInBelt, 0x0e},
            {SCmd::SendItemRemoveFromBelt, 0x0f}, {SCmd::SendItemSwapInBelt, 0x10},
        };
        for (const Ex & e : aEx) {
            e.fn(t.pClient, t.pUnit, pItem, (eD2ItemFlag)0);
            const std::vector<uint8_t> a = t.Drain();
            INFO("0x9c action " << (int)e.nAction << " item " << nItemGuid);
            REQUIRE(a.size() > 8);
            CHECK(a[0] == 0x9c);
            CHECK(a[1] == e.nAction);
            CHECK(a[2] == a.size());
            CHECK(ReadU32(&a[4]) == nItemGuid);
            CHECK(a.size() - 8 == a9d.size() - 13);
            CHECK(std::vector<uint8_t>(a.begin() + 8, a.end()) == std::vector<uint8_t>(a9d.begin() + 13, a9d.end()));
        }
        SCmd::SendItemAddToGround(t.pClient, pItem, (eD2ItemFlag)0);
        std::vector<uint8_t> a = t.Drain();
        REQUIRE(a.size() > 8);
        CHECK(a[1] == 0);
        SCmd::SendItemToCursor(t.pClient, t.pUnit, pItem);
        a = t.Drain();
        REQUIRE(a.size() > 8);
        CHECK(a[1] == 0x12);
        SCmd::SendItemHandleInShop(t.pClient, t.pUnit, pItem, '8');
        a = t.Drain();
        REQUIRE(a.size() > 8);
        CHECK(a[1] == 0x0b);
        SCmd::SendItemHandleInShop(t.pClient, t.pUnit, pItem, '9');
        a = t.Drain();
        REQUIRE(a.size() > 8);
        CHECK(a[1] == 0x0c);
        // Other shop actions send nothing.
        SCmd::SendItemHandleInShop(t.pClient, t.pUnit, pItem, 'A');
        CHECK(t.Drain().empty());
        // 0x3E ITEMUPDATESTAT: 34 bytes queued; byte 1 is the bitstream length + 2 (scmd-world.md).
        SCmd::SendUpdateItemStats(t.pClient, pItem, 0, 0x46, 5, 0);
        a = t.Drain();
        REQUIRE(a.size() == 34);
        CHECK(a[0] == 0x3e);
        CHECK(a[1] >= 3);
        CHECK(a[1] <= 34);
        for (size_t i = a[1]; i < a.size(); i++) {
            CHECK(a[i] == 0);
        }
        // 0x40 / 0x7D with the item's guid.
        SCmd::SendItemSetFlag(t.pClient, pItem, (eD2ItemFlag)0x10, 0);
        CHECK(t.Drain() == Bytes().u8(0x40).u32(nItemGuid).u32(0x10).u32(0).a);
        SCmd::SendSetItemBroken(t.pClient, t.pUnit, pItem, 0, 0);
        CHECK(t.Drain() == Bytes().u8(0x7d).u8(0).u32(nGuid).u32(nItemGuid).u32(0).u32(0).a);
    }
}

TEST_CASE("d2game scmd: 0x3E item stat size grows with the stat value and the layer") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer t(0, "ScmdItemStat");
    REQUIRE(t.Ok());
    t.Drain();
    // The value and the guid travel in as few bits as fit, the layer in 8 or 16 bits: a bigger value or
    // a layer >= 0x100 can only make the declared length (byte 1) grow, never shrink.
    SCmd::SendUpdateItemStats(t.pClient, t.pUnit, 1, 0x10, 1, 0);
    const std::vector<uint8_t> aSmall = t.Drain();
    SCmd::SendUpdateItemStats(t.pClient, t.pUnit, 1, 0x10, 0x7fffffff, 0);
    const std::vector<uint8_t> aBigValue = t.Drain();
    SCmd::SendUpdateItemStats(t.pClient, t.pUnit, 1, 0x10, 1, 0x1234);
    const std::vector<uint8_t> aBigLayer = t.Drain();
    REQUIRE(aSmall.size() == 34);
    REQUIRE(aBigValue.size() == 34);
    REQUIRE(aBigLayer.size() == 34);
    CHECK(aBigValue[1] > aSmall[1]);
    CHECK(aBigLayer[1] > aSmall[1]);
}

TEST_CASE("d2game scmd: 0x82 portal ownership sends nothing for an unknown portal") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer t(0, "ScmdPortal");
    REQUIRE(t.Ok());
    t.Drain();
    SCmd::SendPortalOwnership(t.pGame, t.pClient, 0x7ffffff0, 1);
    CHECK(t.Drain().empty());
}

TEST_CASE("d2game clients: guild, hotkey, golem and status fields round trip") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer t(6, "ClientFields");
    REQUIRE(t.Ok());
    SCLIENT * c = t.pClient;
    char szTag[4] = "XYZ";
    char szOut[32];
    Clients::SetGuildTag(c, szTag);
    memset(szOut, 0, sizeof(szOut));
    Clients::GetGuildTag(c, szOut);
    CHECK(strcmp(szOut, "XYZ") == 0);
    char szName[28] = "Guild Name";
    Clients::SetGuildName(c, szName);
    memset(szOut, 0, sizeof(szOut));
    Clients::GetGuildName(c, szOut);
    CHECK(strcmp(szOut, "Guild Name") == 0);
    Clients::SetGuildFlags(c, 0x1234);
    CHECK(Clients::GetGuildFlags(c) == 0x1234);
    Clients::SetGuildInfo(c, 1, 2, 3);
    uint8_t n1 = 0, n2 = 0, n3 = 0;
    Clients::GetGuildInfo(c, &n1, &n2, &n3);
    CHECK(n1 == 1);
    CHECK(n2 == 2);
    CHECK(n3 == 3);
    // Hotkeys: a new client has all 16 slots unbound (skill -1, item -1).
    int nSkill = 0;
    uint32_t nHand = 0;
    int nItem = 0;
    Clients::GetHotKey(c, 15, &nSkill, &nHand, &nItem);
    CHECK(nSkill == -1);
    CHECK(nItem == -1);
    Clients::SetGotkeyInfo(c, 4, 0x36, 1, 0x99);
    Clients::GetHotKey(c, 4, &nSkill, &nHand, &nItem);
    CHECK(nSkill == 0x36);
    CHECK(nHand == 1);
    CHECK(nItem == 0x99);
    Clients::SetGotkeyInfo(c, 4, 0xffff, 0, -1);
    Clients::SetGolem(c, 0x77);
    CHECK(Clients::GetGolemGUID(c) == 0x77);
    Clients::SetGolem(c, -1);
    Clients::SetCreateTime(c, 123456);
    CHECK(Clients::GetCreateTime(c) == 123456);
    Clients::SetExperienceLoss(c, 500);
    CHECK(Clients::GetExperienceLoss(c) == 500);
    Clients::SetExperienceLoss(c, 0);
    Clients::SetWeaponSwap(c, 1);
    CHECK(Clients::HasWeaponSwapped(c) == 1);
    Clients::SetWeaponSwap(c, 0);
    Clients::SetUnk0x1AD(c, 9);
    CHECK(Clients::GetUnk0x1AD(c) == 9);
    uint32_t nRealm = 0;
    Clients::SetRealm(c, 0xabc);
    Clients::GetRealm(c, &nRealm);
    CHECK(nRealm == 0xabc);
    Clients::SetRealm(c, 0);
    char szAccount[32] = {0};
    Clients::GetAccountName(c, szAccount);
    CHECK(strcmp(szAccount, "test") == 0);
    CHECK(strcmp(Clients::GetCharName(c), "ClientFields") == 0);
    CHECK(Clients::GetClientNo(c) == (int32_t)t.nClientId);
    CHECK(Clients::GetPlayerClassId(c) == 6);
    CHECK(Clients::ReturnFFFFFFFF(c) == -1);
    CHECK(Clients::GetGame(c) == t.pGame);
    CHECK(Clients::GetAct(c) == 0);
    CHECK(Clients::GetRoom(c) == D2Common::Units::UnitGetRoom(t.pUnit));
}

TEST_CASE("d2game clients: status flags and quest progress") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer t(6, "ClientStatus");
    REQUIRE(t.Ok());
    SCLIENT * c = t.pClient;
    // The fixture joins as an expansion character: status bit 0x20.
    CHECK(Clients::ClientTestFlag(c, 0x20) == 0x20);
    CHECK(Clients::ClientTestFlag(c, SAVE_FLAG_HARDCORE) == 0);
    Clients::SetFlagIf(c, 0x04, 1);
    CHECK(Clients::ClientTestFlag(c, SAVE_FLAG_HARDCORE) == 0x04);
    Clients::SetFlagIf(c, 0x04, 0);
    CHECK(Clients::ClientTestFlag(c, SAVE_FLAG_HARDCORE) == 0);
    // Progress (status bits 8-12) is acts completed: 5 per difficulty with the expansion. It only rises.
    Clients::SetClientStatus(c, 3, 1);
    CHECK(((Clients::GetCharacterStatus(c) >> 8) & 0x1f) == 8);
    Clients::SetClientStatus(c, 1, 0);
    CHECK(((Clients::GetCharacterStatus(c) >> 8) & 0x1f) == 8);
    CHECK((Clients::GetCharacterStatus(c) & 0x20) == 0x20);
    Clients::SetFileFlags(c, 0x20);
    CHECK(Clients::GetCharacterStatus(c) == 0x20);
}

TEST_CASE("d2game clients: the id and name tables find the joined client") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer t(1, "ClientLookup");
    REQUIRE(t.Ok());
    CHECK(Clients::IsClientInGame(t.pGame, (int32_t)t.nClientId));
    CHECK(!Clients::IsClientInGame(t.pGame, 0x7fffffff));
    CHECK(Clients::GetClientFromGmeByClientId(t.pGame, (int32_t)t.nClientId) == t.pClient);
    char szName[16] = "clientlookup";  // the name table compares case-insensitively
    CHECK(Clients::GetClientId(szName) == (int32_t)t.nClientId);
    char szOut[16] = {0};
    CHECK(Clients::IsCharacterNameFree(szName, szOut) == 0);
    CHECK(strcmp(szOut, "ClientLookup") == 0);
    char szOther[16] = "NoSuchPlayer";
    CHECK(Clients::IsCharacterNameFree(szOther, nullptr) == 1);
    CHECK(Clients::GetClientId(szOther) == 0);
    memset(szOut, 0, sizeof(szOut));
    CHECK(Clients::GetPlayerNameByClientId((int32_t)t.nClientId, szOut) == 0);
    CHECK(strcmp(szOut, "ClientLookup") == 0);
    CHECK(Clients::GetPlayerNameByClientId(0x7ffffffe, nullptr) == 1);
    // ClientOpenFromId holds the id table's lock on success; LeaveCriticalSectionClientById drops it.
    CHECK(Clients::ClientOpenFromId(t.nClientId) == t.pClient);
    Clients::LeaveCriticalSectionClientById(t.nClientId);
    CHECK(Clients::ClientOpenFromId(0x7ffffffd) == nullptr);
    // The fixture leaves the client fully joined, connection state 4.
    CHECK(Clients::QServerIsClientAllowedToJoin(t.nClientId, 4) == 1);
    CHECK(Clients::QServerIsClientAllowedToJoin(t.nClientId, 3) == 0);
    bool bFound = false;
    for (SCLIENT * p = Clients::GetFirstClientOfGame(t.pGame); p; p = Clients::GetNext(p)) {
        bFound = bFound || p == t.pClient;
    }
    CHECK(bFound);
    CHECK(Clients::ClientGetControlUnit(t.pClient, 0) == t.pUnit);
    CHECK(Clients::IsUnitNearClient(t.pUnit, t.pClient));
}

TEST_CASE("d2game clients: save data arrives in chunks and completes at the total size") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer t(1, "ClientSaveBuf");
    REQUIRE(t.Ok());
    const std::vector<uint8_t> aSave = t.Save();
    REQUIRE(aSave.size() > 0x100);
    // AccumulateSaveData appends chunks to the client's save buffer and reports completion (1) only
    // with the last one, when it marks the save received (client flag 8).
    const uint32_t nTotal = (uint32_t)aSave.size();
    const uint32_t nHalf = nTotal / 2;
    CHECK(Clients::AccumulateSaveData(t.nClientId, (void *)aSave.data(), nHalf, nTotal, 0, 0, 0) == 0);
    CHECK((t.pClient->fClientFlags & 8) == 0);
    CHECK(Clients::AccumulateSaveData(t.nClientId, (void *)(aSave.data() + nHalf), nTotal - nHalf, nTotal, 0, 0, 0) == 1);
    CHECK((t.pClient->fClientFlags & 8) == 8);
    CHECK(Clients::GetSaveGameSize(t.pClient) == nTotal);
    CHECK(memcmp(Clients::GetSaveGame(t.pClient), aSave.data(), nTotal) == 0);
    // An unknown client id accepts nothing.
    CHECK(Clients::AccumulateSaveData(0x7ffffffc, (void *)aSave.data(), 4, nTotal, 0, 0, 0) == 0);
    // HasSaveData needs both a buffer and the transfer flag (0x10) ResetSaveTransferState sets.
    CHECK(!Clients::HasSaveData(t.pClient));
    Clients::ResetSaveTransferState(t.pClient);
    CHECK(Clients::HasSaveData(t.pClient));
    Clients::DeleteCurrentSave(t.pClient);
    CHECK(Clients::GetSaveGame(t.pClient) == nullptr);
    CHECK(!Clients::HasSaveData(t.pClient));
    // GetSaveCompleteFlag reads client flag 0x20, which SetFlags0x20 sets.
    CHECK(Clients::GetSaveCompleteFlag(t.pClient) == 0);
    Clients::SetFlags0x20(t.pClient);
    CHECK(Clients::GetSaveCompleteFlag(t.pClient) == 1);
}

TEST_CASE("d2game clients: the character preview record of a new player") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer t(2, "ClientPreview");
    REQUIRE(t.Ok());
    uint8_t aPreview[0x40];
    memset(aPreview, 0xcc, sizeof(aPreview));
    Clients::FillCharacterPreviewInfo(t.pClient, aPreview);
    // The realm's preview: a 14-bit encoded length word, 11 component bytes, class + 1 @0x0D, 11
    // colours, level @0x19. Every byte of a valid record is non-zero (it is a string to the realm,
    // 0x21 long).
    CHECK(aPreview[2 + 0x0b] == 3);
    CHECK(aPreview[2 + 0x17] == 1);
    CHECK(strlen((const char *)aPreview) == 0x21);
}
