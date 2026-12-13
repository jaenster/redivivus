// Redivivus' own code, not recovered from any Blizzard binary.
//
// The offline save path, read-only: a single-player game without a realm saves through SaveToFile
// and loads through LoadPlayerFromDisk and sReadAndLoadSaveFile. The save directory is the user's
// real one (GetAndCreateSavePath), so these cases never write there: the save runs with writing
// switched off, and the load names a character that has no file.
#include "Redivivus/Server/test/engine/d2game_player2/save_util.h"
#include "Redivivus/Server/test/engine/engine_world.h"

#include "Source/D2Game/D2Game.globals.h"
#include "Source/D2Game/Game/Clients.h"
#include "Source/D2Game/Player/PlayerSave.h"

using namespace D2GamePlayersTest;
using namespace D2GamePlayer2Save;

namespace msg4_disk {

namespace PlayerSave = D2Game::PLAYER::PlayerSave;

// A single-player game without a realm and with save writing off, put back at the end.
struct OfflineScope {
    ::SGAMEDATA * pGame;
    eD2HostGameType eSavedType;
    BOOL bSavedWriting;
    EngineTest::NoBattleNetScope tNoRealm;
    explicit OfflineScope(::SGAMEDATA * p) : pGame(p), eSavedType(p->nGameType), bSavedWriting(PlayerSave::gbSaveFileWritingEnabled) {
        pGame->nGameType = SGAMETYPE_SINGLEPLAYER;
        PlayerSave::gbSaveFileWritingEnabled = 0;
    }
    ~OfflineScope() {
        pGame->nGameType = eSavedType;
        PlayerSave::gbSaveFileWritingEnabled = bSavedWriting;
    }
    OfflineScope(const OfflineScope &) = delete;
    OfflineScope & operator=(const OfflineScope &) = delete;
};

}  // namespace msg4_disk

using namespace msg4_disk;

TEST_CASE("msg4: an offline save goes to SaveToFile, which writes nothing with saving off") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(4, "Msg4Disk");
    REQUIRE(tPlayer.Ok());
    OfflineScope tOffline(tPlayer.pGame);
    char szName[16];
    strcpy(szName, "Msg4Disk");
    // SaveGameAllGameTypes: not an open or LAN host and no realm service, so SaveToFile, whose
    // gbSaveFileWritingEnabled guard (D2GameRoot) skips everything; the result stays the initial 1
    // and the client's save buffer (the open-game path) is not touched.
    const uint32_t nStored = D2Game::GAME::Clients::GetSaveGameSize(tPlayer.pClient);
    CHECK(PlayerSave::SaveGameAllGameTypes(tPlayer.pGame, tPlayer.pUnit, szName, 0) == 1);
    CHECK(D2Game::GAME::Clients::GetSaveGameSize(tPlayer.pClient) == nStored);
    // UNITFLAGEX_UPDATEINV is cleared on every path.
    tPlayer.pUnit->eUnitFlagsEx |= UNITFLAGEX_UPDATEINV;
    PlayerSave::WapperSaveGameAllGameTypes(tPlayer.pGame, tPlayer.pUnit, szName);
    CHECK((tPlayer.pUnit->eUnitFlagsEx & UNITFLAGEX_UPDATEINV) == 0);
    // No unit: 0.
    CHECK(PlayerSave::SaveGameAllGameTypes(tPlayer.pGame, nullptr, szName, 0) == 0);
}

TEST_CASE("msg4: an offline load of a character without a .d2s file answers 0xe") {
    ENGINE_TEST_REQUIRE_DATA();
    TestPlayer tPlayer(1, "Msg4DiskLoad");
    REQUIRE(tPlayer.Ok());
    OfflineScope tOffline(tPlayer.pGame);
    // A name no save can have (the join's name check refuses '#'), so fopen finds nothing:
    // sReadAndLoadSaveFile leaves no unit and LoadPlayerFromDisk answers 0xe.
    char szName[24];
    strcpy(szName, "Msg4#NoSuchSave#");
    D2UnitStrc * pLoaded = tPlayer.pUnit;
    CHECK(PlayerSave::LoadOrCreatePlayerUnit(tPlayer.pGame, tPlayer.pClient, szName, 1, &pLoaded, nullptr, 0, 0) == 0xe);
    CHECK(pLoaded == nullptr);
}
