// TelnetD: the log file (telnetd.log), one time-stamped line per call. The unit and its name
// are inferred: no __FILE__ survives for it. It starts with its own dynamic initialiser
// (6feb4cb0), so it is a unit of its own after TND_IO.CPP; whether Session.cpp's functions are
// part of it is not attested.
//
// Reconstructed from the LoD 1.07 beta TelnetD.dll (2001-04-14, debug build); not part of the
// 1.14d byte match and not linked into Game.exe.

#include "Source/TelnetD/TND_IO.h"

namespace TelnetD {

// Constructed and destroyed, never entered: TND_LogPrintf writes without it.
static CCritSect s_LogCrit;                                           // 1.07 beta TelnetD: 6fec9bf0
static FILE * g_TelnetLogFile = nullptr;                              // 1.07 beta TelnetD: 6fec9c08

// The critical section's constructor and destructor (6feb4cb0-6feb4d80).
static struct LogCritInit {
    LogCritInit() { InitializeCriticalSection(&s_LogCrit.m_critsect); }
    ~LogCritInit() { DeleteCriticalSection(&s_LogCrit.m_critsect); }
} s_LogCritInit;

// Removes every CR and LF in place.
// 1.07 beta TelnetD: 6feb4dc0
char * __fastcall TND_LogStripNewlines(char * pszText) {
    int nOut = 0;
    for (int nIn = 0; pszText[nIn]; ++nIn) {
        if (pszText[nIn] != '\r' && pszText[nIn] != '\n') {
            if (nIn != nOut) {
                pszText[nOut] = pszText[nIn];
            }
            ++nOut;
        }
    }
    pszText[nOut] = '\0';
    return pszText;
}

// Opens the log for appending, once.
// 1.07 beta TelnetD: 6feb4e80
BOOL __fastcall TND_LogOpen(char * pszPath) {
    if (!g_TelnetLogFile) {
        g_TelnetLogFile = fopen(pszPath, "ab");
    }
    return g_TelnetLogFile != nullptr;
}

// Writes "<ctime without its newline> <text>" and CR LF, the text cut to 1023 characters and
// its own CRs and LFs removed.
// 1.07 beta TelnetD: 6feb4f10
void __cdecl TND_LogPrintf(const char * pszFormat, ...) {
    char szTime[26];
    time_t tNow;
    char szText[0x400];
    if (!g_TelnetLogFile) {
        return;
    }
    va_list args;
    va_start(args, pszFormat);
    _vsnprintf(szText, sizeof(szText), pszFormat, args);
    szText[sizeof(szText) - 1] = '\0';
    va_end(args);
    tNow = time(nullptr);
    lstrcpynA(szTime, ctime(&tNow), sizeof(szTime));
    TND_LogStripNewlines(szTime);
    TND_LogStripNewlines(szText);
    fprintf(g_TelnetLogFile, "%s %s\r\n", szTime, szText);
    fflush(g_TelnetLogFile);
}

// 1.07 beta TelnetD: 6feb5080
void __cdecl TND_LogClose() {
    if (g_TelnetLogFile) {
        fclose(g_TelnetLogFile);
        g_TelnetLogFile = nullptr;
    }
}

} // namespace TelnetD
