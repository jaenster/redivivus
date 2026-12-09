#include "mounpaq.h"

extern bool sgQuiet;












struct TExit {
    TExit         *pNext;
    void         (*fnExit)(int);
    unsigned char  bEnabled;
};

static TExit *sgpExits;




void app_exit(int nExitVal) {


    while (sgpExits) {

        TExit *pExit = sgpExits;
        sgpExits = sgpExits->pNext;
        if (pExit->bEnabled)
            pExit->fnExit(nExitVal);
        SMemFree(pExit, __FILE__, __LINE__, 0);
    }


    exit(nExitVal);
}




void app_on_exit(void (*fnExit)(int)) {
    TExit *pExit;

    ASSERT(fnExit);


    for (pExit = sgpExits; pExit; pExit = pExit->pNext) {
        if (pExit->fnExit != fnExit) continue;


        pExit->bEnabled = 1;
        return;
    }


    pExit = (TExit *)SMemAlloc(sizeof(TExit), __FILE__, __LINE__, 0);
    pExit->pNext = sgpExits;
    pExit->bEnabled = 1;
    pExit->fnExit = fnExit;
    sgpExits = pExit;
}




void app_remove_exit(void (*fnExit)(int)) {
    TExit *pExit;

    ASSERT(fnExit);







    for (pExit = sgpExits; pExit; pExit = pExit->pNext) {
        if (pExit->fnExit != fnExit) continue;


        pExit->bEnabled = 0;
        return;
    }
}




void app_message(const char *pszFmt, const va_list varargs) {
    ASSERT(pszFmt && varargs);
    if (sgQuiet)
        return;
    fprintf(stderr, "\n\nFATAL ERROR: ");
    vfprintf(stderr, pszFmt, varargs);
    fprintf(stderr, "\n\n");
}




void app_fatal(const char *pszFmt, ...) {

    if (pszFmt) {
        va_list varargs;
        va_start(varargs, pszFmt);
        app_message(pszFmt, varargs);
        va_end(varargs);
    }

    app_exit(1);
}




void app_fail(const char *pszFile, int nLine) {
    app_fatal("assertion failed %s: %d", pszFile, nLine);
}




static void exit_handler(void) {




    if (sgpExits) app_fatal(NULL);
}




static void abrt_handler(int sig) {
    signal(sig, SIG_IGN);
    app_fatal("abnormal termination");
}
static void fpe_handler(int sig) {
    signal(sig, SIG_IGN);
    app_fatal("math error");
}
static void ill_handler(int sig) {
    signal(sig, SIG_IGN);
    app_fatal("illegal instruction");
}
static void segv_handler(int sig) {
    signal(sig, SIG_IGN);
    app_fatal("illegal storage access");
}
static void int_handler(int sig) {
    signal(sig, SIG_IGN);
    app_fatal("user aborted program");
}






void app_init(void) {




    if (signal(SIGABRT, abrt_handler) == SIG_ERR || signal(SIGFPE, fpe_handler) == SIG_ERR || signal(SIGILL, ill_handler) == SIG_ERR || signal(SIGSEGV, segv_handler) == SIG_ERR || signal(SIGINT, int_handler) == SIG_ERR || signal(SIGTERM, int_handler) == SIG_ERR)

        app_fatal("signal() failed");

    if (atexit(exit_handler))
        app_fatal("atexit() failed");
}
