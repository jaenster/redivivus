/*
 * Redivivus' own code, not recovered from any Blizzard binary.
 *
 * The server library's test: a host with a fake in-memory realm, written against nothing but
 * redivivus/server.h.
 *
 * Without game data it checks the API's contract (versions, arguments, threads, stages) and
 * that a run without data reports RD_ERR_DATA, then says the rest was skipped. With the 1.14d
 * MPQs (D2_MPQ_DIR, or RD_TEST_DATA_DIR) it also runs the server: it creates a game from another
 * thread through rd_server_post, lists, reads and refuses to duplicate it, closes a second one,
 * and, given a character (RD_TEST_D2S, a .d2s file; POSIX only), plays a client's join over
 * TCP so the engine drives the realm: the token lookup (validate_join), the character load
 * answered from another thread, the player entering, leaving and being saved, and the save
 * coming back as the same character. The data is never shipped: it is the tester's own.
 *
 *   redivivus_server_test            exit 0: passed (or passed what it could, and said so)
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "redivivus/server.h"

#if defined(_WIN32)
#include <windows.h>
#else
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <pthread.h>
#include <sys/socket.h>
#include <unistd.h>
#define RD_TEST_CLIENT 1
#endif

static int gnFailures = 0;

#define CHECK(cond) do { \
    if (!(cond)) { fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); gnFailures++; } \
} while (0)

#define CHECK_EQ(a, b) do { \
    long long _a = (long long)(a), _b = (long long)(b); \
    if (_a != _b) { fprintf(stderr, "FAIL %s:%d: %s == %lld, expected %s == %lld\n", __FILE__, __LINE__, #a, _a, #b, _b); gnFailures++; } \
} while (0)

/* ---------------------------------------------------------------------------------------
 * The fake realm: one issued join, one stored character, counters for every callback.
 * ------------------------------------------------------------------------------------- */
#define TEST_ACCOUNT "testaccount"
#define TEST_GAME_HASH 0x5eed1234u

typedef struct FakeRealm {
    rd_server * pServer;
    /* the character the realm stores */
    uint8_t aSave[RD_CHARACTER_SAVE_MAX];
    uint32_t nSaveSize;
    char szCharName[RD_CHAR_NAME_MAX];
    uint32_t nCharClass;
    uint32_t nCharStatus;
    /* the join the realm authorised */
    rd_game_id nJoinGame;
    /* what happened */
    int nValidate, nValidateAdmitted, nLoad, nSave, nUnchanged, nRelease, nEnter, nLeave, nUpdate,
        nLadder, nGameClose, nTicks;
    rd_request_id nLastRequest;
    char szLastSavedAccount[RD_ACCOUNT_NAME_MAX];
    char szEnterAccount[RD_ACCOUNT_NAME_MAX];
    rd_game_id nClosedGame;
} FakeRealm;

static FakeRealm gRealm;

static void CopyName(char * szOut, size_t nSize, const char * szIn) {
    size_t n = szIn ? strlen(szIn) : 0;
    if (n >= nSize) {
        n = nSize - 1;
    }
    if (n) {
        memcpy(szOut, szIn, n);
    }
    szOut[n] = '\0';
}

static int32_t RD_CALL ValidateJoin(void * pUser, const rd_join_request * pRequest, rd_join_grant * pGrant) {
    FakeRealm * r = (FakeRealm *)pUser;
    r->nValidate++;
    /* Admit only the join this realm issued: right game, right hash, right character. */
    if (pRequest->game_id != r->nJoinGame || pRequest->game_hash != TEST_GAME_HASH ||
        strcmp(pRequest->char_name, r->szCharName) != 0) {
        return 0;
    }
    r->nValidateAdmitted++;
    CopyName(pGrant->account_name, sizeof(pGrant->account_name), TEST_ACCOUNT);
    return 1;
}

#if defined(RD_TEST_CLIENT)
static void * DeliverLater(void * pArg) {
    rd_request_id nRequest = *(rd_request_id *)pArg;
    free(pArg);
    usleep(50 * 1000);
    /* From a thread that is not the server's: the delivery is queued for its next pass. */
    if (rd_character_deliver(gRealm.pServer, nRequest, gRealm.aSave, gRealm.nSaveSize) != RD_OK) {
        fprintf(stderr, "FAIL: rd_character_deliver from a host thread\n");
        gnFailures++;
    }
    return NULL;
}
#endif

static void RD_CALL LoadCharacter(void * pUser, const rd_character_request * pRequest) {
    FakeRealm * r = (FakeRealm *)pUser;
    r->nLoad++;
    r->nLastRequest = pRequest->request_id;
    CHECK(strcmp(pRequest->account_name, TEST_ACCOUNT) == 0);
    CHECK(strcmp(pRequest->char_name, r->szCharName) == 0);
    CHECK_EQ(pRequest->game_id, r->nJoinGame);
    if (strcmp(pRequest->char_name, r->szCharName) != 0 || r->nSaveSize == 0) {
        CHECK_EQ(rd_character_refuse(r->pServer, pRequest->request_id), RD_OK);
        return;
    }
#if defined(RD_TEST_CLIENT)
    {
        pthread_t tThread;
        rd_request_id * pArg = (rd_request_id *)malloc(sizeof(rd_request_id));
        *pArg = pRequest->request_id;
        CHECK(pthread_create(&tThread, NULL, DeliverLater, pArg) == 0);
        pthread_detach(tThread);
    }
#endif
}

static void RD_CALL SaveCharacter(void * pUser, const rd_character_save * pSave) {
    FakeRealm * r = (FakeRealm *)pUser;
    r->nSave++;
    CopyName(r->szLastSavedAccount, sizeof(r->szLastSavedAccount), pSave->account_name);
    CHECK(pSave->size >= 0x14 + 16 && pSave->size <= RD_CHARACTER_SAVE_MAX);
    if (pSave->size >= 0x14 + 16 && pSave->size <= RD_CHARACTER_SAVE_MAX) {
        /* A .d2s: the signature, and the name it carries is the character's. */
        CHECK(pSave->data[0] == 0x55 && pSave->data[1] == 0xaa && pSave->data[2] == 0x55 && pSave->data[3] == 0xaa);
        CHECK(strncmp((const char *)pSave->data + 0x14, r->szCharName, 16) == 0);
        CHECK(strcmp(pSave->char_name, r->szCharName) == 0);
        memcpy(r->aSave, pSave->data, pSave->size);
        r->nSaveSize = pSave->size;
    }
}

static void RD_CALL CharacterUnchanged(void * pUser, const char * szChar, const char * szAccount) {
    (void)szChar;
    (void)szAccount;
    ((FakeRealm *)pUser)->nUnchanged++;
}

static void RD_CALL ReleaseCharacter(void * pUser, rd_game_id nGame, const char * szChar, const char * szAccount) {
    (void)nGame;
    (void)szChar;
    (void)szAccount;
    ((FakeRealm *)pUser)->nRelease++;
}

static void RD_CALL PlayerEnter(void * pUser, const rd_player_info * p) {
    FakeRealm * r = (FakeRealm *)pUser;
    r->nEnter++;
    CHECK_EQ(p->game_id, r->nJoinGame);
    CHECK(strcmp(p->char_name, r->szCharName) == 0);
    CHECK_EQ(p->char_class, r->nCharClass);
    CopyName(r->szEnterAccount, sizeof(r->szEnterAccount), p->account_name);
}

static void RD_CALL PlayerLeave(void * pUser, const rd_player_info * p) {
    FakeRealm * r = (FakeRealm *)pUser;
    r->nLeave++;
    CHECK_EQ(p->game_id, r->nJoinGame);
    CHECK(strcmp(p->char_name, r->szCharName) == 0);
    CHECK(strcmp(p->account_name, TEST_ACCOUNT) == 0);
}

static void RD_CALL PlayerUpdate(void * pUser, const rd_player_info * p) {
    (void)p;
    ((FakeRealm *)pUser)->nUpdate++;
}

static void RD_CALL LadderUpdate(void * pUser, const rd_player_info * p) {
    (void)p;
    ((FakeRealm *)pUser)->nLadder++;
}

static void RD_CALL GameClose(void * pUser, const rd_game_closed * g) {
    FakeRealm * r = (FakeRealm *)pUser;
    r->nGameClose++;
    r->nClosedGame = g->game_id;
}

/* ---------------------------------------------------------------------------------------
 * The run: a state machine driven by on_tick, on the server thread.
 * ------------------------------------------------------------------------------------- */
enum Step {
    STEP_WAIT_GAME, STEP_CHECK_GAMES, STEP_CONNECT, STEP_WAIT_LOAD, STEP_JOIN_ACT, STEP_WAIT_ENTER,
    STEP_LEAVE, STEP_WAIT_LEAVE, STEP_CLOSE, STEP_DONE
};

static enum Step geStep = STEP_WAIT_GAME;
static rd_game_id gnGame = 0;
static rd_game_id gnSecondGame = 0;
static int gnStepTicks = 0;
static int gbPostedOnServerThread = 0;
#if defined(RD_TEST_CLIENT)
static int gSocket = -1;
#endif

static void Advance(enum Step eStep) {
    geStep = eStep;
    gnStepTicks = 0;
}

/* Run by rd_server_post: creates the test's game on the server thread. */
static void RD_CALL CreateGames(void * pUser) {
    rd_game_params tParams;
    rd_result nResult;
    (void)pUser;
    gbPostedOnServerThread = 1;
    memset(&tParams, 0, sizeof(tParams));
    tParams.name = "rdtest";
    tParams.password = "";
    tParams.description = "library test";
    tParams.difficulty = 0;
    tParams.expansion = (gRealm.nCharStatus & RD_STATUS_EXPANSION) ? 1 : 0;
    tParams.hardcore = (gRealm.nCharStatus & RD_STATUS_HARDCORE) ? 1 : 0;
    tParams.ladder = (gRealm.nCharStatus & RD_STATUS_LADDER) ? 1 : 0;
    if (!gRealm.nSaveSize) {
        tParams.expansion = 1;
    }
    nResult = rd_game_create(gRealm.pServer, &tParams, &gnGame);
    CHECK_EQ(nResult, RD_OK);
    CHECK(gnGame != 0);
    /* The same name again is refused. */
    {
        rd_game_id nDup = 99;
        CHECK_EQ(rd_game_create(gRealm.pServer, &tParams, &nDup), RD_ERR_NAME_TAKEN);
        CHECK_EQ(nDup, 0);
    }
    tParams.name = "rdtest2";
    tParams.difficulty = 2;
    tParams.hardcore = 1;
    CHECK_EQ(rd_game_create(gRealm.pServer, &tParams, &gnSecondGame), RD_OK);
    gRealm.nJoinGame = gnGame;
}

#if !defined(_WIN32)
static void * PostFromThread(void * pArg) {
    (void)pArg;
    CHECK_EQ(rd_server_post(gRealm.pServer, CreateGames, NULL), RD_OK);
    return NULL;
}
#endif

#if defined(RD_TEST_CLIENT)
static void Drain(void) {
    uint8_t aBuf[4096];
    while (gSocket >= 0 && recv(gSocket, aBuf, sizeof(aBuf), 0) > 0) {
    }
}

static void SendBytes(const uint8_t * p, size_t n) {
    CHECK(send(gSocket, p, n, 0) == (ssize_t)n);
}

/* 0x68 D2GS_GAMELOGON: hash, token, class, version 0xE, 8 bytes, language, name[16]. */
static void SendGameLogon(void) {
    uint8_t a[37];
    memset(a, 0, sizeof(a));
    a[0] = 0x68;
    a[1] = (uint8_t)TEST_GAME_HASH; a[2] = (uint8_t)(TEST_GAME_HASH >> 8);
    a[3] = (uint8_t)(TEST_GAME_HASH >> 16); a[4] = (uint8_t)(TEST_GAME_HASH >> 24);
    a[5] = (uint8_t)gnGame; a[6] = (uint8_t)(gnGame >> 8);
    a[7] = (uint8_t)gRealm.nCharClass;
    a[8] = 0x0e;
    memcpy(a + 0x15, gRealm.szCharName, strlen(gRealm.szCharName));
    SendBytes(a, sizeof(a));
}
#endif

static int32_t RD_CALL OnTick(void * pUser) {
    FakeRealm * r = (FakeRealm *)pUser;
    r->nTicks++;
    gnStepTicks++;
    if (r->nTicks > 25 * 120) {
        fprintf(stderr, "FAIL: the run took too long (stuck at step %d)\n", (int)geStep);
        gnFailures++;
        return 1;
    }
#if defined(RD_TEST_CLIENT)
    Drain();
#endif
    switch (geStep) {
        case STEP_WAIT_GAME:
            if (gnGame) {
                CHECK(gbPostedOnServerThread);
                Advance(STEP_CHECK_GAMES);
            }
            return 0;
        case STEP_CHECK_GAMES: {
            rd_game_info aGames[8];
            rd_game_info tInfo;
            uint32_t n = rd_game_list(r->pServer, NULL, 0);
            CHECK_EQ(n, 2);
            n = rd_game_list(r->pServer, aGames, 8);
            CHECK_EQ(n, 2);
            CHECK_EQ(rd_game_get(r->pServer, gnSecondGame, &tInfo), RD_OK);
            CHECK(strcmp(tInfo.name, "rdtest2") == 0);
            CHECK(strcmp(tInfo.description, "library test") == 0);
            CHECK_EQ(tInfo.difficulty, 2);
            CHECK_EQ(tInfo.hardcore, 1);
            CHECK_EQ(tInfo.players, 0);
            CHECK_EQ(rd_game_get(r->pServer, 0xfff0, &tInfo), RD_ERR_NOT_FOUND);
            /* Closing the second game now: its close is reported. */
            CHECK_EQ(rd_game_close(r->pServer, gnSecondGame), RD_OK);
            CHECK_EQ(r->nGameClose, 1);
            CHECK_EQ(r->nClosedGame, gnSecondGame);
            CHECK_EQ(rd_game_close(r->pServer, gnSecondGame), RD_ERR_NOT_FOUND);
            CHECK_EQ(rd_game_list(r->pServer, NULL, 0), 1);
            CHECK_EQ(rd_player_kick(r->pServer, "Nobody"), RD_ERR_NOT_FOUND);
            if (!r->nSaveSize) {
                printf("SKIP: no character (RD_TEST_D2S), the join is not played\n");
                Advance(STEP_CLOSE);
                return 0;
            }
#if defined(RD_TEST_CLIENT)
            Advance(STEP_CONNECT);
#else
            printf("SKIP: the join is played on POSIX only\n");
            Advance(STEP_CLOSE);
#endif
            return 0;
        }
#if defined(RD_TEST_CLIENT)
        case STEP_CONNECT: {
            struct sockaddr_in tAddr;
            int nOne = 1;
            gSocket = socket(AF_INET, SOCK_STREAM, 0);
            CHECK(gSocket >= 0);
            memset(&tAddr, 0, sizeof(tAddr));
            tAddr.sin_family = AF_INET;
            tAddr.sin_port = htons(4000);
            tAddr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
            if (connect(gSocket, (struct sockaddr *)&tAddr, sizeof(tAddr)) != 0) {
                fprintf(stderr, "FAIL: connect to the server: %s\n", strerror(errno));
                gnFailures++;
                return 1;
            }
            setsockopt(gSocket, IPPROTO_TCP, TCP_NODELAY, &nOne, sizeof(nOne));
            fcntl(gSocket, F_SETFL, fcntl(gSocket, F_GETFL) | O_NONBLOCK);
            Advance(STEP_WAIT_LOAD);
            return 0;
        }
        case STEP_WAIT_LOAD:
            if (gnStepTicks == 5) {
                SendGameLogon();
            }
            if (r->nLoad) {
                CHECK_EQ(r->nValidateAdmitted, 1);
                Advance(STEP_JOIN_ACT);
            }
            return 0;
        case STEP_JOIN_ACT:
            /* The character goes in on a later pass; the client asks for its act after. */
            if (gnStepTicks == 25) {
                const uint8_t aJoin[1] = {0x6b};
                SendBytes(aJoin, 1);
                Advance(STEP_WAIT_ENTER);
            }
            return 0;
        case STEP_WAIT_ENTER:
            if (r->nEnter) {
                CHECK(strcmp(r->szEnterAccount, TEST_ACCOUNT) == 0);
                {
                    rd_game_info tInfo;
                    CHECK_EQ(rd_game_get(r->pServer, gnGame, &tInfo), RD_OK);
                    CHECK_EQ(tInfo.players, 1);
                }
                Advance(STEP_LEAVE);
            }
            return 0;
        case STEP_LEAVE:
            if (gnStepTicks == 25) {
                /* Leave as a player does (0x69), which saves the character. */
                const uint8_t aLeave[1] = {0x69};
                r->nSaveSize = 0;  /* the save must come back */
                SendBytes(aLeave, 1);
                Advance(STEP_WAIT_LEAVE);
            }
            return 0;
        case STEP_WAIT_LEAVE:
            if (r->nLeave) {
                CHECK(r->nSave >= 1 || r->nUnchanged >= 1);
                if (r->nSave) {
                    CHECK(r->nSaveSize > 0);
                    CHECK(strcmp(r->szLastSavedAccount, TEST_ACCOUNT) == 0);
                }
                close(gSocket);
                gSocket = -1;
                Advance(STEP_CLOSE);
            }
            return 0;
#endif
        case STEP_CLOSE:
            CHECK_EQ(rd_game_close(r->pServer, gnGame), RD_OK);
            CHECK_EQ(r->nClosedGame, gnGame);
            CHECK_EQ(rd_game_list(r->pServer, NULL, 0), 0);
            Advance(STEP_DONE);
            return 1;
        default:
            return 1;
    }
}

static void RD_CALL QuietLog(void * pUser, int32_t nLevel, const char * szMessage) {
    (void)pUser;
    printf("  [%d] %s\n", (int)nLevel, szMessage);
    fflush(stdout);
}

static int ReadSave(const char * szPath) {
    FILE * f = fopen(szPath, "rb");
    size_t n;
    if (!f) {
        return 0;
    }
    n = fread(gRealm.aSave, 1, sizeof(gRealm.aSave), f);
    fclose(f);
    if (n < 0x150 || gRealm.aSave[0] != 0x55 || gRealm.aSave[1] != 0xaa) {
        return 0;
    }
    gRealm.nSaveSize = (uint32_t)n;
    CopyName(gRealm.szCharName, sizeof(gRealm.szCharName), (const char *)gRealm.aSave + 0x14);
    gRealm.nCharStatus = gRealm.aSave[0x24];
    gRealm.nCharClass = gRealm.aSave[0x28];
    return 1;
}

int main(void) {
    rd_server_config tConfig;
    rd_realm_callbacks tRealm;
    rd_server * pServer = NULL;
    rd_server * pSecond = NULL;
    rd_result nResult;
    const char * szData = getenv("RD_TEST_DATA_DIR");
    const char * szSave = getenv("RD_TEST_D2S");
    rd_game_params tParams;
    rd_game_id nGame = 0;

    memset(&gRealm, 0, sizeof(gRealm));
    if (szSave && *szSave && !ReadSave(szSave)) {
        fprintf(stderr, "FAIL: %s is not a .d2s\n", szSave);
        return 1;
    }

    /* The contract, before anything runs. */
    CHECK_EQ(rd_server_api_version(), RD_SERVER_API_VERSION);
    CHECK(strcmp(rd_result_string(RD_ERR_NAME_TAKEN), "a game of that name runs") == 0);
    rd_server_config_init(&tConfig);
    CHECK_EQ(tConfig.api_version, RD_SERVER_API_VERSION);
    CHECK_EQ(tConfig.struct_size, sizeof(tConfig));
    tConfig.api_version = RD_SERVER_API_VERSION + 1;
    CHECK_EQ(rd_server_create(&tConfig, NULL, &pServer), RD_ERR_VERSION);
    CHECK(pServer == NULL);
    rd_server_config_init(&tConfig);
    tConfig.listen_port = 4001;
    CHECK_EQ(rd_server_create(&tConfig, NULL, &pServer), RD_ERR_UNSUPPORTED);
    tConfig.listen_port = 4000;
    tConfig.listen_address = "127.0.0.1";
    CHECK_EQ(rd_server_create(&tConfig, NULL, &pServer), RD_ERR_UNSUPPORTED);
    CHECK_EQ(rd_server_create(NULL, NULL, &pServer), RD_ERR_INVALID_ARGUMENT);

    rd_server_config_init(&tConfig);
    tConfig.data_dir = szData && *szData ? szData : NULL;
    tConfig.log = QuietLog;
    memset(&tRealm, 0, sizeof(tRealm));
    tRealm.user = &gRealm;
    tRealm.validate_join = ValidateJoin;
    tRealm.load_character = LoadCharacter;
    tRealm.save_character = SaveCharacter;
    tRealm.character_unchanged = CharacterUnchanged;
    tRealm.release_character = ReleaseCharacter;
    tRealm.on_player_enter = PlayerEnter;
    tRealm.on_player_leave = PlayerLeave;
    tRealm.on_player_update = PlayerUpdate;
    tRealm.on_ladder_update = LadderUpdate;
    tRealm.on_game_close = GameClose;
    tRealm.on_tick = OnTick;
    CHECK_EQ(rd_server_create(&tConfig, &tRealm, &pServer), RD_OK);
    CHECK(pServer != NULL);
    gRealm.pServer = pServer;
    CHECK_EQ(rd_server_create(&tConfig, &tRealm, &pSecond), RD_ERR_STATE);

    /* Engine calls off the server thread are refused, not run. */
    memset(&tParams, 0, sizeof(tParams));
    tParams.name = "early";
    CHECK_EQ(rd_game_create(pServer, &tParams, &nGame), RD_ERR_WRONG_THREAD);
    CHECK_EQ(rd_game_list(pServer, NULL, 0), 0);
    CHECK_EQ(rd_player_kick(pServer, "Nobody"), RD_ERR_WRONG_THREAD);
    CHECK_EQ(rd_character_deliver(pServer, 12345, gRealm.aSave, 1), RD_ERR_NOT_FOUND);
    CHECK_EQ(rd_character_refuse(pServer, 12345), RD_ERR_NOT_FOUND);
    CHECK_EQ(rd_server_post(pServer, NULL, NULL), RD_ERR_INVALID_ARGUMENT);

    /* The games are created from a host thread, through the server's queue. */
#if defined(_WIN32)
    CHECK_EQ(rd_server_post(pServer, CreateGames, NULL), RD_OK);
#else
    {
        pthread_t tThread;
        CHECK(pthread_create(&tThread, NULL, PostFromThread, NULL) == 0);
        pthread_join(tThread, NULL);
    }
#endif

    nResult = rd_server_run(pServer);
    if (nResult == RD_ERR_DATA) {
        CHECK_EQ(gRealm.nTicks, 0);
        CHECK_EQ(rd_server_run(pServer), RD_ERR_STATE);
        CHECK_EQ(rd_server_post(pServer, CreateGames, NULL), RD_ERR_STATE);
        rd_server_destroy(pServer);
        if (gnFailures) {
            fprintf(stderr, "%d check(s) failed\n", gnFailures);
            return 1;
        }
        printf("PASS (API contract); SKIP: no game data, the server did not run "
               "(set RD_TEST_DATA_DIR or D2_MPQ_DIR to the 1.14d MPQs)\n");
        return 0;
    }
    CHECK_EQ(nResult, RD_OK);
    CHECK_EQ(geStep, STEP_DONE);
    CHECK_EQ(rd_server_run(pServer), RD_ERR_STATE);
    if (gRealm.nLoad) {
        printf("realm: %d validate (%d admitted), %d load, %d save, %d unchanged, %d enter, %d leave, "
               "%d level, %d ladder, %d release, %d closed\n",
            gRealm.nValidate, gRealm.nValidateAdmitted, gRealm.nLoad, gRealm.nSave, gRealm.nUnchanged,
            gRealm.nEnter, gRealm.nLeave, gRealm.nUpdate, gRealm.nLadder, gRealm.nRelease, gRealm.nGameClose);
        CHECK_EQ(gRealm.nEnter, 1);
        CHECK_EQ(gRealm.nLeave, 1);
    }
    rd_server_destroy(pServer);
    if (gnFailures) {
        fprintf(stderr, "%d check(s) failed\n", gnFailures);
        return 1;
    }
    printf("PASS%s\n", gRealm.nLoad ? " (with a join)" : " (games only)");
    return 0;
}
