// Redivivus' own code, not recovered from any Blizzard binary.
//
// The NPC proxy records of D2Game Unit/sunitproxy.cpp (the per-player gamble inventory, the
// interaction list, the trade queue and its processing, the act refresh run when players enter or
// leave a town) and the NPC interaction list of Monster/MonsterAI.cpp (the sub-AI states, ClearAISub,
// FreeAndResetAiSub), on Act I town NPCs talked to by a player with a client.
#include "Redivivus/Server/test/engine/d2game_items/npc_fixture.h"
#include "Redivivus/Server/test/engine/d2game_units4/u4_world.h"

#include "Source/D2Game/Monster/MonsterAI.h"
#include "Source/Fog/Memory.h"

#include <vector>

using namespace d2game_items;

namespace units4_npc {

namespace Proxy = D2Game::UNIT::sunitproxy;
namespace MAI = D2Game::Monster::MonsterAI;

bool HasInteraction(D2GameNpcStrc * pData, D2UnitStrc * pPlayer) {
    for (D2NpcPlayerInteractionStrc * p = pData->pPlayerInteractions; p; p = p->pNext) {
        if (p->nPlayerGUID == (int)pPlayer->nUnitGUID) {
            return true;
        }
    }
    return false;
}

int CountQuality(D2UnitStrc * pNpc, int nQuality) {
    int n = 0;
    for (D2UnitStrc * pItem = Inv::GetFirstItem(InvOf(pNpc)); pItem; pItem = Inv::GetNextItem(pItem)) {
        n += CItems::GetItemQuality(pItem) == nQuality ? 1 : 0;
    }
    return n;
}

// Frees the trade-queue entries pushed onto an NPC record since pBefore was its head; nothing in
// 1.14d drains them (DiscardTradeListRolls always returns 0), so the case takes them off itself.
void DropQueued(D2GameNpcStrc * pData, D2SUnitProxyStrc_Line0x85 * pBefore) {
    ::SGAMEDATA * pGame = Town().pGame;
    while (pData->pProxyQueue && pData->pProxyQueue != pBefore) {
        D2SUnitProxyStrc_Line0x85 * p = pData->pProxyQueue;
        pData->pProxyQueue = p->pNext;
        Fog::Memory::FreeServerMemory(pGame->pMemoryPool, p, __FILE__, __LINE__, 0);
    }
}

}  // namespace units4_npc

using namespace units4_npc;

TEST_CASE("units4: a gambler keeps one proxy inventory per player until it is removed") {
    ITEMS_TEST_REQUIRE_TOWN();
    ::SGAMEDATA * pGame = Town().pGame;
    Hero tHero(0, "u4gamble");
    REQUIRE(tHero.pPlayer != nullptr);
    SetStat(tHero.pPlayer, UNITSTAT_level, 30);
    Npc tGheed(kGheed);
    Npc tAkara(kAkara, -2, 0);
    REQUIRE(tGheed.pNpc != nullptr);
    REQUIRE(tAkara.pNpc != nullptr);
    D2GameNpcStrc * pData = tGheed.Data();
    REQUIRE(pData != nullptr);
    CHECK(pData->bGambler != 0);
    tGheed.Talk(tHero.pPlayer);
    tGheed.Menu(tHero.pPlayer, 2);
    REQUIRE(Proxy::GetPlayerProxyInventory(pGame, tHero.pPlayer, tGheed.pNpc) != nullptr);
    // Akara is no gambler: no proxy, and removing one from her does nothing.
    CHECK(Proxy::GetPlayerProxyInventory(pGame, tHero.pPlayer, tAkara.pNpc) == nullptr);
    Proxy::RemovePlayerProxyInventory(pGame, tAkara.pNpc, tHero.pPlayer);
    // Another player's GUID leaves this player's proxy alone. A second player, not a monster: a
    // monster's GUID is counted apart from the players' and can be this player's.
    Hero tOther(1, "u4gambleB");
    REQUIRE(tOther.pPlayer != nullptr);
    REQUIRE(tOther.pPlayer->nUnitGUID != tHero.pPlayer->nUnitGUID);
    Proxy::RemovePlayerProxyInventory(pGame, tGheed.pNpc, tOther.pPlayer);
    CHECK(Proxy::GetPlayerProxyInventory(pGame, tHero.pPlayer, tGheed.pNpc) != nullptr);

    // The proxy items go to the client with the NPC's own (SendProxyItemsToClient).
    tHero.TakePackets();
    Proxy::SendProxyItemsToClient(pGame, tGheed.pNpc, tHero.pPlayer, tHero.pClient);

    // 00536f40 RemovePlayerProxyInventory frees this player's node and its items.
    Proxy::RemovePlayerProxyInventory(pGame, tGheed.pNpc, tHero.pPlayer);
    CHECK(Proxy::GetPlayerProxyInventory(pGame, tHero.pPlayer, tGheed.pNpc) == nullptr);

    // Gambling again makes a new one; RemovePlayerFromNpc drops it and the interaction node.
    tGheed.Menu(tHero.pPlayer, 2);
    REQUIRE(Proxy::GetPlayerProxyInventory(pGame, tHero.pPlayer, tGheed.pNpc) != nullptr);
    Proxy::AddPlayerInteraction(pGame, pData, tHero.pPlayer);
    CHECK(HasInteraction(pData, tHero.pPlayer));
    Proxy::RemovePlayerFromNpc(pGame, tHero.pPlayer, tGheed.pNpc);
    CHECK(Proxy::GetPlayerProxyInventory(pGame, tHero.pPlayer, tGheed.pNpc) == nullptr);
    CHECK_FALSE(HasInteraction(pData, tHero.pPlayer));
    // A second removal finds nothing to remove.
    Proxy::RemovePlayerFromNpc(pGame, tHero.pPlayer, tGheed.pNpc);
    tGheed.Close(tHero.pPlayer);
}

TEST_CASE("units4: AddPlayerInteraction finds the player's node or pushes a new one") {
    ITEMS_TEST_REQUIRE_TOWN();
    ::SGAMEDATA * pGame = Town().pGame;
    Hero tA(0, "u4interA");
    Hero tB(1, "u4interB");
    REQUIRE(tA.pPlayer != nullptr);
    REQUIRE(tB.pPlayer != nullptr);
    Npc tNpc(kAkara);
    REQUIRE(tNpc.pNpc != nullptr);
    D2GameNpcStrc * pData = tNpc.Data();
    REQUIRE(pData != nullptr);
    D2NpcPlayerInteractionStrc * pA = Proxy::AddPlayerInteraction(pGame, pData, tA.pPlayer);
    REQUIRE(pA != nullptr);
    CHECK(pA->nPlayerGUID == (int)tA.pPlayer->nUnitGUID);
    D2NpcPlayerInteractionStrc * pB = Proxy::AddPlayerInteraction(pGame, pData, tB.pPlayer);
    CHECK(pData->pPlayerInteractions == pB);
    CHECK(pB->pNext == pA);
    // Found again, not pushed twice.
    CHECK(Proxy::AddPlayerInteraction(pGame, pData, tA.pPlayer) == pA);
    // RemovePlayerFromNpc unlinks a node in the middle of the list and at its head.
    Proxy::RemovePlayerFromNpc(pGame, tA.pPlayer, tNpc.pNpc);
    CHECK_FALSE(HasInteraction(pData, tA.pPlayer));
    CHECK(HasInteraction(pData, tB.pPlayer));
    Proxy::RemovePlayerFromNpc(pGame, tB.pPlayer, tNpc.pNpc);
    CHECK_FALSE(HasInteraction(pData, tB.pPlayer));
}

TEST_CASE("units4: trade actions queue only on an open store and refill requests drop magic stock") {
    ITEMS_TEST_REQUIRE_TOWN();
    ::SGAMEDATA * pGame = Town().pGame;
    Hero tHero(0, "u4queue");
    REQUIRE(tHero.pPlayer != nullptr);
    SetStat(tHero.pPlayer, UNITSTAT_level, 30);
    Npc tNpc(kCharsi);
    REQUIRE(tNpc.pNpc != nullptr);
    D2GameNpcStrc * pData = tNpc.Data();
    REQUIRE(pData != nullptr);
    tNpc.Talk(tHero.pPlayer);
    tNpc.Menu(tHero.pPlayer, 1);
    REQUIRE(pData->sTrade.bStoreFilled == 1);
    REQUIRE(pData->sTrade.bHasStore == 1);
    D2SUnitProxyStrc_Line0x85 * pHead = pData->pProxyQueue;

    // QueueTradeAction (00536790) pushes [unit, action, param, type 0] while the store is filled and
    // trading; otherwise nothing.
    const int32_t bTrading = pData->bTrading;
    pData->bTrading = 0;
    Proxy::QueueTradeAction(tNpc.pNpc, pGame, tHero.pPlayer, 7, 3);
    CHECK(pData->pProxyQueue == pHead);
    pData->bTrading = 1;
    Proxy::QueueTradeAction(tNpc.pNpc, pGame, tHero.pPlayer, 7, 3);
    REQUIRE(pData->pProxyQueue != pHead);
    D2SUnitProxyStrc_Line0x85 * q = pData->pProxyQueue;
    CHECK(q->pUnit == tHero.pPlayer);
    CHECK(q->nAction == 3);
    CHECK(q->dwTradeParam == 7u);
    CHECK(q->nEntryType == 0);
    CHECK(q->pNext == pHead);

    // RefreshGambleForAllNpcs (a level-up) pushes [level, action 4, param 1] on every open store.
    Proxy::RefreshGambleForAllNpcs(pGame, tHero.pPlayer, 31);
    REQUIRE(pData->pProxyQueue != q);
    D2SUnitProxyStrc_Line0x85 * r = pData->pProxyQueue;
    CHECK(r->nAction == 4);
    CHECK(r->dwTradeParam == 1u);
    CHECK((intptr_t)r->pUnit == 31);
    CHECK(r->pNext == q);

    // ProcessNpcItemQueue (005369e0): every entry's param is cleared; each type-0 action-4 entry
    // with a param takes one magic (quality 4) item off the NPC's shelf; type-0 entries stay queued
    // (DiscardTradeListRolls returns 0).
    const int nMagic = CountQuality(tNpc.pNpc, QUALITY_MAGIC);
    Proxy::ProcessNpcItemQueue(pGame, tNpc.pNpc);
    CHECK(r->dwTradeParam == 0u);
    CHECK(q->dwTradeParam == 0u);
    CHECK(pData->pProxyQueue == r);
    CHECK(CountQuality(tNpc.pNpc, QUALITY_MAGIC) == (nMagic > 0 ? nMagic - 1 : 0));
    // A second pass finds no param set: nothing more is taken.
    Proxy::ProcessNpcItemQueue(pGame, tNpc.pNpc);
    CHECK(CountQuality(tNpc.pNpc, QUALITY_MAGIC) == (nMagic > 0 ? nMagic - 1 : 0));

    pData->bTrading = bTrading;
    DropQueued(pData, pHead);
    tNpc.Close(tHero.pPlayer);
}

TEST_CASE("units4: an item held for an NPC goes onto its shelf when the queue is processed") {
    ITEMS_TEST_REQUIRE_TOWN();
    ::SGAMEDATA * pGame = Town().pGame;
    Hero tHero(0, "u4held");
    REQUIRE(tHero.pPlayer != nullptr);
    Npc tNpc(kCharsi);
    REQUIRE(tNpc.pNpc != nullptr);
    D2GameNpcStrc * pData = tNpc.Data();
    REQUIRE(pData != nullptr);
    tNpc.Talk(tHero.pPlayer);
    tNpc.Menu(tHero.pPlayer, 1);
    D2SUnitProxyStrc_Line0x85 * pHead = pData->pProxyQueue;
    D2UnitStrc * pItem = NewItem("isc");
    REQUIRE(pItem != nullptr);
    CItems::SetItemDataPage(pItem, INVPAGE_TRADEGRID1);
    // ItemToInventory takes an item from the cursor mode only, as the vendor's restock hands it over.
    D2Common::Units::ChangeAnimMode(pItem, eD2ItemAnimMode_ns::Cursor);
    // AddItemToNpcProxy (0x85) pushes a type-1 entry.
    Proxy::AddItemToNpcProxy(tNpc.pNpc, pGame, pItem, 0);
    REQUIRE(pData->pProxyQueue != pHead);
    CHECK(pData->pProxyQueue->nEntryType == 1);
    CHECK(pData->pProxyQueue->pUnit == pItem);
    // ProcessNpcItemQueue puts it in the NPC's inventory (ItemToInventory, the other trade grid on a
    // retry), marks it the NPC's (SetItemForNpc) and frees the entry.
    Proxy::ProcessNpcItemQueue(pGame, tNpc.pNpc);
    CHECK(pData->pProxyQueue == pHead);
    bool bOnShelf = false;
    for (D2UnitStrc * p = Inv::GetFirstItem(InvOf(tNpc.pNpc)); p; p = Inv::GetNextItem(p)) {
        bOnShelf = bOnShelf || p == pItem;
    }
    CHECK(bOnShelf);
    tNpc.Close(tHero.pPlayer);
}

TEST_CASE("units4: the act refresh marks an idle store for restock or resets it when the town empties") {
    ITEMS_TEST_REQUIRE_TOWN();
    ::SGAMEDATA * pGame = Town().pGame;
    Hero tHero(0, "u4refresh");
    REQUIRE(tHero.pPlayer != nullptr);
    SetStat(tHero.pPlayer, UNITSTAT_level, 30);
    Npc tNpc(kCharsi);
    REQUIRE(tNpc.pNpc != nullptr);
    D2GameNpcStrc * pData = tNpc.Data();
    REQUIRE(pData != nullptr);
    tNpc.Talk(tHero.pPlayer);
    tNpc.Menu(tHero.pPlayer, 1);
    tNpc.Close(tHero.pPlayer);
    REQUIRE(pData->sTrade.bStoreFilled == 1);
    const int32_t bTrading = pData->bTrading;
    pData->bTrading = 1;

    // bResult 0 (players still in town): a store last traded over 240000 ms ago is flagged for a
    // restock and stamped now (UpdateNpcProxiesForAct 00537230). GetTickCount counts from boot, so
    // the stale stamp is taken back from now: a stamp of 0 is not stale on a machine up for less
    // than four minutes, as a fresh CI runner is.
    const DWORD dwBefore = GetTickCount();
    const DWORD dwStale = dwBefore - 240001u;
    pData->sTrade.bRefillStorePending = 0;
    pData->sTrade.dwLastTradeTick = dwStale;
    Proxy::UpdateNpcProxiesForAct(pGame, 0, FALSE);
    CHECK(pData->sTrade.bRefillStorePending == 1);
    CHECK(pData->sTrade.dwLastTradeTick >= dwBefore);
    // A recent trade is left alone.
    pData->sTrade.bRefillStorePending = 0;
    Proxy::UpdateNpcProxiesForAct(pGame, 0, FALSE);
    CHECK(pData->sTrade.bRefillStorePending == 0);
    // Another act's refresh does not touch an Act I store.
    pData->sTrade.dwLastTradeTick = dwStale;
    Proxy::UpdateNpcProxiesForAct(pGame, 1, FALSE);
    CHECK(pData->sTrade.bRefillStorePending == 0);

    // A player entering the encampment (IterateNpcIntroUnits): the town holds this player, so the
    // refresh runs with bResult 0 and flags the stale store.
    Proxy::IterateNpcIntroUnits(pGame, tHero.pPlayer, LEVEL_RogueEncampment, LEVEL_RogueEncampment);
    CHECK(pData->sTrade.bRefillStorePending == 1);

    // bResult 1 (the town is empty): the store is emptied for a fresh fill.
    Proxy::UpdateNpcProxiesForAct(pGame, 0, TRUE);
    CHECK(pData->sTrade.bStoreFilled == 0);
    CHECK(pData->sTrade.dwLastTradeTick == 0u);
    CHECK(pData->pInventory != nullptr);
    pData->bTrading = bTrading;
    pData->sTrade.bRefillStorePending = 1;
}

TEST_CASE("units4: the NPC's interaction list moves a talking player through its states") {
    ITEMS_TEST_REQUIRE_TOWN();
    ::SGAMEDATA * pGame = Town().pGame;
    Hero tHero(0, "u4substate");
    REQUIRE(tHero.pPlayer != nullptr);
    Hero tOther(1, "u4subother");
    REQUIRE(tOther.pPlayer != nullptr);
    Npc tNpc(kAkara);
    REQUIRE(tNpc.pNpc != nullptr);
    D2MonsterAiStrc * pAi = tNpc.Ai();
    REQUIRE(pAi != nullptr);
    CHECK_FALSE(MAI::HasUnitInSubAi(pAi, tHero.pPlayer));
    // Nobody listed: NpcStateIsntZero reads 1, NpcStateIs2 reads 0.
    CHECK(MAI::NpcStateIsntZero(tNpc.pNpc, tHero.pPlayer) == 1);
    CHECK(MAI::NpcStateIs2(tNpc.pNpc, tHero.pPlayer) == 0);
    tNpc.Talk(tHero.pPlayer);
    REQUIRE(MAI::HasUnitInSubAi(pAi, tHero.pPlayer));
    CHECK(MAI::HasAiSub(pAi));
    CHECK(MAI::CountMonstersByAi(pAi) == 1);
    CHECK_FALSE(MAI::HasUnitInSubAi(pAi, tOther.pPlayer));
    // 0 -> 1 (NpcStateMoveState0To1, which also runs the heal on interact) -> 2 (NpcStateMoveState1To2).
    MAI::NpcStateMoveState0To1(pGame, tHero.pPlayer, tNpc.pNpc, pAi);
    CHECK(MAI::NpcStateIsntZero(tNpc.pNpc, tHero.pPlayer) == 1);
    CHECK(MAI::NpcStateIs2(tNpc.pNpc, tHero.pPlayer) == 0);
    MAI::NpcStateMoveState1To2(tNpc.pNpc, tHero.pPlayer);
    CHECK(MAI::NpcStateIs2(tNpc.pNpc, tHero.pPlayer) == 1);
    // A second 1 -> 2 on state 2 changes nothing; a player not listed is ignored.
    MAI::NpcStateMoveState1To2(tNpc.pNpc, tHero.pPlayer);
    MAI::NpcStateMoveState1To2(tNpc.pNpc, tOther.pPlayer);
    CHECK(MAI::NpcStateIs2(tNpc.pNpc, tHero.pPlayer) == 1);

    // FreeAndResetAiSub (00?) on a listed player of state >= 1 unlinks it and clears its interaction.
    MAI::FreeAndResetAiSub(pGame, tHero.pPlayer, tNpc.pNpc, pAi);
    CHECK_FALSE(MAI::HasUnitInSubAi(pAi, tHero.pPlayer));
    CHECK_FALSE(MAI::HasAiSub(pAi));

    // ClearAISub empties the list, tells each listed player's client the interaction stopped
    // (SendInteractionStop) and clears its interaction.
    tNpc.Talk(tHero.pPlayer);
    tNpc.Talk(tOther.pPlayer);
    CHECK(MAI::CountMonstersByAi(pAi) == 2);
    tHero.TakePackets();
    MAI::ClearAISub(pGame, tNpc.pNpc, nullptr, false);
    CHECK(pAi->pAiSub == nullptr);
    CHECK_FALSE(tHero.TakePackets().empty());
    eD2UnitType eType = 0;
    uint32_t nGuid = 0;
    CHECK_FALSE(D2Game::UNIT::SUnit::GetInteractInfo(tHero.pPlayer, &eType, &nGuid));
    // Not a monster: nothing.
    MAI::ClearAISub(pGame, tHero.pPlayer, nullptr, false);
}
