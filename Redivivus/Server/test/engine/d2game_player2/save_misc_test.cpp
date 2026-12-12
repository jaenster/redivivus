// Redivivus' own code, not recovered from any Blizzard binary.
//
// PlayerSave's helpers and its save dispatcher: the hex formatter, the CRC32 save checksum (which
// leaves out the checksum, the two times and the map seed of a current-format header), and
// SaveGameAllGameTypes on the realm path (SaveToFileBnet: store a changed image, skip an unchanged one).
#include "Redivivus/Server/test/engine/d2game_player2/save_util.h"

#include "Source/D2Common/Stats/StatsEx.h"
#include "Source/D2Game/Game/Clients.h"
#include "Source/D2Game/Game/Server.data.h"
#include "Source/D2Game/Items/ItemMode.h"
#include "Source/Fog/Save.h"

using namespace D2GamePlayersTest;
using namespace D2GamePlayer2Save;

namespace {

namespace PlayerSave = D2Game::PLAYER::PlayerSave;

// The reflected CRC-32 of zlib (polynomial 0xedb88320, start and final xor ~0): CRC32("123456789")
// is 0xcbf43926.
uint32_t Crc32(const uint8_t * p, size_t n) {
    uint32_t c = 0xffffffffu;
    for (size_t i = 0; i < n; i++) {
        c ^= p[i];
        for (int k = 0; k < 8; k++) {
            c = (c >> 1) ^ (0xedb88320u & (0u - (c & 1)));
        }
    }
    return ~c;
}

}  // namespace

TEST_CASE("d2game player: ByteArrayToHexString writes 0x and two lowercase digits a byte") {
    char sz[32];
    memset(sz, 'z', sizeof(sz));
    uint8_t aData[4] = {0x00, 0x9f, 0xa5, 0xff};
    char * pEnd = PlayerSave::ByteArrayToHexString(sz, aData, 4);
    CHECK(strcmp(sz, "0x009fa5ff") == 0);
    // It returns the terminator's address.
    CHECK(pEnd == sz + 10);
    CHECK(*pEnd == 0);
    // No bytes: nothing written, null returned.
    memset(sz, 'z', sizeof(sz));
    CHECK(PlayerSave::ByteArrayToHexString(sz, aData, 0) == nullptr);
    CHECK(sz[0] == 'z');
    char a2[2];
    PlayerSave::ByteToHexChar(a2, 0x3c);
    CHECK(a2[0] == '3');
    CHECK(a2[1] == 'c');
}

TEST_CASE("d2game player: the save CRC skips the checksum, times and seed of a current header") {
    // A 0x14f-byte header image: version 0x60 (> 0x5b) leaves out 0x0c, 0x30, 0x34 and 0xab
    // (D2SaveFileHeaderStrc dwChecksum, nTime32, nTimeEx, nInitSeed); version 0x5b hashes them.
    std::vector<uint8_t> a(0x14f);
    for (size_t i = 0; i < a.size(); i++) {
        a[i] = (uint8_t)(i * 7 + 3);
    }
    PutU32(a, 4, 0x60);
    std::vector<uint8_t> aZeroed = a;
    for (size_t n : {(size_t)0x0c, (size_t)0x30, (size_t)0x34, (size_t)0xab}) {
        PutU32(aZeroed, n, 0);
    }
    const std::vector<uint8_t> aCopy = a;
    const uint32_t nCrc = PlayerSave::CalcChecksum((D2SaveFileHeaderStrc *)a.data(), (int32_t)a.size());
    CHECK(nCrc == Crc32(aZeroed.data(), aZeroed.size()));
    // The fields are put back.
    CHECK(a == aCopy);
    // Changing a left-out field does not change it; changing any other byte does.
    PutU32(a, 0x30, 0xdeadbeef);
    CHECK(PlayerSave::CalcChecksum((D2SaveFileHeaderStrc *)a.data(), (int32_t)a.size()) == nCrc);
    a[0x40] ^= 1;
    CHECK(PlayerSave::CalcChecksum((D2SaveFileHeaderStrc *)a.data(), (int32_t)a.size()) != nCrc);
    // An old version hashes everything.
    std::vector<uint8_t> aOld = aCopy;
    PutU32(aOld, 4, 0x5b);
    CHECK(PlayerSave::CalcChecksum((D2SaveFileHeaderStrc *)aOld.data(), (int32_t)aOld.size()) == Crc32(aOld.data(), aOld.size()));
    const uint8_t aCheck[9] = {'1', '2', '3', '4', '5', '6', '7', '8', '9'};
    CHECK(Crc32(aCheck, 9) == 0xcbf43926u);
}

// SaveGameAllGameTypes: an open-bnet or LAN game saves to the client's buffer, a realm game
// (BattleNetServerService set) through SaveToFileBnet, which hands a changed image to the realm and
// keeps it as the client's save and checksum, and returns 0 for an image equal to the last one.
TEST_CASE("d2game player: the realm save stores a changed image and skips an unchanged one") {
    ENGINE_TEST_REQUIRE_DATA();
    ::SGAMEDATA * pGame = EngineTest::SharedGame();
    REQUIRE(pGame != nullptr);
    const bool bBuffer = pGame->nGameType == SGAMETYPE_OBNET_HOST || pGame->nGameType == SGAMETYPE_LAN_HOST;
    if (!bBuffer && !BattleNetServerService) {
        MESSAGE("this server would write the save to disk; skipped");
        return;
    }
    TestPlayer tPlayer(3, "TestSaveRealm");
    REQUIRE(tPlayer.Ok());
    char szName[16];
    strcpy(szName, "TestSaveRealm");
    const BOOL bFirst = PlayerSave::SaveGameAllGameTypes(pGame, tPlayer.pUnit, szName, 0);
    CHECK(bFirst == 1);
    const D2SaveFileHeaderStrc * pStored = D2Game::GAME::Clients::GetSaveGame(tPlayer.pClient);
    REQUIRE(pStored != nullptr);
    const uint32_t nStored = D2Game::GAME::Clients::GetSaveGameSize(tPlayer.pClient);
    std::vector<uint8_t> aNow = tPlayer.Save();
    REQUIRE(nStored == aNow.size());
    std::vector<uint8_t> aStored((const uint8_t *)pStored, (const uint8_t *)pStored + nStored);
    for (size_t i = 0x30; i < 0x34; i++) {
        aNow[i] = aStored[i];
    }
    Seal(aNow);
    CHECK(aStored == aNow);
    if (bBuffer) {
        return;
    }
    CHECK((uint32_t)D2Game::ITEMS::ItemMode::GetSaveChecksum(tPlayer.pClient) == PlayerSave::CalcChecksum((D2SaveFileHeaderStrc *)aStored.data(), (int32_t)aStored.size()));
    // Unchanged: 0. With more gold: stored again.
    CHECK(PlayerSave::SaveGameAllGameTypes(pGame, tPlayer.pUnit, szName, 0) == 0);
    D2Common::Stats::StatsEx::SetUnitStat(tPlayer.pUnit, UNITSTAT_gold, 777, 0);
    CHECK(PlayerSave::SaveGameAllGameTypes(pGame, tPlayer.pUnit, szName, 0) == 1);
    CHECK(D2Game::GAME::Clients::GetSaveGameSize(tPlayer.pClient) >= nStored);
}
