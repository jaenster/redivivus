// Redivivus' own code, not recovered from any Blizzard binary.
//
// The realm callback table the engine calls (D2BattleNetEventCallbackTable, registered with
// SetupAsBnetServer), translated into the host's rd_realm_callbacks.
//
// Every slot here is a function of exactly the slot's type, assigned without a cast: the
// engine is compiled from this tree, so the table's declared prototypes are the calling
// contract, and a function of another type called through a slot would be undefined (on
// x86, a wrong __fastcall stack count corrupts the engine's stack where nothing checks it).
// Slots the engine tests for null before calling stay null when nothing needs them.
//
// A player's session: validate_join hands the engine a per-join cookie as the client's
// player data (FindPlayerToken's second out argument, pClient->dwPlayerData); the engine
// gives it back on the character delivery (OnDatabaseCharacterReceived checks it),
// on every save and on the leave. The session keeps the account and the game for the
// notifications whose engine arguments lack them.
#include <cstddef>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <ctime>

#include "Source/globals/globals.h"
#include "Source/D2Client/D2BattleNetEventCallbackTable.h"  // the realm table, filed under D2Client
#include "Source/D2Client/D2ClientStrc.h"
#include "Source/D2Client/Game/Game/SGAMEDATA.h"
#include "Source/D2Common/D2Common.h"
#include "Source/D2Common/DataTbls/LvlTbls.h"
#include "Source/D2Common/Dungeon/Dungeon.h"
#include "Source/D2Common/Stats/StatsEx.h"
#include "Source/D2Common/Units/Units.h"
#include "Source/D2Game/Game/Clients.h"
#include "Source/D2Game/Game/Server.h"
#include "Source/D2Game/Game/Server/ServerCmd.h"
#include "Source/D2Game/Unit/SUnit.h"
#include "Source/D2Net/D2Net.h"
#include "Redivivus/Server/ServerInternal.h"

namespace Redivivus::Server {
namespace {

namespace GS = D2Game::GAME::Server;

struct Session {
    uint32_t nCookie;  // 0: a free slot
    rd_game_id nGameId;
    uint32_t nAge;     // gnNextCookie when it was made: the oldest goes first when all are taken
    char szCharName[RD_CHAR_NAME_MAX];
    char szAccount[RD_ACCOUNT_NAME_MAX];
    char aGuildTag[4];     // validate_join's guild_tag; all NUL: the save's
    uint16_t nGuildFlags;  // validate_join's guild_flags; 0: the save's
};

// Joins in flight and players in games. Bounded: a join the engine drops before it creates
// the client (the game vanished) never reaches the leave that would end its session, so when
// every slot is taken the oldest is reused. The engine seats at most 8 players in each of at
// most RD_ENGINE_MAX_GAMES games.
constexpr size_t kMaxSessions = 256;
constexpr size_t kMaxPendingLoads = 256;

Lock gRealmLock;  // guards everything below
Session gaSessions[kMaxSessions];
rd_request_id gaPendingLoads[kMaxPendingLoads];  // 0: a free slot
uint32_t gnNextCookie = 0;
uint64_t gnDropSeedState = 0;

uint32_t NextCookie() {
    gnNextCookie++;
    if (gnNextCookie == 0) {
        gnNextCookie = 1;
    }
    return gnNextCookie;
}

void CopyField(char * szOut, size_t nSize, const char * szIn) {
    size_t n = 0;
    if (szIn) {
        for (; n + 1 < nSize && szIn[n]; n++) {
            szOut[n] = szIn[n];
        }
    }
    memset(szOut + n, 0, nSize - n);
}

const Session * FindSessionByCookie(uint32_t nCookie) {
    for (const Session & s : gaSessions) {
        if (nCookie && s.nCookie == nCookie) {
            return &s;
        }
    }
    return nullptr;
}

const Session * FindSession(rd_game_id nGameId, const char * szCharName) {
    if (!szCharName) {
        return nullptr;
    }
    for (const Session & s : gaSessions) {
        if (s.nCookie && (nGameId == 0 || s.nGameId == nGameId) && strcmp(s.szCharName, szCharName) == 0) {
            return &s;
        }
    }
    return nullptr;
}

Session * NewSession() {
    Session * pOldest = &gaSessions[0];
    for (Session & s : gaSessions) {
        if (!s.nCookie) {
            return &s;
        }
        if (s.nAge < pOldest->nAge) {
            pOldest = &s;
        }
    }
    return pOldest;
}

void DropSession(uint32_t nCookie) {
    for (Session & s : gaSessions) {
        if (s.nCookie == nCookie) {
            memset(&s, 0, sizeof(s));
        }
    }
    for (rd_request_id & n : gaPendingLoads) {
        if (n && (uint32_t)(n >> 32) == nCookie) {
            n = 0;
        }
    }
}

// The account a session holds for a player, or "", copied out under the lock.
struct AccountName {
    char sz[RD_ACCOUNT_NAME_MAX];
};

AccountName AccountFor(rd_game_id nGameId, const char * szCharName) {
    AccountName t;
    LockGuard tLock(gRealmLock);
    const Session * s = FindSession(nGameId, szCharName);
    CopyField(t.sz, sizeof(t.sz), s ? s->szAccount : "");
    return t;
}

const char * Str(const char * sz) {
    return sz ? sz : "";
}

// SplitMix64: well-spread low bits, which the drop rolls (state mod a small range) read.
uint32_t NextDropSeed() {
    LockGuard tLock(gRealmLock);
    if (gnDropSeedState == 0) {
        // Per process: two servers started in the same second differ by their tick count.
        uint32_t aNow[2];
        NowFileTime(aNow);
        gnDropSeedState = (((uint64_t)aNow[1] << 32) | aNow[0]) ^ ((uint64_t)GetTickCount() << 16);
    }
    gnDropSeedState += 0x9E3779B97F4A7C15ull;
    uint64_t z = gnDropSeedState;
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
    z ^= z >> 31;
    const uint32_t v = (uint32_t)z;
    return v ? v : 0x9E3779B9u;
}

// ---------------------------------------------------------------------------------------
// The slots, in table order.
// ---------------------------------------------------------------------------------------

// 0x00, QServerDestroyGameByToken: (game id, product 'D2XP'/'D2DV', players spawned, seconds).
void __fastcall CloseGame(uint32_t nGameId, uint32_t nProduct, uint32_t nSpawnedPlayers, uint32_t nSeconds) {
    ForgetGame(nGameId);
    const rd_realm_callbacks & r = Realm();
    if (r.on_game_close) {
        rd_game_closed t;
        memset(&t, 0, sizeof(t));
        t.game_id = nGameId;
        t.expansion = nProduct == 0x44325850 ? 1 : 0;  // 'D2XP'
        t.players_spawned = nSpawnedPlayers;
        t.seconds = nSeconds;
        r.on_game_close(r.user, &t);
    }
    Log(RD_LOG_INFO, "game %u closed after %u s", (unsigned)nGameId, (unsigned)nSeconds);
}

// 0x04, CleanUpClient: a client left. The engine's arguments: &pClient->pRealm, the game id,
// class, level, experience (low dword, then its sign), the character status, the character
// name, the appearance block, pClient->dwSave, 0, 0, the account, pClient->dwPlayerData,
// five zeros, &pClient->ftFileTime.
void __fastcall LeaveGame(uint32_t *, int nGameId, int nClass, int nLevel, int nExperience, int, int nStatus,
                          void * pCharName, void *, int, int, int, void * pAccount, int nPlayerData,
                          int, int, int, int, int, void *) {
    const char * szCharName = Str((const char *)pCharName);
    {
        LockGuard tLock(gRealmLock);
        DropSession((uint32_t)nPlayerData);
    }
    const rd_realm_callbacks & r = Realm();
    if (r.on_player_leave) {
        rd_player_info t;
        memset(&t, 0, sizeof(t));
        t.game_id = (rd_game_id)(uint16_t)nGameId;
        t.char_name = szCharName;
        t.account_name = Str((const char *)pAccount);
        t.char_class = (uint32_t)nClass;
        t.char_level = (uint32_t)nLevel;
        t.char_status = (uint32_t)(uint16_t)nStatus;
        t.experience = (uint32_t)nExperience;
        r.on_player_leave(r.user, &t);
    }
}

// 0x08, SrvJoinGame: the client is in the game and waits for its character.
// The first argument is &pClient->pRealm. The answer must not come from inside this call:
// the engine marks the client as waiting (ClientSetDwSaveTo1) only after it returns, so the
// answer is queued and handed over on the next pass (RunPendingWork).
void __fastcall GetDatabaseCharacter(D2ClientStrc * pRealmField, LPCSTR szCharName, DWORD dwClientId, LPCSTR szAccount) {
    const D2ClientStrc * pClient = (const D2ClientStrc *)((const char *)pRealmField - offsetof(D2ClientStrc, pRealm));
    const uint32_t nCookie = pClient->dwPlayerData;
    const rd_game_id nGameId = pClient->pGame ? pClient->pGame->nServerToken : 0;
    const rd_request_id nRequestId = ((rd_request_id)nCookie << 32) | (uint32_t)dwClientId;
    {
        LockGuard tLock(gRealmLock);
        bool bStored = false;
        for (rd_request_id & n : gaPendingLoads) {
            if (!n) {
                n = nRequestId;
                bStored = true;
                break;
            }
        }
        if (!bStored) {
            Log(RD_LOG_ERROR, "character %s: too many loads pending, refused", Str(szCharName));
        }
    }
    const rd_realm_callbacks & r = Realm();
    if (!r.load_character) {
        Log(RD_LOG_WARN, "character %s (account %s) requested, no realm to load it from", Str(szCharName), Str(szAccount));
        rd_character_refuse(Handle(), nRequestId);
        return;
    }
    rd_character_request t;
    memset(&t, 0, sizeof(t));
    t.request_id = nRequestId;
    t.game_id = nGameId;
    t.client_id = (uint32_t)dwClientId;
    t.char_name = Str(szCharName);
    t.account_name = Str(szAccount);
    r.load_character(r.user, &t);
}

// 0x0C, SaveToFileBnet: (&realm id, character name, account, &{u16 size; .d2s}, size + 2,
// pClient->dwPlayerData).
void __fastcall SaveDatabaseCharacter(uint32_t *, char * szCharName, char * szAccount, void * pSave, int nSize,
                                      uint32_t nPlayerData) {
    if (!pSave || nSize <= 2) {
        Log(RD_LOG_WARN, "save of %s: the engine passed no data", Str(szCharName));
        return;
    }
    const rd_realm_callbacks & r = Realm();
    if (!r.save_character) {
        Log(RD_LOG_WARN, "save of %s (account %s, %d bytes) dropped, no realm to store it", Str(szCharName), Str(szAccount), nSize - 2);
        return;
    }
    rd_game_id nGameId = 0;
    {
        LockGuard tLock(gRealmLock);
        const Session * s = FindSessionByCookie(nPlayerData);
        if (s) {
            nGameId = s->nGameId;
        }
    }
    rd_character_save t;
    memset(&t, 0, sizeof(t));
    t.game_id = nGameId;
    t.char_name = Str(szCharName);
    t.account_name = Str(szAccount);
    t.data = (const uint8_t *)pSave + 2;
    t.size = (uint32_t)(nSize - 2);
    r.save_character(r.user, &t);
}

// 0x10: the engine's own log line, cdecl and variadic. Only ever tested for null in 1.14d
// (beside the system-message slot), but it is the realm's log, so it logs.
void ServerLogMessage(int nLevel, const char * szFormat, ...) {
    char szLine[1024];
    va_list args;
    va_start(args, szFormat);
    vsnprintf(szLine, sizeof(szLine), szFormat ? szFormat : "", args);
    va_end(args);
    Log(RD_LOG_DEBUG, "engine[%d]: %s", nLevel, szLine);
}

// 0x14, UpdateClients: a player is in the game (state 4, visible to the others).
void __fastcall EnterGame(uint32_t nGameId, char * szCharName, uint16_t nClass, uint32_t nLevel, uint32_t nStatus) {
    const rd_realm_callbacks & r = Realm();
    if (!r.on_player_enter) {
        return;
    }
    const AccountName tAccount = AccountFor(nGameId, szCharName);
    rd_player_info t;
    memset(&t, 0, sizeof(t));
    t.game_id = nGameId;
    t.char_name = Str(szCharName);
    t.account_name = tAccount.sz;
    t.char_class = nClass;
    t.char_level = nLevel;
    t.char_status = nStatus & 0xffff;
    r.on_player_enter(r.user, &t);
}

// 0x18, IsValidChecks: (character name, the logon's game hash, the logon's
// game token = the game id, then six out arguments: the account (a 52-byte buffer), the
// client's player data, and four the engine passes on but never reads).
// FindPlayerToken refused a join because the game was full; the engine reports it next, on this
// thread, as a refusal of the realm.
bool gbFullRefused = false;

int __fastcall FindPlayerToken(char * szCharName, uint32_t nGameHash, int nGameToken, void * pAccountOut,
                               void * pPlayerDataOut, void *, void *, void *, void *) {
    const rd_realm_callbacks & r = Realm();
    if (!r.validate_join) {
        Log(RD_LOG_INFO, "join of %s refused, no realm issued it", Str(szCharName));
        return 0;
    }
    rd_join_request tRequest;
    memset(&tRequest, 0, sizeof(tRequest));
    tRequest.game_id = (rd_game_id)(uint16_t)nGameToken;
    tRequest.game_hash = nGameHash;
    tRequest.char_name = Str(szCharName);
    // A game full at the players its creator chose (rd_game_params.max_players). The engine's
    // own full check (sIsTokenFirstGame) runs only without a realm, and CreateClient's limit is
    // the engine's, so a chosen one is held here, before the realm takes the join.
    uint32_t nPlayers = 0;
    uint32_t nMaxPlayers = 0;
    if (GameIsFull(tRequest.game_id, &nPlayers, &nMaxPlayers)) {
        Log(RD_LOG_INFO, "join of %s to game %u refused, the game is full (%u of %u players)", Str(szCharName),
            (unsigned)tRequest.game_id, (unsigned)nPlayers, (unsigned)nMaxPlayers);
        // IsValidChecks reports this refusal as the realm's, right after (JoinRefused).
        gbFullRefused = true;
        return 0;
    }
    rd_join_grant tGrant;
    memset(&tGrant, 0, sizeof(tGrant));
    if (!r.validate_join(r.user, &tRequest, &tGrant)) {
        Log(RD_LOG_INFO, "join of %s to game %u refused by the realm", Str(szCharName), (unsigned)tRequest.game_id);
        return 0;
    }
    tGrant.account_name[RD_ACCOUNT_NAME_MAX - 1] = '\0';
    uint32_t nCookie;
    {
        LockGuard tLock(gRealmLock);
        Session * s = NewSession();
        memset(s, 0, sizeof(*s));
        nCookie = NextCookie();
        s->nCookie = nCookie;
        s->nAge = nCookie;
        s->nGameId = tRequest.game_id;
        CopyField(s->szCharName, sizeof(s->szCharName), szCharName);
        CopyField(s->szAccount, sizeof(s->szAccount), tGrant.account_name);
        memcpy(s->aGuildTag, tGrant.guild_tag, sizeof(s->aGuildTag));
        s->nGuildFlags = tGrant.guild_flags;
    }
    if (pAccountOut) {
        memcpy(pAccountOut, tGrant.account_name, strlen(tGrant.account_name) + 1);
    }
    if (pPlayerDataOut) {
        *(uint32_t *)pPlayerDataOut = nCookie;
    }
    return 1;
}

// 0x20, SrvJoinGame: the client could not be added to the game after it was admitted.
// The first argument is &pGame->pBnetGameData.
void __fastcall UnlockDatabaseCharacter(uint32_t * pGameData, char * szCharName, char * szAccount) {
    rd_game_id nGameId = 0;
    if (pGameData) {
#if defined(__clang__) || defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Winvalid-offsetof"
#endif
        const ::SGAMEDATA * pGame = (const ::SGAMEDATA *)((const char *)pGameData - offsetof(::SGAMEDATA, pBnetGameData));
#if defined(__clang__) || defined(__GNUC__)
#pragma GCC diagnostic pop
#endif
        nGameId = pGame->nServerToken;
    }
    {
        LockGuard tLock(gRealmLock);
        const Session * s = FindSession(nGameId, szCharName);
        if (s) {
            DropSession(s->nCookie);
        }
    }
    const rd_realm_callbacks & r = Realm();
    if (r.release_character) {
        r.release_character(r.user, nGameId, Str(szCharName), Str(szAccount));
    }
}

// 0x28, SaveAllPlayers / SavePlayerOnCleanUp: a character's ladder standing.
void __fastcall UpdateCharacterLadder(char * szCharName, uint16_t nClass, uint32_t nLevel, uint64_t nExperience,
                                      uint16_t nStatus, void *) {
    const rd_realm_callbacks & r = Realm();
    if (!r.on_ladder_update) {
        return;
    }
    rd_game_id nGameId = 0;
    AccountName tAccount;
    {
        LockGuard tLock(gRealmLock);
        const Session * s = FindSession(0, szCharName);
        if (s) {
            nGameId = s->nGameId;
        }
        CopyField(tAccount.sz, sizeof(tAccount.sz), s ? s->szAccount : "");
    }
    rd_player_info t;
    memset(&t, 0, sizeof(t));
    t.game_id = nGameId;
    t.char_name = Str(szCharName);
    t.account_name = tAccount.sz;
    t.char_class = nClass;
    t.char_level = nLevel;
    t.char_status = nStatus;
    t.experience = nExperience;
    r.on_ladder_update(r.user, &t);
}

// 0x2C, a level up: (game id, character name, class, level).
void __fastcall UpdateGameInformation(int nGameId, char * szCharName, int32_t nClass, int32_t nLevel) {
    const rd_realm_callbacks & r = Realm();
    if (!r.on_player_update) {
        return;
    }
    const rd_game_id nId = (rd_game_id)(uint16_t)nGameId;
    const AccountName tAccount = AccountFor(nId, szCharName);
    rd_player_info t;
    memset(&t, 0, sizeof(t));
    t.game_id = nId;
    t.char_name = Str(szCharName);
    t.account_name = tAccount.sz;
    t.char_class = (uint32_t)nClass;
    t.char_level = (uint32_t)nLevel;
    r.on_player_update(r.user, &t);
}

// 0x34, CreateBattleNetGame: the value is stored in pGame->pBnetGameData, which the drop
// code reads as the low half of the item-quality random state. Left null, every game would
// roll the same qualities, so every game gets its own seed.
int SetGameData() {
    return (int)NextDropSeed();
}

// 0x38, SaveToFileBnet: the character was checked and is unchanged since the realm's copy.
void __fastcall RelockDatabaseCharacter(uint32_t *, char * szCharName, char * szAccount) {
    const rd_realm_callbacks & r = Realm();
    if (r.character_unchanged) {
        r.character_unchanged(r.user, Str(szCharName), Str(szAccount));
    }
}

// 0x54, CalculateGetFlags: the realm's stored save time, compared with the time the
// delivery set for the client (now). Called without a null test, so it is always set; zero
// ("oldest") makes the delivered save the current one, which it is.
void __fastcall GetDatabaseFileTime(FILETIME * pFileTime) {
    if (pFileTime) {
        pFileTime->dwLowDateTime = 0;
        pFileTime->dwHighDateTime = 0;
    }
}

// The engine's refusal hook (Server.h): a join refused by the game logon's checks, with the
// token and name the client sent, or by a 0xB4 (SendConnectionRefused), with neither: the
// game is the one the connection was assigned to, the name the one its client record has.
// The connections whose logon the checks refused, closed on the next pass (CloseRefusedLogons)
// once the 0xB4 that tells the client why went out. gbTellingRefusal: that 0xB4 is passing
// through the engine's hook, which reports every 0xB4; this one was reported already.
int32_t gaRefusedLogons[64];
uint32_t gnRefusedLogons = 0;
bool gbTellingRefusal = false;

void __fastcall JoinRefused(int32_t nClientId, uint16_t nGameToken, const char * szCharName, int32_t nReason) {
    if (gbTellingRefusal) {
        return;
    }
    if (gbFullRefused) {
        gbFullRefused = false;
        if (nReason == GS::SERVER_JOIN_REFUSED_REALM) {
            nReason = RD_JOIN_REFUSED_GAME_FULL;
        }
    }
    rd_game_id nGameId = nGameToken;
    if (!nGameId) {
        nGameId = GameIdOfHashToken(D2Net::Game::Server::QServerGetClientGameToken((uint32_t)nClientId));
    }
    char szName[RD_CHAR_NAME_MAX];
    if (szCharName) {
        CopyField(szName, sizeof(szName), szCharName);  // the client's bytes: cut at 15
    } else {
        char szFound[RD_CHAR_NAME_MAX];
        memset(szFound, 0, sizeof(szFound));
        // GetPlayerNameByClientId answers 0 when it found the client.
        const bool bFound = !D2Game::GAME::Clients::GetPlayerNameByClientId(nClientId, szFound);
        CopyField(szName, sizeof(szName), bFound ? szFound : "");
    }
    const AccountName tAccount = AccountFor(nGameId, szName);
    Log(RD_LOG_INFO, "join of %s (account %s, client %d) to game %u refused: reason 0x%x", szName,
        tAccount.sz[0] ? tAccount.sz : "-", (int)nClientId, (unsigned)nGameId, (unsigned)nReason);
    const rd_realm_callbacks & r = Realm();
    if (r.on_join_refused) {
        rd_join_refusal t;
        memset(&t, 0, sizeof(t));
        t.game_id = nGameId;
        t.client_id = (uint32_t)nClientId;
        t.char_name = szName;
        t.account_name = tAccount.sz;
        t.reason = (uint32_t)nReason;
        r.on_join_refused(r.user, &t);
    }
    // A refusal of the game logon's checks leaves the connection open in the engine: the realm
    // path of D2GS_GAMELOGON (CCmd) answers nothing and drops nothing. The client is told as the
    // engine tells it without a realm (sIsTokenFirstGame: 0x0F for a full game, 6 for any other
    // refusal) and the connection is closed. CONNECTION_IN_USE is a connection already in a game:
    // that one stays.
    if (nReason > 0x100 && nReason != GS::SERVER_JOIN_REFUSED_CONNECTION_IN_USE) {
        gbTellingRefusal = true;
        GS::ServerCmd::SendConnectionRefused(nClientId, nReason == RD_JOIN_REFUSED_GAME_FULL ? 0x0f : 0x06);
        gbTellingRefusal = false;
        bool bQueued = false;
        for (uint32_t i = 0; i < gnRefusedLogons; i++) {
            bQueued = bQueued || gaRefusedLogons[i] == nClientId;
        }
        if (!bQueued) {
            if (gnRefusedLogons == sizeof(gaRefusedLogons) / sizeof(gaRefusedLogons[0])) {
                D2Net::Game::Server::QServerKillConnection(nClientId);  // a flood: no wait for the 0xB4
            } else {
                gaRefusedLogons[gnRefusedLogons++] = nClientId;
            }
        }
    }
}

}  // namespace

// The engine's codes are the API's.
static_assert(RD_JOIN_REFUSED_NAME_LENGTH == GS::SERVER_JOIN_REFUSED_NAME_LENGTH, "refusal codes");
static_assert(RD_JOIN_REFUSED_LANGUAGE == GS::SERVER_JOIN_REFUSED_LANGUAGE, "refusal codes");
static_assert(RD_JOIN_REFUSED_CONNECTION_IN_USE == GS::SERVER_JOIN_REFUSED_CONNECTION_IN_USE, "refusal codes");
static_assert(RD_JOIN_REFUSED_NAME_IN_USE == GS::SERVER_JOIN_REFUSED_NAME_IN_USE, "refusal codes");
static_assert(RD_JOIN_REFUSED_NO_GAME == GS::SERVER_JOIN_REFUSED_NO_GAME, "refusal codes");
static_assert(RD_JOIN_REFUSED_CLASS == GS::SERVER_JOIN_REFUSED_CLASS, "refusal codes");
static_assert(RD_JOIN_REFUSED_NAME_CHARACTERS == GS::SERVER_JOIN_REFUSED_NAME_CHARACTERS, "refusal codes");
static_assert(RD_JOIN_REFUSED_REALM == GS::SERVER_JOIN_REFUSED_REALM, "refusal codes");

// The engine asks whether a seat whose connection is gone may be ended for this logon (Server.h).
static int32_t __fastcall StaleSeat(const char * szCharName) {
    const rd_realm_callbacks & r = Realm();
    char szName[RD_CHAR_NAME_MAX];
    CopyField(szName, sizeof(szName), szCharName);
    const int32_t bRelease = r.release_stale_seat && r.release_stale_seat(r.user, szName) ? 1 : 0;
    Log(RD_LOG_INFO, "%s is still seated with its connection gone: %s", szName,
        bRelease ? "the seat is ended for the new logon" : "the logon is refused");
    return bRelease;
}

// A level's name in the game's language (Levels.txt's LevelName through the string table, as
// the load converts it), UTF-8 for the host; "" for no level.
static void AreaName(uint32_t nArea, char * szOut, size_t nCap) {
    size_t n = 0;
    const D2LevelsTxt * pRow = nArea != 0 ? D2Common::DATATBLS::LvlTbls::LevelsGetLine((eD2LevelId)nArea) : nullptr;
    for (size_t i = 0; pRow && i < sizeof(pRow->wszLevelName) / sizeof(pRow->wszLevelName[0]); i++) {
        const uint16_t w = pRow->wszLevelName[i];
        const size_t nLen = w < 0x80 ? 1 : w < 0x800 ? 2 : 3;
        if (w == 0 || n + nLen >= nCap) {
            break;
        }
        if (nLen == 1) {
            szOut[n++] = (char)w;
        } else if (nLen == 2) {
            szOut[n++] = (char)(0xC0 | (w >> 6));
            szOut[n++] = (char)(0x80 | (w & 0x3F));
        } else {
            szOut[n++] = (char)(0xE0 | (w >> 12));
            szOut[n++] = (char)(0x80 | ((w >> 6) & 0x3F));
            szOut[n++] = (char)(0x80 | (w & 0x3F));
        }
    }
    szOut[n] = 0;
}

// The engine's chat hook (Server.h): a player's line, before anyone hears it.
static int32_t __fastcall Chat(::SGAMEDATA * pGame, D2UnitStrc * pUnit, const char * szText, const char * szWhisperTo) {
    const rd_realm_callbacks & r = Realm();
    D2ClientStrc * pClient = r.on_player_chat ? D2Game::UNIT::SUnit::UnitGetClient(pUnit, (char *)__FILE__, __LINE__) : nullptr;
    if (!pClient) {
        return 0;
    }
    char szName[RD_CHAR_NAME_MAX];
    CopyField(szName, sizeof(szName), pClient->szCharName);
    const rd_game_id nGameId = pGame ? pGame->nServerToken : 0;
    AccountName tAccount;
    {
        LockGuard tLock(gRealmLock);
        const Session * s = FindSessionByCookie(pClient->dwPlayerData);
        CopyField(tAccount.sz, sizeof(tAccount.sz), s ? s->szAccount : "");
    }
    D2RoomStrc * pRoom = D2Common::Units::UnitGetRoom(pUnit);
    rd_player_info t;
    memset(&t, 0, sizeof(t));
    t.game_id = nGameId;
    t.char_name = szName;
    t.account_name = tAccount.sz;
    t.char_class = pClient->nClass;
    t.char_level = (uint32_t)D2Common::Stats::StatsEx::StatsGetCurrentStat(pUnit, UNITSTAT_level, 0);
    t.char_status = pClient->nCharacterStatus;
    t.act = pClient->nAct;
    t.area = pRoom ? (uint32_t)D2Common::DUNGEON::Dungeon::DrlgRoomGetLevelIdFromRoom(pRoom) : 0;
    t.x = D2Common::Units::GetXPosFromDynamicPathUnit(pUnit);
    t.y = D2Common::Units::GetYPosFromDynamicPathUnit(pUnit);
    char szAreaName[RD_AREA_NAME_MAX];
    AreaName(t.area, szAreaName, sizeof(szAreaName));
    t.area_name = szAreaName;
    return r.on_player_chat(r.user, &t, Str(szText), Str(szWhisperTo)) ? 1 : 0;
}

// The engine's guild hook (Server.h): the character loaded; the realm's tag and flags, if
// validate_join gave them, go over what its save set.
static void __fastcall Guild(D2ClientStrc * pClient) {
    char aTag[4];
    uint16_t nFlags = 0;
    {
        LockGuard tLock(gRealmLock);
        const Session * s = pClient ? FindSessionByCookie(pClient->dwPlayerData) : nullptr;
        if (!s) {
            return;
        }
        memcpy(aTag, s->aGuildTag, sizeof(aTag));
        nFlags = s->nGuildFlags;
    }
    if (aTag[0]) {
        D2Game::GAME::Clients::SetGuildTag(pClient, aTag);
    }
    if (nFlags) {
        D2Game::GAME::Clients::SetGuildFlags(pClient, (short)nFlags);
    }
}

void CloseRefusedLogons() {
    const uint32_t n = gnRefusedLogons;
    gnRefusedLogons = 0;
    for (uint32_t i = 0; i < n; i++) {
        D2Net::Game::Server::QServerKillConnection(gaRefusedLogons[i]);
    }
}

D2BattleNetEventCallbackTable * BuildRealmTable() {
    static D2BattleNetEventCallbackTable sTable;
    memset(&sTable, 0, sizeof(sTable));
    sTable.fpCloseGame = &CloseGame;
    sTable.fpLeaveGame = &LeaveGame;
    sTable.fpGetDatabaseCharacter = &GetDatabaseCharacter;
    sTable.fpSaveDatabaseCharacter = &SaveDatabaseCharacter;
    sTable.fpServerLogMessage = (uint8_t *)(void *)&ServerLogMessage;  // typed as data in the tree; never called through
    sTable.fpEnterGame = &EnterGame;
    sTable.fpFindPlayerToken = &FindPlayerToken;
    sTable.fpUnlockDatabaseCharacter = &UnlockDatabaseCharacter;
    sTable.fpUpdateCharacterLadder = &UpdateCharacterLadder;
    sTable.fpUpdateGameInformation = &UpdateGameInformation;
    sTable.fpSetGameData = &SetGameData;
    sTable.fpRelockDatabaseCharacter = &RelockDatabaseCharacter;
    sTable.fpGetDatabaseFileTime = &GetDatabaseFileTime;
    // Not a slot of the table, but the realm's to hear: the engine's refusals.
    GS::gpfnServerJoinRefusedHook = &JoinRefused;
    GS::gpfnServerStaleSeatHook = &StaleSeat;
    GS::gpfnServerChatHook = &Chat;
    GS::gpfnServerGuildHook = &Guild;
    return &sTable;
}

void ResetRealmState() {
    LockGuard tLock(gRealmLock);
    memset(gaSessions, 0, sizeof(gaSessions));
    memset(gaPendingLoads, 0, sizeof(gaPendingLoads));
}

bool IsRequestPending(rd_request_id nRequestId) {
    LockGuard tLock(gRealmLock);
    for (rd_request_id n : gaPendingLoads) {
        if (n && n == nRequestId) {
            return true;
        }
    }
    return false;
}

void DeliverCharacter(rd_request_id nRequestId, const uint8_t * pData, uint32_t nSize, bool bRefuse) {
    {
        LockGuard tLock(gRealmLock);
        bool bFound = false;
        for (rd_request_id & n : gaPendingLoads) {
            if (n && n == nRequestId) {
                n = 0;
                bFound = true;
                break;
            }
        }
        if (!bFound) {
            return;  // answered twice, or the client left meanwhile
        }
    }
    const uint32_t nClientId = (uint32_t)nRequestId;
    const uint32_t nCookie = (uint32_t)(nRequestId >> 32);
    // The two dwords the engine copies into pClient->ftFileTime: the save is as of now.
    uint32_t aNow[2];
    NowFileTime(aNow);
    int aFileTime[2] = {(int)aNow[0], (int)aNow[1]};
    uint8_t aNoData[2] = {0, 0};
    if (bRefuse) {
        GS::OnDatabaseCharacterReceived(nClientId, aNoData, 0, 0, 1, 0, aFileTime, nCookie);
        Log(RD_LOG_INFO, "character for client %u refused, the client is dropped", (unsigned)nClientId);
        return;
    }
    GS::OnDatabaseCharacterReceived(nClientId, (void *)pData, (uint16_t)nSize, (uint16_t)nSize, 0, 0, aFileTime, nCookie);
}

}  // namespace Redivivus::Server
