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
 * and (POSIX only) plays a client's join over TCP so the engine drives the realm: the token
 * lookup (validate_join), the character load answered from another thread, the player entering,
 * leaving and being saved (or found unchanged), and the save coming back as the same character.
 * The character is a new one the engine makes from a bare header, or the tester's own .d2s
 * (RD_TEST_D2S). The data is never shipped: it is the tester's own.
 *
 *   redivivus_server_test            exit 0: passed (or passed what it could, and said so)
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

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
#include <sys/file.h>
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
    /* More players than the engine holds: the engine's limit. */
    tParams.max_players = 1000;
    /* 0xFFFFFFFF is the engine's "random", not a seed */
    tParams.seed = 0xffffffffu;
    CHECK_EQ(rd_game_create_ex(gRealm.pServer, &tParams, (uint32_t)sizeof(tParams), &gnSecondGame), RD_ERR_INVALID_ARGUMENT);
    tParams.seed = 0x5eed1234u;
    CHECK_EQ(rd_game_create_ex(gRealm.pServer, &tParams, (uint32_t)sizeof(tParams), &gnSecondGame), RD_OK);
    {
        rd_game_info tFirst, tSecond;
        CHECK_EQ(rd_game_get_ex(gRealm.pServer, gnSecondGame, &tSecond, (uint32_t)sizeof(tSecond)), RD_OK);
        CHECK_EQ(tSecond.seed, 0x5eed1234u);
        /* the first game, created before with no seed, has a rolled one */
        CHECK_EQ(rd_game_get_ex(gRealm.pServer, gnGame, &tFirst, (uint32_t)sizeof(tFirst)), RD_OK);
        CHECK(tFirst.seed != 0x5eed1234u);
    }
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
static uint8_t gaGreeting[2];
static int gnGreetingBytes = 0;

static void Drain(void) {
    uint8_t aBuf[4096];
    ssize_t n;
    while (gSocket >= 0 && (n = recv(gSocket, aBuf, sizeof(aBuf), 0)) > 0) {
        ssize_t i;
        for (i = 0; i < n && gnGreetingBytes < 2; i++) {
            gaGreeting[gnGreetingBytes++] = aBuf[i];
        }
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

/* Seconds since *pStart, which the first call sets. The run limits count wall time, not ticks: a
 * server that falls behind under load runs its missed ticks back to back, so ticks outrun the clock. */
static double ElapsedSeconds(time_t * pStart) {
    if (*pStart == 0) {
        *pStart = time(NULL);
    }
    return difftime(time(NULL), *pStart);
}

static int32_t RD_CALL OnTick(void * pUser) {
    static time_t tStart = 0;
    FakeRealm * r = (FakeRealm *)pUser;
    r->nTicks++;
    gnStepTicks++;
    if (ElapsedSeconds(&tStart) > 120) {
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
            {
                /* The players a game takes: the engine's limit for a game created without a
                 * choice (rd_game_create) and for one that asked for more than it holds. The
                 * first release's calls leave the field alone. */
                rd_game_info tFirst, aWide[3];
                uint32_t nLimit;
                memset(&tFirst, 0xee, sizeof(tFirst));
                CHECK_EQ(rd_game_get(r->pServer, gnGame, &tFirst), RD_OK);
                CHECK_EQ(tFirst.max_players, 0xeeeeeeeeu);
                CHECK_EQ(tFirst.seed, 0xeeeeeeeeu);
                CHECK_EQ(rd_game_get_ex(r->pServer, gnGame, &tFirst, (uint32_t)sizeof(tFirst)), RD_OK);
                nLimit = tFirst.max_players;
                CHECK(nLimit >= 8);
                printf("the engine takes %u players a game\n", (unsigned)nLimit);
                CHECK_EQ(rd_game_get_ex(r->pServer, gnSecondGame, &tInfo, (uint32_t)sizeof(tInfo)), RD_OK);
                CHECK_EQ(tInfo.max_players, nLimit);
                CHECK_EQ(rd_game_get_ex(r->pServer, gnGame, &tInfo, (uint32_t)RD_GAME_INFO_SIZE_V1 - 1),
                    RD_ERR_INVALID_ARGUMENT);
                /* A host with a longer struct (a newer header): entries its size apart, the bytes
                 * past what this library knows zeroed. */
                memset(aWide, 0xee, sizeof(aWide));
                CHECK_EQ(rd_game_list_ex(r->pServer, aWide, 2, (uint32_t)sizeof(rd_game_info) + 4), 2);
                CHECK(((const uint8_t *)aWide)[sizeof(rd_game_info)] == 0);
                CHECK_EQ(((const rd_game_info *)((const uint8_t *)aWide + sizeof(rd_game_info) + 4))->max_players, nLimit);
                CHECK_EQ(rd_game_list_ex(r->pServer, aWide, 2, (uint32_t)RD_GAME_INFO_SIZE_V1 - 1), 0);
            }
            /* Closing the second game now: its close is reported. */
            CHECK_EQ(rd_game_close(r->pServer, gnSecondGame), RD_OK);
            CHECK_EQ(r->nGameClose, 1);
            CHECK_EQ(r->nClosedGame, gnSecondGame);
            CHECK_EQ(rd_game_close(r->pServer, gnSecondGame), RD_ERR_NOT_FOUND);
            CHECK_EQ(rd_game_list(r->pServer, NULL, 0), 1);
            CHECK_EQ(rd_player_kick(r->pServer, "Nobody"), RD_ERR_NOT_FOUND);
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
                /* The config was a first-release one: raw_stream past its struct_size is not
                 * read, so the stream is the compressed one. */
                CHECK_EQ(gnGreetingBytes, 2);
                CHECK_EQ(gaGreeting[0], 0xaf);
                CHECK_EQ(gaGreeting[1], 0x01);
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

static int gbSawExtraArchive;  /* the scenario's extra archive was logged as open at 6000 */

static void RD_CALL QuietLog(void * pUser, int32_t nLevel, const char * szMessage) {
    (void)pUser;
    if (strstr(szMessage, "(priority 6000): open")) {
        gbSawExtraArchive = 1;
    }
    printf("  [%d] %s\n", (int)nLevel, szMessage);
    fflush(stdout);
}

static void FixChecksum(uint8_t * p, uint32_t n) {
    uint32_t nSum = 0, i;
    memset(p + 0x0c, 0, 4);
    for (i = 0; i < n; i++) {
        nSum = ((nSum << 1) | (nSum >> 31)) + p[i];
    }
    p[0x0c] = (uint8_t)nSum; p[0x0d] = (uint8_t)(nSum >> 8);
    p[0x0e] = (uint8_t)(nSum >> 16); p[0x0f] = (uint8_t)(nSum >> 24);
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

/* Without RD_TEST_D2S: a character the realm has just made, as a realm hands one to the game
 * server. Only the .d2s header, with status bit 0 set ("new"): the engine's header parse
 * (ParseHeaderAndCreateUnit) answers 2 at a header that ends the file, and the load builds a
 * fresh character of the class (sCreateNewCharacter). An expansion sorceress, level 1. */
#define TEST_NEW_CHAR_NAME "Rdtest"
#define TEST_D2S_HEADER_SIZE 0x14f
static void MakeNewCharacter(void) {
    uint8_t * p = gRealm.aSave;
    const uint32_t nSize = TEST_D2S_HEADER_SIZE;
    const uint32_t nStatus = RD_STATUS_EXPANSION | 0x01;
    memset(p, 0, nSize);
    p[0x00] = 0x55; p[0x01] = 0xaa; p[0x02] = 0x55; p[0x03] = 0xaa;
    p[0x04] = 0x60;  /* the 1.10+ file version */
    p[0x08] = (uint8_t)nSize; p[0x09] = (uint8_t)(nSize >> 8);
    memcpy(p + 0x14, TEST_NEW_CHAR_NAME, strlen(TEST_NEW_CHAR_NAME));
    p[0x24] = (uint8_t)nStatus;
    p[0x28] = RD_CLASS_SORCERESS;
    p[0x2b] = 1;     /* level */
    FixChecksum(p, nSize);
    gRealm.nSaveSize = nSize;
    CopyName(gRealm.szCharName, sizeof(gRealm.szCharName), TEST_NEW_CHAR_NAME);
    gRealm.nCharStatus = RD_STATUS_EXPANSION;
    gRealm.nCharClass = RD_CLASS_SORCERESS;
}

/* ---------------------------------------------------------------------------------------
 * The scenarios: several games and clients at once, each in a process of its own (the engine
 * runs once per process), forked before this process creates its server. POSIX only.
 *
 *   limit  the engine's default of one connection per address: a second client from the same
 *          address is closed before its game logon is asked about
 *   two    2 games, 4 clients from one address (connections_per_ip -1), every account with a
 *          character in each game; then every client hops to the other game, while its
 *          account's other character is still in a game. Port 4000, the compressed stream.
 *   seven  7 games (an 8th is refused), 14 clients, the same hop, on listen_port 4123 (nothing
 *          on 4000) with raw_stream: the 0xAF00 greeting and the packets unframed.
 *   full   1 game of the engine's limit of players (rd_game_info.max_players): that many clients
 *          enter it, one more is refused before the realm is asked.
 *   chosen 1 game its creator made for 3 players (rd_game_params.max_players): 3 clients enter,
 *          a 4th is refused.
 *   rejoin 1 client plays, drops its connection without leaving and logs on again at once, 30
 *          times: the seat it left is ended for each new logon (release_stale_seat), none is
 *          refused. rejoin-retail: the same without the callback, as the engine always was: a
 *          logon right after the drop is refused (NAME_IN_USE) until the seat times out.
 * ------------------------------------------------------------------------------------- */
#if defined(RD_TEST_CLIENT)
#include <signal.h>
#include <sys/wait.h>

static double NowMs(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec * 1000.0 + (double)t.tv_nsec / 1e6;
}

#define SCN_MAX_CLIENTS 26  /* one letter a name */
#define SCN_MAX_GAMES RD_ENGINE_MAX_GAMES

enum ClientState {
    CS_WAIT, CS_LOGON, CS_WAIT_LOAD, CS_WAIT_CHAR, CS_WAIT_ENTER, CS_IN, CS_WAIT_LEAVE, CS_DONE, CS_REFUSED
};

typedef struct TestClient {
    char szName[RD_CHAR_NAME_MAX];
    char szAccount[RD_ACCOUNT_NAME_MAX];
    uint8_t aSave[RD_CHARACTER_SAVE_MAX];
    uint32_t nSaveSize;
    int nSocket;
    enum ClientState eState;
    int nTicks;          /* in this state */
    int nDelay;          /* ticks to wait in CS_WAIT */
    int nHold;           /* ticks in CS_IN since everyone entered this round */
    int nRound;
    int nGameIndex;      /* the game of this round */
    int bAuthorised;     /* the realm issued the join for nGameIndex */
    /* what the realm saw for it */
    int nValidate, nLoad, nEnter, nLeave, nSave, nUnchanged;
    int nLoadsSeen;
    /* the stream of the current connection */
    uint8_t aIn[8192];
    int bSawSeed;            /* a 0x03 for act 1 with the scenario's seed came */
    size_t nIn;
    int nSavesAtEnter;   /* nSave + nUnchanged when it entered this round */
    int nPeerLeaves;     /* leaves of other players from the game it was in (each saves it too) */
    int nPeerLeavesAtEnter;
    int nPeerSaves;      /* those leaves while it played: the most of nMidGameSaves they explain */
    int nMidGameSaves;   /* saves and unchanged checks while it played, before its leave */
    double fEnterMs;     /* when it entered this round */
    double fPlayedMs;    /* how long it played, over its rounds */
    uint64_t nFramesAtEnter; /* the server's frames run when it entered this round */
    uint64_t nFramesPlayed;  /* the frames the server ran while it played, over its rounds */
    int nGreeting;       /* the greeting's second byte, -1 before it came */
    int nFirstPacket;    /* the first packet's id after the greeting, -1 before it came */
    int bDropped;        /* the server closed the connection while the client was playing */
    int bSawJoin;        /* a 0x5B announcing it came (raw stream); its guild below */
    char szJoinTag[5];
    unsigned nJoinFlags;
} TestClient;

typedef struct Scenario {
    const char * szName;
    int nGames;
    int nClients;
    int nRounds;
    uint16_t nPort;          /* the config's listen_port; 0: 4000 */
    int32_t nPerIp;          /* the config's connections_per_ip */
    uint32_t bRaw;           /* the config's raw_stream */
    int bLimitProbe;         /* the limit scenario */
    uint32_t nSaveFrames;    /* the config's save_interval_frames */
    int nHold;               /* extra ticks every client plays before it leaves */
    uint32_t nIdleMs;        /* the config's empty_game_idle_ms; nonzero: a game nobody joins, and
                              * the played games are left to close by themselves */
    uint32_t nIdleAfterMs;   /* rd_server_set_empty_game_idle once every client left */
    int bRefuseProbe;        /* the refuse scenario (RefuseTick) */
    const char * szListen;   /* the config's listen_address; "::": the odd clients come over IPv6 */
    uint32_t nMaxPlayers;    /* the games' rd_game_params.max_players */
    int bOneOver;            /* the last client joins a full game and is refused; nClients 0:
                                one more than the engine's limit */
    const char * szExtraArchive; /* the config's one extra archive */
    int bNoData;             /* the extra archive is missing: rd_server_run fails with RD_ERR_DATA */
    uint32_t nSeed;          /* every game's rd_game_params.seed; with raw_stream each client must
                              * be sent it in its act's 0x03 */
    int nRejoin;             /* the rejoin scenarios (RejoinTick): 1 with release_stale_seat, 2 without */
    int bChat;               /* the chat scenario (ChatTick) */
    int bHalt;               /* the halt scenario (HaltTick) */
} Scenario;

static const Scenario * gpScn;
static rd_server * gpScnServer;
static TestClient gaClients[SCN_MAX_CLIENTS];
static rd_game_id gaScnGames[SCN_MAX_GAMES];
static int gnScnGamesClosed = 0;
static int gnScnReleases = 0;
static int gnScnStrangers = 0;  /* callbacks naming a character no client plays */
static int gnScnTicks = 0;
static double gfScnFirstTickMs = 0; /* when the server's first pass ended */
static int gnScnPhase = 0;      /* 0 create, 1 play, 2 close */
static rd_game_id gnScnIdleGame = 0;  /* the game nobody joins */
static double gfScnIdleCreated = 0, gfScnIdleClosed = 0;
static double gfScnLastLeave = 0, gfScnPlayedClosed = 0;
static int gbScnIdleSet = 0;

/* The refusals on_join_refused reported. */
typedef struct Refusal {
    rd_game_id nGame;
    uint32_t nClient;
    uint32_t nReason;
    char szName[RD_CHAR_NAME_MAX];
    char szAccount[RD_ACCOUNT_NAME_MAX];
} Refusal;
static Refusal gaRefusals[8];
static int gnRefusals = 0;
static int gnScnClients = 0;    /* the clients that play: the scenario's, or the limit's + 1 */
static int gbScnFullSeen = 0;   /* the game reported itself full while the last client waited */

/* The game stream's Huffman code: Fog's table of code lengths, codes assigned longest first. */
static const uint8_t kHuffLengths[256] = {
    1, 4, 6, 7, 7, 6, 7, 7, 7, 8, 7, 8, 8, 7, 9, 8, 8, 8, 7, 6, 6, 7, 8, 8, 8, 9, 9, 10, 10, 8, 7, 8,
    8, 10, 10, 10, 10, 9, 10, 10, 9, 10, 10, 10, 10, 10, 10, 11, 9, 9, 10, 10, 10, 10, 10, 10, 10, 10, 10, 9, 10, 10, 10, 10,
    9, 10, 10, 9, 10, 9, 10, 10, 10, 10, 10, 10, 9, 9, 10, 11, 9, 8, 9, 10, 11, 9, 9, 10, 9, 10, 10, 10, 11, 10, 10, 10,
    10, 10, 9, 9, 9, 10, 10, 7, 7, 7, 10, 9, 8, 7, 10, 10, 10, 11, 10, 10, 10, 10, 10, 10, 10, 10, 10, 11, 10, 10, 10, 10,
    7, 10, 10, 10, 11, 11, 11, 11, 11, 10, 10, 11, 11, 11, 11, 10, 9, 11, 11, 10, 11, 9, 9, 9, 10, 11, 11, 11, 11, 11, 11, 11,
    10, 11, 10, 11, 11, 11, 11, 11, 11, 11, 11, 11, 11, 11, 11, 11, 10, 11, 11, 11, 11, 11, 11, 11, 10, 11, 11, 11, 11, 11, 11, 11,
    10, 11, 10, 11, 11, 11, 11, 11, 11, 11, 11, 11, 11, 11, 10, 11, 11, 11, 11, 11, 11, 11, 11, 11, 11, 11, 11, 11, 11, 11, 11, 11,
    10, 11, 10, 11, 11, 11, 11, 11, 10, 11, 11, 11, 11, 11, 11, 11, 10, 11, 11, 11, 11, 11, 11, 11, 10, 11, 11, 11, 11, 11, 11, 6,
};
static uint8_t gaHuffSym[2048];
static uint8_t gaHuffLen[2048];

static void BuildHuffman(void) {
    uint8_t aOrder[256];
    uint16_t aCodes[256];
    int n = 0, l, s, i;
    for (l = 11; l >= 1; l--) {
        for (s = 0; s < 256; s++) {
            if (kHuffLengths[s] == l) {
                aOrder[n++] = (uint8_t)s;
            }
        }
    }
    aCodes[aOrder[0]] = 0;
    for (i = 0; i < 255; i++) {
        aCodes[aOrder[i + 1]] = (uint16_t)((aCodes[aOrder[i]] + 1) >> (kHuffLengths[aOrder[i]] - kHuffLengths[aOrder[i + 1]]));
    }
    for (s = 0; s < 256; s++) {
        int nShift = 11 - kHuffLengths[s];
        int nFirst = aCodes[s] << nShift;
        for (i = nFirst; i < nFirst + (1 << nShift); i++) {
            gaHuffSym[i] = (uint8_t)s;
            gaHuffLen[i] = kHuffLengths[s];
        }
    }
}

/* The first byte a compressed frame body decodes to, or -1. */
static int HuffFirstByte(const uint8_t * p, size_t n) {
    uint32_t nWindow = 0;
    size_t k;
    for (k = 0; k < 3; k++) {
        nWindow = (nWindow << 8) | (k < n ? p[k] : 0);
    }
    if (n == 0 || gaHuffLen[(nWindow >> 13) & 0x7ff] > n * 8) {
        return -1;
    }
    return gaHuffSym[(nWindow >> 13) & 0x7ff];
}

/* The .d2s checksum: each byte added to the sum rotated left by one, the field itself zero. */
static TestClient * ClientByName(const char * szName) {
    int i;
    for (i = 0; gpScn && i < gnScnClients; i++) {
        if (szName && strcmp(gaClients[i].szName, szName) == 0) {
            return &gaClients[i];
        }
    }
    gnScnStrangers++;
    return NULL;
}

static rd_game_id ClientGame(const TestClient * c) {
    return gaScnGames[c->nGameIndex];
}

static int32_t RD_CALL ScnValidate(void * pUser, const rd_join_request * r, rd_join_grant * g) {
    TestClient * c = ClientByName(r->char_name);
    (void)pUser;
    if (!c) {
        return 0;
    }
    c->nValidate++;
    if (gpScn->bOneOver && c == &gaClients[gnScnClients - 1]) {
        fprintf(stderr, "FAIL [%s] the realm was asked about %s's join to a full game\n", gpScn->szName, c->szName);
        gnFailures++;
        return 0;
    }
    if (!c->bAuthorised || r->game_id != ClientGame(c) || r->game_hash != TEST_GAME_HASH) {
        fprintf(stderr, "FAIL [%s] join of %s to game %u was not issued\n", gpScn->szName, c->szName, (unsigned)r->game_id);
        gnFailures++;
        return 0;
    }
    c->bAuthorised = 0;
    CopyName(g->account_name, sizeof(g->account_name), c->szAccount);
    if (gpScn->bChat) {
        /* the realm's guild for it: four characters, no NUL */
        memcpy(g->guild_tag, "RDVS", sizeof(g->guild_tag));
        g->guild_flags = 0x1234;
    }
    return 1;
}

typedef struct DeliverArg {
    rd_request_id nRequest;
    TestClient * c;
} DeliverArg;

static void * ScnDeliverLater(void * pArg) {
    DeliverArg * a = (DeliverArg *)pArg;
    usleep(20 * 1000);
    if (rd_character_deliver(gpScnServer, a->nRequest, a->c->aSave, a->c->nSaveSize) != RD_OK) {
        fprintf(stderr, "FAIL [%s] rd_character_deliver for %s\n", gpScn->szName, a->c->szName);
        gnFailures++;
    }
    free(a);
    return NULL;
}

static void RD_CALL ScnLoad(void * pUser, const rd_character_request * r) {
    TestClient * c = ClientByName(r->char_name);
    pthread_t tThread;
    DeliverArg * a;
    (void)pUser;
    if (!c) {
        rd_character_refuse(gpScnServer, r->request_id);
        return;
    }
    c->nLoad++;
    CHECK(strcmp(r->account_name, c->szAccount) == 0);
    CHECK_EQ(r->game_id, ClientGame(c));
    a = (DeliverArg *)malloc(sizeof(*a));
    a->nRequest = r->request_id;
    a->c = c;
    CHECK(pthread_create(&tThread, NULL, ScnDeliverLater, a) == 0);
    pthread_detach(tThread);
}

static void RD_CALL ScnSave(void * pUser, const rd_character_save * s) {
    TestClient * c = ClientByName(s->char_name);
    (void)pUser;
    if (!c) {
        return;
    }
    c->nSave++;
    CHECK(strcmp(s->account_name, c->szAccount) == 0);
    CHECK(s->size >= 0x14 + 16 && s->size <= RD_CHARACTER_SAVE_MAX);
    if (s->size >= 0x14 + 16 && s->size <= RD_CHARACTER_SAVE_MAX) {
        CHECK(strncmp((const char *)s->data + 0x14, c->szName, 16) == 0);
        memcpy(c->aSave, s->data, s->size);
        c->nSaveSize = s->size;
    }
}

/* The engine found the character as the realm holds it (SaveToFileBnet compares the new save
 * with the one delivered, less its checksum, times and seed) and saved nothing. */
static void RD_CALL ScnUnchanged(void * pUser, const char * szChar, const char * szAccount) {
    TestClient * c = ClientByName(szChar);
    (void)pUser;
    if (!c) {
        return;
    }
    c->nUnchanged++;
    CHECK(strcmp(szAccount, c->szAccount) == 0);
}

static void RD_CALL ScnRelease(void * pUser, rd_game_id nGame, const char * szChar, const char * szAccount) {
    (void)pUser;
    (void)szAccount;
    gnScnReleases++;
    if (!gpScn->bRefuseProbe) {
        fprintf(stderr, "FAIL [%s] %s released from game %u\n", gpScn->szName, szChar, (unsigned)nGame);
        gnFailures++;
    }
}

static void RD_CALL ScnRefused(void * pUser, const rd_join_refusal * r) {
    (void)pUser;
    printf("[%s] refused: %s (account '%s') joining game %u, reason 0x%x\n", gpScn->szName, r->char_name,
        r->account_name, (unsigned)r->game_id, (unsigned)r->reason);
    if (gnRefusals < (int)(sizeof(gaRefusals) / sizeof(gaRefusals[0]))) {
        Refusal * f = &gaRefusals[gnRefusals];
        f->nGame = r->game_id;
        f->nClient = r->client_id;
        f->nReason = r->reason;
        CopyName(f->szName, sizeof(f->szName), r->char_name);
        CopyName(f->szAccount, sizeof(f->szAccount), r->account_name);
    }
    gnRefusals++;
}

static void RD_CALL ScnEnter(void * pUser, const rd_player_info * p) {
    TestClient * c = ClientByName(p->char_name);
    (void)pUser;
    if (!c) {
        return;
    }
    c->nEnter++;
    CHECK_EQ(p->game_id, ClientGame(c));
    CHECK(strcmp(p->account_name, c->szAccount) == 0);
}

static void RD_CALL ScnLeave(void * pUser, const rd_player_info * p) {
    TestClient * c = ClientByName(p->char_name);
    (void)pUser;
    if (!c) {
        return;
    }
    c->nLeave++;
    CHECK_EQ(p->game_id, ClientGame(c));
    /* A leave saves everyone still in the game as well (SavePlayerOnCleanUp's loop, 1.14d): that is
     * a save of theirs while they play that is not the interval's. */
    {
        int i;
        for (i = 0; i < gnScnClients; i++) {
            TestClient * o = &gaClients[i];
            if (o != c && o->eState == CS_IN && o->nEnter > o->nRound && ClientGame(o) == p->game_id) {
                o->nPeerLeaves++;
            }
        }
    }
    CHECK(strcmp(p->account_name, c->szAccount) == 0);
    gfScnLastLeave = NowMs();
}

static void RD_CALL ScnGameClose(void * pUser, const rd_game_closed * g) {
    (void)pUser;
    gnScnGamesClosed++;
    if (gnScnIdleGame && g->game_id == gnScnIdleGame) {
        gfScnIdleClosed = NowMs();
    } else if (g->game_id == gaScnGames[0]) {
        gfScnPlayedClosed = NowMs();
    }
}

/* A connection to the server on 127.0.0.1, or with bV6 on ::1. */
/* The game frames the server has run: each pass with a frame runs one, in every game. */
static uint64_t ScnFramesRun(void) {
    rd_server_stats t;
    memset(&t, 0, sizeof(t));
    t.struct_size = sizeof(t);
    return rd_server_get_stats(gpScnServer, &t) == RD_OK ? t.busy_passes : 0;
}

static int ScnConnectTo(uint16_t nPort, int bV6) {
    struct sockaddr_in tAddr;
    struct sockaddr_in6 tAddr6;
    int nOne = 1;
    int s = socket(bV6 ? AF_INET6 : AF_INET, SOCK_STREAM, 0);
    if (s < 0) {
        return -1;
    }
    memset(&tAddr, 0, sizeof(tAddr));
    tAddr.sin_family = AF_INET;
    tAddr.sin_port = htons(nPort);
    tAddr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    memset(&tAddr6, 0, sizeof(tAddr6));
    tAddr6.sin6_family = AF_INET6;
    tAddr6.sin6_port = htons(nPort);
    tAddr6.sin6_addr = in6addr_loopback;
    if (bV6 ? connect(s, (struct sockaddr *)&tAddr6, sizeof(tAddr6)) : connect(s, (struct sockaddr *)&tAddr, sizeof(tAddr))) {
        close(s);
        return -1;
    }
    setsockopt(s, IPPROTO_TCP, TCP_NODELAY, &nOne, sizeof(nOne));
    fcntl(s, F_SETFL, fcntl(s, F_GETFL) | O_NONBLOCK);
    return s;
}

static int ScnConnect(uint16_t nPort) {
    return ScnConnectTo(nPort, 0);
}

static int ScnIsV6Client(int nIndex) {
    return gpScn->szListen && strcmp(gpScn->szListen, "::") == 0 && (nIndex & 1);
}

static void ScnSend(TestClient * c, const uint8_t * p, size_t n) {
    if (send(c->nSocket, p, n, 0) != (ssize_t)n) {
        fprintf(stderr, "FAIL [%s] send to the server for %s: %s\n", gpScn->szName, c->szName, strerror(errno));
        gnFailures++;
    }
}

static void ScnSendLogon(TestClient * c) {
    uint8_t a[37];
    const rd_game_id nGame = ClientGame(c);
    memset(a, 0, sizeof(a));
    a[0] = 0x68;
    a[1] = (uint8_t)TEST_GAME_HASH; a[2] = (uint8_t)(TEST_GAME_HASH >> 8);
    a[3] = (uint8_t)(TEST_GAME_HASH >> 16); a[4] = (uint8_t)(TEST_GAME_HASH >> 24);
    a[5] = (uint8_t)nGame; a[6] = (uint8_t)(nGame >> 8);
    a[7] = gRealm.nCharClass;
    a[8] = 0x0e;
    memcpy(a + 0x15, c->szName, strlen(c->szName));
    ScnSend(c, a, sizeof(a));
}

/* Reads what the server sent: the greeting, then the first packet (from its frame when the
 * stream is compressed). Returns 0 when the server closed the connection. */
static int ScnRead(TestClient * c) {
    for (;;) {
        ssize_t n;
        if (c->nIn == sizeof(c->aIn)) {
            c->nIn = 0;  /* past what is checked: keep reading, keep nothing */
        }
        n = recv(c->nSocket, c->aIn + c->nIn, sizeof(c->aIn) - c->nIn, 0);
        if (n == 0) {
            return 0;
        }
        if (n < 0) {
            return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR ? 1 : 0;
        }
        if (gpScn && gpScn->nSeed && gpScn->bRaw) {
            /* 0x03 act seed(4) area(2) ...: act 1's carries the game's seed */
            size_t i;
            const size_t nFrom = c->nIn >= 5 ? c->nIn - 5 : 0;
            c->nIn += (size_t)n;
            for (i = nFrom; i + 6 <= c->nIn; i++) {
                const uint8_t * q = c->aIn + i;
                if (q[0] == 0x03 && q[1] == 0 && q[2] == (uint8_t)gpScn->nSeed && q[3] == (uint8_t)(gpScn->nSeed >> 8) &&
                    q[4] == (uint8_t)(gpScn->nSeed >> 16) && q[5] == (uint8_t)(gpScn->nSeed >> 24)) {
                    c->bSawSeed = 1;
                }
            }
        } else if (gpScn && gpScn->bRaw) {
            /* 0x5B the player joined: [0x5B][size, 2][unit id, 4][class][name, 16][level, 2]
             * [party, 2][2][2][guild flags, 2][guild tag, NUL][guild name, NUL] */
            size_t i;
            const size_t nName = strlen(c->szName) + 1;
            const size_t nFrom = c->nIn >= 0x26 ? c->nIn - 0x26 : 0;
            c->nIn += (size_t)n;
            for (i = nFrom; i + 0x27 <= c->nIn; i++) {
                const uint8_t * q = c->aIn + i;
                if (q[0] == 0x5b && memcmp(q + 8, c->szName, nName) == 0) {
                    c->bSawJoin = 1;
                    c->nJoinFlags = (unsigned)q[0x20] | ((unsigned)q[0x21] << 8);
                    memcpy(c->szJoinTag, q + 0x22, sizeof(c->szJoinTag) - 1);
                    c->szJoinTag[sizeof(c->szJoinTag) - 1] = '\0';
                }
            }
        } else {
            c->nIn += (size_t)n;
        }
        if (c->nGreeting < 0 && c->nIn >= 2) {
            CHECK_EQ(c->aIn[0], 0xaf);
            c->nGreeting = c->aIn[1];
        }
        if (c->nGreeting >= 0 && c->nFirstPacket < 0 && c->nIn >= 3) {
            if (c->nGreeting == 0) {
                c->nFirstPacket = c->aIn[2];
            } else {
                /* a frame: its length, one byte below 0xF0 or two, then the compressed body */
                const size_t nHeader = c->aIn[2] < 0xf0 ? 1 : 2;
                const size_t nTotal = nHeader == 1 ? c->aIn[2] : (c->nIn >= 4 ? (((size_t)c->aIn[2] & 0x0f) << 8) | c->aIn[3] : 0);
                if (nTotal && c->nIn >= 2 + nTotal) {
                    c->nFirstPacket = HuffFirstByte(c->aIn + 2 + nHeader, nTotal - nHeader);
                }
            }
        }
    }
}

static int ScnAllInRound(int nRound) {
    int i;
    for (i = 0; i < gnScnClients; i++) {
        if (gaClients[i].nEnter < nRound + 1) {
            return 0;
        }
    }
    return 1;
}

static void ScnStartRound(TestClient * c, int nIndex) {
    /* a scenario without games (noarchive, halt) has no client that plays */
    c->nGameIndex = gpScn->nGames ? (nIndex + c->nRound) % gpScn->nGames : 0;
    c->eState = CS_WAIT;
    c->nTicks = 0;
    c->nDelay = c->nRound == 0 ? nIndex * 2 : (nIndex % 4) * 3;
    c->nHold = 0;
    c->nIn = 0;
    c->nGreeting = -1;
    c->nFirstPacket = -1;
}

static void ScnStepClient(TestClient * c, int nIndex) {
    const uint16_t nPort = gpScn->nPort ? gpScn->nPort : 4000;
    c->nTicks++;
    if (c->nSocket >= 0 && !ScnRead(c)) {
        close(c->nSocket);
        c->nSocket = -1;
        if (c->eState != CS_WAIT_LEAVE) {
            c->bDropped = 1;
            if (gpScn->bLimitProbe) {
                /* what is checked is what the engine did; RunScenario says it */
                c->eState = nIndex == 1 ? CS_REFUSED : CS_DONE;
                return;
            }
            if (gpScn->bOneOver && nIndex == gnScnClients - 1) {
                c->eState = CS_REFUSED;
                return;
            }
            fprintf(stderr, "FAIL [%s] %s (round %d, game %u) dropped in state %d\n", gpScn->szName, c->szName,
                c->nRound, (unsigned)ClientGame(c), (int)c->eState);
            gnFailures++;
            c->eState = CS_DONE;
            return;
        }
    }
    switch (c->eState) {
        case CS_WAIT:
            if (gpScn->bLimitProbe && nIndex == 1 && gaClients[0].eState != CS_IN) {
                return;  /* the second client comes when the first one plays */
            }
            if (gpScn->bOneOver && nIndex == gnScnClients - 1) {
                int j;
                for (j = 0; j < nIndex; j++) {
                    if (gaClients[j].eState != CS_IN) {
                        return;  /* the last client comes when the game is full */
                    }
                }
                if (!gbScnFullSeen) {
                    rd_game_info tInfo;
                    CHECK_EQ(rd_game_get_ex(gpScnServer, gaScnGames[0], &tInfo, (uint32_t)sizeof(tInfo)), RD_OK);
                    CHECK_EQ(tInfo.players, (uint32_t)nIndex);
                    CHECK_EQ(tInfo.max_players, (uint32_t)nIndex);
                    gbScnFullSeen = 1;
                    c->nTicks = 0;
                }
            }
            if (c->nTicks >= c->nDelay) {
                c->nSocket = ScnConnectTo(nPort, ScnIsV6Client(nIndex));
                if (c->nSocket < 0) {
                    fprintf(stderr, "FAIL [%s] connect to %s port %u: %s\n", gpScn->szName,
                        ScnIsV6Client(nIndex) ? "::1" : "127.0.0.1", (unsigned)nPort, strerror(errno));
                    gnFailures++;
                    c->eState = CS_DONE;
                    return;
                }
                c->eState = CS_LOGON;
                c->nTicks = 0;
            }
            return;
        case CS_LOGON:
            if (c->nTicks == 3) {
                c->bAuthorised = 1;
                c->nLoadsSeen = c->nLoad;
                ScnSendLogon(c);
                c->eState = CS_WAIT_LOAD;
                c->nTicks = 0;
            }
            return;
        case CS_WAIT_LOAD:
            if (gpScn->bOneOver && nIndex == gnScnClients - 1 && c->nTicks > 150) {
                /* refused, and the server should have closed the connection by now */
                fprintf(stderr, "FAIL [%s] %s was refused and is still connected\n", gpScn->szName, c->szName);
                gnFailures++;
                close(c->nSocket);
                c->nSocket = -1;
                c->eState = CS_REFUSED;
                return;
            }
            if (c->nLoad > c->nLoadsSeen) {
                c->eState = CS_WAIT_CHAR;
                c->nTicks = 0;
            }
            return;
        case CS_WAIT_CHAR:
            if (c->nTicks >= 25) {
                const uint8_t aJoin[1] = {0x6b};
                ScnSend(c, aJoin, 1);
                c->eState = CS_WAIT_ENTER;
                c->nTicks = 0;
            }
            return;
        case CS_WAIT_ENTER:
            if (c->nEnter > c->nRound) {
                c->eState = CS_IN;
                c->nTicks = 0;
                c->nSavesAtEnter = c->nSave + c->nUnchanged;
                c->nPeerLeavesAtEnter = c->nPeerLeaves;
                c->fEnterMs = NowMs();
                c->nFramesAtEnter = ScnFramesRun();
            }
            return;
        case CS_IN:
            if (gpScn->bOneOver) {
                if (gaClients[gnScnClients - 1].eState == CS_REFUSED && c->nTicks > 25) {
                    const uint8_t aLeave[1] = {0x69};
                    ScnSend(c, aLeave, 1);
                    c->eState = CS_WAIT_LEAVE;
                    c->nTicks = 0;
                }
                return;
            }
            if (gpScn->bLimitProbe) {
                if (gaClients[1].eState == CS_REFUSED && c->nTicks > 25) {
                    const uint8_t aLeave[1] = {0x69};
                    ScnSend(c, aLeave, 1);
                    c->eState = CS_WAIT_LEAVE;
                    c->nTicks = 0;
                }
                return;
            }
            /* Everyone plays this round at once before anyone leaves; then the odd clients stay
             * a while, so their account's other character joins the next game while they play. */
            if (ScnAllInRound(c->nRound)) {
                c->nHold++;
            }
            if (c->nTicks > 25 && c->nHold > 25 + gpScn->nHold + (c->nRound == 0 && (nIndex & 1) ? 150 : 0)) {
                const uint8_t aLeave[1] = {0x69};
                /* the stream as the config asked for it */
                CHECK_EQ(c->nGreeting, gpScn->bRaw ? 0 : 1);
                CHECK_EQ(c->nFirstPacket, 0x01);
                c->nMidGameSaves += c->nSave + c->nUnchanged - c->nSavesAtEnter;
                c->nPeerSaves += c->nPeerLeaves - c->nPeerLeavesAtEnter;
                c->fPlayedMs += NowMs() - c->fEnterMs;
                c->nFramesPlayed += ScnFramesRun() - c->nFramesAtEnter;
                ScnSend(c, aLeave, 1);
                c->eState = CS_WAIT_LEAVE;
                c->nTicks = 0;
            }
            return;
        case CS_WAIT_LEAVE:
            if (c->nLeave > c->nRound) {
                if (c->nSocket >= 0) {
                    close(c->nSocket);
                    c->nSocket = -1;
                }
                c->nRound++;
                if (c->nRound < gpScn->nRounds) {
                    ScnStartRound(c, nIndex);
                } else {
                    c->eState = CS_DONE;
                }
            }
            return;
        default:
            return;
    }
}

static int32_t RD_CALL ScnTick(void * pUser) {
    int i, bDone = 1;
    (void)pUser;
    static time_t tStart = 0;
    gnScnTicks++;
    if (gnScnTicks == 1) {
        gfScnFirstTickMs = NowMs();
    }
    if (ElapsedSeconds(&tStart) > 240) {
        fprintf(stderr, "FAIL [%s] the run took too long\n", gpScn->szName);
        for (i = 0; i < gnScnClients; i++) {
            fprintf(stderr, "  %s: state %d round %d game %d, %d validate %d load %d enter %d leave\n", gaClients[i].szName,
                (int)gaClients[i].eState, gaClients[i].nRound, gaClients[i].nGameIndex, gaClients[i].nValidate,
                gaClients[i].nLoad, gaClients[i].nEnter, gaClients[i].nLeave);
        }
        gnFailures++;
        return 1;
    }
    if (gnScnPhase == 0) {
        rd_game_params p;
        char szName[16];
        rd_game_id nExtra = 0;
        rd_server_stats tBefore, tAfter;
        memset(&tBefore, 0, sizeof(tBefore));
        tBefore.struct_size = sizeof(tBefore);
        tAfter = tBefore;
        CHECK_EQ(rd_server_get_stats(gpScnServer, &tBefore), RD_OK);
        memset(&p, 0, sizeof(p));
        p.expansion = (gRealm.nCharStatus & RD_STATUS_EXPANSION) ? 1 : 0;
        p.hardcore = (gRealm.nCharStatus & RD_STATUS_HARDCORE) ? 1 : 0;
        p.ladder = (gRealm.nCharStatus & RD_STATUS_LADDER) ? 1 : 0;
        p.name = szName;
        p.max_players = gpScn->nMaxPlayers;
        p.seed = gpScn->nSeed;
        for (i = 0; i < gpScn->nGames; i++) {
            snprintf(szName, sizeof(szName), "scn%d", i);
            if (gpScn->nMaxPlayers || gpScn->nSeed) {
                CHECK_EQ(rd_game_create_ex(gpScnServer, &p, (uint32_t)sizeof(p), &gaScnGames[i]), RD_OK);
            } else {
                CHECK_EQ(rd_game_create(gpScnServer, &p, &gaScnGames[i]), RD_OK);
            }
        }
        if (gpScn->bOneOver && gpScn->nClients == 0) {
            /* one more client than the engine takes */
            rd_game_info tInfo;
            CHECK_EQ(rd_game_get_ex(gpScnServer, gaScnGames[0], &tInfo, (uint32_t)sizeof(tInfo)), RD_OK);
            gnScnClients = (int)tInfo.max_players + 1;
            if (gnScnClients > SCN_MAX_CLIENTS) {
                fprintf(stderr, "FAIL [%s] %d players a game is more than the test's %d clients\n", gpScn->szName,
                    (int)tInfo.max_players, SCN_MAX_CLIENTS);
                gnFailures++;
                gnScnClients = 0;
                return 1;
            }
        }
        if (gpScn->nGames == RD_ENGINE_MAX_GAMES) {
            p.name = "scnfull";
            CHECK_EQ(rd_game_create(gpScnServer, &p, &nExtra), RD_ERR_FULL);
        }
        CHECK_EQ(rd_game_list(gpScnServer, NULL, 0), gpScn->nGames);
        for (i = 0; i < gpScn->nGames; i++) {
            rd_game_info tInfo;
            CHECK_EQ(rd_game_get_ex(gpScnServer, gaScnGames[i], &tInfo, (uint32_t)sizeof(tInfo)), RD_OK);
            if (gpScn->nSeed) {
                CHECK_EQ(tInfo.seed, gpScn->nSeed);
            } else {
                CHECK(tInfo.seed != 0);  /* rolled: 0 has odds of one in 2^32 */
            }
        }
        if (gpScn->nIdleMs) {
            p.name = "scnidle";
            CHECK_EQ(rd_game_create(gpScnServer, &p, &gnScnIdleGame), RD_OK);
            gfScnIdleCreated = NowMs();
        }
        /* Every game takes one of Fog's pool managers. */
        CHECK_EQ(rd_server_get_stats(gpScnServer, &tAfter), RD_OK);
        CHECK_EQ(tAfter.pool_managers_total, 8);
        CHECK(tBefore.passes >= 1);
        CHECK(tAfter.passes == tBefore.passes);
        CHECK_EQ(tAfter.pool_managers_in_use,
            tBefore.pool_managers_in_use + rd_game_list(gpScnServer, NULL, 0));
        if (gpScn->nGames == RD_ENGINE_MAX_GAMES) {
            /* the library's limit is the engine's: the global manager and one per game */
            CHECK_EQ(tAfter.pool_managers_in_use, tAfter.pool_managers_total);
        }
        if (gpScn->nPort && gpScn->nPort != 4000) {
            /* the listener moved: nothing answers on the default port */
            int s = ScnConnect(4000);
            CHECK(s < 0);
            if (s >= 0) {
                close(s);
            }
        }
        gnScnPhase = 1;
        return 0;
    }
    for (i = 0; i < gnScnClients; i++) {
        ScnStepClient(&gaClients[i], i);
        if (gaClients[i].eState != CS_DONE && gaClients[i].eState != CS_REFUSED) {
            bDone = 0;
        }
    }
    if (!bDone) {
        return 0;
    }
    if (!gbScnIdleSet) {
        rd_server_stats t;
        memset(&t, 0, sizeof(t));
        t.struct_size = sizeof(t);
        CHECK_EQ(rd_server_get_stats(gpScnServer, &t), RD_OK);
        CHECK(t.busy_passes > 0 && t.busy_passes <= t.passes);
        CHECK(t.max_pass_us > 0 && t.max_pass_us >= t.last_pass_us);
        printf("[%s] %llu passes, %llu with a frame in %.1f s; the last took %u us, the longest %u us; %u of %u pool "
               "managers\n", gpScn->szName, (unsigned long long)t.passes, (unsigned long long)t.busy_passes,
            (NowMs() - gfScnFirstTickMs) / 1000.0, (unsigned)t.last_pass_us, (unsigned)t.max_pass_us,
            (unsigned)t.pool_managers_in_use, (unsigned)t.pool_managers_total);
        t.struct_size = 4;
        CHECK_EQ(rd_server_get_stats(gpScnServer, &t), RD_ERR_INVALID_ARGUMENT);
    }
    if (gpScn->nIdleMs) {
        /* The played games are empty now: they close by themselves, after the idle time set
         * from here on. */
        if (!gbScnIdleSet) {
            CHECK_EQ(rd_server_set_empty_game_idle(gpScnServer, gpScn->nIdleAfterMs), RD_OK);
            gbScnIdleSet = 1;
        }
        return gnScnGamesClosed == gpScn->nGames + 1;
    }
    for (i = 0; i < gpScn->nGames; i++) {
        CHECK_EQ(rd_game_close(gpScnServer, gaScnGames[i]), RD_OK);
    }
    return 1;
}

/* refuse: a logon for a game that does not exist (refused by the logon's checks, which tell the
 * client nothing), then an expansion character admitted by the realm into a classic game (refused
 * after its load with a 0xB4). Both reach on_join_refused with the engine's reason. */
static int gnRefuseStep = 0;

static int32_t RD_CALL RefuseTick(void * pUser) {
    TestClient * c;
    static time_t tStart = 0;
    (void)pUser;
    if (ElapsedSeconds(&tStart) > 120) {
        fprintf(stderr, "FAIL [%s] stuck at step %d (%d refusals)\n", gpScn->szName, gnRefuseStep, gnRefusals);
        gnFailures++;
        return 1;
    }
    if (gnScnPhase == 0) {
        rd_game_params p;
        memset(&p, 0, sizeof(p));
        p.hardcore = (gRealm.nCharStatus & RD_STATUS_HARDCORE) ? 1 : 0;
        p.ladder = (gRealm.nCharStatus & RD_STATUS_LADDER) ? 1 : 0;
        p.name = "refusexp";
        p.expansion = 1;
        CHECK_EQ(rd_game_create(gpScnServer, &p, &gaScnGames[0]), RD_OK);
        p.name = "refuseclassic";
        p.expansion = 0;
        CHECK_EQ(rd_game_create(gpScnServer, &p, &gaScnGames[1]), RD_OK);
        gaScnGames[2] = gaScnGames[0] + 100;  /* no game has this id */
        gaClients[0].nGameIndex = 2;
        gaClients[1].nGameIndex = 1;
        gnScnPhase = 1;
        return 0;
    }
    c = &gaClients[gnRefuseStep < 3 ? 0 : 1];
    c->nTicks++;
    if (c->nSocket >= 0 && !ScnRead(c)) {
        close(c->nSocket);
        c->nSocket = -1;
    }
    switch (gnRefuseStep) {
        case 0:
        case 3:
            c->nSocket = ScnConnect(4000);
            CHECK(c->nSocket >= 0);
            c->nTicks = 0;
            gnRefuseStep++;
            return 0;
        case 1:
        case 4:
            if (c->nTicks == 3) {
                c->bAuthorised = 1;
                ScnSendLogon(c);
                c->nTicks = 0;
                gnRefuseStep++;
            }
            return 0;
        case 2:
            /* the logon's checks refused it: the client is told (0xB4) and the server closes the
             * connection (ScnRead above sees the end) */
            if (gnRefusals >= 1 && c->nSocket < 0) {
                gnRefuseStep++;
            }
            return 0;
        case 5:
            if (c->nLoad && c->nTicks > 25) {
                const uint8_t aJoin[1] = {0x6b};
                ScnSend(c, aJoin, 1);
                c->nTicks = 0;
                gnRefuseStep++;
            }
            return 0;
        case 6:
            if (gnRefusals >= 2 && c->nTicks > 25) {
                gnRefuseStep++;
            }
            return 0;
        default:
            if (c->nSocket >= 0) {
                close(c->nSocket);
                c->nSocket = -1;
            }
            CHECK_EQ(rd_game_close(gpScnServer, gaScnGames[0]), RD_OK);
            CHECK_EQ(rd_game_close(gpScnServer, gaScnGames[1]), RD_OK);
            return 1;
    }
}

/* rejoin: the realm vouches for a join it issued. */
static int gnRejoinAsked = 0;
static int gnRejoinRefusedRounds = 0;

static int32_t RD_CALL ScnReleaseStaleSeat(void * pUser, const char * szChar) {
    TestClient * c = ClientByName(szChar);
    (void)pUser;
    gnRejoinAsked++;
    return c && c->bAuthorised ? 1 : 0;
}

/* One client, gpScn->nRounds rounds: log on, enter, then close the connection without a leave and
 * log on again at once. A refused logon (the server closes the connection) waits and tries again. */
static int32_t RD_CALL RejoinTick(void * pUser) {
    TestClient * c = &gaClients[0];
    static time_t tStart = 0;
    static int nDoneTicks = 0;
    (void)pUser;
    if (ElapsedSeconds(&tStart) > 200) {
        fprintf(stderr, "FAIL [%s] stuck in state %d, round %d (%d enter, %d leave, %d refused)\n", gpScn->szName,
            (int)c->eState, c->nRound, c->nEnter, c->nLeave, gnRefusals);
        gnFailures++;
        return 1;
    }
    if (gnScnPhase == 0) {
        rd_game_params p;
        memset(&p, 0, sizeof(p));
        p.expansion = (gRealm.nCharStatus & RD_STATUS_EXPANSION) ? 1 : 0;
        p.hardcore = (gRealm.nCharStatus & RD_STATUS_HARDCORE) ? 1 : 0;
        p.ladder = (gRealm.nCharStatus & RD_STATUS_LADDER) ? 1 : 0;
        p.name = "rejoin";
        CHECK_EQ(rd_game_create(gpScnServer, &p, &gaScnGames[0]), RD_OK);
        c->nGameIndex = 0;
        c->nDelay = 0;
        gnScnPhase = 1;
        return 0;
    }
    c->nTicks++;
    if (c->nSocket >= 0 && !ScnRead(c)) {
        close(c->nSocket);
        c->nSocket = -1;
        if (c->eState == CS_WAIT_LOAD) {
            /* refused: try the same round again a little later */
            gnRejoinRefusedRounds++;
            c->eState = CS_WAIT;
            c->nTicks = 0;
            c->nDelay = 50;
            return 0;
        }
        fprintf(stderr, "FAIL [%s] dropped in state %d, round %d\n", gpScn->szName, (int)c->eState, c->nRound);
        gnFailures++;
        return 1;
    }
    switch (c->eState) {
        case CS_WAIT:
            if (c->nTicks >= c->nDelay) {
                c->nIn = 0;
                c->nGreeting = -1;
                c->nFirstPacket = -1;
                c->nSocket = ScnConnect(gpScn->nPort ? gpScn->nPort : 4000);
                if (c->nSocket < 0) {
                    fprintf(stderr, "FAIL [%s] connect: %s\n", gpScn->szName, strerror(errno));
                    gnFailures++;
                    return 1;
                }
                c->eState = CS_LOGON;
                c->nTicks = 0;
            }
            return 0;
        case CS_LOGON:
            if (c->nTicks == 3) {
                c->bAuthorised = 1;
                c->nLoadsSeen = c->nLoad;
                ScnSendLogon(c);
                c->eState = CS_WAIT_LOAD;
                c->nTicks = 0;
            }
            return 0;
        case CS_WAIT_LOAD:
            if (c->nLoad > c->nLoadsSeen) {
                c->eState = CS_WAIT_CHAR;
                c->nTicks = 0;
            }
            return 0;
        case CS_WAIT_CHAR:
            if (c->nTicks >= 25) {
                const uint8_t aJoin[1] = {0x6b};
                ScnSend(c, aJoin, 1);
                c->eState = CS_WAIT_ENTER;
                c->nTicks = 0;
            }
            return 0;
        case CS_WAIT_ENTER:
            if (c->nEnter > c->nRound) {
                c->eState = CS_IN;
                c->nTicks = 0;
            }
            return 0;
        case CS_IN:
            if (c->nTicks >= 25) {
                /* gone without a word, and straight back: the time a client takes to ask the
                 * realm for the join again, a few ticks, long enough for the server to see the
                 * connection end and short of the engine's timeout of the seat */
                close(c->nSocket);
                c->nSocket = -1;
                c->nRound++;
                c->eState = c->nRound < gpScn->nRounds ? CS_WAIT : CS_DONE;
                c->nTicks = 0;
                c->nDelay = 8;
            }
            return 0;
        default:
            /* the last seat ends by the engine's own timeout */
            if (c->nLeave < gpScn->nRounds && ++nDoneTicks < 1500) {
                return 0;
            }
            CHECK_EQ(rd_game_close(gpScnServer, gaScnGames[0]), RD_OK);
            return 1;
    }
}

/* chat: the realm hears the players' lines, takes some (on_player_chat) and answers
 * (rd_player_message). */
static int gnChatHeard = 0;
static int gnChatTaken = 0;
static rd_result gnChatAnswer = RD_ERR_ENGINE;  /* rd_player_message from inside on_player_chat */
static rd_player_info gtChatPlayer;             /* the first line's speaker; its strings copied below */
static char gszChatName[RD_CHAR_NAME_MAX];
static char gszChatAccount[RD_ACCOUNT_NAME_MAX];
static char gszChatArea[RD_AREA_NAME_MAX];
static rd_result gnChatGame = RD_ERR_ENGINE;     /* rd_game_get from inside on_player_chat */
static rd_game_info gtChatGame;
static char gaszChatText[4][64];
static char gaszChatTo[4][RD_CHAR_NAME_MAX];

static int32_t RD_CALL ScnChat(void * pUser, const rd_player_info * p, const char * szText, const char * szTo) {
    (void)pUser;
    if (!ClientByName(p->char_name)) {
        return 0;
    }
    if (gnChatHeard == 0) {
        gtChatPlayer = *p;
        CopyName(gszChatName, sizeof(gszChatName), p->char_name);
        CopyName(gszChatAccount, sizeof(gszChatAccount), p->account_name);
        CopyName(gszChatArea, sizeof(gszChatArea), p->area_name);
        gnChatGame = rd_game_get(gpScnServer, p->game_id, &gtChatGame);
    }
    if (gnChatHeard < 4) {
        CopyName(gaszChatText[gnChatHeard], sizeof(gaszChatText[0]), szText);
        CopyName(gaszChatTo[gnChatHeard], sizeof(gaszChatTo[0]), szTo);
    }
    gnChatHeard++;
    if (strcmp(szTo, "rdvs") == 0 || strncmp(szText, "@rdvs", 5) == 0) {
        gnChatTaken++;
        gnChatAnswer = rd_player_message(gpScnServer, p->char_name, NULL, "the report is in");
        return 1;
    }
    return 0;
}

/* The 0x26 carrying szText in what the client was sent (raw stream: [0x26][type][language]
 * [subtype][unit id, 4][colour][name colour][name, NUL][text, NUL]): its type, -1 when none.
 * szFrom (16 bytes) gets its name, pnColour its colour. */
static int SawChat(const TestClient * c, const char * szText, char * szFrom, int * pnColour) {
    const size_t nText = strlen(szText) + 1;
    size_t j;
    for (j = 0; j + 11 < c->nIn; j++) {
        const uint8_t * p = c->aIn + j;
        const size_t nRoom = c->nIn - j - 10;
        const size_t nName = strnlen((const char *)p + 10, nRoom < 16 ? nRoom : 16);
        if (p[0] != 0x26 || nName == 16 || j + 10 + nName + 1 + nText > c->nIn) {
            continue;
        }
        if (memcmp(p + 10 + nName + 1, szText, nText) == 0) {
            if (szFrom) {
                memset(szFrom, 0, RD_CHAR_NAME_MAX);
                memcpy(szFrom, p + 10, nName);
            }
            if (pnColour) {
                *pnColour = p[8];
            }
            return p[1];
        }
    }
    return -1;
}

static int StreamHas(const TestClient * c, const char * sz) {
    const size_t n = strlen(sz);
    size_t j;
    for (j = 0; j + n <= c->nIn; j++) {
        if (memcmp(c->aIn + j, sz, n) == 0) {
            return 1;
        }
    }
    return 0;
}

/* A 0x15 chat line: [0x15][type 1][locale 0][text, NUL][whisper target, NUL][0] (the size rule
 * reads a third byte: docs/packets.md). */
static void SendChatLine(TestClient * c, const char * szText, const char * szTo) {
    uint8_t a[300];
    const size_t nText = strlen(szText) + 1, nTo = strlen(szTo) + 1;
    a[0] = 0x15;
    a[1] = 1;
    a[2] = 0;
    memcpy(a + 3, szText, nText);
    memcpy(a + 3 + nText, szTo, nTo);
    a[3 + nText + nTo] = 0;
    ScnSend(c, a, 3 + nText + nTo + 1);
}

/* One client in one game: it says three lines (one to the game, a whisper to "rdvs", an @rdvs
 * report), then the realm whispers to it; it leaves. */
static int32_t RD_CALL ChatTick(void * pUser) {
    TestClient * c = &gaClients[0];
    static time_t tStart = 0;
    static int nStage = 0;
    (void)pUser;
    if (ElapsedSeconds(&tStart) > 120) {
        fprintf(stderr, "FAIL [%s] stuck in state %d, stage %d\n", gpScn->szName, (int)c->eState, nStage);
        gnFailures++;
        return 1;
    }
    if (gnScnPhase == 0) {
        rd_game_params p;
        memset(&p, 0, sizeof(p));
        p.expansion = (gRealm.nCharStatus & RD_STATUS_EXPANSION) ? 1 : 0;
        p.hardcore = (gRealm.nCharStatus & RD_STATUS_HARDCORE) ? 1 : 0;
        p.ladder = (gRealm.nCharStatus & RD_STATUS_LADDER) ? 1 : 0;
        p.name = "chat";
        CHECK_EQ(rd_game_create(gpScnServer, &p, &gaScnGames[0]), RD_OK);
        c->nGameIndex = 0;
        gnScnPhase = 1;
        return 0;
    }
    if (c->eState != CS_IN && c->eState != CS_WAIT_LEAVE) {
        ScnStepClient(c, 0);
        if (c->eState == CS_IN) {
            c->nTicks = 0;
        }
        return 0;
    }
    c->nTicks++;
    if (c->nSocket >= 0 && !ScnRead(c)) {
        close(c->nSocket);
        c->nSocket = -1;
        if (c->eState != CS_WAIT_LEAVE) {  /* the leave closes it */
            fprintf(stderr, "FAIL [%s] dropped at stage %d\n", gpScn->szName, nStage);
            gnFailures++;
            return 1;
        }
    }
    if (c->eState == CS_WAIT_LEAVE) {
        if (c->nLeave < 1) {
            return 0;
        }
        CHECK_EQ(rd_game_close(gpScnServer, gaScnGames[0]), RD_OK);
        return 1;
    }
    if (nStage == 0 && c->nTicks >= 25) {
        /* what the client was sent from here on */
        c->nIn = 0;
        CHECK_EQ(rd_player_message(gpScnServer, c->szName, NULL, NULL), RD_ERR_INVALID_ARGUMENT);
        CHECK_EQ(rd_player_message(gpScnServer, "Nobody", NULL, "x"), RD_ERR_NOT_FOUND);
        CHECK_EQ(rd_player_message(gpScnServer, c->szName, "a name too long for one", "x"), RD_ERR_INVALID_ARGUMENT);
        SendChatLine(c, "hello all", "");
        SendChatLine(c, "a whisper for the team", "rdvs");
        SendChatLine(c, "@rdvs the report", "");
        nStage = 1;
        c->nTicks = 0;
    } else if (nStage == 1 && c->nTicks >= 25) {
        char szFrom[17];
        int nColour = -1;
        CHECK_EQ(gnChatHeard, 3);
        CHECK_EQ(gnChatTaken, 2);
        CHECK_EQ(gnChatAnswer, RD_OK);
        CHECK(strcmp(gszChatName, c->szName) == 0);
        CHECK(strcmp(gszChatAccount, c->szAccount) == 0);
        CHECK_EQ(gtChatPlayer.game_id, gaScnGames[0]);
        CHECK_EQ(gtChatPlayer.char_class, gRealm.nCharClass);
        CHECK(gtChatPlayer.char_level >= 1);
        CHECK_EQ(gtChatPlayer.act, 0);
        CHECK_EQ(gtChatPlayer.area, 1);  /* the Rogue Encampment */
        CHECK(strcmp(gszChatArea, "Rogue Encampment") == 0);
        CHECK(gtChatPlayer.x > 0 && gtChatPlayer.y > 0);
        CHECK_EQ(gnChatGame, RD_OK);
        CHECK_EQ(gtChatGame.game_id, gaScnGames[0]);
        /* the realm's guild, as every player in the game is told of it */
        CHECK(c->bSawJoin);
        CHECK(strcmp(c->szJoinTag, "RDVS") == 0);
        CHECK_EQ(c->nJoinFlags, 0x1234u);
        CHECK(strcmp(gaszChatText[0], "hello all") == 0 && strcmp(gaszChatTo[0], "") == 0);
        CHECK(strcmp(gaszChatText[1], "a whisper for the team") == 0 && strcmp(gaszChatTo[1], "rdvs") == 0);
        CHECK(strcmp(gaszChatText[2], "@rdvs the report") == 0 && strcmp(gaszChatTo[2], "") == 0);
        /* the line to the game came back as the game's chat; the taken ones never went out (no
         * line, no "rdvs is not in game"), and their answer came as a gold game message */
        CHECK_EQ(SawChat(c, "hello all", szFrom, NULL), 1);
        CHECK(strcmp(szFrom, c->szName) == 0);
        CHECK(!StreamHas(c, "the team"));
        CHECK(!StreamHas(c, "rdvs"));
        CHECK_EQ(SawChat(c, "the report is in", szFrom, &nColour), 4);
        CHECK_EQ(nColour, 4);
        CHECK(strcmp(szFrom, "") == 0);
        CHECK_EQ(rd_player_message(gpScnServer, c->szName, "rdvs", "seen, thanks"), RD_OK);
        nStage = 2;
        c->nTicks = 0;
    } else if (nStage == 2 && c->nTicks >= 25) {
        char szFrom[17];
        CHECK_EQ(SawChat(c, "seen, thanks", szFrom, NULL), 2);  /* a whisper */
        CHECK(strcmp(szFrom, "rdvs") == 0);
        printf("[%s] %d lines heard, %d taken and answered; area %u (%s) of act %u at %d,%d in %s; guild {%s} flags 0x%x\n",
            gpScn->szName, gnChatHeard, gnChatTaken, (unsigned)gtChatPlayer.area, gszChatArea, (unsigned)gtChatPlayer.act,
            (int)gtChatPlayer.x, (int)gtChatPlayer.y, gtChatGame.name,
            c->szJoinTag, c->nJoinFlags);
        {
            const uint8_t aLeave[1] = {0x69};
            ScnSend(c, aLeave, 1);
        }
        c->eState = CS_WAIT_LEAVE;
        nStage = 3;
    }
    return 0;
}

#if defined(RD_TEST_STATIC_LIBRARY)
/* The engine's halt (Fog::Src::ErrorManager::UnrecoverableInternalErrorHalt), reached by its C++
 * name in the static library: the test's way to make the engine halt. */
extern void _ZN3Fog3Src12ErrorManager30UnrecoverableInternalErrorHaltEPcPvi(char * szMessage, void * pAddress,
                                                                           int32_t nLine);
#endif

/* halt: the engine halts; on_halt hears it, and the process ends with the code the scenario
 * expects (kHaltExit) only when it did. */
enum { kHaltExit = 77, kHaltLine = 0x1234 };

static void RD_CALL ScnHalt(void * pUser, const char * szWhere, int32_t nLine, const char * szReport) {
    CHECK(pUser == &gpScn);
    CHECK_EQ(nLine, kHaltLine);
    CHECK(strncmp(szWhere, "redivivus_server_test+0x", 24) == 0);
    CHECK(strstr(szReport, "Unrecoverable internal error") != NULL);
    CHECK(strstr(szReport, "(line 4660)") != NULL);
    printf("[%s] on_halt: %s, line %d: %s\n", gpScn->szName, szWhere, (int)nLine, szReport);
    fflush(stdout);
    _exit(gnFailures ? 1 : kHaltExit);
}

static int32_t RD_CALL HaltTick(void * pUser) {
    (void)pUser;
#if defined(RD_TEST_STATIC_LIBRARY)
    _ZN3Fog3Src12ErrorManager30UnrecoverableInternalErrorHaltEPcPvi("", (void *)0x5ba, kHaltLine);
#endif
    fprintf(stderr, "FAIL [%s] the engine's halt came back\n", gpScn->szName);
    gnFailures++;
    return 1;
}

/* True when the 5-byte 0xB4 refusal with nReason is in what the client was sent (raw stream). */
static int SawRefusal(const TestClient * c, uint32_t nReason) {
    size_t i;
    for (i = 0; i + 5 <= c->nIn; i++) {
        if (c->aIn[i] == 0xb4 && c->aIn[i + 1] == (uint8_t)nReason && c->aIn[i + 2] == 0 && c->aIn[i + 3] == 0 &&
            c->aIn[i + 4] == 0) {
            return 1;
        }
    }
    return 0;
}

static int RunScenario(const Scenario * pScn) {
    rd_server_config tConfig;
    rd_realm_callbacks tRealm;
    rd_result nResult;
    int i, nEntered = 0;
    gpScn = pScn;
    gnScnClients = pScn->nClients;
    BuildHuffman();
    for (i = 0; i < SCN_MAX_CLIENTS; i++) {
        TestClient * c = &gaClients[i];
        memset(c, 0, sizeof(*c));
        /* Each client its own character: the tester's save, renamed. Two characters per account. */
        snprintf(c->szName, sizeof(c->szName), "Rdtest%c", 'a' + i);
        snprintf(c->szAccount, sizeof(c->szAccount), "account%d", i / 2);
        memcpy(c->aSave, gRealm.aSave, gRealm.nSaveSize);
        c->nSaveSize = gRealm.nSaveSize;
        memset(c->aSave + 0x14, 0, 16);
        memcpy(c->aSave + 0x14, c->szName, strlen(c->szName));
        FixChecksum(c->aSave, c->nSaveSize);
        c->nSocket = -1;
        ScnStartRound(c, i);
    }
    rd_server_config_init(&tConfig);
    tConfig.data_dir = getenv("RD_TEST_DATA_DIR");
    tConfig.log = QuietLog;
    tConfig.listen_port = pScn->nPort;
    tConfig.connections_per_ip = pScn->nPerIp;
    tConfig.raw_stream = pScn->bRaw;
    tConfig.save_interval_frames = pScn->nSaveFrames;
    tConfig.empty_game_idle_ms = pScn->nIdleMs;
    tConfig.listen_address = pScn->szListen;
    if (pScn->szExtraArchive) {
        tConfig.extra_archives = &pScn->szExtraArchive;
        tConfig.extra_archive_count = 1;
    }
    memset(&tRealm, 0, sizeof(tRealm));
    tRealm.validate_join = ScnValidate;
    tRealm.load_character = ScnLoad;
    tRealm.save_character = ScnSave;
    tRealm.character_unchanged = ScnUnchanged;
    tRealm.release_character = ScnRelease;
    tRealm.on_player_enter = ScnEnter;
    tRealm.on_player_leave = ScnLeave;
    tRealm.on_game_close = ScnGameClose;
    tRealm.on_tick = pScn->bRefuseProbe ? RefuseTick : pScn->nRejoin ? RejoinTick : pScn->bChat ? ChatTick
        : pScn->bHalt ? HaltTick : ScnTick;
    if (pScn->bHalt) {
        tConfig.on_halt = ScnHalt;
        tConfig.halt_user = &gpScn;
    }
    tRealm.on_join_refused = ScnRefused;
    if (pScn->bChat) {
        tRealm.on_player_chat = ScnChat;
    }
    if (pScn->nRejoin == 1) {
        tRealm.release_stale_seat = ScnReleaseStaleSeat;
        tConfig.keep_young_games = 1;  /* 30 rounds outlive 1500 frames: the game must stay */
    }
    CHECK_EQ(rd_server_create(&tConfig, &tRealm, &gpScnServer), RD_OK);
    nResult = rd_server_run(gpScnServer);
    if (pScn->bNoData) {
        /* the archive was asked for and is not there: no data, no game */
        CHECK_EQ(nResult, RD_ERR_DATA);
        CHECK(!gbSawExtraArchive);
        rd_server_destroy(gpScnServer);
        printf("[%s] a missing extra archive: rd_server_run returned %d\n", pScn->szName, (int)nResult);
        return gnFailures ? 1 : 0;
    } else {
        CHECK_EQ(nResult, RD_OK);
        CHECK(gbSawExtraArchive == (pScn->szExtraArchive != NULL));
    }
    rd_server_destroy(gpScnServer);
    CHECK_EQ(gnScnStrangers, 0);
    CHECK_EQ(gnScnGamesClosed, pScn->nGames + (pScn->nIdleMs ? 1 : 0));
    if (pScn->nIdleMs) {
        /* The game nobody joined closed after the config's idle time; the played one, after the
         * idle time set once its players had left. The engine checks every 40 ms or so. */
        const double fIdle = gfScnIdleClosed - gfScnIdleCreated;
        const double fPlayed = gfScnPlayedClosed - gfScnLastLeave;
        printf("[%s] the empty game closed after %.0f ms (empty_game_idle_ms %u), the played one %.0f ms after "
               "its last leave (set to %u)\n", pScn->szName, fIdle, (unsigned)pScn->nIdleMs, fPlayed,
            (unsigned)pScn->nIdleAfterMs);
        CHECK(fIdle >= pScn->nIdleMs && fIdle < pScn->nIdleMs + 2000);
        CHECK(fPlayed >= pScn->nIdleAfterMs && fPlayed < pScn->nIdleAfterMs + 2000);
    }
    if (pScn->bChat) {
        CHECK_EQ(gaClients[0].nEnter, 1);
        CHECK_EQ(gaClients[0].nLeave, 1);
        CHECK_EQ(gnChatHeard, 3);
        return gnFailures ? 1 : 0;
    }
    if (pScn->nRejoin) {
        const TestClient * c = &gaClients[0];
        printf("[%s] %d drops and logons again at once: %d entered, %d refused and tried again, %d leaves, "
               "release_stale_seat asked %d times\n", pScn->szName, pScn->nRounds, c->nEnter, gnRejoinRefusedRounds,
            c->nLeave, gnRejoinAsked);
        CHECK_EQ(c->eState, CS_DONE);
        CHECK_EQ(c->nEnter, pScn->nRounds);
        CHECK_EQ(c->nLeave, pScn->nRounds);
        CHECK_EQ(gnRefusals, gnRejoinRefusedRounds);
        if (pScn->nRejoin == 1) {
            /* every seat left behind was ended for the next logon, none refused */
            CHECK_EQ(gnRefusals, 0);
            CHECK(gnRejoinAsked >= 1);
        } else {
            /* the engine as it shipped: logons right after a drop are refused */
            CHECK(gnRefusals >= 1);
            CHECK_EQ(gnRejoinAsked, 0);
            CHECK(gnRefusals < 1 || gaRefusals[0].nReason == RD_JOIN_REFUSED_NAME_IN_USE);
        }
        return gnFailures ? 1 : 0;
    }
    if (pScn->bRefuseProbe) {
        const TestClient * c = &gaClients[1];
        CHECK_EQ(gnRefusals, 2);
        CHECK_EQ(gaRefusals[0].nReason, RD_JOIN_REFUSED_NO_GAME);
        CHECK_EQ(gaRefusals[0].nGame, gaScnGames[2]);
        CHECK(strcmp(gaRefusals[0].szName, gaClients[0].szName) == 0);
        CHECK(strcmp(gaRefusals[0].szAccount, "") == 0);
        CHECK_EQ(gaClients[0].nValidate, 0);
        CHECK(SawRefusal(&gaClients[0], 6));
        CHECK_EQ(gaRefusals[1].nReason, RD_JOIN_REFUSED_EXPANSION_CHARACTER);
        CHECK_EQ(gaRefusals[1].nGame, gaScnGames[1]);
        CHECK(strcmp(gaRefusals[1].szName, c->szName) == 0);
        CHECK(strcmp(gaRefusals[1].szAccount, c->szAccount) == 0);
        CHECK_EQ(c->nValidate, 1);
        CHECK_EQ(c->nEnter, 0);
        /* the client was told, as the engine tells it */
        CHECK(SawRefusal(c, RD_JOIN_REFUSED_EXPANSION_CHARACTER));
        printf("[%s] after the 0xB4: %d leave, %d release, %d save, %d unchanged\n", pScn->szName, c->nLeave,
            gnScnReleases, c->nSave, c->nUnchanged);
        return gnFailures ? 1 : 0;
    }
    /* No join of the other scenarios is refused (the limit's second connection is closed before
     * its logon is read). */
    if (!pScn->bOneOver) {
        CHECK_EQ(gnRefusals, 0);
    }
    if (pScn->bOneOver) {
        /* The game took as many players as it holds, then refused one more before the realm
         * was asked about it: no validate, no load, no release (ScnRelease fails the run). */
        const TestClient * pLast = gnScnClients ? &gaClients[gnScnClients - 1] : NULL;
        CHECK(gnScnClients >= 2);
        CHECK(gbScnFullSeen);
        for (i = 0; i + 1 < gnScnClients; i++) {
            const TestClient * c = &gaClients[i];
            CHECK_EQ(c->eState, CS_DONE);
            CHECK_EQ(c->bDropped, 0);
            CHECK_EQ(c->nEnter, 1);
            CHECK_EQ(c->nLeave, 1);
            nEntered += c->nEnter;
        }
        if (pLast) {
            CHECK_EQ(pLast->eState, CS_REFUSED);
            CHECK_EQ(pLast->bDropped, 1);  /* the server closed it */
            CHECK_EQ(pLast->nValidate, 0);
            CHECK_EQ(pLast->nLoad, 0);
            CHECK_EQ(pLast->nEnter, 0);
        }
        /* reported as a refusal of the game logon: the game is full */
        CHECK_EQ(gnRefusals, 1);
        if (gnRefusals == 1 && pLast) {
            CHECK_EQ(gaRefusals[0].nReason, RD_JOIN_REFUSED_GAME_FULL);
            CHECK_EQ(gaRefusals[0].nGame, gaScnGames[0]);
            CHECK(strcmp(gaRefusals[0].szName, pLast->szName) == 0);
            CHECK(strcmp(gaRefusals[0].szAccount, "") == 0);
        }
        printf("[%s] a game of %d players: %d entered, the next one was refused%s\n", pScn->szName,
            gnScnClients - 1, nEntered, pLast && pLast->bDropped ? " and disconnected" : "");
    } else if (pScn->bLimitProbe) {
        /* The second connection from the address was closed before its logon was asked about. */
        CHECK_EQ(gaClients[1].eState, CS_REFUSED);
        CHECK_EQ(gaClients[1].nValidate, 0);
        CHECK_EQ(gaClients[0].nEnter, 1);
        printf("[%s] the second connection from one address was refused; the first %s\n", pScn->szName,
            gaClients[0].bDropped ? "was dropped with it" : "stayed");
    } else {
        for (i = 0; i < pScn->nClients; i++) {
            const TestClient * c = &gaClients[i];
            CHECK_EQ(c->eState, CS_DONE);
            CHECK_EQ(c->bDropped, 0);
            CHECK_EQ(c->nValidate, pScn->nRounds);
            CHECK_EQ(c->nEnter, pScn->nRounds);
            CHECK_EQ(c->nLeave, pScn->nRounds);
            /* Every leave saves the character or reports it unchanged. */
            CHECK(c->nSave + c->nUnchanged >= pScn->nRounds);
            if (pScn->nSeed && pScn->bRaw) {
                CHECK(c->bSawSeed);  /* its games' act 1 was made from the chosen seed */
            }
            if (pScn->nSaveFrames) {
                /* A short save interval saves (or checks) every player while it plays: one save
                 * every interval of the frames the server ran meanwhile, one more or less for the
                 * edges, and one more for each other player's leave. The frames are the server's
                 * count, not the clock's: a machine too slow for 25 frames a second runs fewer of
                 * them in a second, and the interval is in frames. */
                const int nIntervals = (int)(c->nFramesPlayed / pScn->nSaveFrames);
                printf("[%s] %s: %d saves in %llu frames of play (%.1f s), an interval of %u frames\n", pScn->szName,
                    c->szName, c->nMidGameSaves, (unsigned long long)c->nFramesPlayed, c->fPlayedMs / 1000.0,
                    (unsigned)pScn->nSaveFrames);
                if (nIntervals < 3 || c->nMidGameSaves < nIntervals - 1 ||
                    c->nMidGameSaves > nIntervals + 1 + c->nPeerSaves) {
                    fprintf(stderr, "FAIL [%s] %s: %d saves while playing, expected %d to %d (3 intervals or more)\n",
                        pScn->szName, c->szName, c->nMidGameSaves, nIntervals - 1, nIntervals + 1 + c->nPeerSaves);
                    gnFailures++;
                }
            } else {
                /* The engine's interval, 8192 frames, never comes in a test this short: what it
                 * was saved while it played, other players' leaves saved (one each at most: a
                 * leave whose own save finds its character unchanged saves nobody else). */
                if (c->nMidGameSaves > c->nPeerSaves) {
                    fprintf(stderr, "FAIL [%s] %s: %d saves while playing, %d leaves of others in its game\n",
                        pScn->szName, c->szName, c->nMidGameSaves, c->nPeerSaves);
                    gnFailures++;
                }
            }
            nEntered += c->nEnter;
        }
        printf("[%s] %d games, %d clients: %d of %d joins entered (port %u, %s stream); the first client saved %d "
               "times in %.1f s of play\n", pScn->szName, pScn->nGames, pScn->nClients, nEntered,
            pScn->nClients * pScn->nRounds, (unsigned)(pScn->nPort ? pScn->nPort : 4000), pScn->bRaw ? "raw" : "compressed",
            gaClients[0].nMidGameSaves, gaClients[0].fPlayedMs / 1000.0);
        for (i = 0; i < pScn->nClients; i++) {
            if (ScnIsV6Client(i)) {
                printf("[%s] %s came over IPv6 (::1) and entered %d time(s)\n", pScn->szName, gaClients[i].szName,
                    gaClients[i].nEnter);
            }
        }
    }
    return gnFailures ? 1 : 0;
}

/* A scenario running in a child process. */
typedef struct ScenarioChild {
    const Scenario * pScn;
    pid_t nPid;         /* 0: not started (another scenario was asked for) */
    char szOutput[256]; /* where its output goes while others run beside it; empty: to ours */
} ScenarioChild;

/* Starts a scenario in a child process. bBeside: other scenarios run while it does, so its
 * output is kept in a file and printed whole when it is waited for. */
static void StartScenarioChild(ScenarioChild * pChild, const Scenario * pScn, int bBeside) {
    const char * szOnly = getenv("RD_TEST_SCENARIO");  /* run one scenario by name */
    int nOutput = -1;
    memset(pChild, 0, sizeof(*pChild));
    pChild->pScn = pScn;
    if (szOnly && *szOnly && strcmp(szOnly, pScn->szName) != 0) {
        return;
    }
    if (bBeside) {
        const char * szTmp = getenv("TMPDIR");
        snprintf(pChild->szOutput, sizeof(pChild->szOutput), "%s/rd-server-test-XXXXXX", szTmp && *szTmp ? szTmp : "/tmp");
        nOutput = mkstemp(pChild->szOutput);
        if (nOutput < 0) {
            pChild->szOutput[0] = 0;  /* its lines come between the others' then */
        }
    }
    fflush(stdout);
    fflush(stderr);
    pChild->nPid = fork();
    if (pChild->nPid < 0) {
        fprintf(stderr, "FAIL [%s] fork: %s\n", pScn->szName, strerror(errno));
        gnFailures++;
        pChild->nPid = 0;
    } else if (pChild->nPid == 0) {
        if (nOutput >= 0) {
            dup2(nOutput, STDOUT_FILENO);
            dup2(nOutput, STDERR_FILENO);
        }
        gnFailures = 0;  /* the parent's are counted there */
        alarm(300);
        exit(RunScenario(pScn));
    }
    if (nOutput >= 0) {
        close(nOutput);
    }
}

/* Waits for a started scenario; its failures are counted here. */
static void FinishScenarioChild(ScenarioChild * pChild) {
    const Scenario * pScn = pChild->pScn;
    int nStatus = 0;
    int bWaited;
    if (!pChild->nPid) {
        return;
    }
    bWaited = waitpid(pChild->nPid, &nStatus, 0) == pChild->nPid;
    if (pChild->szOutput[0]) {
        FILE * f = fopen(pChild->szOutput, "rb");
        char aLine[1024];
        fflush(stderr);
        while (f && fgets(aLine, sizeof(aLine), f)) {
            fputs(aLine, stdout);
        }
        if (f) {
            fclose(f);
        }
        fflush(stdout);
        unlink(pChild->szOutput);
    }
    if (!bWaited) {
        fprintf(stderr, "FAIL [%s] waitpid: %s\n", pScn->szName, strerror(errno));
        gnFailures++;
    } else if (WIFSIGNALED(nStatus)) {
        fprintf(stderr, "FAIL [%s] the server process died of signal %d\n", pScn->szName, WTERMSIG(nStatus));
        gnFailures++;
    } else if (pScn->bHalt && WIFEXITED(nStatus) && WEXITSTATUS(nStatus) == kHaltExit) {
        printf("PASS [%s]\n", pScn->szName);
    } else if (pScn->bHalt || !WIFEXITED(nStatus) || WEXITSTATUS(nStatus) != 0) {
        fprintf(stderr, "FAIL [%s] the scenario failed (exit %d)\n", pScn->szName, WEXITSTATUS(nStatus));
        gnFailures++;
    } else {
        printf("PASS [%s]\n", pScn->szName);
    }
}

/* Runs a scenario in a child process, alone on its port. */
static void RunScenarioChild(const Scenario * pScn) {
    ScenarioChild tChild;
    StartScenarioChild(&tChild, pScn, 0);
    FinishScenarioChild(&tChild);
}

static void RunScenarios(void) {
    static const Scenario kLimit = {"limit", 1, 2, 1, 0, 0, 0, 1};
    static const Scenario kTwo = {"two", 2, 4, 2, 0, -1, 0, 0};
    static const Scenario kSeven = {"seven", 7, 14, 2, 4123, -1, 1, 0, .nSeed = 0x5eed1234u};
    /* tuned: the config's settings past the first release, each one checked by what it changes */
    static const Scenario kTuned = {"tuned", 1, 2, 1, 0, -1, 0, 0, 25, 150, 4000, 1000, 0, "::", 0, 0, "d2char.mpq"};
    /* The two long ones, a client each and nearly all of it waiting, run on ports of their own
     * beside the rest, which run one after another. */
    static const Scenario kRejoin = {"rejoin", 1, 1, 30, 4001, -1, 1, 0, .nRejoin = 1};
    static const Scenario kRejoinRetail = {"rejoin-retail", 1, 1, 10, 4002, -1, 1, 0, .nRejoin = 2};
    ScenarioChild tRejoin;
    ScenarioChild tRejoinRetail;
    StartScenarioChild(&tRejoin, &kRejoin, 1);
    StartScenarioChild(&tRejoinRetail, &kRejoinRetail, 1);
    RunScenarioChild(&kLimit);
    RunScenarioChild(&kTwo);
    RunScenarioChild(&kSeven);
    RunScenarioChild(&kTuned);
    {
        static const Scenario kRefuse = {"refuse", 2, 2, 1, 0, -1, 1, 0, 0, 0, 0, 0, 1};
        RunScenarioChild(&kRefuse);
    }
    {
        /* full: the engine's limit of clients, then one more; chosen: a game made for three */
        static const Scenario kFull = {"full", 1, 0, 1, 0, -1, 0, 0, 0, 0, 0, 0, 0, NULL, 0, 1};
        static const Scenario kChosen = {"chosen", 1, 4, 1, 0, -1, 0, 0, 0, 0, 0, 0, 0, NULL, 3, 1};
        RunScenarioChild(&kFull);
        RunScenarioChild(&kChosen);
        static const Scenario kNoArchive = {"noarchive", 0, 0, 1, 0, -1, 0, 0, 0, 0, 0, 0, 0, NULL, 0, 0,
            "rd-no-such-archive.mpq", 1};
        RunScenarioChild(&kNoArchive);
    }
    {
        /* chat: the realm hears and answers the players (a raw stream, read for its 0x26s) */
        static const Scenario kChat = {"chat", 1, 1, 1, 0, -1, 1, 0, .bChat = 1};
        RunScenarioChild(&kChat);
    }
#if defined(RD_TEST_STATIC_LIBRARY)
    {
        /* halt: the engine halts while it runs, and the host hears it first */
        static const Scenario kHalt = {"halt", 0, 0, 1, 0, -1, 0, 0, .bHalt = 1};
        RunScenarioChild(&kHalt);
    }
#endif
    FinishScenarioChild(&tRejoin);
    FinishScenarioChild(&tRejoinRetail);
}
#endif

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

#if !defined(_WIN32)
    /* The servers listen on fixed ports (4000 to 4002, 4123) and the clients go by fixed names, so two
     * runs on one machine would join each other's servers. One run at a time; the lock goes
     * with the process. */
    {
        const int nLock = open("/tmp/redivivus_server_test.lock", O_RDWR | O_CREAT, 0666);
        if (nLock >= 0 && flock(nLock, LOCK_EX | LOCK_NB) != 0) {
            printf("waiting for another redivivus_server_test on this machine\n");
            fflush(stdout);
            flock(nLock, LOCK_EX);
        }
    }
#endif

    memset(&gRealm, 0, sizeof(gRealm));
    if (szSave && *szSave) {
        if (!ReadSave(szSave)) {
            fprintf(stderr, "FAIL: %s is not a .d2s\n", szSave);
            return 1;
        }
    } else {
        MakeNewCharacter();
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
    CHECK_EQ(rd_server_config_size(), sizeof(tConfig));
    CHECK(rd_server_config_size() >= RD_SERVER_CONFIG_SIZE_V2);
    rd_server_config_init(&tConfig);
    tConfig.struct_size = (uint32_t)RD_SERVER_CONFIG_SIZE_V1 - 1;
    CHECK_EQ(rd_server_create(&tConfig, NULL, &pServer), RD_ERR_VERSION);
    rd_server_config_init(&tConfig);
    tConfig.listen_port = 4000;
    tConfig.listen_address = "127.0.0.1";
    CHECK_EQ(rd_server_create(&tConfig, NULL, &pServer), RD_ERR_UNSUPPORTED);
    tConfig.listen_address = "::1";
    CHECK_EQ(rd_server_create(&tConfig, NULL, &pServer), RD_ERR_UNSUPPORTED);
    rd_server_config_init(&tConfig);
    CHECK_EQ(tConfig.pandemonium_event, 0);
    tConfig.raw_stream = 2;
    CHECK_EQ(rd_server_create(&tConfig, NULL, &pServer), RD_ERR_INVALID_ARGUMENT);
    rd_server_config_init(&tConfig);
    CHECK_EQ(tConfig.realm_size, sizeof(rd_realm_callbacks));
    tConfig.realm_size = (uint32_t)RD_REALM_CALLBACKS_SIZE_V1 - 1;
    CHECK_EQ(rd_server_create(&tConfig, NULL, &pServer), RD_ERR_INVALID_ARGUMENT);
    rd_server_config_init(&tConfig);
    tConfig.pandemonium_event = 2;
    CHECK_EQ(rd_server_create(&tConfig, NULL, &pServer), RD_ERR_INVALID_ARGUMENT);
    CHECK_EQ(rd_server_create(NULL, NULL, &pServer), RD_ERR_INVALID_ARGUMENT);
    CHECK(pServer == NULL);
    rd_server_config_init(&tConfig);
    tConfig.extra_archive_count = 1;
    CHECK_EQ(rd_server_create(&tConfig, NULL, &pServer), RD_ERR_INVALID_ARGUMENT);
    {
        static const char * kMany[RD_MAX_EXTRA_ARCHIVES + 1];
        int i;
        for (i = 0; i <= RD_MAX_EXTRA_ARCHIVES; i++) {
            kMany[i] = "extra.mpq";
        }
        tConfig.extra_archives = kMany;
        tConfig.extra_archive_count = RD_MAX_EXTRA_ARCHIVES + 1;
        CHECK_EQ(rd_server_create(&tConfig, NULL, &pServer), RD_ERR_INVALID_ARGUMENT);
        kMany[0] = "";
        tConfig.extra_archive_count = 1;
        CHECK_EQ(rd_server_create(&tConfig, NULL, &pServer), RD_ERR_INVALID_ARGUMENT);
    }
    CHECK(pServer == NULL);

#if defined(RD_TEST_CLIENT)
    /* Several games and clients, each scenario a server process of its own, before this
     * process creates its server. */
    if (gRealm.nSaveSize && ((szData && *szData) || getenv("D2_MPQ_DIR"))) {
        RunScenarios();
    }
#endif

    /* This run is a host built against the first release of the header: its config ends at
     * log_user, and what lies past that is not read (here: values that would change it). */
    rd_server_config_init(&tConfig);
    tConfig.struct_size = (uint32_t)RD_SERVER_CONFIG_SIZE_V1;
    tConfig.connections_per_ip = 5;
    tConfig.raw_stream = 7;
    tConfig.pandemonium_event = 7;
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
    CHECK_EQ(rd_game_create_ex(pServer, &tParams, (uint32_t)sizeof(tParams), &nGame), RD_ERR_WRONG_THREAD);
    CHECK_EQ(rd_game_create_ex(pServer, &tParams, (uint32_t)RD_GAME_PARAMS_SIZE_V1 - 1, &nGame), RD_ERR_INVALID_ARGUMENT);
    CHECK_EQ(rd_game_list(pServer, NULL, 0), 0);
    CHECK_EQ(rd_player_kick(pServer, "Nobody"), RD_ERR_WRONG_THREAD);
    CHECK_EQ(rd_player_message(pServer, "Nobody", NULL, "x"), RD_ERR_WRONG_THREAD);
    CHECK_EQ(rd_server_set_empty_game_idle(pServer, 1000), RD_ERR_WRONG_THREAD);
    {
        rd_server_stats tStats;
        memset(&tStats, 0, sizeof(tStats));
        tStats.struct_size = sizeof(tStats);
        CHECK_EQ(rd_server_get_stats(pServer, &tStats), RD_ERR_WRONG_THREAD);
    }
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
