// Storm Mac's SFILE.CPP: the MPQ archive and file layer, 1.14d Intel Mac build (DiabloII_macho).
// The records are the Windows Storm's (Source/Storm/Source/SFile.h) with the Win32-on-Mac
// layer's types: a HANDLE is the layer's 32-bit index, a list's end is marked with the
// terminator's address | 1 (StormMac/H/stpl.h).
//
// Mac-only: see Win32Mac/Source/Win32/Win32Mac.h for why the guard is spelled
// `#if !defined(_WIN32) && D2_MAC_CARBON`.
#pragma once

#include "D2Arch.h"

#if !defined(_WIN32) && D2_MAC_CARBON

#pragma GCC visibility push(hidden)
#include "Source/StormMac/H/stpl.h"
#pragma GCC visibility pop
#include "Source/StormMac/Win32Mac/Source/Win32/Win32Mac.h"

struct FILEREC;
struct ARCHIVEREC;
struct AUDIOSTREAM;
struct REQUEST;
struct SSignatureData;
// The Mac DirectSound shim's buffer (Storm::IDirectSoundBuffer); only the calls this file makes.
// The layer implements each method as a free function taking the object first
// (Win32_DirectSound.cpp, Win32MacDirectSound.h); the members here are those functions: this
// file's calls pass fewer arguments than the layer declares, so they bind to the layer's symbols.
struct IDirectSoundBuffer {
    int SetVolume(int nVolume) __asm__("__Z28IDirectSoundBuffer_SetVolumeP18IDirectSoundBufferi");
    int SetPan(int nPan) __asm__("__Z25IDirectSoundBuffer_SetPanP18IDirectSoundBufferi");
    int SetCurrentPosition(DWORD dwPosition)
        __asm__("__Z37IDirectSoundBuffer_SetCurrentPositionP18IDirectSoundBufferj");
    int GetCurrentPosition(DWORD* pdwPlayCursor, DWORD* pdwWriteCursor)
        __asm__("__Z37IDirectSoundBuffer_GetCurrentPositionP18IDirectSoundBufferPjS1_");
    int Release() __asm__("__Z26IDirectSoundBuffer_ReleaseP18IDirectSoundBuffer");
    int Lock(DWORD dwOffset, DWORD dwBytes, void** ppvAudioPtr1, DWORD* pdwAudioBytes1, void** ppvAudioPtr2,
             DWORD* pdwAudioBytes2, DWORD dwFlags) __asm__("__Z23IDirectSoundBuffer_LockP18IDirectSoundBufferiiPiS1_S1_S1_j");
    int Unlock() __asm__("__Z25IDirectSoundBuffer_UnlockP18IDirectSoundBufferPvjS1_j");
    int Stop() __asm__("__Z23IDirectSoundBuffer_StopP18IDirectSoundBuffer");
    int Play(DWORD dwReserved1, DWORD dwPriority, DWORD dwFlags)
        __asm__("__Z23IDirectSoundBuffer_PlayP18IDirectSoundBufferjjj");
};

struct HASHENTRY {
    uint32_t dwHashA;       // 0x00
    uint32_t dwHashB;       // 0x04
    uint16_t languageId;       // 0x08
    uint16_t platformId;     // 0x0A
    uint32_t block;  // 0x0C
};

struct ARCHIVEHEADER {
    uint32_t signature;            // 0x00  'MPQ\x1a'
    uint32_t headersize;       // 0x04
    uint32_t archivesize;      // 0x08
    uint16_t version;     // 0x0C
    uint16_t sectorsizeid;   // 0x0E
    uint32_t hashoffset;     // 0x10
    uint32_t blockoffset;    // 0x14
    uint32_t hashcount;    // 0x18
    uint32_t blockcount;   // 0x1C
};

// The block table entry as held in memory: the 0x10-byte disk entry plus the attributes
// (file time, CRC).
struct BLOCKENTRY {
    uint32_t offset;           // 0x00
    uint32_t sizealloc;    // 0x04
    uint32_t sizefile;          // 0x08
    uint32_t flags;             // 0x0C  0xff00 compressed, 0x10000 encrypted, 0x80000000 exists
    FILETIME time;          // 0x10
    uint32_t crc;             // 0x18
};

struct ARCHIVEREC {
    TSLink<ARCHIVEREC> m_link;            // 0x000  pPrev, pNext
    char archivename[260];                 // 0x008
    HANDLE handle;                            // 0x10C
    int nArchiveType;                        // 0x110  0 disk, 1 and 3 read by the I/O thread (3: on a CD)
    int priority;                           // 0x114  the list is in descending priority
    FILEREC* sectorfile;            // 0x118  file whose aligned run is cached in pSectorBuffer
    uint32_t sectorlocation;                // 0x11C
    uint32_t sectorsize;                    // 0x120
    void* sectorbuffer;                     // 0x124
    uint32_t sectorbytesread;                // 0x128
    uint32_t startinglocation;                 // 0x12C
    uint32_t endinglocation;               // 0x130
    ARCHIVEHEADER* header;             // 0x134
    BLOCKENTRY* blocktable;        // 0x138
    HASHENTRY* hashtable;          // 0x13C
    uint32_t lastlocation;                       // 0x140  where the last checked read ended
    int refcount;                           // 0x144
    FILEREC* ownerarchivefile;           // 0x148  the archive opened as a file (closed with it)

    ARCHIVEREC() {}
    ~ARCHIVEREC();
};

struct FILEREC {
    TSLink<FILEREC> m_link;        // 0x00  pPrev, pNext
    char name[260];                    // 0x008
    char* actualName;                        // 0x10C
    HANDLE handle;                            // 0x110
    ARCHIVEREC* archive;                 // 0x114
    BLOCKENTRY* block;        // 0x118
    uint32_t key;                    // 0x11C
    uint32_t location;                       // 0x120
    uint32_t lastlocation;                   // 0x124
    uint32_t sectors;                   // 0x128
    uint32_t* sectoroffsettable;                  // 0x12C
    BOOL sectoroffsettablevalid;                     // 0x130
    BOOL dda;                      // 0x134  a DirectSound stream reads this file
    void* readaheadbuffer;                       // 0x138
    uint32_t readaheadoffset;                     // 0x13C
    uint32_t readaheadbytes;                    // 0x140
    uint32_t refcount;                      // 0x144
    uint32_t crc;                  // 0x148
    BOOL crcavail;                   // 0x14C
    uint32_t crcstate;                 // 0x150
    uint32_t crcexpected;              // 0x154

    FILEREC() : actualName(NULL), handle(NULL), archive(NULL), sectoroffsettable(NULL), readaheadbuffer(NULL) {}
    ~FILEREC();
};

struct AUDIOSTREAM {
    TSLink<AUDIOSTREAM> m_link;        // 0x00  pPrev, pNext
    FILEREC* file;                 // 0x08
    uint32_t nextwrite;                      // 0x0C
    uint32_t bytespersecond;               // 0x10
    uint32_t loop;                 // 0x14
    int fillstatus;                         // 0x18
    uint32_t bytespastend;                  // 0x1C
    uint32_t waveheadersize;               // 0x20
    uint32_t wavedatasize;                 // 0x24
    uint32_t startingoffset;                    // 0x28
    uint32_t playcursor;                    // 0x2C
    uint32_t writecursor;                       // 0x30
    int volume;                             // 0x34
    int pan;                                // 0x38
    IDirectSoundBuffer* soundbuffer;             // 0x3C
    uint32_t soundbuffersize;                    // 0x40
    uint32_t soundbufferlocal;               // 0x44
    uint8_t fillvalue;                        // 0x48
    uint8_t pad49[3];                        // 0x49
    uint32_t refcount;                      // 0x4C

    AUDIOSTREAM() {}
    ~AUDIOSTREAM();
};

struct REQUEST {
    TSLink<REQUEST> m_link;        // 0x00  pPrev, pNext
    HANDLE event;                 // 0x08
    FILEREC* file;                    // 0x0C
    int location;                            // 0x10
    uint32_t approxarchivelocation;                   // 0x14
    int requiredcompletiontime;                           // 0x18
    int urgent;                              // 0x1C
    void* buffer;                    // 0x20
    void* bufferbegin;                   // 0x24
    IDirectSoundBuffer* soundbuffer;             // 0x28  the DirectSound buffer the request fills
    uint32_t soundbufferoffset;                     // 0x2C
    AUDIOSTREAM* stream;    // 0x30
    int bytestoread;                        // 0x34
    uint32_t autodelrequest;                      // 0x38
    uint32_t bytesread;                // 0x3C
    void* asyncparam;                       // 0x40

    REQUEST() {}
    ~REQUEST();
};
// What cancelling a request leaves for the I/O thread to signal.
struct SFileEventNode : TSLinkedNode<SFileEventNode> {  // m_link at 0x00
    HANDLE hEvent;                  // 0x08
};

typedef char D2MPQ_size_block[(sizeof(BLOCKENTRY) == 0x1c) ? 1 : -1];
typedef char D2MPQ_size_archive[(sizeof(ARCHIVEREC) == 0x14c) ? 1 : -1];
typedef char D2MPQ_size_file[(sizeof(FILEREC) == 0x158) ? 1 : -1];
typedef char D2MPQ_size_stream[(sizeof(AUDIOSTREAM) == 0x50) ? 1 : -1];
typedef char D2MPQ_size_async[(sizeof(REQUEST) == 0x44) ? 1 : -1];

// The Mac DirectSound shim's device (Storm::IDirectSound).
struct IDirectSound {
    int CreateSoundBuffer(const void* pDescription, IDirectSoundBuffer** ppBuffer)
        __asm__("__Z30IDirectSound_CreateSoundBufferP12IDirectSoundPKjPP18IDirectSoundBufferPv");
};

// ---- the entry points of the other Storm files this one calls ----
int SCompDecompress(uint8_t* pDest, uint32_t* pnDestSize, uint8_t* pSource, uint32_t nSourceSize, uint32_t dwFlags);
extern "C" {
#include "3rdparty/blast/blast.h"
}
void SErrReportResourceLeak(const char* szType);
void SErrReportNamedResourceLeak(const char* szType, const char* szName);
void SSignatureVerifyStreamBegin(SSignatureData** ppContext, uint32_t nModulusLen, uint32_t nExponentLen);
uint32_t SSignatureVerifyStreamGetSignatureLength(SSignatureData* pContext);
void SSignatureVerifyStreamProvideData(SSignatureData* pContext, uint8_t* pData, size_t nSize);
int SSignatureVerifyStreamFinish(SSignatureData* pContext, void* pModulus, void* pExponent);

int SErrDisplayError(uint32_t nErrorCode, const char* pStackTrace, int32_t nTraceFlags, const char* pCustomMsg,
                     int32_t nMessageFlags, UINT nExitCode);
// mode 1 starts a CRC, 2 adds data, 4 finishes it
void STORM_Crc32(const uint8_t* pData, int nSize, uint32_t* pCrc, uint32_t nMode);
uint8_t STORM_IsCDVolume(int16_t nVRefNum);

// ---- the Win32 layer entry points this file calls (Win32Mac.h has the rest) ----
HANDLE CreateFile(LPCSTR lpFileName, DWORD dwDesiredAccess, DWORD dwShareMode, LPVOID lpSecurityAttributes,
                  DWORD dwCreationDisposition, DWORD dwFlagsAndAttributes, HANDLE hTemplateFile);
void MoveMemory(void* pDest, const void* pSource, size_t nSize);
DWORD SetFilePointer(HANDLE hFile, LONG lDistanceToMove, LPLONG lpDistanceToMoveHigh, DWORD dwMoveMethod);
BOOL ReadFile(HANDLE hFile, LPVOID lpBuffer, DWORD nNumberOfBytesToRead, LPDWORD lpNumberOfBytesRead,
              OVERLAPPED* lpOverlapped);
DWORD GetFileSize(HANDLE hFile, LPDWORD lpFileSizeHigh);
DWORD GetFileAttributes(LPCSTR lpFileName);
HANDLE GetModuleHandle(LPCSTR szModuleName);
DWORD GetModuleFileName(HANDLE hModule, char* szFileName, DWORD nSize);
char* PATH_MakeFullPath(char* szFullPath, LPCSTR szPath, DWORD nBufferSize);
HANDLE CreateEventA(SECURITY_ATTRIBUTES* lpEventAttributes, BOOL bManualReset, BOOL bInitialState, LPCSTR lpName);
BOOL SetEvent(HANDLE hEvent);
DWORD GetLastError(void);
HANDLE CreateThread(LPVOID lpThreadAttributes, size_t dwStackSize, LPTHREAD_START_ROUTINE pfnStart,
                    LPVOID lpParameter, DWORD dwCreationFlags, LPDWORD lpThreadId, LPCSTR szName);
BOOL SetThreadPriority(HANDLE hThread, int nPriority);

#endif  // D2_OS_MAC
