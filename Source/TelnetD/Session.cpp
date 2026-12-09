// TelnetD: the console's event procedure, the telnet session. The unit and its name are
// inferred (see Log.cpp); the procedure's own name is attested by its log line.
//
// The session is line based and has no telnet option negotiation and no prompts: the first
// line is the user name, the second the password, checked with LogonUserA against the server
// machine's Windows accounts. A failed logon closes the connection. After that every line goes
// to the host's command handler, after a CR LF. Characters are echoed only once logged on.
//
// Reconstructed from the LoD 1.07 beta TelnetD.dll (2001-04-14, debug build); not part of the
// 1.14d byte match and not linked into Game.exe.

#include "Source/TelnetD/TND_IO.h"

namespace TelnetD {

enum {
    SESSION_USERNAME = 1,
    SESSION_PASSWORD = 2,
    SESSION_COMMAND = 3,
};

#pragma pack(push, 4)
// The user data of a console connection, malloc'd on connect. The name is ours; the TelnetD
// Ghidra program calls it CONNREC (see README).
struct SESSIONREC {
    int nState;                     // 0x000 SESSION_*
    uint32_t nEchoed;               // 0x004 bytes of the pending line already echoed
    HANDLE hToken;                  // 0x008 LogonUserA's token
    char szUser[0x100];             // 0x00C
    char szPassword[0x100];         // 0x10C
};
#pragma pack(pop)
static_assert(sizeof(SESSIONREC) == 0x20C, "SESSIONREC is 0x20C bytes");

static uint32_t __fastcall TelnetState_ReadUsername(SOCKET hSocket, SESSIONREC * pSession, char * pData, uint32_t cbData);
static uint32_t __fastcall TelnetReadLine(char * pszLine, char * pData, uint32_t cbData);
static uint32_t __fastcall TelnetState_ReadPassword(SOCKET hSocket, SESSIONREC * pSession, char * pData, uint32_t cbData);
static uint32_t __fastcall TelnetState_ReadCommand(SOCKET hSocket, SESSIONREC * pSession, char * pData, uint32_t cbData);

// Logs every event with both ends of the connection. CONNECT makes the session, DISCONNECT
// frees it; DATA without a CR or LF yet only echoes (once logged on), DATA with one hands the
// buffered line to the session state. FALSE closes the connection.
// 1.07 beta TelnetD: 6feb50f0
BOOL __stdcall RealEventProc(CONNREC * pConn, SOCKET hSocket, int nEvent, void ** ppUser,
                             char * pData, uint32_t cbData, uint32_t * pcbConsumed) {
    int nAddrLen;
    sockaddr_in addrPeer;
    sockaddr_in addrLocal;

    nAddrLen = sizeof(sockaddr_in);
    if (getpeername(hSocket, (sockaddr *)&addrPeer, &nAddrLen) == SOCKET_ERROR) {
        memset(&addrPeer, 0, sizeof(addrPeer));
    }
    nAddrLen = sizeof(sockaddr_in);
    if (getsockname(hSocket, (sockaddr *)&addrLocal, &nAddrLen) == SOCKET_ERROR) {
        memset(&addrLocal, 0, sizeof(addrLocal));
    }
    const unsigned char * pPeerAddr = (const unsigned char *)&addrPeer.sin_addr;
    const unsigned char * pLocalAddr = (const unsigned char *)&addrLocal.sin_addr;
    TND_LogPrintf("RealEventProc(%d): %d.%d.%d.%d:%d --> %d.%d.%d.%d:%d", nEvent,
                  pPeerAddr[0], pPeerAddr[1],
                  pPeerAddr[2], pPeerAddr[3], ntohs(addrPeer.sin_port),
                  pLocalAddr[0], pLocalAddr[1],
                  pLocalAddr[2], pLocalAddr[3], ntohs(addrLocal.sin_port));

    switch (nEvent) {
        case TND_EVENT_CONNECT: {
            int nPeerLen = sizeof(sockaddr_in);
            sockaddr_in addrFrom;
            getpeername(hSocket, (sockaddr *)&addrFrom, &nPeerLen);
            TND_LogPrintf("Connection from %s", inet_ntoa(in_addr(addrFrom.sin_addr)));
            *ppUser = malloc(sizeof(SESSIONREC));
            if (!*ppUser) {
                return FALSE;
            }
            SESSIONREC * pNew = (SESSIONREC *)*ppUser;
            memset(pNew, 0, sizeof(SESSIONREC));
            pNew->nState = SESSION_USERNAME;
            break;
        }
        case TND_EVENT_DISCONNECT:
            if (*ppUser) {
                SESSIONREC * pOld = (SESSIONREC *)*ppUser;
                if (pOld->hToken) {
                    CloseHandle(pOld->hToken);
                }
                free(pOld);
            }
            return FALSE;
        case TND_EVENT_DATA: {
            SESSIONREC * pSession = (SESSIONREC *)*ppUser;
            int bFailed = pSession == nullptr;
            if (pSession) {
                if (strchr(pData, '\r') || strchr(pData, '\n')) {
                    switch (pSession->nState) {
                        case SESSION_USERNAME:
                            *pcbConsumed = TelnetState_ReadUsername(hSocket, pSession, pData, cbData);
                            break;
                        case SESSION_PASSWORD:
                            *pcbConsumed = TelnetState_ReadPassword(hSocket, pSession, pData, cbData);
                            break;
                        case SESSION_COMMAND:
                            *pcbConsumed = TelnetState_ReadCommand(hSocket, pSession, pData, cbData);
                            break;
                    }
                    bFailed = *pcbConsumed == 0;
                    pSession->nEchoed = 0;
                } else {
                    if (pSession->nState != SESSION_USERNAME && pSession->nState != SESSION_PASSWORD && cbData > pSession->nEchoed) {
                        send(hSocket, pData + pSession->nEchoed, cbData - pSession->nEchoed, 0);
                        pSession->nEchoed = cbData;
                    }
                    *pcbConsumed = 0;
                }
            }
            return !bFailed;
        }
    }
    return TRUE;
}

// The user name line; the session then waits for the password.
// 1.07 beta TelnetD: 6feb5500
static uint32_t __fastcall TelnetState_ReadUsername(SOCKET hSocket, SESSIONREC * pSession, char * pData, uint32_t cbData) {
    pSession->nState = SESSION_PASSWORD;
    return TelnetReadLine(pSession->szUser, pData, cbData);
}

// Copies one line into a 256-byte buffer, applying backspaces and keeping the last character
// once the buffer is full, and returns the bytes it took including the line end (a CR LF pair
// counts both). The scan may look at the byte after cbData, which TND_IO keeps a terminator.
// 1.07 beta TelnetD: 6feb5570
static uint32_t __fastcall TelnetReadLine(char * pszLine, char * pData, uint32_t cbData) {
    char * pCursor = pData;
    int nLength = 0;
    uint32_t nRead = 0;
    while (nRead <= cbData) {
        char c = *pCursor++;
        ++nRead;
        if (c == '\0' || c == '\n' || c == '\r') {
            break;
        }
        if (c == '\b') {
            nLength = nLength - 1 < 0 ? 0 : nLength - 1;
        } else {
            pszLine[nLength] = c;
            nLength = nLength + 1 > 0xFF ? 0xFF : nLength + 1;
        }
    }
    pszLine[nLength] = '\0';
    if (nRead < cbData && (*pCursor == '\r' || *pCursor == '\n')) {
        ++nRead;
    }
    return nRead;
}

// The password line, then LogonUserA (interactive, default provider, no domain). A failure is
// logged and returns 0, which closes the connection; success enters command mode silently.
// 1.07 beta TelnetD: 6feb56d0
static uint32_t __fastcall TelnetState_ReadPassword(SOCKET hSocket, SESSIONREC * pSession, char * pData, uint32_t cbData) {
    uint32_t nRead = TelnetReadLine(pSession->szPassword, pData, cbData);
    TND_LogPrintf("User %s logging on.", pSession->szUser);
    if (!LogonUserA(pSession->szUser, nullptr, pSession->szPassword, LOGON32_LOGON_INTERACTIVE,
                    LOGON32_PROVIDER_DEFAULT, &pSession->hToken)) {
        DWORD dwError = GetLastError();
        TND_LogPrintf("Logon failed (%d).", dwError);
        return 0;
    }
    pSession->nState = SESSION_COMMAND;
    return nRead;
}

// Ends the echoed line with CR LF and hands the command line to the host.
// 1.07 beta TelnetD: 6feb57d0
static uint32_t __fastcall TelnetState_ReadCommand(SOCKET hSocket, SESSIONREC * pSession, char * pData, uint32_t cbData) {
    // The line buffer and the dead dword after it, as in the original frame (ebp-0x110 and
    // ebp-0x10, the count at ebp-0xC). A 255-character line makes the strcat below write two
    // bytes past the buffer; in the original they land in that unused slot, and keeping the
    // slot keeps the overrun off the count and the saved registers here too.
    struct {
        char szLine[0x100];
        uint32_t nUnused;
    } frame;
    uint32_t nRead = 0;
    send(hSocket, "\r\n", strlen("\r\n"), 0);
    nRead = TelnetReadLine(frame.szLine, pData, cbData);
    if (g_TelnetCommandProc) {
        g_TelnetCommandProc(g_TelnetCallbackContext, frame.szLine);
    }
    // Appended after the handler has seen the line, and never used.
    strcat(frame.szLine, "\r\n");
    return nRead;
}

} // namespace TelnetD
