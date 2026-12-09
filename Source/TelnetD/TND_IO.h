// TelnetD: the declarations its units share. The DLL keeps no header name; this one is ours.
//
// Reconstructed from the LoD 1.07 beta TelnetD.dll (2001-04-14, debug build); not part of
// the 1.14d byte match and not linked into Game.exe. Offsets are the binary's 32-bit offsets.
//
// TND_IO.CPP is a small socket server on Win32 overlapped I/O: one listening socket per
// TND_Listen, accepted through WSAAsyncSelect on a hidden window, one CONNREC per connection
// on an I/O completion port, reads and queued writes (memory or TransmitFile) completed by
// worker threads, and an event procedure per connection that sees connect, disconnect and
// data. telnetd.cpp runs it on its own thread for the telnet console.

#pragma once

#include "Source/D2Headers/d2_platform.h"
#include "Source/Storm/Storm.h"
#include "Source/Storm/H/stpl.h"
#include "Source/TelnetD/TelnetD.h"

struct CONNREC;

namespace TelnetD {

// The events TND_IO reports to a connection's event procedure.
// Names: the hand-made TND_EVENT enum of the TelnetD Ghidra program.
enum TND_EVENT {
    TND_EVENT_CONNECT = 1,          // accepted; *ppUser is the connection's user data
    TND_EVENT_DISCONNECT = 2,       // the connection is being destroyed
    TND_EVENT_DATA = 3,             // pData holds cbData bytes; *pcbConsumed is how many it took
};

// A connection's event procedure. FALSE from CONNECT drops the connection's first read; FALSE
// from DATA closes the socket.
typedef BOOL (__stdcall * TND_EVENTPROC)(CONNREC * pConn, SOCKET hSocket, int nEvent, void ** ppUser,
                                         char * pData, uint32_t cbData, uint32_t * pcbConsumed);

// The window messages TND_IO posts to its window.
enum {
    TND_WM_ACCEPT = 0x7500,         // WSAAsyncSelect on a listening socket (wParam the socket)
    TND_WM_ADDSOCKET = 0x7501,      // TND_PostConnection: wParam the socket, lParam its event procedure
};

#pragma pack(push, 4)

// A queued write: a memory block (hFile -1) or a file sent with TransmitFile.
struct SENDREC {
    SENDREC * pNext;                // 0x00
    HANDLE hFile;                   // 0x04 INVALID_HANDLE_VALUE for a memory block
    uint32_t cbData;                // 0x08
    char aData[4];                  // 0x0C the block, allocated to its length
};
static_assert(sizeof(void*) != 4 || sizeof(SENDREC) == 0x10, "SENDREC is 0x10 bytes");

// A listening socket and the event procedure its connections get.
struct LISTENREC {
    SOCKET hSocket;                 // 0x00
    TND_EVENTPROC pfnEvent;         // 0x04
    LISTENREC * pNext;              // 0x08
};
static_assert(sizeof(void*) != 4 || sizeof(LISTENREC) == 0xC, "LISTENREC is 0x0C bytes");

#pragma pack(pop)

// The reader/writer lock that guards the connection list: an auto-reset event held by the
// writer or by the reader group, a manual-reset event that lets the other readers in, and the
// reader count from -1. The class is a Storm header class instantiated in the DLL; its name
// is not attested, and the tree's Storm has none like it.
struct TND_RWLOCK {
    HANDLE hWriterEvent;            // 0x00 auto-reset, created signalled
    HANDLE hReaderEvent;            // 0x04 manual-reset
    LONG nReaders;                  // 0x08 -1 when none
};
static_assert(sizeof(void*) != 4 || sizeof(TND_RWLOCK) == 0xC, "TND_RWLOCK is 0x0C bytes");

void __fastcall TND_RWLockInit(TND_RWLOCK * pLock);                   // 1.07 beta TelnetD: 6feb4ba0
void __fastcall TND_RWLockDestroy(TND_RWLOCK * pLock);                // 1.07 beta TelnetD: 6feb4c40
void __fastcall TND_RWLockEnter(TND_RWLOCK * pLock, BOOL bForWriting); // 1.07 beta TelnetD: 6feb2890
void __fastcall TND_RWLockLeave(TND_RWLOCK * pLock, BOOL bForWriting); // 1.07 beta TelnetD: 6feb2970

} // namespace TelnetD

#pragma pack(push, 4)

// One connection. The name is attested by the RTTI type descriptor .?AUCONNREC@@ that
// TSList<CONNREC>::DeleteNode uses; the TelnetD Ghidra program has the name on the 0x20C
// session record of Session.cpp instead (see README). The original derives it from Storm's
// TSLinkedNode<CONNREC>, which the tree's stpl.h does not have; m_link is that base's link.
struct CONNREC {
    // TSLinkedNode<CONNREC>'s constructor and destructor (6feb30c0, 6feb22e0): an unlinked
    // link, unlinked again on the way out.
    CONNREC() { m_link.Constructor(); }
    ~CONNREC() { m_link.Unlink(); }

    TSLink<CONNREC> m_link;         // 0x000 the link in g_TND_ConnList
    CRITICAL_SECTION critsect;      // 0x008 guards hSocket and the send queue
    SOCKET hSocket;                 // 0x020 INVALID_SOCKET once closed
    sockaddr_in addrPeer;           // 0x024 getpeername at creation
    TelnetD::TND_EVENTPROC pfnEvent; // 0x034
    void * pUser;                   // 0x038 the event procedure's data
    DWORD cbRead;                   // 0x03C ReadFile's count
    DWORD cbWritten;                // 0x040 WriteFile's count
    OVERLAPPED ovRead;              // 0x044
    OVERLAPPED ovWrite;             // 0x058
    LONG nRefCount;                 // 0x06C one for the creator, one per pending read or write
    TelnetD::SENDREC * pSendQueue;  // 0x070 the head is being written
    uint32_t cbBuffered;            // 0x074 bytes in aBuffer the event procedure has not taken
    char aBuffer[0x5B4];            // 0x078
};
static_assert(sizeof(void*) != 4 || sizeof(CONNREC) == 0x62C, "CONNREC is 0x62C bytes");

#pragma pack(pop)

// The out-of-line TSList<CONNREC> members the DLL instantiates (stpl_CONNREC.cpp).
template<> TSLink<CONNREC> * TSList<CONNREC, TSGetLink<CONNREC>>::Link(CONNREC * ptr);
template<> void TSList<CONNREC, TSGetLink<CONNREC>>::LinkNode(CONNREC * ptr, uint32_t nLinkType, CONNREC * pExisting);
template<> CONNREC * TSList<CONNREC, TSGetLink<CONNREC>>::Next(CONNREC * ptr);
template<> CONNREC * TSList<CONNREC, TSGetLink<CONNREC>>::RawNext(CONNREC * ptr);
template<> void TSList<CONNREC, TSGetLink<CONNREC>>::UnlinkNode(CONNREC * ptr);
template<> void TSList<CONNREC, TSGetLink<CONNREC>>::UnlinkAll();
template<> CONNREC * TSList<CONNREC, TSGetLink<CONNREC>>::DeleteNode(CONNREC * ptr);

namespace TelnetD {

// TSList<CONNREC>::Head, which the tree's TSList does not declare.
CONNREC * TSList_Head(TSList<CONNREC, TSGetLink<CONNREC>> * pList);  // 1.07 beta TelnetD: 6feb21c0

// ---- telnetd.cpp
extern void * g_TelnetCallbackContext;                                // 1.07 beta TelnetD: 6fec96a0
extern TelnetCommandProc g_TelnetCommandProc;                         // 1.07 beta TelnetD: 6fec9aac

// ---- TND_IO.cpp
extern TND_RWLOCK g_TND_ConnListLock;                                 // 1.07 beta TelnetD: 6fec9bb8
extern TSList<CONNREC, TSGetLink<CONNREC>> g_TND_ConnList;            // 1.07 beta TelnetD: 6fec9bd0

BOOL __fastcall TND_PostConnection(SOCKET hSocket, TND_EVENTPROC pfnEvent); // 1.07 beta TelnetD: 6feb2c50
void __cdecl TND_DrainPendingAccepts();                               // 1.07 beta TelnetD: 6feb2cd0
void __cdecl TND_IoShutdown();                                        // 1.07 beta TelnetD: 6feb3520
BOOL __fastcall TND_IoInit(HWND hWnd);                                // 1.07 beta TelnetD: 6feb3710
BOOL __fastcall TND_Listen(uint16_t nPort, TND_EVENTPROC pfnEvent);  // 1.07 beta TelnetD: 6feb3fd0
BOOL __fastcall TND_HandleSocketMessage(UINT uMsg, WPARAM wParam, LPARAM lParam); // 1.07 beta TelnetD: 6feb4250
BOOL __fastcall TND_Send(CONNREC * pConn, const void * pData, uint32_t cbData); // 1.07 beta TelnetD: 6feb42f0
BOOL __fastcall TND_SetEventProc(CONNREC * pConn, TND_EVENTPROC pfnEvent); // 1.07 beta TelnetD: 6feb4510
BOOL __fastcall TND_SendFile(CONNREC * pConn, HANDLE hFile);          // 1.07 beta TelnetD: 6feb45a0

// ---- Log.cpp
char * __fastcall TND_LogStripNewlines(char * pszText);               // 1.07 beta TelnetD: 6feb4dc0
BOOL __fastcall TND_LogOpen(char * pszPath);                          // 1.07 beta TelnetD: 6feb4e80
void __cdecl TND_LogPrintf(const char * pszFormat, ...);              // 1.07 beta TelnetD: 6feb4f10
void __cdecl TND_LogClose();                                          // 1.07 beta TelnetD: 6feb5080

// ---- Session.cpp
BOOL __stdcall RealEventProc(CONNREC * pConn, SOCKET hSocket, int nEvent, void ** ppUser,
                             char * pData, uint32_t cbData, uint32_t * pcbConsumed); // 1.07 beta TelnetD: 6feb50f0

} // namespace TelnetD
