// Redivivus' own code, not recovered from any Blizzard binary.
//
// Map generation checks that need the game's tables, run in the server library's process.
//
// The Barracks: DRLGMAZE_GenerateBarracksLayout places the Barracks against the side of the
// Outer Cloister that the cloister's picked map file opens on. On a 64-bit build that file
// index was once read through the wrong member of the level's data union (a maze txt record
// instead of the preset data), which put the Barracks on the wrong side of a north gate: the
// gate led into black, unwalkable ground. Each seed below compares the Barracks with what the
// retail engine generates (libd2, cell exact against retail dumps), for a west and a north
// gate, and checks that rooms on both sides of the gate list each other as near rooms.
//
// Without the 1.14d MPQs (RD_TEST_DATA_DIR or D2_MPQ_DIR) it says so and passes.
//
//   redivivus_drlg_test            exit 0: passed (or skipped without data)
#include "Source/globals/globals.h"
#include "Source/D2Common/D2Common.h"
#include "Source/D2Common/Drlg/Drlg.h"
#include "Source/D2Common/Drlg/DrlgRoom.h"
#include "Source/D2Common/Dungeon/Dungeon.h"
#include "redivivus/server.h"

#include <stdio.h>
#include <stdlib.h>

namespace {

int gnFailures = 0;
bool gbRan = false;

#define CHECK_EQ(a, b) do { \
    long long _a = (long long)(a), _b = (long long)(b); \
    if (_a != _b) { fprintf(stderr, "FAIL %s:%d: %s == %lld, expected %lld\n", __FILE__, __LINE__, #a, _a, _b); gnFailures++; } \
} while (0)

#define CHECK(cond) do { \
    if (!(cond)) { fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); gnFailures++; } \
} while (0)

constexpr int kOuterCloister = 27;
constexpr int kBarracks = 28;

// The Barracks of Act I, Normal, as the retail engine places it: tile origin and size.
struct BarracksCase {
    int32_t nSeed;
    int nX, nY, nWidth, nHeight;
    int nRooms;
};

const BarracksCase kCases[] = {
    { 1, 2940, 966, 60, 56, 52 },           // gate on the west side
    { 3, 3022, 862, 30, 98, 52 },           // gate on the north side
    { 0x1234567, 3012, 862, 40, 98, 52 },   // gate on the north side
};

D2DrlgLevelStrc * InitLevel(D2DrlgStrc * pDrlg, int nLevel) {
    D2DrlgLevelStrc * pLevel = D2Common::Drlg::GetLevelAndAlloc(pDrlg, nLevel);
    if (!pLevel->pRoomExFirst) {
        D2Common::Drlg::InitLevel(pLevel);
    }
    return pLevel;
}

// Rooms of pLevel that list a room of nOther among their near rooms.
int CountRoomsLinkedTo(D2DrlgStrc * pDrlg, D2DrlgLevelStrc * pLevel, int nOther) {
    int nLinked = 0;
    for (D2RoomExStrc * pRoomEx = pLevel->pRoomExFirst; pRoomEx; pRoomEx = pRoomEx->pRoomExNext) {
        if (!pRoomEx->nDrlgRoomsExNearCount) {
            D2Common::Drlg::DrlgRoom::DRLGROOMEX_InitNearRoomsAndVisTiles(pDrlg->pMemoryPool, pRoomEx);
        }
        for (int i = 0; i < pRoomEx->nDrlgRoomsExNearCount; i++) {
            if ((int)pRoomEx->ppDrlgRoomsExNear[i]->pLevel->eD2LevelId == nOther) {
                nLinked++;
                break;
            }
        }
    }
    return nLinked;
}

void CheckBarracks(const BarracksCase & tCase, BOOL bClientSide) {
    D2DrlgActStrc * pAct = D2Common::DUNGEON::Dungeon::AllocAct(0, tCase.nSeed, bClientSide, nullptr, 0, nullptr,
        (eD2LevelId)1, nullptr, nullptr);
    D2DrlgStrc * pDrlg = pAct->pDrlg;
    D2DrlgLevelStrc * pCloister = InitLevel(pDrlg, kOuterCloister);
    D2DrlgLevelStrc * pBarracks = InitLevel(pDrlg, kBarracks);
    printf("seed %d (%s): barracks at %d,%d size %dx%d\n", (int)tCase.nSeed, bClientSide ? "client" : "server",
        pBarracks->sCoordinatesAndSize.WorldPosition.x, pBarracks->sCoordinatesAndSize.WorldPosition.y,
        pBarracks->sCoordinatesAndSize.WorldSize.x, pBarracks->sCoordinatesAndSize.WorldSize.y);
    CHECK_EQ(pBarracks->sCoordinatesAndSize.WorldPosition.x, tCase.nX);
    CHECK_EQ(pBarracks->sCoordinatesAndSize.WorldPosition.y, tCase.nY);
    CHECK_EQ(pBarracks->sCoordinatesAndSize.WorldSize.x, tCase.nWidth);
    CHECK_EQ(pBarracks->sCoordinatesAndSize.WorldSize.y, tCase.nHeight);
    CHECK_EQ(pBarracks->nRoomExCount, tCase.nRooms);
    CHECK(CountRoomsLinkedTo(pDrlg, pCloister, kBarracks) > 0);
    CHECK(CountRoomsLinkedTo(pDrlg, pBarracks, kOuterCloister) > 0);
    D2Common::DUNGEON::Dungeon::FreeAct(pAct);
}

int32_t RD_CALL OnTick(void *) {
    gbRan = true;
    for (const BarracksCase & tCase : kCases) {
        CheckBarracks(tCase, FALSE);
        CheckBarracks(tCase, TRUE);
    }
    return 1;
}

void RD_CALL QuietLog(void *, int32_t, const char *) {
}

}  // namespace

int main() {
    const char * szData = getenv("RD_TEST_DATA_DIR");
    if (!szData || !*szData) {
        szData = getenv("D2_MPQ_DIR");
    }
    if (!szData || !*szData) {
        printf("redivivus_drlg_test: skipped (set RD_TEST_DATA_DIR or D2_MPQ_DIR to the 1.14d MPQs)\n");
        return 0;
    }

    rd_server_config tConfig;
    rd_server_config_init(&tConfig);
    tConfig.data_dir = szData;
    tConfig.listen_port = 47613;
    tConfig.log = QuietLog;
    rd_realm_callbacks tRealm = {};
    tRealm.on_tick = OnTick;
    rd_server * pServer = nullptr;
    if (rd_server_create(&tConfig, &tRealm, &pServer) != RD_OK) {
        fprintf(stderr, "FAIL: rd_server_create\n");
        return 1;
    }
    const rd_result eRun = rd_server_run(pServer);
    rd_server_destroy(pServer);
    if (!gbRan) {
        fprintf(stderr, "FAIL: the server never ticked (%s)\n", rd_result_string(eRun));
        return 1;
    }
    printf("redivivus_drlg_test: %s\n", gnFailures ? "FAILED" : "passed");
    return gnFailures ? 1 : 0;
}
