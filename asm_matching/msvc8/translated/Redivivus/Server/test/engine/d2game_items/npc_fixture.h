// Redivivus' own code, not recovered from any Blizzard binary.
//
// A town NPC for the trading cases: spawned by SpawnMonster beside the spawn point, talked to as the
// 0x13 interact and 0x38 menu packets do (NPCBeginInteractionFromUnit, UseMenu), freed afterwards.
#pragma once

#include "Redivivus/Server/test/engine/d2game_items/items_fixture.h"

#include "Source/D2Common/DataTbls/MonsterTbls.h"
#include "Source/D2Game/Monster/MonsterAI.h"
#include "Source/D2Game/Monsters/Spawn.h"
#include "Source/D2Game/Quests/QUESTS.h"
#include "Source/D2Game/Unit/SUNITNPC.h"
#include "Source/D2Game/Unit/sunitproxy.h"
#include "Source/D2Headers/D2OriginalModes.h"

namespace d2game_items {

namespace NPC = D2Game::UNIT::SUNITNPC;

// monstats.txt rows of the Act I town NPCs.
constexpr int32_t kGheed = 0x93;
constexpr int32_t kAkara = 0x94;
constexpr int32_t kKashya = 0x96;
constexpr int32_t kCharsi = 0x9a;
constexpr int32_t kCain = 0x92;

struct Npc {
    UNIT * pNpc = nullptr;

    explicit Npc(int32_t nClass, int nDx = 2, int nDy = 0) {
        Where & w = Town();
        if (w.pGame) {
            pNpc = D2Game::Monsters::Spawn::SpawnMonster(w.pGame, w.pRoom, nClass, w.nX + nDx, w.nY + nDy, MMODE_NEUTRAL);
        }
        // The vendor's stock lives in the game's NPC record, shared by every unit of the class: ask
        // for a restock, as the record's timer does (sunitproxy), so this unit gets a store.
        if (D2GameNpcStrc * pData = Data()) {
            pData->sTrade.bRefillStorePending = 1;
        }
    }

    ~Npc() {
        if (pNpc) {
            SUnit::FreeServerUnit(Town().pGame, pNpc);
        }
    }

    D2MonsterAiStrc * Ai() const {
        return pNpc && pNpc->uTypeData.ptMonsterInfo ? pNpc->uTypeData.ptMonsterInfo->pMonsterAi : nullptr;
    }

    D2GameNpcStrc * Data() const {
        int nIndex = 0;
        return pNpc ? D2Game::UNIT::sunitproxy::GetGameNpcByUnit(Town().pGame, pNpc, &nIndex) : nullptr;
    }

    uint32_t Guid() const {
        return UnitGetId(pNpc);
    }

    // The player starts talking to the NPC (the interact packet's server half). NPC talk sends the
    // quest log, which needs the game's quest set: the first player to join picks it
    // (OnPlayerJoinGame), so a hero joins the quests first.
    void Talk(UNIT * pPlayer) {
        D2Game::Quests::QUESTS::OnPlayerJoinGame(Town().pGame, pPlayer, 0);
        D2Game::Monster::MonsterAI::NPCBeginInteractionFromUnit(Town().pGame, pPlayer, pNpc, Ai(), 0);
    }

    // The 0x38 menu: 1 trade, 2 gamble, 3 hire (UseMenu's quest-state argument carries the menu).
    int Menu(UNIT * pPlayer, int nMenu, uint32_t nParam = 0) {
        return NPC::UseMenu(Town().pGame, pPlayer, (eD2QuestState)nMenu, Guid(), nParam);
    }

    void Close(UNIT * pPlayer) {
        D2Game::PLAYER::Player::EndInteraction(Town().pGame, pPlayer);
    }

    const D2NpcTxt * Txt() const {
        return D2Common::DATATBLS::MonsterTbls::NpcGetLine(UnitGetClass(pNpc));
    }

    Npc(const Npc &) = delete;
    Npc & operator=(const Npc &) = delete;
};

}  // namespace d2game_items
