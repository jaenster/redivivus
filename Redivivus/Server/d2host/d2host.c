/*
 * Redivivus' own code, not recovered from any Blizzard binary.
 *
 * d2host: the dedicated server as a program. A thin host on the server library
 * (redivivus/server.h) with no realm: it logs every realm question and answers none, so no
 * join token is valid and no client gets into a game. A host that serves players (a realm
 * such as d2-dedicated-server) links the library the same way and fills in the callbacks.
 *
 * What it adds to the library is what a console program needs: the command line handed to
 * the engine as it is, Ctrl-C and the stop signals, and -exitafter <seconds>.
 *
 * Written in C on purpose: it uses nothing but the public header.
 */
#if defined(_WIN32)
#include <windows.h>
#else
#include <signal.h>
#include <string.h>
#include <sys/time.h>
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "redivivus/server.h"

static rd_server * gpServer = NULL;
static double gdExitAt = 0.0; /* seconds on the monotonic-enough clock below, 0: never */

static double NowSeconds(void) {
#if defined(_WIN32)
    return (double)GetTickCount() / 1000.0;
#else
    struct timeval tv;
    gettimeofday(&tv, NULL);
    return (double)tv.tv_sec + (double)tv.tv_usec / 1e6;
#endif
}

/* One timestamped line per message on stdout, flushed at once so a supervisor or a pipe
 * sees it as it happens. */
static void HostLogLine(const char * szMessage) {
    char szTime[32];
    const time_t tNow = time(NULL);
    const struct tm * pNow = localtime(&tNow);
    if (!pNow || !strftime(szTime, sizeof(szTime), "%Y-%m-%d %H:%M:%S", pNow)) {
        szTime[0] = '\0';
    }
    printf("%s d2host: %s\n", szTime, szMessage);
    fflush(stdout);
}

static void RD_CALL OnLog(void * pUser, int32_t nLevel, const char * szMessage) {
    (void)pUser;
    (void)nLevel;
    HostLogLine(szMessage);
}

/* The realm d2host does not have. validate_join refuses (the library logs the refusal);
 * the rest would only be reached after an admitted join. */
static int32_t RD_CALL NoRealmValidateJoin(void * pUser, const rd_join_request * pRequest, rd_join_grant * pGrant) {
    char szLine[128];
    (void)pUser;
    (void)pGrant;
    snprintf(szLine, sizeof(szLine), "realm: join token of %s refused, no realm issued it",
        pRequest->char_name ? pRequest->char_name : "?");
    HostLogLine(szLine);
    return 0;
}

static int32_t RD_CALL OnTick(void * pUser) {
    (void)pUser;
    if (gdExitAt > 0.0 && NowSeconds() >= gdExitAt) {
        HostLogLine("-exitafter reached");
        return 1;
    }
    return 0;
}

#if defined(_WIN32)
/* Ctrl-C, Ctrl-Break, closing the console, logoff and shutdown all ask the server to finish
 * its pass and leave. */
static BOOL WINAPI ConsoleCtrlHandler(DWORD dwCtrlType) {
    switch (dwCtrlType) {
        case CTRL_C_EVENT:
        case CTRL_BREAK_EVENT:
        case CTRL_CLOSE_EVENT:
        case CTRL_LOGOFF_EVENT:
        case CTRL_SHUTDOWN_EVENT:
            rd_server_request_stop(gpServer);
            return TRUE;
        default:
            return FALSE;
    }
}

/* The raw command line minus the program name, as WinMain's lpCmdLine would be. */
static const char * RawCommandLine(void) {
    const char * szCmdLine = GetCommandLineA();
    if (*szCmdLine == '"') {
        szCmdLine = strchr(szCmdLine + 1, '"');
        return szCmdLine ? szCmdLine + 1 : "";
    }
    while (*szCmdLine && *szCmdLine != ' ' && *szCmdLine != '\t') {
        szCmdLine++;
    }
    return szCmdLine;
}
#else
/* SIGINT, SIGTERM and SIGHUP ask the same, as the console's events do on Windows. */
static void OnStopSignal(int nSignal) {
    (void)nSignal;
    rd_server_request_stop(gpServer);
}

static void SetStopSignals(int bOn) {
    static const int kSignals[] = {SIGINT, SIGTERM, SIGHUP};
    struct sigaction tAction;
    size_t i;
    memset(&tAction, 0, sizeof(tAction));
    tAction.sa_handler = bOn ? &OnStopSignal : SIG_DFL;
    sigemptyset(&tAction.sa_mask);
    for (i = 0; i < sizeof(kSignals) / sizeof(kSignals[0]); i++) {
        sigaction(kSignals[i], &tAction, NULL);
    }
}
#endif

int main(int argc, char ** argv) {
    rd_server_config tConfig;
    rd_realm_callbacks tRealm;
    rd_result nResult;
    char * szArgs;
    size_t nArgsSize = 1;
    const char * pExit;
    int i;

#if defined(_WIN32)
    const char * szRaw = RawCommandLine();
    (void)argc;
    (void)argv;
    nArgsSize += strlen(szRaw);
    szArgs = (char *)malloc(nArgsSize);
    if (!szArgs) {
        return 1;
    }
    memcpy(szArgs, szRaw, nArgsSize);
#else
    for (i = 1; i < argc; i++) {
        nArgsSize += strlen(argv[i]) + 1;
    }
    szArgs = (char *)malloc(nArgsSize);
    if (!szArgs) {
        return 1;
    }
    szArgs[0] = '\0';
    for (i = 1; i < argc; i++) {
        strcat(szArgs, " ");
        strcat(szArgs, argv[i]);
    }
#endif
    (void)i;

    {
        char szLine[1100];
        snprintf(szLine, sizeof(szLine), "Redivivus dedicated server, command line:%s -server", szArgs);
        HostLogLine(szLine);
    }

    /* -exitafter <seconds>: stop on a timer (the tests use it). */
    pExit = strstr(szArgs, "-exitafter");
    if (pExit) {
        const long nSeconds = strtol(pExit + strlen("-exitafter"), NULL, 10);
        if (nSeconds > 0) {
            gdExitAt = NowSeconds() + (double)nSeconds;
        }
    }

    rd_server_config_init(&tConfig);
    tConfig.engine_args = szArgs;
    tConfig.log = &OnLog;
    memset(&tRealm, 0, sizeof(tRealm));
    tRealm.validate_join = &NoRealmValidateJoin;
    tRealm.on_tick = &OnTick;

    nResult = rd_server_create(&tConfig, &tRealm, &gpServer);
    if (nResult != RD_OK) {
        fprintf(stderr, "d2host: %s\n", rd_result_string(nResult));
        free(szArgs);
        return 1;
    }
#if defined(_WIN32)
    SetConsoleCtrlHandler(&ConsoleCtrlHandler, TRUE);
#else
    SetStopSignals(1);
#endif
    nResult = rd_server_run(gpServer);
#if defined(_WIN32)
    SetConsoleCtrlHandler(&ConsoleCtrlHandler, FALSE);
#else
    SetStopSignals(0);
#endif
    rd_server_destroy(gpServer);
    free(szArgs);
    if (nResult != RD_OK) {
        char szLine[128];
        snprintf(szLine, sizeof(szLine), "stopped: %s", rd_result_string(nResult));
        HostLogLine(szLine);
        return 1;
    }
    HostLogLine("stopped");
    return 0;
}
