// Redivivus' own code, not recovered from any Blizzard binary.
//
// The 0x38 NPC menu packet (PlayerMsg ReceiveNpcMenuSelect, handed to SUNITNPC UseMenu, 1.14d
// 00579d60) for the quest services: Charsi's imbue, Akara's respec, Larzuk's sockets, Anya's name,
// and the travel NPCs refusing a player who has not earned the trip.
#include "Redivivus/Server/test/engine/d2game_players/player_fixture.h"
#include "Redivivus/Server/test/engine/d2game_players/quests_test_scope.h"
#include "Redivivus/Server/test/engine/d2game_items/items_fixture.h"

#include "Source/D2Common/Skills/Skills.h"
#include "Source/D2Game/Player/PlayerMsg.h"
#include "Source/D2Game/Skills/SkillsServer.h"

#include <string.h>

#include <algorithm>
#include <vector>

using namespace D2GamePlayersTest;

namespace npc2_menu {

namespace Q = D2Game::Quests::QUESTS;
namespace QT = D2GamePlayersQuestTest;
namespace It = d2game_items;

// monstats.txt rows.
constexpr uint32_t kAkara = 0x94;
constexpr uint32_t kWarriv = 0x9b;
constexpr uint32_t kCharsi = 0x9a;
constexpr uint32_t kMeshif2 = 0xd2;
constexpr uint32_t kLarzuk = 0x1ff;
constexpr uint32_t kAnya = 0x200;

// eD2ServerIncomingStatus.
constexpr int32_t kOk = 0;
constexpr int32_t kBadParams = 3;

// The 13-byte 0x38 packet: [0x38][menu u32][npc guid u32][item guid u32] (the handler hands the first
// dword to UseMenu as the quest state and the second as the NPC).
int32_t Menu(TestPlayer & tPlayer, uint32_t nMenu, uint32_t nNpc, uint32_t nItem) {
    char a[13];
    a[0] = 0x38;
    memcpy(a + 1, &nMenu, 4);
    memcpy(a + 5, &nNpc, 4);
    memcpy(a + 9, &nItem, 4);
    return (int32_t)D2Game::PLAYER::PlayerMsg::HandleIncomingPacketAfterClientCheck(tPlayer.pGame, tPlayer.pUnit, a, 13);
}

// The 7-byte 0x58 answer (SendItemAccept): [0x58][npc guid u32][ui type][ui state].
struct Accept {
    bool bFound = false;
    uint32_t nGuid = 0;
    int nType = -1;
};

Accept FindAccept(const std::vector<uint8_t> & aStream) {
    Accept t;
    const std::vector<uint8_t> p = FindFramedPacket(aStream, 0x58, 7);
    if (!p.empty()) {
        t.bFound = true;
        t.nGuid = ReadU32(&p[1]);
        t.nType = p[5];
    }
    return t;
}

// A new item of the class on the player's cursor (the item the service works on is always the
// cursor item: sUnitHasItemInInventory compares the hand item's GUID).
D2UnitStrc * OnCursor(TestPlayer & tPlayer, const char * szCode, eD2ItemQuality eQuality) {
    D2UnitStrc * pItem = It::GroundItem(szCode, eQuality);
    if (pItem && !It::PickUp(tPlayer.pUnit, pItem)) {
        It::FreeGround(pItem);
        return nullptr;
    }
    return pItem;
}

D2UnitStrc * HandItem(TestPlayer & tPlayer) {
    return It::Inv::INVENTORYGetHandItem(tPlayer.pUnit->pInventory);
}

// The GUIDs of the items in the player's inventory.
std::vector<uint32_t> Carried(TestPlayer & tPlayer) {
    std::vector<uint32_t> a;
    for (D2UnitStrc * p = It::Inv::GetFirstItem(tPlayer.pUnit->pInventory); p; p = It::Inv::GetNextItem(p)) {
        a.push_back(UnitGetId(p));
    }
    return a;
}

// The first item of the class in the player's inventory whose GUID is not in aBefore.
D2UnitStrc * FindCarried(TestPlayer & tPlayer, int32_t nClassId, const std::vector<uint32_t> & aBefore) {
    for (D2UnitStrc * p = It::Inv::GetFirstItem(tPlayer.pUnit->pInventory); p; p = It::Inv::GetNextItem(p)) {
        if (p->nClassId == nClassId && std::find(aBefore.begin(), aBefore.end(), UnitGetId(p)) == aBefore.end()) {
            return p;
        }
    }
    return nullptr;
}

// Frees what a case left on the ground and the cursor.
struct GroundGuard {
    ::SGAMEDATA * pGame;
    std::vector<uint32_t> aKeep;
    TestPlayer * pPlayer;
    explicit GroundGuard(TestPlayer & tPlayer) : pGame(tPlayer.pGame), aKeep(UnitGuids(tPlayer.pGame, UNIT_ITEM)), pPlayer(&tPlayer) {}
    ~GroundGuard() {
        if (D2UnitStrc * pHand = HandItem(*pPlayer)) {
            It::Inv::SetCursorItem(pPlayer->pUnit->pInventory, nullptr);
            It::FreeItem(pHand);
        }
        RemoveGroundItemsExcept(pGame, aKeep);
    }
};

bool IsOnGround(::SGAMEDATA * pGame, uint32_t nGuid) {
    D2UnitStrc * p = D2Game::UNIT::SUnit::FindUnitFromTable(pGame, UNIT_ITEM, nGuid);
    return p && UnitGetMode(p) == eD2ItemAnimMode_ns::Ground;
}

}  // namespace npc2_menu

using namespace npc2_menu;

TEST_CASE("npc2: the imbue menu needs the item on the cursor and Charsi's reward") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(0, "Npc2Imb1");
    REQUIRE(tPlayer.Ok());
    REQUIRE(It::Town().pGame == tPlayer.pGame);
    QT::QuestScope tQuests(tPlayer.pGame);
    GroundGuard tGround(tPlayer);
    QT::ScopedNpc tCharsi(tPlayer, kCharsi);
    REQUIRE(tCharsi.Get() != nullptr);
    const uint32_t nNpc = UnitGetId(tCharsi.Get());

    // A GUID that is not the cursor item: UseMenu returns 3 (00579f79) and the dispatcher passes it on.
    CHECK(Menu(tPlayer, 0, nNpc, 0x7ffffff0) == kBadParams);

    // The cursor item without A1Q3's reward pending: 0x58 with ui type 7, and the item drops.
    D2UnitStrc * pItem = OnCursor(tPlayer, "ssd", QUALITY_NORMAL);
    REQUIRE(pItem != nullptr);
    const uint32_t nItem = UnitGetId(pItem);
    tPlayer.Drain();
    CHECK(Menu(tPlayer, 0, nNpc, nItem) == kOk);
    Accept t = FindAccept(tPlayer.Drain());
    CHECK(t.bFound);
    CHECK(t.nGuid == nNpc);
    CHECK(t.nType == 7);
    CHECK(HandItem(tPlayer) == nullptr);
    CHECK(IsOnGround(tPlayer.pGame, nItem));

    // With the reward pending, a magic item is not imbuable (IsValidImbumeItem refuses magic and
    // better): type 7 again, the item drops and the reward stays pending.
    D2BitBufferStrc * pRecord = QT::Record(tPlayer);
    QT::Set(pRecord, QUEST_ToolsOfTheTrade, QUESTSTATE_RewardAwaits);
    D2UnitStrc * pMagic = OnCursor(tPlayer, "ssd", QUALITY_MAGIC);
    REQUIRE(pMagic != nullptr);
    const uint32_t nMagic = UnitGetId(pMagic);
    tPlayer.Drain();
    CHECK(Menu(tPlayer, 0, nNpc, nMagic) == kOk);
    t = FindAccept(tPlayer.Drain());
    CHECK(t.nType == 7);
    CHECK(IsOnGround(tPlayer.pGame, nMagic));
    CHECK(QT::Has(pRecord, QUEST_ToolsOfTheTrade, QUESTSTATE_RewardAwaits));
}

TEST_CASE("npc2: Charsi imbues a normal item into a rare of the same class at clvl + 4") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(0, "Npc2Imb2");
    REQUIRE(tPlayer.Ok());
    QT::QuestScope tQuests(tPlayer.pGame);
    GroundGuard tGround(tPlayer);
    QT::ScopedNpc tCharsi(tPlayer, kCharsi);
    REQUIRE(tCharsi.Get() != nullptr);
    const uint32_t nNpc = UnitGetId(tCharsi.Get());
    It::SetStat(tPlayer.pUnit, UNITSTAT_level, 30);

    D2BitBufferStrc * pRecord = QT::Record(tPlayer);
    QT::Set(pRecord, QUEST_ToolsOfTheTrade, QUESTSTATE_RewardAwaits);
    // Finished in a previous game: DeactivateToolsOfTrade leaves the game's quest block alone.
    QT::Set(pRecord, QUEST_ToolsOfTheTrade, QUESTSTATE_FinishedInPreviousGame);
    D2UnitStrc * pItem = OnCursor(tPlayer, "ssd", QUALITY_NORMAL);
    REQUIRE(pItem != nullptr);
    const uint32_t nItem = UnitGetId(pItem);
    const int32_t nClass = pItem->nClassId;
    const std::vector<uint32_t> aBefore = Carried(tPlayer);
    tPlayer.Drain();
    CHECK(Menu(tPlayer, 0, nNpc, nItem) == kOk);
    const Accept t = FindAccept(tPlayer.Drain());
    CHECK(t.nType == 6);
    CHECK(t.nGuid == nNpc);

    // The cursor item is gone and a new one of its class is in the pack: rare (eQuality forced to
    // QUALITY_RARE), identified, item level GetLevel(player) = 30, plus 4 since it is above 5.
    CHECK(HandItem(tPlayer) == nullptr);
    CHECK(D2Game::UNIT::SUnit::FindUnitFromTable(tPlayer.pGame, UNIT_ITEM, nItem) == nullptr);
    D2UnitStrc * pRare = FindCarried(tPlayer, nClass, aBefore);
    REQUIRE(pRare != nullptr);
    CHECK(It::CItems::GetItemQuality(pRare) == QUALITY_RARE);
    CHECK(It::CItems::CheckItemFlag(pRare, ITEMFLAG_IDENTIFIED, __LINE__, (char *)__FILE__) != 0);
    CHECK(It::CItems::GetItemDataItemLevel(pRare) == 34);
    // DeactivateToolsOfTrade: completed, the pending reward cleared.
    CHECK(QT::Has(pRecord, QUEST_ToolsOfTheTrade, QUESTSTATE_Completed));
    CHECK_FALSE(QT::Has(pRecord, QUEST_ToolsOfTheTrade, QUESTSTATE_RewardAwaits));
}

TEST_CASE("npc2: Akara's respec refunds the spent stat and skill points") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(0, "Npc2Resp");
    REQUIRE(tPlayer.Ok());
    QT::QuestScope tQuests(tPlayer.pGame);
    QT::ScopedNpc tAkara(tPlayer, kAkara);
    REQUIRE(tAkara.Get() != nullptr);
    const uint32_t nNpc = UnitGetId(tAkara.Get());
    D2UnitStrc * pUnit = tPlayer.pUnit;

    // charstats.txt Amazon: str 20, dex 25, int 15, vit 20. 15 points in strength, 5 in dexterity,
    // 3 levels of Magic Arrow (skill 6).
    namespace SX = D2Common::Stats::StatsEx;
    SX::SetUnitStat(pUnit, UNITSTAT_strength, 35, 0);
    SX::SetUnitStat(pUnit, UNITSTAT_dexterity, 30, 0);
    SX::SetUnitStat(pUnit, UNITSTAT_statpts, 0, 0);
    SX::SetUnitStat(pUnit, UNITSTAT_newskills, 0, 0);
    D2Game::SKILLS::SkillsServer::SetSkill(pUnit, (eD2Skills)6, 3, 1);
    REQUIRE(D2Common::Skills::GetSkillByIdAndOwner(pUnit, (eD2Skills)6, -1) != nullptr);

    // Without QUEST_Respec's reward pending the menu does nothing (normal difficulty never grants it).
    CHECK(Menu(tPlayer, 0, nNpc, 0) == kOk);
    CHECK(SX::GetUnitStat(pUnit, UNITSTAT_strength, 0) == 35);
    CHECK(SX::GetUnitStat(pUnit, UNITSTAT_newskills, 0) == 0);

    D2BitBufferStrc * pRecord = QT::Record(tPlayer);
    QT::Set(pRecord, QUEST_Respec, QUESTSTATE_RewardAwaits);
    QT::Set(pRecord, QUEST_Respec, QUESTSTATE_FinishedInPreviousGame);
    CHECK(Menu(tPlayer, 0, nNpc, 0) == kOk);
    // ClearStats (00570c80): each stat back to its charstats value, the difference into statpts.
    CHECK(SX::GetUnitStat(pUnit, UNITSTAT_strength, 0) == 20);
    CHECK(SX::GetUnitStat(pUnit, UNITSTAT_dexterity, 0) == 25);
    CHECK(SX::GetUnitStat(pUnit, UNITSTAT_statpts, 0) == 20);
    // ClearSkills (00570360): the class skill's levels into newskills.
    CHECK(SX::GetUnitStat(pUnit, UNITSTAT_newskills, 0) == 3);
    D2SkillStrc * pSkill = D2Common::Skills::GetSkillByIdAndOwner(pUnit, (eD2Skills)6, -1);
    CHECK((pSkill == nullptr || D2Common::Skills::GetSkillLevel(pUnit, pSkill, 0) == 0));
    // DeactivateRespecQuest (0058fd50).
    CHECK(QT::Has(pRecord, QUEST_Respec, QUESTSTATE_Completed));
    CHECK_FALSE(QT::Has(pRecord, QUEST_Respec, QUESTSTATE_RewardAwaits));
}

TEST_CASE("npc2: Larzuk sockets a normal item to its maximum and a rare with one") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(0, "Npc2Sock");
    REQUIRE(tPlayer.Ok());
    QT::QuestScope tQuests(tPlayer.pGame);
    GroundGuard tGround(tPlayer);
    QT::ScopedNpc tLarzuk(tPlayer, kLarzuk);
    REQUIRE(tLarzuk.Get() != nullptr);
    const uint32_t nNpc = UnitGetId(tLarzuk.Get());
    D2BitBufferStrc * pRecord = QT::Record(tPlayer);

    // Without A5Q1's reward pending: type 7 and the item drops.
    D2UnitStrc * pItem = OnCursor(tPlayer, "ssd", QUALITY_NORMAL);
    REQUIRE(pItem != nullptr);
    uint32_t nItem = UnitGetId(pItem);
    tPlayer.Drain();
    CHECK(Menu(tPlayer, 0, nNpc, nItem) == kOk);
    CHECK(FindAccept(tPlayer.Drain()).nType == 7);
    CHECK(IsOnGround(tPlayer.pGame, nItem));

    struct Row {
        eD2ItemQuality eQuality;
        int nSockets;
    };
    // items.txt ssd: 1x3, gemsockets 2, so a normal one gets min(area 3, 2) = 2 (RollSocketCount with
    // GetMaxSockCount); UseMenu caps a rare at 1 (0057a3c0: qualities 5..9 take 1).
    const int nGem = It::ItemsTxt("ssd")->bGemSockets;
    CHECK(nGem == 2);
    const Row aRows[] = {{QUALITY_NORMAL, 2}, {QUALITY_RARE, 1}};
    for (const Row & r : aRows) {
        INFO("quality " << (int)r.eQuality);
        QT::Set(pRecord, QUEST_SiegeOnHaggorath, QUESTSTATE_RewardAwaits);
        QT::Set(pRecord, QUEST_SiegeOnHaggorath, QUESTSTATE_FinishedInPreviousGame);
        pItem = OnCursor(tPlayer, "ssd", r.eQuality);
        REQUIRE(pItem != nullptr);
        nItem = UnitGetId(pItem);
        const int32_t nClass = pItem->nClassId;
        const std::vector<uint32_t> aBefore = Carried(tPlayer);
        tPlayer.Drain();
        CHECK(Menu(tPlayer, 0, nNpc, nItem) == kOk);
        CHECK(FindAccept(tPlayer.Drain()).nType == 6);
        CHECK(HandItem(tPlayer) == nullptr);
        D2UnitStrc * pNew = FindCarried(tPlayer, nClass, aBefore);
        REQUIRE(pNew != nullptr);
        CHECK(It::CItems::GetItemQuality(pNew) == r.eQuality);
        CHECK(It::CItems::CheckItemFlag(pNew, ITEMFLAG_SOCKETED, __LINE__, (char *)__FILE__) != 0);
        CHECK(It::Stat(pNew, UNITSTAT_item_numsockets) == r.nSockets);
        // A5Q1 ClaimReward: completed, reward cleared.
        CHECK(QT::Has(pRecord, QUEST_SiegeOnHaggorath, QUESTSTATE_Completed));
        CHECK_FALSE(QT::Has(pRecord, QUEST_SiegeOnHaggorath, QUESTSTATE_RewardAwaits));
        // A socketed item cannot be socketed again (CheckIfItemCanHaveSockets tests ITEMFLAG_SOCKETED).
        CHECK(It::CItems::CheckIfItemCanHaveSockets(pNew) == 0);
    }
}

TEST_CASE("npc2: Anya writes the player's name on a nameable item") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(0, "Npc2Anya");
    REQUIRE(tPlayer.Ok());
    QT::QuestScope tQuests(tPlayer.pGame);
    GroundGuard tGround(tPlayer);
    QT::ScopedNpc tAnya(tPlayer, kAnya);
    REQUIRE(tAnya.Get() != nullptr);
    const uint32_t nNpc = UnitGetId(tAnya.Get());
    D2BitBufferStrc * pRecord = QT::Record(tPlayer);

    // Without A5Q4's reward pending: type 7, dropped.
    D2UnitStrc * pItem = OnCursor(tPlayer, "ssd", QUALITY_RARE);
    REQUIRE(pItem != nullptr);
    uint32_t nItem = UnitGetId(pItem);
    tPlayer.Drain();
    CHECK(Menu(tPlayer, 0, nNpc, nItem) == kOk);
    CHECK(FindAccept(tPlayer.Drain()).nType == 7);
    CHECK(IsOnGround(tPlayer.pGame, nItem));

    QT::Set(pRecord, QUEST_BetrayalOfHaggorath, QUESTSTATE_RewardAwaits);
    pItem = OnCursor(tPlayer, "ssd", QUALITY_RARE);
    REQUIRE(pItem != nullptr);
    nItem = UnitGetId(pItem);
    const int32_t nClass = pItem->nClassId;
    const std::vector<uint32_t> aBefore = Carried(tPlayer);
    tPlayer.Drain();
    CHECK(Menu(tPlayer, 0, nNpc, nItem) == kOk);
    CHECK(FindAccept(tPlayer.Drain()).nType == 6);
    D2UnitStrc * pNamed = FindCarried(tPlayer, nClass, aBefore);
    REQUIRE(pNamed != nullptr);
    CHECK((It::CItems::GetItemDataD2ItemFlag(pNamed) & ITEMFLAG_PLAYERNAME) != 0);
    CHECK(strcmp(It::CItems::GetItemDataPlayerName(pNamed), D2Common::Units::GetPlayerData(tPlayer.pUnit)->szCharName) == 0);
    CHECK(QT::Has(pRecord, QUEST_BetrayalOfHaggorath, QUESTSTATE_Completed));
    CHECK_FALSE(QT::Has(pRecord, QUEST_BetrayalOfHaggorath, QUESTSTATE_RewardAwaits));

    // A named item cannot be named twice (CheckIfItemCanBeNamed tests ITEMFLAG_PLAYERNAME).
    CHECK(It::CItems::CheckIfItemCanBeNamed(pNamed) == 0);
}

TEST_CASE("npc2: Warriv and Meshif keep a player who has not finished the act") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(0, "Npc2Trav");
    REQUIRE(tPlayer.Ok());
    QT::QuestScope tQuests(tPlayer.pGame);
    const int32_t nLevel = D2Common::DUNGEON::Dungeon::DrlgRoomGetLevelIdFromRoom(D2Common::Units::UnitGetRoom(tPlayer.pUnit));
    {
        // Warriv (0x9b) moves on only with Sisters to the Slaughter completed.
        QT::ScopedNpc tWarriv(tPlayer, kWarriv);
        REQUIRE(tWarriv.Get() != nullptr);
        CHECK(Menu(tPlayer, 0, UnitGetId(tWarriv.Get()), 0) == kOk);
    }
    {
        // Meshif (0xd2) needs menu 0 and The Seven Tombs; a non-zero menu returns before the record.
        QT::ScopedNpc tMeshif(tPlayer, kMeshif2);
        REQUIRE(tMeshif.Get() != nullptr);
        QT::Set(QT::Record(tPlayer), QUEST_TheSevenTombs, QUESTSTATE_Completed);
        CHECK(Menu(tPlayer, 4, UnitGetId(tMeshif.Get()), 0) == kOk);
    }
    CHECK(D2Common::DUNGEON::Dungeon::DrlgRoomGetLevelIdFromRoom(D2Common::Units::UnitGetRoom(tPlayer.pUnit)) == nLevel);
    CHECK(nLevel == LEVEL_RogueEncampment);
}
