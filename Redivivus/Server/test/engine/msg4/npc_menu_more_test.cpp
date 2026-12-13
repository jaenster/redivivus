// Redivivus' own code, not recovered from any Blizzard binary.
//
// The 0x38 NPC menu (UseMenu, 1.14d 00579d60) on the paths d2game_npc2 leaves: an unknown or
// non-interactive monster, Larzuk and Anya without the cursor item or with an item they cannot
// work, a magic item's socket roll, a personalized item through Charsi's imbue, a full pack that
// drops the reward on the ground, and NPCs whose menu falls through.
#include "Redivivus/Server/test/engine/d2game_players/player_fixture.h"
#include "Redivivus/Server/test/engine/d2game_players/quests_test_scope.h"
#include "Redivivus/Server/test/engine/d2game_items/items_fixture.h"

#include "Source/D2Game/Player/PlayerMsg.h"
#include "Source/D2Game/Unit/SUNITNPC.h"

#include <string.h>

#include <algorithm>
#include <vector>

using namespace D2GamePlayersTest;

namespace msg4_menu {

namespace QT = D2GamePlayersQuestTest;
namespace It = d2game_items;

// monstats.txt rows.
constexpr uint32_t kGheed = 0x93;
constexpr uint32_t kCharsi = 0x9a;
constexpr uint32_t kTyrael2 = 0x16f;
constexpr uint32_t kLarzuk = 0x1ff;
constexpr uint32_t kAnya = 0x200;
constexpr uint32_t kCain5 = 0x208;
constexpr uint32_t kZombie = 2;

constexpr int32_t kOk = 0;
constexpr int32_t kBadTarget = 1;
constexpr int32_t kBadParams = 3;

// [0x38][menu u32][npc guid u32][item guid u32].
int32_t Menu(TestPlayer & tPlayer, uint32_t nMenu, uint32_t nNpc, uint32_t nItem) {
    char a[13];
    a[0] = 0x38;
    memcpy(a + 1, &nMenu, 4);
    memcpy(a + 5, &nNpc, 4);
    memcpy(a + 9, &nItem, 4);
    return (int32_t)D2Game::PLAYER::PlayerMsg::HandleIncomingPacketAfterClientCheck(tPlayer.pGame, tPlayer.pUnit, a, 13);
}

// The ui type of the 7-byte 0x58 answer [0x58][npc guid][ui type][ui state]; -1 when none.
int AcceptType(const std::vector<uint8_t> & aStream) {
    const std::vector<uint8_t> p = FindFramedPacket(aStream, 0x58, 7);
    return p.empty() ? -1 : p[5];
}

D2UnitStrc * HandItem(TestPlayer & tPlayer) {
    return It::Inv::INVENTORYGetHandItem(tPlayer.pUnit->pInventory);
}

D2UnitStrc * OnCursor(TestPlayer & tPlayer, const char * szCode, eD2ItemQuality eQuality) {
    D2UnitStrc * pItem = It::GroundItem(szCode, eQuality);
    if (pItem && !It::PickUp(tPlayer.pUnit, pItem)) {
        It::FreeGround(pItem);
        return nullptr;
    }
    return pItem;
}

std::vector<uint32_t> Carried(TestPlayer & tPlayer) {
    std::vector<uint32_t> a;
    for (D2UnitStrc * p = It::Inv::GetFirstItem(tPlayer.pUnit->pInventory); p; p = It::Inv::GetNextItem(p)) {
        a.push_back(UnitGetId(p));
    }
    return a;
}

D2UnitStrc * FindCarried(TestPlayer & tPlayer, int32_t nClassId, const std::vector<uint32_t> & aBefore) {
    for (D2UnitStrc * p = It::Inv::GetFirstItem(tPlayer.pUnit->pInventory); p; p = It::Inv::GetNextItem(p)) {
        if (p->nClassId == nClassId && std::find(aBefore.begin(), aBefore.end(), UnitGetId(p)) == aBefore.end()) {
            return p;
        }
    }
    return nullptr;
}

// A ground item of the class lying in the game that was not there before: what a full pack drops.
D2UnitStrc * NewGroundItem(::SGAMEDATA * pGame, int32_t nClassId, const std::vector<uint32_t> & aBefore) {
    for (uint32_t nGuid : UnitGuids(pGame, UNIT_ITEM)) {
        if (std::find(aBefore.begin(), aBefore.end(), nGuid) != aBefore.end()) {
            continue;
        }
        D2UnitStrc * p = D2Game::UNIT::SUnit::FindUnitFromTable(pGame, UNIT_ITEM, nGuid);
        if (p && p->nClassId == nClassId && UnitGetMode(p) == eD2ItemAnimMode_ns::Ground) {
            return p;
        }
    }
    return nullptr;
}

// Fills every free cell of the pack with 1x1 potions. The player's leave frees them.
void FillPack(TestPlayer & tPlayer) {
    for (int i = 0; i < 40; i++) {
        D2UnitStrc * pPotion = OnCursor(tPlayer, "hp1", QUALITY_NORMAL);
        if (!pPotion) {
            return;
        }
        if (!It::ToGrid(tPlayer.pUnit, pPotion, 0, 0, true)) {
            It::Inv::SetCursorItem(tPlayer.pUnit->pInventory, nullptr);
            It::FreeItem(pPotion);
            return;
        }
    }
}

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

}  // namespace msg4_menu

using namespace msg4_menu;

TEST_CASE("msg4: the menu ignores an unknown unit and a monster without the interact flag") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(0, "Msg4MenuA");
    REQUIRE(tPlayer.Ok());
    QT::QuestScope tQuests(tPlayer.pGame);
    tPlayer.Drain();
    // No monster of the GUID: the packet's range check (sCloseEnoughToInteract) finds no target,
    // and UseMenu itself returns 0.
    CHECK(Menu(tPlayer, 0, 0x7ffffff0, 0) == kBadTarget);
    CHECK(D2Game::UNIT::SUNITNPC::UseMenu(tPlayer.pGame, tPlayer.pUnit, (eD2QuestState)0, 0x7ffffff0, 0) == 0);
    // A zombie (monstats row 2) lacks the interact flag (bit 9) that town NPCs have: 0, no answer.
    QT::ScopedNpc tZombie(tPlayer, kZombie);
    REQUIRE(tZombie.Get() != nullptr);
    CHECK(Menu(tPlayer, 0, UnitGetId(tZombie.Get()), 0) == kOk);
    CHECK(AcceptType(tPlayer.Drain()) == -1);
}

TEST_CASE("msg4: Larzuk and Anya need the item on the cursor") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(0, "Msg4MenuB");
    REQUIRE(tPlayer.Ok());
    QT::QuestScope tQuests(tPlayer.pGame);
    GroundGuard tGround(tPlayer);
    for (uint32_t nClass : {kLarzuk, kAnya}) {
        QT::ScopedNpc tNpc(tPlayer, nClass);
        REQUIRE(tNpc.Get() != nullptr);
        // A GUID that is not the cursor item: UseMenu returns 3, which the dispatcher passes on.
        CHECK(Menu(tPlayer, 0, UnitGetId(tNpc.Get()), 0x7ffffff0) == kBadParams);
        // The pack's own item is not on the cursor either.
        D2UnitStrc * pCarried = It::Inv::GetFirstItem(tPlayer.pUnit->pInventory);
        REQUIRE(pCarried != nullptr);
        CHECK(Menu(tPlayer, 0, UnitGetId(tNpc.Get()), UnitGetId(pCarried)) == kBadParams);
    }
}

TEST_CASE("msg4: Larzuk refuses an item that takes no sockets and Anya a quiver") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(0, "Msg4MenuC");
    REQUIRE(tPlayer.Ok());
    QT::QuestScope tQuests(tPlayer.pGame);
    GroundGuard tGround(tPlayer);
    D2BitBufferStrc * pRecord = QT::Record(tPlayer);
    {
        QT::ScopedNpc tLarzuk(tPlayer, kLarzuk);
        REQUIRE(tLarzuk.Get() != nullptr);
        QT::Set(pRecord, QUEST_SiegeOnHaggorath, QUESTSTATE_RewardAwaits);
        // A ring has no gem sockets (items.txt): CheckIfItemCanHaveSockets fails, type 7, it drops,
        // and the reward stays pending.
        D2UnitStrc * pRing = OnCursor(tPlayer, "rin", QUALITY_MAGIC);
        REQUIRE(pRing != nullptr);
        const uint32_t nRing = UnitGetId(pRing);
        tPlayer.Drain();
        CHECK(Menu(tPlayer, 0, UnitGetId(tLarzuk.Get()), nRing) == kOk);
        CHECK(AcceptType(tPlayer.Drain()) == 7);
        CHECK(IsOnGround(tPlayer.pGame, nRing));
        CHECK(QT::Has(pRecord, QUEST_SiegeOnHaggorath, QUESTSTATE_RewardAwaits));
    }
    {
        QT::ScopedNpc tAnya(tPlayer, kAnya);
        REQUIRE(tAnya.Get() != nullptr);
        QT::Set(pRecord, QUEST_BetrayalOfHaggorath, QUESTSTATE_RewardAwaits);
        // A quiver cannot be named (CheckIfItemCanBeNamed 0062c6a0 refuses the bow quiver type):
        // type 7, dropped.
        D2UnitStrc * pItem = OnCursor(tPlayer, "aqv", QUALITY_NORMAL);
        REQUIRE(pItem != nullptr);
        const uint32_t nItem = UnitGetId(pItem);
        tPlayer.Drain();
        CHECK(Menu(tPlayer, 0, UnitGetId(tAnya.Get()), nItem) == kOk);
        CHECK(AcceptType(tPlayer.Drain()) == 7);
        CHECK(IsOnGround(tPlayer.pGame, nItem));
        CHECK(QT::Has(pRecord, QUEST_BetrayalOfHaggorath, QUESTSTATE_RewardAwaits));
    }
}

TEST_CASE("msg4: Larzuk gives a magic item one or two sockets") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(0, "Msg4MenuD");
    REQUIRE(tPlayer.Ok());
    QT::QuestScope tQuests(tPlayer.pGame);
    GroundGuard tGround(tPlayer);
    QT::ScopedNpc tLarzuk(tPlayer, kLarzuk);
    REQUIRE(tLarzuk.Get() != nullptr);
    D2BitBufferStrc * pRecord = QT::Record(tPlayer);
    QT::Set(pRecord, QUEST_SiegeOnHaggorath, QUESTSTATE_RewardAwaits);
    QT::Set(pRecord, QUEST_SiegeOnHaggorath, QUESTSTATE_FinishedInPreviousGame);
    // A magic short sword: max 2 sockets (gemsockets 2), the magic case caps at 2 and rolls
    // RandomNumber(2) + 1 off the item's seed, so 1 or 2.
    D2UnitStrc * pItem = OnCursor(tPlayer, "ssd", QUALITY_MAGIC);
    REQUIRE(pItem != nullptr);
    const int32_t nClass = pItem->nClassId;
    const std::vector<uint32_t> aBefore = Carried(tPlayer);
    tPlayer.Drain();
    CHECK(Menu(tPlayer, 0, UnitGetId(tLarzuk.Get()), UnitGetId(pItem)) == kOk);
    CHECK(AcceptType(tPlayer.Drain()) == 6);
    D2UnitStrc * pNew = FindCarried(tPlayer, nClass, aBefore);
    REQUIRE(pNew != nullptr);
    CHECK(It::CItems::GetItemQuality(pNew) == QUALITY_MAGIC);
    const int32_t nSockets = It::Stat(pNew, UNITSTAT_item_numsockets);
    CHECK(nSockets >= 1);
    CHECK(nSockets <= 2);
}

TEST_CASE("msg4: Charsi's imbue keeps the name of a personalized item") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(0, "Msg4MenuE");
    REQUIRE(tPlayer.Ok());
    QT::QuestScope tQuests(tPlayer.pGame);
    GroundGuard tGround(tPlayer);
    QT::ScopedNpc tCharsi(tPlayer, kCharsi);
    REQUIRE(tCharsi.Get() != nullptr);
    D2BitBufferStrc * pRecord = QT::Record(tPlayer);
    QT::Set(pRecord, QUEST_ToolsOfTheTrade, QUESTSTATE_RewardAwaits);
    QT::Set(pRecord, QUEST_ToolsOfTheTrade, QUESTSTATE_FinishedInPreviousGame);
    D2UnitStrc * pItem = OnCursor(tPlayer, "ssd", QUALITY_NORMAL);
    REQUIRE(pItem != nullptr);
    It::CItems::EditItemDataItemFlag(pItem, ITEMFLAG_PLAYERNAME, 1);
    It::CItems::SetPlayerName(pItem, (char *)"Engraver");
    const int32_t nClass = pItem->nClassId;
    const std::vector<uint32_t> aBefore = Carried(tPlayer);
    tPlayer.Drain();
    CHECK(Menu(tPlayer, 0, UnitGetId(tCharsi.Get()), UnitGetId(pItem)) == kOk);
    CHECK(AcceptType(tPlayer.Drain()) == 6);
    // UseMenu copies the old name and writes it on the rare with ITEMFLAG_PLAYERNAME.
    D2UnitStrc * pRare = FindCarried(tPlayer, nClass, aBefore);
    REQUIRE(pRare != nullptr);
    CHECK(It::CItems::GetItemQuality(pRare) == QUALITY_RARE);
    CHECK((It::CItems::GetItemDataD2ItemFlag(pRare) & ITEMFLAG_PLAYERNAME) != 0);
    CHECK(strcmp(It::CItems::GetItemDataPlayerName(pRare), "Engraver") == 0);
}

TEST_CASE("msg4: with a full pack the imbued, socketed and named items drop at the player") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(0, "Msg4MenuF");
    REQUIRE(tPlayer.Ok());
    QT::QuestScope tQuests(tPlayer.pGame);
    GroundGuard tGround(tPlayer);
    It::SetStat(tPlayer.pUnit, UNITSTAT_level, 30);
    FillPack(tPlayer);
    D2BitBufferStrc * pRecord = QT::Record(tPlayer);
    struct Row {
        uint32_t nNpc;
        eD2Quests eQuest;
        eD2ItemQuality eQuality;
    };
    const Row aRows[] = {
        {kCharsi, QUEST_ToolsOfTheTrade, QUALITY_NORMAL},
        {kLarzuk, QUEST_SiegeOnHaggorath, QUALITY_NORMAL},
        {kAnya, QUEST_BetrayalOfHaggorath, QUALITY_RARE},
    };
    for (const Row & r : aRows) {
        INFO("npc " << r.nNpc);
        QT::ScopedNpc tNpc(tPlayer, r.nNpc);
        REQUIRE(tNpc.Get() != nullptr);
        QT::Set(pRecord, r.eQuest, QUESTSTATE_RewardAwaits);
        QT::Set(pRecord, r.eQuest, QUESTSTATE_FinishedInPreviousGame);
        // A 1x3 short sword: the pack of 1x1 potions has no room (ItemToInventory fails), so the
        // reward goes to FindBestSpotToSpawnItem beside the player and is dropped there.
        D2UnitStrc * pItem = OnCursor(tPlayer, "ssd", r.eQuality);
        REQUIRE(pItem != nullptr);
        const int32_t nClass = pItem->nClassId;
        const std::vector<uint32_t> aGround = UnitGuids(tPlayer.pGame, UNIT_ITEM);
        tPlayer.Drain();
        CHECK(Menu(tPlayer, 0, UnitGetId(tNpc.Get()), UnitGetId(pItem)) == kOk);
        CHECK(AcceptType(tPlayer.Drain()) == 6);
        CHECK(HandItem(tPlayer) == nullptr);
        CHECK(NewGroundItem(tPlayer.pGame, nClass, aGround) != nullptr);
        CHECK(QT::Has(pRecord, r.eQuest, QUESTSTATE_Completed));
    }
}

TEST_CASE("msg4: Tyrael, Cain in Harrogath and Gheed do nothing for a non-zero menu") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(0, "Msg4MenuG");
    REQUIRE(tPlayer.Ok());
    QT::QuestScope tQuests(tPlayer.pGame);
    const int32_t nLevel = D2Common::DUNGEON::Dungeon::DrlgRoomGetLevelIdFromRoom(D2Common::Units::UnitGetRoom(tPlayer.pUnit));
    // Tyrael (0x16f) and Cain (0x208) travel only for menu 0 (Tyrael also needs Terror's End): menu
    // 4 returns 0 before anything. Gheed has no menu-0 service: the class chain ends in return 0.
    tPlayer.Drain();
    for (uint32_t nClass : {kTyrael2, kCain5, kGheed}) {
        INFO("npc " << nClass);
        QT::ScopedNpc tNpc(tPlayer, nClass);
        REQUIRE(tNpc.Get() != nullptr);
        CHECK(Menu(tPlayer, 4, UnitGetId(tNpc.Get()), 0) == kOk);
        if (nClass == kGheed) {
            CHECK(Menu(tPlayer, 0, UnitGetId(tNpc.Get()), 0) == kOk);
        }
    }
    CHECK(AcceptType(tPlayer.Drain()) == -1);
    CHECK(D2Common::DUNGEON::Dungeon::DrlgRoomGetLevelIdFromRoom(D2Common::Units::UnitGetRoom(tPlayer.pUnit)) == nLevel);
}
