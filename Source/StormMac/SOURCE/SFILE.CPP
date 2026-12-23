// Storm Mac's SFILE.CPP: the MPQ archive and file layer with its asynchronous reader (a
// thread that serves CD reads and the DirectSound streams), 1.14d Intel Mac build
// (DiabloII_macho). __FILE__ is ".../StormMac/Storm Mac/SOURCE/SFILE.CPP" (the SMemAlloc
// calls). The Windows Storm's SFile.cpp is the same code on Win32 types.
//
// Records and lists: every record (archive, file, stream, request) starts with its list
// link, so the lists' link offset is 0. All of it runs under one lock (s_tLock).
#include "Source/StormMac/SOURCE/SFILE.h"

#if !defined(_WIN32) && D2_MAC_CARBON

#include "Source/StormMac/H/StormApi.h"

#include <ctype.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>

// BLOCKENTRY flags.
enum : uint32_t {
    MPQ_COMPRESSED_PKWARE = 0x100,
    MPQ_COMPRESSED_SCOMP = 0x200,
    MPQ_COMPRESSEDMASK = 0xff00,
    MPQ_ENCRYPTED = 0x10000,
    MPQ_ENCRYPTED_FIXLOC = 0x20000,
};

// HASHENTRY block values that name no block.
enum : uint32_t {
    DEALLOCATED = 0xfffffffe,
    NOBLOCK = 0xffffffff,
};

// AUDIOSTREAM fillstatus.
enum : int {
    FILL_UNREQUESTED = 0,
    FILL_REQUESTED = 1,
    FILL_PLAYING = 2,
};

enum : int {
    READAHEAD = 0x1000,
};

// The modes of SFileSetIoErrorMode.
enum : int {
    SFILE_ERRORMODE_RETURNCODE = 0,
    SFILE_ERRORMODE_CUSTOM = 1,
    SFILE_ERRORMODE_FATAL = 2,
};

#define SFILE_FILE "/Users/bclemetson/dev/diablo2/Diablo2/Source/DiabloAll/../../../StormMac/Storm Mac/SOURCE/SFILE.CPP"

// A critical section: a recursive pthread mutex.
void CRITSECT_Init(pthread_mutex_t* pMutex);

class SFileCritSect {
public:
    pthread_mutex_t m_tMutex;

    SFileCritSect();
    ~SFileCritSect();
};

template<class T>
class SFileList : public TSExplicitList<T, 0> {};

// The statics, in the order the file's static initialiser builds them (00017700).
// 1.14d mac: 003f0500
static TSExplicitList<ARCHIVEREC, 0> s_tArchiveList;
// 1.14d mac: 003f050c
static TSExplicitList<REQUEST, 0> s_tRequestQueue;
// 1.14d mac: 003f0518
static SFileCritSect s_tLock;
// 1.14d mac: 003f0544
static TSExplicitList<FILEREC, 0> s_tFileList;
// 1.14d mac: 003f0550
// The completion events of cancelled requests, for the I/O thread to signal.
static TSExplicitList<SFileEventNode, 0> s_tCompletionList;
// 1.14d mac: 003f055c
static TSExplicitList<AUDIOSTREAM, 0> s_tStreamList;
// 1.14d mac: 003f0568
static SFileCritSect s_tQueueLock;

// 1.14d mac: 003f059c
static IDirectSound* s_pDirectSound;
// 1.14d mac: 003f05a0
static uint32_t s_dwDirectAccessFlags;
// 1.14d mac: 003f05a8
static void* s_pWaveBuffer;
// 1.14d mac: 003f05ac
static HANDLE s_hCdEvent;
// 1.14d mac: 003f05b0
static uint8_t s_bCdThreadDraining;
// 1.14d mac: 003f05b4
static HANDLE s_hCdThread;
// 1.14d mac: 003f05b8
static REQUEST* s_pCurrentRequest;
// 1.14d mac: 003f05bc
static uint8_t s_bCdThreadExit;
// 1.14d mac: 003f05c0
static uint32_t* s_pCryptTable;
// 1.14d mac: 003f05c4
static char s_szBasePath[260];
// 1.14d mac: 003f06c8
static uint32_t s_nAsyncBudget;
// 1.14d mac: 003f06cc
static uint32_t s_nIoErrorMode;
// 1.14d mac: 003f06d0
uint16_t s_languageId;
// 1.14d mac: 003f06d2
static uint8_t s_nSearchPlatform;
// 1.14d mac: 003f06d4
static DWORD s_dwCdThreadId;
// 1.14d mac: 003970c8
static BOOL s_bSeekOptimization = 1;
// 1.14d mac: 00321850
uint8_t gaSFileSignatureRsaModulus[256] = {
    0x77, 0x64, 0xf8, 0x57, 0x1d, 0xfb, 0xb0, 0x09, 0xc4, 0xe6, 0x28, 0x91,
    0x34, 0xe3, 0x55, 0x61, 0x15, 0x8a, 0xe9, 0x07, 0xfc, 0xaa, 0x60, 0xb3,
    0x82, 0xb7, 0xe2, 0xa4, 0x40, 0x15, 0x01, 0x3f, 0xc2, 0x36, 0xa8, 0x9d,
    0x95, 0xd0, 0x54, 0x69, 0xaa, 0xf5, 0xed, 0x5c, 0x7f, 0x21, 0xc5, 0x55,
    0x95, 0x56, 0x5b, 0x2f, 0xc6, 0xdd, 0x2c, 0xbd, 0x74, 0xa3, 0x5a, 0x0d,
    0x70, 0x98, 0x9a, 0x01, 0x36, 0x51, 0x78, 0x71, 0x9b, 0x8e, 0xcb, 0xb8,
    0x84, 0x67, 0x30, 0xf4, 0x43, 0xb3, 0xa3, 0x50, 0xa3, 0xba, 0xa4, 0xf7,
    0xb1, 0x94, 0xe5, 0x5b, 0x95, 0x8b, 0x1a, 0xe4, 0x04, 0x1d, 0xfb, 0xcf,
    0x0e, 0xe6, 0x97, 0x4c, 0xdc, 0xe4, 0x28, 0x7f, 0xb8, 0x58, 0x4a, 0x45,
    0x1b, 0xc8, 0x8c, 0xd0, 0xfd, 0x2e, 0x77, 0xc4, 0x30, 0xd8, 0x3d, 0xd2,
    0xd5, 0xfa, 0xba, 0x9d, 0x1e, 0x02, 0xf6, 0x7b, 0xbe, 0x08, 0x95, 0xcb,
    0xb0, 0x53, 0x3e, 0x1c, 0x41, 0x45, 0xfc, 0x27, 0x6f, 0x63, 0x6a, 0x73,
    0x91, 0xa9, 0x42, 0x00, 0x12, 0x93, 0xf8, 0x5b, 0x83, 0xed, 0x52, 0x77,
    0x4e, 0x38, 0x08, 0x16, 0x23, 0x10, 0x85, 0x4c, 0x0b, 0xa9, 0x8c, 0x9c,
    0x40, 0x4c, 0xaf, 0x6e, 0xa7, 0x89, 0x02, 0xc5, 0x06, 0x96, 0x99, 0x41,
    0xd4, 0x31, 0x03, 0x4a, 0xa9, 0x2b, 0x17, 0x52, 0xdd, 0x5c, 0x4e, 0x5f,
    0x16, 0xc3, 0x81, 0x0f, 0x2e, 0xe2, 0x17, 0x45, 0x2b, 0x7b, 0x65, 0x7a,
    0xa3, 0x18, 0x87, 0xc2, 0xb2, 0xf5, 0xcd, 0x9c, 0xba, 0xcb, 0xde, 0x07,
    0x6f, 0x7c, 0x8b, 0x03, 0x68, 0xe6, 0x3c, 0x5a, 0x2c, 0xae, 0xdc, 0xc3,
    0xc8, 0x38, 0x35, 0x82, 0xda, 0x4d, 0x04, 0xce, 0x9c, 0x68, 0x47, 0x7d,
    0xb4, 0x1d, 0x98, 0x42, 0x8c, 0xf8, 0x27, 0x7e, 0xc8, 0x87, 0xf6, 0x24,
    0xce, 0x7e, 0x06, 0xb1,
};
// 1.14d mac: 00321950
uint8_t gaSFileSignatureRsaExponent[4] = {0x01, 0x00, 0x01, 0x00};

#define SFILE_LOCK() pthread_mutex_lock(&s_tLock.m_tMutex)
#define SFILE_UNLOCK() pthread_mutex_unlock(&s_tLock.m_tMutex)

static int32_t GetStreamPosition(AUDIOSTREAM* pStream);
int OpenArchive(ARCHIVEREC* pArchive, uint32_t nFlags, int32_t bAllowEmpty,
                        ARCHIVEREC** ppArchiveOut);
static void CreateCdThread(void);
struct FSSpec;
static int SFILE_CancelAsyncRequest(HANDLE hBuffer, IDirectSoundBuffer* pStream);
static void SFILE_InitCryptTable(void);

uint32_t SFileAuthenticateArchiveEx(ARCHIVEREC* handle, uint32_t* extendedresult, void* modulus,
                                    uint32_t modulusSize, void* exponent, uint32_t exponentSize);

// 1.14d mac: 00011fec
int Storm::Source::SFile::SFileAuthenticateArchive(ARCHIVEREC* handle, uint32_t* extendedresult) {
    if (SFileAuthenticateArchiveEx(handle, extendedresult, NULL, 0, NULL, 0)) {
        return 1;
    }
    if (extendedresult) {
        *extendedresult = 0;
    }
    SErrSetLastError(0x4dc);
    return 0;
}

// 1.14d mac: 0001204e
uint32_t SFileAuthenticateArchiveEx(ARCHIVEREC* handle, uint32_t* extendedresult, void* modulus,
                                    uint32_t modulusSize, void* exponent, uint32_t exponentSize) {
    uint32_t nDummy;
    uint32_t* pnResult = extendedresult ? extendedresult : &nDummy;
    *pnResult = 0;
    SSignatureData* pContext = NULL;
    bool bCustom = modulus != NULL || exponent != NULL;
    SSignatureVerifyStreamBegin(&pContext, bCustom ? modulusSize : 0x100, bCustom ? exponentSize : 4);
    const void* pModulus = bCustom ? modulus : gaSFileSignatureRsaModulus;
    const void* pExponent = bCustom ? exponent : gaSFileSignatureRsaExponent;

    SFILE_LOCK();
    uint8_t* pData = (uint8_t*)SMemAlloc(0x10000, SFILE_FILE, 0xa7f, 0x10000000);
    DWORD dwSavedPos = SetFilePointer(handle->handle, 0, NULL, 1);
    if (dwSavedPos != 0xFFFFFFFF && SetFilePointer(handle->handle, handle->startinglocation, NULL, 0) != 0xFFFFFFFF) {
        uint32_t nRemaining = handle->header->archivesize + SSignatureVerifyStreamGetSignatureLength(pContext);
        while (nRemaining) {
            size_t nRead = 0;
            uint32_t nChunk = nRemaining > 0x10000 ? 0x10000 : nRemaining;
            if (!ReadFile(handle->handle, pData, nChunk, (LPDWORD)&nRead, 0) || nRead != nChunk) {
                goto done;
            }
            SSignatureVerifyStreamProvideData(pContext, pData, nChunk);
            nRemaining -= nChunk;
        }
        SetFilePointer(handle->handle, dwSavedPos, NULL, 0);
    }
done:
    SMemFree(pData, SFILE_FILE, 0xaa5, 0);
    SFILE_UNLOCK();
    int nVerified = SSignatureVerifyStreamFinish(pContext, (void*)pModulus, (void*)pExponent);
    *pnResult = (nVerified != 0) * 4 + 1;
    return nVerified != 0;
}

// 1.14d mac: 00012264
void Storm::Source::SFile::CancelAsyncRequestNoReturn(void* pParam) {
    int32_t nParam = (int32_t)pParam;
    if (nParam != 0) {
        SFILE_CancelAsyncRequest(nParam, NULL);
        return;
    }
    SErrSetLastError(0x57);
}

// 1.14d mac: 0001228d
// Drops every queued request that reads into hBuffer or fills pStream, and leaves a request
// carrying the dropped one's completion event so that the I/O thread signals it.
static int SFILE_CancelAsyncRequest(HANDLE hBuffer, IDirectSoundBuffer* pStream) {
    int nCancelled = 0;
    if (pStream != NULL || hBuffer != 0) {
        SFILE_LOCK();
        nCancelled = 0;
        REQUEST* pRequest = s_tRequestQueue.Head();
        while (pRequest != NULL) {
            if ((hBuffer == 0 || pRequest->bufferbegin != (void*)hBuffer) &&
                (pStream == NULL || pRequest->soundbuffer != pStream)) {
                pRequest = s_tRequestQueue.Next(pRequest);
            } else {
                HANDLE hEvent = pRequest->event;
                if (hEvent != 0) {
                    SFileEventNode* pSignal = s_tCompletionList.NewNode(LIST_LINK_BEFORE, 0, 0);
                    pSignal->hEvent = hEvent;
                }
                pRequest = s_tRequestQueue.DeleteNode(pRequest);
                nCancelled = 1;
            }
        }
        SFILE_UNLOCK();
    }
    return nCancelled;
}

// 1.14d mac: 0001239c
int Storm::Source::SFile::SFileCloseArchive(ARCHIVEREC* handle) {
    SFILE_LOCK();
    if (handle->ownerarchivefile != NULL) {
        SFileCloseFile(handle->ownerarchivefile);
    }
    s_tArchiveList.UnlinkNode(handle);
    if (--handle->refcount == 0) {
        delete handle;
    }
    SFILE_UNLOCK();
    return 1;
}

// 1.14d mac: 00012401
int Storm::Source::SFile::SFileCloseFile(FILEREC* handle) {
    SFILE_LOCK();
    s_tFileList.UnlinkNode(handle);
    if (handle != NULL) {
        if (--handle->refcount == 0) {
            delete handle;
        }
    }
    SFILE_UNLOCK();
    return 1;
}

// 1.14d mac: 000128ed
BOOL Storm::Source::SFile::SFileDdaEnd(FILEREC* handle) {
    SFILE_LOCK();
    AUDIOSTREAM* pStream = s_tStreamList.Head();
    while (pStream != NULL) {
        FILEREC* pStreamFile = pStream->file;
        AUDIOSTREAM* pNextStream = s_tStreamList.Next(pStream);
        if (pStreamFile == handle) {
            if (s_pCurrentRequest != NULL && s_pCurrentRequest->soundbuffer != NULL &&
                s_pCurrentRequest->soundbuffer == pStream->soundbuffer) {
                s_pCurrentRequest->soundbuffer = NULL;
            }
            SFILE_CancelAsyncRequest(0, pStream->soundbuffer);
            s_tStreamList.UnlinkNode(pStream);
            if (--pStream->refcount == 0) {
                delete pStream;
            }
        }
        pStream = pNextStream;
    }
    handle->dda = 0;
    SFILE_UNLOCK();
    return 1;
}

// 1.14d mac: 000129bc
DWORD Storm::Source::SFile::SFileSetFilePointer(FILEREC* handle, int32_t distancetomove, int* distancetomovehigh,
                          DWORD movemethod) {
    if (distancetomovehigh != NULL && *distancetomovehigh != 0) {
        SErrSetLastError(0x57);
        return 0xFFFFFFFF;
    }
    SFILE_LOCK();
    if (handle->handle != 0) {
        SFILE_UNLOCK();
        return SetFilePointer(handle->handle, distancetomove, NULL, movemethod);
    }
    uint32_t nFileSize;
    if (movemethod == 0) {
        handle->location = distancetomove;
    } else {
        if (movemethod == 1) {
            nFileSize = handle->location;
        } else if (movemethod == 2) {
            nFileSize = handle->block->sizefile;
        } else {
            distancetomove = handle->location;
            goto seeked;
        }
        if (distancetomove < 0 && nFileSize < (uint32_t)-distancetomove) {
            handle->location = 0;
            distancetomove = 0;
        } else {
            distancetomove += nFileSize;
            handle->location = distancetomove;
        }
    }
seeked:
    uint32_t nLast = handle->block->sizefile - 1;
    if ((uint32_t)distancetomove < nLast) {
        nLast = distancetomove;
    }
    handle->location = nLast;
    handle->readaheadoffset = 0;
    handle->readaheadbytes = 0;
    SFILE_UNLOCK();
    return nLast;
}

// 1.14d mac: 00013080
// Walks a RIFF-style stream of (id, size) pairs to the chunk with the given id.
static uint32_t FindChunk(FILEREC* pMPQFile, int32_t nChunkId, int* pChunkSize) {
    // A chunk header, read whole: a struct, not an array (1.14d has no stack guard here).
    struct {
        int32_t nId;
        int32_t nSize;
    } tEntry;
    while (true) {
        if (!SFileReadFileEx2(pMPQFile, &tEntry, sizeof(tEntry), NULL, NULL, 0, NULL)) {
            return 0;
        }
        if (tEntry.nId == nChunkId) {
            break;
        }
        if (SFileSetFilePointer(pMPQFile, tEntry.nSize, NULL, 1) == 0xFFFFFFFF) {
            return 0;
        }
    }
    pChunkSize[0] = tEntry.nSize;
    DWORD dwPos = SFileSetFilePointer(pMPQFile, 0, NULL, 1);
    pChunkSize[1] = dwPos;
    return dwPos != 0xFFFFFFFF;
}

static DWORD CdThreadProc(LPVOID pParam);
// 1.14d mac: 00013132
static void CreateCdThread(void) {
    if (s_hCdThread == 0) {
        s_hCdEvent = CreateEventA(0, 0, 0, NULL);
        s_hCdThread = CreateThread(0, 0, CdThreadProc, 0, 0, &s_dwCdThreadId, "CdThreadProc");
        SetThreadPriority(s_hCdThread, 1);
    }
}

// 1.14d mac: 000131d7
BOOL Storm::Source::SFile::SFileDdaDestroy(void) {
    SFILE_LOCK();
    s_bCdThreadDraining = 1;
    SFILE_UNLOCK();
    while (s_hCdThread != 0) {
        if ((s_pCurrentRequest == NULL && s_tRequestQueue.Head() == NULL) ||
            WaitForSingleObject(s_hCdThread, 10) != WAIT_TIMEOUT) {
            break;
        }
    }
    SFILE_LOCK();
    AUDIOSTREAM* pStream = s_tStreamList.Head();
    while (pStream != NULL) {
        AUDIOSTREAM* pNextStream = s_tStreamList.Next(pStream);
        s_tStreamList.UnlinkNode(pStream);
        if (--pStream->refcount == 0) {
            delete pStream;
        }
        pStream = pNextStream;
    }
    s_pDirectSound = NULL;
    s_bCdThreadDraining = 0;
    SFILE_UNLOCK();
    return 1;
}

// 1.14d mac: 000132d6
BOOL Storm::Source::SFile::SFileDdaGetPos(FILEREC* handle, uint32_t* position, uint32_t* maxposition) {
    SFILE_LOCK();
    BOOL nResult = 0;
    uint32_t nSize;
    uint32_t nPosition;
    AUDIOSTREAM* pStream = s_tStreamList.Head();
    while (true) {
        if (pStream == NULL) {
            SErrSetLastError(STORM_ERROR_NOT_PLAYING);
            nSize = 0;
            nPosition = 0;
            break;
        }
        if (pStream->file == handle) {
            nSize = pStream->wavedatasize;
            nResult = 1;
            nPosition = 0;
            if ((uint32_t)pStream->fillstatus > FILL_REQUESTED) {
                if (pStream->fillstatus == 4) {
                    SErrSetLastError(STORM_ERROR_NOT_PLAYING);
                    nResult = 0;
                    nPosition = nSize;
                } else {
                    GetStreamPosition(pStream);
                    nPosition = pStream->playcursor;
                }
            }
            break;
        }
        pStream = s_tStreamList.Next(pStream);
    }
    if (position != NULL) {
        *position = nPosition;
    }
    if (maxposition != NULL) {
        *maxposition = nSize;
    }
    SFILE_UNLOCK();
    return nResult;
}

// 1.14d mac: 000133a1
static int32_t GetStreamPosition(AUDIOSTREAM* pStream) {
    DWORD dwPlayCursor = 0;
    DWORD dwWriteCursor = 0;
    int nResult = pStream->soundbuffer->GetCurrentPosition(&dwPlayCursor, &dwWriteCursor);
    DWORD dwResult = 0xFFFFFFFF;
    if (nResult >= 0) {
        int nAhead = pStream->writecursor % pStream->soundbuffersize - dwPlayCursor;
        int nWrap = -(int)pStream->soundbuffersize;
        if (0 < nAhead) {
            nWrap = 0;
        }
        uint32_t nValidBytes = (pStream->writecursor - nAhead) + nWrap;
        if (nValidBytes >= pStream->wavedatasize) {
            nValidBytes = pStream->wavedatasize;
        }
        pStream->playcursor = nValidBytes;
        dwResult = dwPlayCursor;
    }
    return dwResult;
}

// 1.14d mac: 00013418
BOOL Storm::Source::SFile::SFileDdaInitialize(IDirectSound* directsound) {
    if (directsound == NULL) {
        SErrSetLastError(0x57);
        return 0;
    }
    s_pDirectSound = directsound;
    return 1;
}

// 1.14d mac: 0001344b
int SFileDestroy(void) {
    SFileDdaDestroy();
    if (s_hCdThread != 0) {
        s_bCdThreadExit = 1;
        SetEvent(s_hCdEvent);
        WaitForSingleObject(s_hCdThread, 1000);
        if (s_hCdEvent != 0) {
            CloseHandle(s_hCdEvent);
            s_hCdEvent = 0;
        }
        if (s_hCdThread != 0) {
            CloseHandle(s_hCdThread);
            s_hCdThread = 0;
        }
    }
    REQUEST* pCurrent = s_pCurrentRequest;
    if (pCurrent != NULL) {
        delete pCurrent;
        s_pCurrentRequest = NULL;
    }
    REQUEST* pRequest;
    while ((pRequest = s_tRequestQueue.Head()) != NULL) {
        delete pRequest;
    }
    AUDIOSTREAM* pStream = s_tStreamList.Head();
    while (pStream != NULL) {
        SErrReportResourceLeak("AUDIOSTREAM");
        delete pStream;
        pStream = s_tStreamList.Head();
    }
    FILEREC* pFile;
    while ((pFile = s_tFileList.Head()) != NULL) {
        SErrReportNamedResourceLeak("HSFILE", pFile->name);
        delete pFile;
    }
    ARCHIVEREC* pArchive = s_tArchiveList.Head();
    while (pArchive != NULL) {
        SErrReportNamedResourceLeak("HSARCHIVE", pArchive->archivename);
        delete pArchive;
        pArchive = s_tArchiveList.Head();
    }
    if (s_pCryptTable != NULL) {
        SMemFree(s_pCryptTable, SFILE_FILE, 0xd6d, 0);
        s_pCryptTable = NULL;
    }
    if (s_pWaveBuffer != NULL) {
        SMemFree(s_pWaveBuffer, SFILE_FILE, 0xd79, 0);
        s_pWaveBuffer = NULL;
    }
    return 1;
}

// 1.14d mac: 000136bd
int32_t Storm::Source::SFile::SFileEnableDirectAccess(BOOL access) {
    s_dwDirectAccessFlags = access;
    return 1;
}

// 1.14d mac: 000136d6
void Storm::Source::SFile::SFileEnableSeekOptimization(BOOL enable) {
    s_bSeekOptimization = enable;
}

static void ConvertRelativePathName(const char* inputpath, char* outputpath, int32_t strippath);
static uint32_t CheckFileExistsOnDisk(const char* filename, uint32_t dwFlags, char* localfilename);
static BLOCKENTRY* GetFileBlockEntry(ARCHIVEREC* pArchive, const char* szFileName, uint32_t dwFlags,
                                              ARCHIVEREC** ppArchiveOut);
static int SFILE_GetHashTableIndex(uint32_t nUnused, const char* szFileName, ARCHIVEREC* pArchive,
                                   uint16_t nLocale, uint8_t nPlatform);

// 1.14d mac: 000136ea
int SFileFileExistsEx(ARCHIVEREC* archivehandle, const char* filename, uint32_t flags) {
    char szDiskPath[260];
    int nResult;
    if (*filename == '\0' || filename == NULL) {
        SErrSetLastError(0x57);
        return 0;
    }
    SFILE_LOCK();
    SFILE_InitCryptTable();
    if ((flags & 3) == 0 || CheckFileExistsOnDisk(filename, flags, szDiskPath) == 0) {
        nResult = GetFileBlockEntry(archivehandle, filename, flags, NULL) != NULL;
    } else {
        nResult = 2;
    }
    SFILE_UNLOCK();
    return nResult;
}

// 1.14d mac: 000137af
// The MPQ crypt table: 5 x 256 dwords from the generator seed 0x100001.
static void SFILE_InitCryptTable(void) {
    if (s_pCryptTable == NULL) {
        uint32_t* pTable = (uint32_t*)SMemAlloc(0x1400, SFILE_FILE, 0x31e, 0);
        s_pCryptTable = pTable;
        uint32_t dwSeed = 0x100001;
        for (int nIndex = 0; nIndex != 0x100; nIndex++) {
            uint32_t* pEntry = pTable;
            for (int nRow = 5; nRow != 0; nRow--) {
                uint32_t dwHigh = (dwSeed * 0x7d + 3) % 0x2aaaab;
                dwSeed = (dwHigh * 0x7d + 3) % 0x2aaaab;
                *pEntry = dwHigh * 0x10000 | (dwSeed & 0xffff);
                pEntry += 0x100;
            }
            pTable++;
        }
    }
}

// 1.14d mac: 0001387f
static uint32_t CheckFileExistsOnDisk(const char* filename, uint32_t dwFlags, char* localfilename) {
    uint32_t nFound = 0;
    if ((dwFlags & 3) != 0) {
        if (dwFlags & 2) {
            ConvertRelativePathName(filename, localfilename, 1);
            uint32_t dwAttributes = GetFileAttributes(localfilename) >> 4;
            uint32_t nIsDirectory = dwAttributes & 1;
            if ((dwAttributes & 1) == 0) {
                nFound = nIsDirectory ^ 1;
                goto done;
            }
        }
        if (dwFlags & 1) {
            if (*filename == '\\' || strstr(filename, ":\\") != NULL || strstr(filename, "\\\\") != NULL) {
                SStrCopy(localfilename, filename, 0x104);
            } else {
                ConvertRelativePathName(filename, localfilename, 0);
            }
            nFound = ((GetFileAttributes(localfilename) >> 4) & 1) ^ 1;
        }
    }
done:
    return nFound;
}

// 1.14d mac: 00013955
// The block table entry of a file in the given archive, or in the first open archive that has it.
static BLOCKENTRY* GetFileBlockEntry(ARCHIVEREC* pArchive, const char* szFileName, uint32_t dwFlags,
                                              ARCHIVEREC** ppArchiveOut) {
    int nHashIndex;
    DWORD dwErrCode;
    if (ppArchiveOut != NULL) {
        *ppArchiveOut = NULL;
    }
    if (pArchive == NULL) {
        pArchive = s_tArchiveList.Head();
        if (pArchive != NULL && s_pCryptTable != NULL) {
            while (pArchive != NULL) {
                nHashIndex = SFILE_GetHashTableIndex(s_languageId, szFileName, pArchive, s_languageId, s_nSearchPlatform);
                if (nHashIndex != -1) {
                    goto found;
                }
                pArchive = s_tArchiveList.Next(pArchive);
            }
        }
    } else {
        nHashIndex = SFILE_GetHashTableIndex(s_languageId, szFileName, pArchive, s_languageId, s_nSearchPlatform);
        if (nHashIndex != -1) {
        found:
            int nBlockIndex = pArchive->hashtable[nHashIndex].block;
            uint32_t dwBlockFlags = pArchive->blocktable[nBlockIndex].flags;
            if ((int)dwBlockFlags < 0 && ((dwFlags & 4) == 0 || (dwBlockFlags & (MPQ_COMPRESSEDMASK | MPQ_ENCRYPTED)) == 0)) {
                BLOCKENTRY* pBlock = pArchive->blocktable + nBlockIndex;
                if (pBlock == NULL) {
                    return NULL;
                }
                if (ppArchiveOut != NULL) {
                    *ppArchiveOut = pArchive;
                }
                return pBlock;
            }
            dwErrCode = 0x3ee;
            goto fail;
        }
    }
    dwErrCode = 2;
fail:
    SErrSetLastError(dwErrCode);
    return NULL;
}

// 1.14d mac: 00013a6f
void BuildDefaultBasePath(void) {
    HANDLE hModule = GetModuleHandle(NULL);
    GetModuleFileName(hModule, s_szBasePath, 0x104);
    char* pLastSlash = SStrChrR(s_szBasePath, '\\');
    if (pLastSlash != NULL) {
        *pLastSlash = '\0';
    }
    SStrPack(s_szBasePath, "\\", 0x104);
}

// 1.14d mac: 00013adb
int Storm::Source::SFile::SFileGetFileName(FILEREC* file, char* buffer, int32_t bufferchars) {
    if (buffer == NULL) {
        SErrSetLastError(0x57);
        return 0;
    }
    *buffer = '\0';
    SFILE_LOCK();
    SStrCopy(buffer, file->name, bufferchars);
    SFILE_UNLOCK();
    return 1;
}

// 1.14d mac: 00013b40
DWORD Storm::Source::SFile::SFileGetFileSize(FILEREC* handle, LPDWORD filesizehigh) {
    DWORD dwSize;
    if (filesizehigh != NULL) {
        *filesizehigh = 0;
    }
    SFILE_LOCK();
    if (handle->handle == 0) {
        dwSize = handle->block->sizefile;
        SFILE_UNLOCK();
    } else {
        SFILE_UNLOCK();
        dwSize = GetFileSize(handle->handle, filesizehigh);
    }
    return dwSize;
}

uint32_t SFileLoadFileEx2(ARCHIVEREC* pArchive, const char* szFileName, void** ppOutBuffer, DWORD* pdwOutSize,
                          size_t nExtraPadBytes, uint32_t nSearchScope, int32_t nReadCtx, int nReadFlags);

// 1.14d mac: 00013bad
uint32_t Storm::Source::SFile::SFileLoadFile(const char* filename, void** buffer, DWORD* bytes, uint32_t extraBytes,
                       OVERLAPPED* overlapped) {
    int32_t nReadCtx = (int32_t)overlapped;
    uint32_t nDiskScope = (s_dwDirectAccessFlags & 1) + 2;
    if ((s_dwDirectAccessFlags & 2) == 0) {
        nDiskScope = s_dwDirectAccessFlags & 1;
    }
    uint32_t nNoSource = !((s_dwDirectAccessFlags != 0) | !s_tArchiveList.IsEmpty());
    return SFileLoadFileEx2(NULL, filename, buffer, bytes, extraBytes, nNoSource | nDiskScope,
                            nReadCtx, 0);
}

// 1.14d mac: 00013c35
uint32_t SFileLoadFileEx2(ARCHIVEREC* pArchive, const char* szFileName, void** ppOutBuffer, DWORD* pdwOutSize,
                          size_t nExtraPadBytes, uint32_t nSearchScope, int32_t nReadCtx, int nReadFlags) {
    if (ppOutBuffer != NULL && (*ppOutBuffer = NULL, szFileName != NULL)) {
        if (pdwOutSize != NULL) {
            *pdwOutSize = 0;
        }
        FILEREC* pFile = NULL;
        if (SFileOpenFileEx(pArchive, szFileName, nSearchScope, (void**)&pFile) != 0) {
            DWORD dwFileSize = SFileGetFileSize(pFile, NULL);
            void* pBuffer = SMemAlloc(dwFileSize + nExtraPadBytes, SFILE_FILE, 0xf2d, 0);
            if (SFileReadFileEx2(pFile, pBuffer, dwFileSize, NULL, (OVERLAPPED*)nReadCtx, nReadFlags, NULL) == 0) {
                if (pBuffer != NULL) {
                    SMemFree(pBuffer, SFILE_FILE, 0xf43, 0);
                }
            } else {
                if (0 < (int)nExtraPadBytes) {
                    bzero((char*)pBuffer + dwFileSize, nExtraPadBytes);
                }
                *ppOutBuffer = pBuffer;
                if (pdwOutSize != NULL) {
                    *pdwOutSize = dwFileSize;
                }
            }
        }
        if (pFile != NULL) {
            SFileCloseFile(pFile);
        }
        return *ppOutBuffer != NULL;
    }
    SErrSetLastError(0x57);
    return 0;
}

// 1.14d mac: 00013d8b
uint32_t Storm::Source::SFile::SFileLoadFileEx(ARCHIVEREC* archive, const char* filename, void** buffer, DWORD* bytes,
                         uint32_t extraBytes, uint32_t flags, OVERLAPPED* overlapped) {
    return SFileLoadFileEx2(archive, filename, buffer, bytes, extraBytes, flags, (int32_t)overlapped, 0);
}

// 1.14d mac: 0001453f
static void ConvertRelativePathName(const char* inputpath, char* outputpath, int32_t strippath) {
    char szPath[260];
    if (s_szBasePath[0] == '\0') {
        BuildDefaultBasePath();
    }
    if (strippath != 0) {
        char* pLastSlash = SStrChrR(inputpath, '\\');
        if (pLastSlash != NULL) {
            inputpath = pLastSlash + 1;
        }
    }
    sprintf(szPath, "%s%s", s_szBasePath, inputpath);
    PATH_MakeFullPath(outputpath, szPath, 0x104);
}

// 1.14d mac: 00014d7d
static void Decrypt(uint32_t* data, uint32_t bytes, uint32_t key) {
    uint32_t nKey = 0xEEEEEEEE;
    uint32_t* pTable = s_pCryptTable;
    for (uint32_t nCount = bytes >> 2; nCount != 0; nCount--) {
        nKey += pTable[0x400 + (key & 0xff)];
        uint32_t nDecrypted = (nKey + key) ^ *data;
        *data++ = nDecrypted;
        nKey = nDecrypted + 3 + (nKey << 5) + nKey;
        key = ((~key) << 0x15) + 0x11111111 | (key >> 0xb);
    }
}
typedef int (*PFNSFILEREADERROR)(const char* szFileName, DWORD dwLastError, int nRetryCount);

// 1.14d mac: 003970cc
static uint32_t s_nDataChunkSize = 0x20000;
// 1.14d mac: 003970d0
static int32_t s_nReadErrorMode = SFILE_ERRORMODE_FATAL;
// 1.14d mac: 003f06cc
static PFNSFILEREADERROR s_pfnReadError;

// 1.14d mac: 00014c64
static BOOL ReadFileChecked(int32_t position, uint32_t* currentposition, HANDLE file, void* buffer,
                                  uint32_t bytestoread, uint32_t* bytesread, const char* filename) {
    int nRetryCount = 0;
    do {
        do {
            while (true) {
                if (position != -1) {
                    SetFilePointer(file, position, NULL, 0);
                }
                int nRead = ReadFile(file, buffer, bytestoread, bytesread, 0);
                *currentposition = *bytesread + position;
                if (nRead != 0) {
                    if (*bytesread == bytestoread) {
                        return 1;
                    }
                    SErrSetLastError(0x26);
                    return 0;
                }
                DWORD dwLastError = GetLastError();
                if (s_nReadErrorMode != SFILE_ERRORMODE_FATAL) {
                    if (s_nReadErrorMode == SFILE_ERRORMODE_RETURNCODE) {
                        return 0;
                    }
                    if (s_nReadErrorMode == SFILE_ERRORMODE_CUSTOM) {
                        if (s_pfnReadError == NULL) {
                            return 0;
                        }
                        int nRetry = s_pfnReadError(filename, dwLastError, nRetryCount);
                        nRetryCount++;
                        if (nRetry == 0) {
                            return 0;
                        }
                    }
                    break;
                }
                SErrDisplayError(dwLastError, filename, SERR_LINECODE_FILE, NULL, 0, 1);
            }
        } while (true);
    } while (true);
}

// 1.14d mac: 00014ffd
static BOOL SyncReadFile(FILEREC* pFileHandle, int32_t nFileOffset, void* pOutputBuf,
                               uint32_t nBytesToRead, uint32_t* pBytesRead) {
    uint32_t aResult[2];
    aResult[1] = 0xFFFFFFFF;
    aResult[0] = 0;
    ReadFileChecked(nFileOffset, &aResult[1], pFileHandle->handle, pOutputBuf, nBytesToRead, &aResult[0],
                          pFileHandle->name);
    if (pBytesRead != NULL) {
        *pBytesRead = aResult[0];
    }
    return aResult[0] == nBytesToRead;
}

// 1.14d mac: 00014de3
int32_t Storm::Source::SFile::SFileOpenFile(const char* filename, FILEREC** handle) {
    uint32_t nDiskScope = (s_dwDirectAccessFlags & 1) + 2;
    if ((s_dwDirectAccessFlags & 2) == 0) {
        nDiskScope = s_dwDirectAccessFlags & 1;
    }
    uint32_t nNoSource = !((s_dwDirectAccessFlags != 0) | !s_tArchiveList.IsEmpty());
    return SFileOpenFileEx(NULL, filename, nNoSource | nDiskScope, (void**)handle);
}

// 1.14d mac: 00014fbb
int Storm::Source::SFile::SFileReadFile(FILEREC* handle, void* buffer, uint32_t bytestoread, uint32_t* bytesread,
                  OVERLAPPED* overlapped) {
    return SFileReadFileEx2(handle, buffer, bytestoread, bytesread, overlapped, 0, NULL);
}

// 1.14d mac: 0001545d
void Storm::Source::SFile::SFileSetAsyncBudget(uint32_t bytesPerSec) {
    s_nAsyncBudget = bytesPerSec;
}

// 1.14d mac: 00015471
int32_t Storm::Source::SFile::SFileSetBasePath(const char* path) {
    if (path == NULL) {
        SErrSetLastError(0x57);
        return 0;
    }
    if (*path == '\0') {
        s_szBasePath[0] = '\0';
    } else {
        char cLastChar = path[SStrLen(path) - 1];
        if (0x104 < SStrLen(path) + 1 + (cLastChar != '\\')) {
            SErrSetLastError(0xa1);
            return 0;
        }
        SFILE_LOCK();
        SStrCopy(s_szBasePath, path, 0x104);
        if (cLastChar != '\\') {
            SStrPack(s_szBasePath, "\\", 0x104);
        }
        SFILE_UNLOCK();
    }
    return 1;
}

// 1.14d mac: 0001553b
void Storm::Source::SFile::SFileSetDataChunkSize(uint32_t bytes) {
    if ((bytes & (bytes - 1)) == 0) {
        s_nDataChunkSize = bytes;
    } else {
        SErrSetLastError(0x57);
    }
}

// 1.14d mac: 0001556a
BOOL Storm::Source::SFile::SFileSetIoErrorMode(int32_t errormode, int (*pfnErrorHandler)(void*, uint32_t, int)) {
    s_nReadErrorMode = errormode;
    s_pfnReadError = (PFNSFILEREADERROR)pfnErrorHandler;
    return 1;
}

// 1.14d mac: 0001558c
int32_t Storm::Source::SFile::SFileUnloadFile(void* buffer) {
    if (buffer == NULL) {
        SErrSetLastError(0x57);
        return 0;
    }
    SMemFree(buffer, SFILE_FILE, 0x12ee, 0);
    return 1;
}

static uint32_t InternalReadAligned(FILEREC* pMPQFile, uint32_t nAlignedOffset, void* pBuffer,
                                          uint32_t nBytes);

// 1.14d mac: 000155db
static uint32_t InternalReadAlignedSector(FILEREC* file, uint32_t location) {
    ARCHIVEREC* pArchive = file->archive;
    if (pArchive->sectorfile == file && pArchive->sectorlocation == location) {
        return pArchive->sectorbytesread;
    }
    uint32_t nBytes = pArchive->sectorsize;
    uint32_t nFileSize = file->block->sizefile;
    if (nFileSize < nBytes + location && (file->block->flags & MPQ_COMPRESSEDMASK) == 0) {
        nBytes = nFileSize - location;
    }
    pArchive->sectorfile = file;
    pArchive = file->archive;
    pArchive->sectorlocation = location;
    uint32_t nResult = InternalReadAligned(file, location, pArchive->sectorbuffer, nBytes);
    file->archive->sectorbytesread = nResult;
    return nResult;
}

// What the decompression callbacks work on: a source (pointer at 0x0C, count at 0x14) and a
// destination (buffer, running offset).
struct SFileDecompressSource {
    uint8_t pad00[0x0C];
    void* pData;         // 0x0C
    uint8_t pad10[4];
    uint32_t nSize;      // 0x14
};
struct SFileDecompressSink {
    uint8_t* pBuffer;    // 0x00
    int nOffset;         // 0x04
};

// 1.14d mac: 00015c1f
static uint32_t SFILE_DecompressReadCallback(SFileDecompressSource* pState, void** ppData) {
    *ppData = pState->pData;
    return pState->nSize;
}

// 1.14d mac: 00015c32
static int SFILE_DecompressWriteCallback(SFileDecompressSink* pOutput, void* pData, size_t nSize) {
    memcpy(pOutput->pBuffer + pOutput->nOffset, pData, nSize);
    pOutput->nOffset += nSize;
    return 0;
}

// 1.14d mac: 00015c64
// Probes the archive's hash table for the three hashes of a name: the exact locale and
// platform wins; a neutral entry is the fallback.
static int SFILE_GetHashTableIndex(uint32_t nUnused, const char* szFileName, ARCHIVEREC* pArchive, uint16_t nLocale,
                                   uint8_t nPlatform) {
    uint32_t nStartIndex = 0x7fed7fed;
    uint32_t dwHashA = 0x7fed7fed;
    uint32_t dwHashB = 0x7fed7fed;
    if (szFileName != NULL) {
        int32_t nSeed2 = 0xEEEEEEEE;
        for (const char* p = szFileName; *p; p++) {
            uint32_t nChar = toupper(*p) & 0xff;
            nStartIndex = (nStartIndex + nSeed2) ^ s_pCryptTable[nChar];
            nSeed2 = nStartIndex + 3 + nSeed2 * 0x21 + nChar;
        }
        nSeed2 = 0xEEEEEEEE;
        for (const char* p = szFileName; *p; p++) {
            uint32_t nChar = toupper(*p) & 0xff;
            dwHashA = (dwHashA + nSeed2) ^ s_pCryptTable[0x100 + nChar];
            nSeed2 = dwHashA + 3 + nSeed2 * 0x21 + nChar;
        }
        nSeed2 = 0xEEEEEEEE;
        for (const char* p = szFileName; *p; p++) {
            uint32_t nChar = toupper(*p) & 0xff;
            dwHashB = (dwHashB + nSeed2) ^ s_pCryptTable[0x200 + nChar];
            nSeed2 = dwHashB + 3 + nSeed2 * 0x21 + nChar;
        }
    }
    HASHENTRY* pTable = pArchive->hashtable;
    uint32_t dwMask = pArchive->header->hashcount - 1;
    nStartIndex &= dwMask;
    uint32_t nFallbackIndex = 0xFFFFFFFF;
    uint32_t nIndex = nStartIndex;
    while (true) {
        HASHENTRY* pEntry = &pTable[nIndex];
        if (pEntry->block == NOBLOCK) {
            return nFallbackIndex;
        }
        if (pEntry->dwHashA == dwHashA && pEntry->dwHashB == dwHashB && pEntry->block != DEALLOCATED) {
            int16_t nEntryLocale = pEntry->languageId;
            bool bTryFallback = true;
            if (nEntryLocale == (int16_t)nLocale) {
                if ((char)pEntry->platformId == (char)nPlatform) {
                    return nIndex;
                }
            } else if (nEntryLocale != 0 && nEntryLocale != (int16_t)nLocale) {
                bTryFallback = false;
            }
            if (bTryFallback) {
                char cPlatform = (char)pEntry->platformId;
                if (cPlatform == '\0' || cPlatform == (char)nPlatform) {
                    nFallbackIndex = nIndex;
                }
            }
        }
        nIndex = (nIndex + 1) & dwMask;
        if (nIndex == nStartIndex) {
            return nFallbackIndex;
        }
    }
}

// The records' destructors (the Free...Record functions): each unlinks the record, once by
// hand and once in the link member's own destructor.

// 1.14d mac: 00017278 ARCHIVEREC::~ARCHIVEREC[D2]
ARCHIVEREC::~ARCHIVEREC() {
    if (handle != 0 && ownerarchivefile == NULL) {
        CloseHandle(handle);
    }
    if (sectorbuffer != NULL) {
        SMemFree(sectorbuffer, SFILE_FILE, 0xf0, 0);
    }
    if (header != NULL) {
        SMemFree(header, SFILE_FILE, 0xf1, 0);
    }
    if (blocktable != NULL) {
        SMemFree(blocktable, SFILE_FILE, 0xf8, 0);
    }
    if (hashtable != NULL) {
        SMemFree(hashtable, SFILE_FILE, 0xf9, 0);
    }
    m_link.Unlink();
}

// 1.14d mac: 0001737c FILEREC::~FILEREC[D2]
FILEREC::~FILEREC() {
    if (handle != 0) {
        CloseHandle(handle);
    }
    if (archive != NULL) {
        archive->sectorfile = NULL;
    }
    if (sectoroffsettable != NULL) {
        SMemFree(sectoroffsettable, SFILE_FILE, 0x124, 0);
    }
    if (readaheadbuffer != NULL) {
        SMemFree(readaheadbuffer, SFILE_FILE, 0x125, 0);
    }
    if (archive != NULL) {
        if (--archive->refcount == 0) {
            delete archive;
        }
    }
    if (actualName != NULL) {
        SMemFree(actualName, SFILE_FILE, 0x127, 0);
    }
    m_link.Unlink();
}

// 1.14d mac: 00016a72 SFileCritSect::~SFileCritSect[D2]
SFileCritSect::~SFileCritSect() {
    pthread_mutex_destroy(&m_tMutex);
}

typedef void (*PFNSFILEOPENCALLBACK)(const char* szFileName, void* pParam);
// 1.14d mac: 003f0594
static PFNSFILEOPENCALLBACK s_pfnOpenCallback;
// 1.14d mac: 003f0598
static void* s_pOpenCallbackParam;

// The key a name hashes to under hash type 3 (the name past any drive and directory).
static uint32_t SFILE_HashFileKey(const char* szName) {
    uint32_t dwKey = 0x7fed7fed;
    if (szName != NULL) {
        int32_t nSeed2 = 0xEEEEEEEE;
        for (; *szName; szName++) {
            uint32_t nChar = toupper(*szName) & 0xff;
            dwKey = (dwKey + nSeed2) ^ s_pCryptTable[0x300 + nChar];
            nSeed2 = dwKey + 3 + nSeed2 * 0x21 + nChar;
        }
    }
    return dwKey;
}

// 1.14d mac: 00013dd3
// Opens a file from the disk when the flags allow and it is there, else from the archives.
// Returns 2 for a disk file, 1 for an archive file, 0 on failure; with flag 4 the handle is
// the raw file (positioned on the data for an archive file) instead of a record.
int Storm::Source::SFile::SFileOpenFileEx(ARCHIVEREC* archivehandle, const char* filename, uint32_t flags, void** handle) {
    FILEREC** ppFile = (FILEREC**)handle;
    char szDiskPath[260];
    ARCHIVEREC* pArchive;
    uint32_t nResult;
    if (ppFile != NULL) {
        *ppFile = NULL;
        if (*filename != '\0' && filename != NULL) {
            if (s_pfnOpenCallback != NULL) {
                s_pfnOpenCallback(filename, s_pOpenCallbackParam);
            }
            SFILE_LOCK();
            SFILE_InitCryptTable();
            bool bFromArchive = true;
            if ((flags & 3) != 0) {
                if (CheckFileExistsOnDisk(filename, flags, szDiskPath) == 0) {
                    bFromArchive = true;
                } else {
                    HANDLE hDisk = CreateFile(szDiskPath, 0x80000000, 1, 0, 3, 0x8000000, 0);
                    if (hDisk == 0) {
                        bFromArchive = true;
                    } else {
                        bFromArchive = false;
                        void* pHandle = (void*)hDisk;
                        if ((flags & 4) == 0) {
                            FILEREC* pFile = s_tFileList.NewNode(LIST_LINK_AFTER, 0, 0);
                            SStrCopy(pFile->name, filename, 0x104);
                            pFile->actualName = SStrDup(szDiskPath);
                            pFile->handle = hDisk;
                            pFile->refcount = 1;
                            pFile->crcavail = 0;
                            pHandle = pFile;
                        }
                        *ppFile = (FILEREC*)pHandle;
                        nResult = 2;
                    }
                }
            }
            if (bFromArchive) {
                BLOCKENTRY* pBlockEntry = GetFileBlockEntry(archivehandle, filename, flags, &pArchive);
                nResult = 0;
                if (pBlockEntry != NULL) {
                    if ((flags & 4) == 0) {
                        const char* szName = filename;
                        char* pColon = SStrChrR(szName, ':');
                        if (pColon != NULL) {
                            szName = pColon + 1;
                        }
                        char* pSlash = SStrChrR(szName, '\\');
                        if (pSlash != NULL) {
                            szName = pSlash + 1;
                        }
                        uint32_t dwFileKey = SFILE_HashFileKey(szName);
                        uint32_t nFileSize = pBlockEntry->sizefile;
                        if (pBlockEntry->flags & MPQ_ENCRYPTED_FIXLOC) {
                            dwFileKey = ((dwFileKey + pBlockEntry->offset) - pArchive->startinglocation) ^ nFileSize;
                        }
                        uint32_t* pSectorOffsets = NULL;
                        uint32_t nSectors = ((nFileSize - 1) + pArchive->sectorsize) / pArchive->sectorsize;
                        if ((uint8_t)(pBlockEntry->flags >> 8) != 0) {
                            pSectorOffsets = (uint32_t*)SMemAlloc(nSectors * 4 + 4, SFILE_FILE, 0x1118, 0);
                        }
                        FILEREC* pFile = s_tFileList.NewNode(LIST_LINK_AFTER, 0, 0);
                        SStrCopy(pFile->name, filename, 0x104);
                        pFile->handle = 0;
                        pFile->archive = pArchive;
                        pFile->block = pBlockEntry;
                        pFile->key = dwFileKey;
                        pFile->sectors = nSectors;
                        pFile->sectoroffsettable = pSectorOffsets;
                        pFile->readaheadbuffer = SMemAlloc(READAHEAD, SFILE_FILE, 0x1123, 0);
                        pFile->refcount = 1;
                        pFile->crcavail = pBlockEntry->crc != 0;
                        pFile->crcstate = 1;
                        if (pArchive != NULL) {
                            pArchive->refcount++;
                        }
                        *ppFile = pFile;
                        nResult = 1;
                    } else {
                        HANDLE hRaw = CreateFile(pArchive->archivename, 0x80000000, 1, 0, 3, 0x8000000, 0);
                        *ppFile = (FILEREC*)hRaw;
                        nResult = hRaw != 0;
                        if (hRaw == 0) {
                            SErrSetLastError(2);
                        } else {
                            SetFilePointer(hRaw, pBlockEntry->offset, NULL, 0);
                        }
                    }
                }
            }
            SFILE_UNLOCK();
            return nResult;
        }
    }
    SErrSetLastError(0x57);
    return 0;
}

// 1.14d mac: 00014226
int Storm::Source::SFile::SFileOpenArchive(const char* szArchiveName, int* pnPriority, uint32_t dwFlags, ARCHIVEREC** phArchive) {
    int nPriority = (int)pnPriority;
    uint16_t aSpec[38];
    char szPath[260];
    if (phArchive != NULL) {
        *phArchive = NULL;
        if (*szArchiveName != '\0' && szArchiveName != NULL) {
            SFILE_LOCK();
            SFILE_InitCryptTable();
            SStrCopy(szPath, szArchiveName, 0x104);
            szPath[259] = '\0';
            if (GetFileAttributes(szPath) & 0x10) {
                if (*szArchiveName != '\\' && strstr(szArchiveName, ":\\") == NULL &&
                    strstr(szArchiveName, "\\\\") == NULL) {
                    ConvertRelativePathName(szArchiveName, szPath, 0);
                } else {
                    SStrCopy(szPath, szArchiveName, 0x104);
                }
            }
            uint32_t bOnCd = 0;
            if (FilepathToFSSpec((FSSpec*)aSpec, szPath, 0) == 0) {
                bOnCd = STORM_IsCDVolume(aSpec[0]) & 0xff;
            }
            if ((dwFlags & 1) == 0 || bOnCd != 0) {
                HANDLE hFile = CreateFile(szPath, 0x80000000, 1, 0, 3, 0, 0);
                if (hFile != 0) {
                    ARCHIVEREC* pArchive = (ARCHIVEREC*)SMemAlloc(sizeof(ARCHIVEREC), "", SERR_LINECODE_OBJECT, SMEM_FLAG_ZEROMEMORY);
                    if (pArchive != NULL) {
                        new (pArchive) ARCHIVEREC;
                    }
                    SStrCopy(pArchive->archivename, szPath, 0x104);
                    pArchive->handle = hFile;
                    pArchive->priority = nPriority;
                    pArchive->refcount = 1;
                    if (bOnCd == 0) {
                        pArchive->nArchiveType = (dwFlags & 2) == 0 ? 0 : 1;
                    } else {
                        pArchive->nArchiveType = 3;
                    }
                    pArchive->header = (ARCHIVEHEADER*)SMemAlloc(0x20, SFILE_FILE, 0xf95, 0);
                    pArchive->startinglocation = 0;
                    pArchive->endinglocation = GetFileSize(hFile, NULL);
                    int nResult = OpenArchive(pArchive, dwFlags, bOnCd, phArchive);
                    SFILE_UNLOCK();
                    return nResult;
                }
            } else {
                SErrSetLastError(0xf);
            }
            SFILE_UNLOCK();
            return 0;
        }
    }
    SErrSetLastError(0x57);
    return 0;
}

// 1.14d mac: 000145e7
// Finds the MPQ header (every 0x200 bytes from the start), reads and decrypts the hash and
// block tables, links the archive by priority and reads its (attributes) file.
int OpenArchive(ARCHIVEREC* pArchive, uint32_t nFlags, int32_t bAllowEmpty,
                        ARCHIVEREC** ppArchiveOut) {
    uint8_t* pScanBuffer = (uint8_t*)SMemAlloc(0x1000, SFILE_FILE, 0xfaa, 0);
    uint32_t nOffset = pArchive->startinglocation;
    uint32_t nBufferPos = 0;
    uint32_t nBufferLen = 0;
    uint32_t nBytesRead;
    while (true) {
        if (nBufferLen + nBufferPos <= nOffset) {
            SetFilePointer(pArchive->handle, nOffset, NULL, 0);
            nBytesRead = 0;
            ReadFile(pArchive->handle, pScanBuffer, 0x1000, &nBytesRead, 0);
            if (nBytesRead < 0x20 ||
                (nBufferPos = nOffset, nBufferLen = nBytesRead, nOffset = pArchive->startinglocation,
                 pArchive->endinglocation <= pArchive->startinglocation + 0x20)) {
                if (pArchive != NULL) {
                    delete pArchive;
                }
                SErrSetLastError(STORM_ERROR_NOT_ARCHIVE);
                SMemFree(pScanBuffer, SFILE_FILE, 0xfc7, 0);
                return 0;
            }
        }
        memcpy(pArchive->header, pScanBuffer + (nOffset - nBufferPos), sizeof(ARCHIVEHEADER));
        if (pArchive->header->signature == 0x1a51504d && pArchive->header->headersize > 0x1f) {
            break;
        }
        nOffset = pArchive->startinglocation + 0x200;
        pArchive->startinglocation = nOffset;
    }
    SMemFree(pScanBuffer, SFILE_FILE, 0xfee, 0);

    ARCHIVEHEADER* pHeader = pArchive->header;
    pArchive->sectorsize = 0x200 << (pHeader->sectorsizeid & 0x1f);
    pArchive->sectorbuffer = SMemAlloc(pArchive->sectorsize, SFILE_FILE, 0xff3, 0);
    pArchive->hashtable = (HASHENTRY*)SMemAlloc(pHeader->hashcount << 4, SFILE_FILE, 0xffc, 0);
    ReadFileChecked(pHeader->hashoffset + pArchive->startinglocation, &pArchive->lastlocation, pArchive->handle,
                          pArchive->hashtable, pHeader->hashcount << 4, &nBytesRead, pArchive->archivename);
    Decrypt((uint32_t*)pArchive->hashtable, pHeader->hashcount << 4,
                  SFILE_HashFileKey("(hash table)"));

    pArchive->blocktable =
        (BLOCKENTRY*)SMemAlloc(pHeader->blockcount * 0x1c, SFILE_FILE, 0x101b, 0);
    ReadFileChecked(pHeader->blockoffset + pArchive->startinglocation, &pArchive->lastlocation, pArchive->handle,
                          pArchive->blocktable, pHeader->blockcount << 4, &nBytesRead,
                          pArchive->archivename);
    Decrypt((uint32_t*)pArchive->blocktable, pHeader->blockcount << 4,
                  SFILE_HashFileKey("(block table)"));

    // The disk entries are 0x10 bytes; spread them out to make room for the attributes.
    BLOCKENTRY* pBlocks = pArchive->blocktable;
    uint32_t nBlocks = pHeader->blockcount;
    int nBlock = nBlocks - 1;
    BLOCKENTRY* pDest = pBlocks + nBlock;
    BLOCKENTRY* pFirst = pDest;
    if (nBlocks > 1) {
        void* pSource = (char*)pBlocks + nBlock * 0x10;
        do {
            MoveMemory(pDest, pSource, 0x10);
            pDest->time.dwHighDateTime = 0;
            pDest->time.dwLowDateTime = 0;
            pDest->crc = 0;
            pDest--;
            pSource = (char*)pSource - 0x10;
            nBlock--;
            pFirst = pBlocks;
        } while (nBlock != 0);
    }
    if (nBlocks != 0) {
        pFirst->time.dwHighDateTime = 0;
        pFirst->time.dwLowDateTime = 0;
        pFirst->crc = 0;
    }
    if (pArchive->startinglocation != 0) {
        nBlocks = pHeader->blockcount;
        for (uint32_t i = 0; i < nBlocks; i++) {
            if (pBlocks[i].offset != 0) {
                pBlocks[i].offset += pArchive->startinglocation;
                nBlocks = pHeader->blockcount;
            }
        }
    }

    // Higher priority first.
    ARCHIVEREC* pRef = NULL;
    for (ARCHIVEREC* pNext = s_tArchiveList.Head(); pNext != NULL; pNext = s_tArchiveList.Next(pNext)) {
        if (pNext->priority <= pArchive->priority) {
            pRef = pNext;
            break;
        }
    }
    s_tArchiveList.LinkNode(pArchive, LIST_LINK_BEFORE, pRef);
    if (pArchive->nArchiveType == 0) {
        if ((nFlags & 1) != 0 && bAllowEmpty == 0) {
            SFileCloseArchive(pArchive);
            SErrSetLastError(0xf);
            return 0;
        }
    } else {
        CreateCdThread();
    }
    *ppArchiveOut = pArchive;
    SFILE_UNLOCK();

    // The (attributes) file: CRCs and file times for the blocks.
    BLOCKENTRY* pTable = pArchive->blocktable;
    int nCount = pArchive->header->blockcount;
    FILEREC* pAttrFile;
    if (SFileOpenFileEx(pArchive, "(attributes)", 0, (void**)&pAttrFile) != 0) {
        DWORD nSize = SFileGetFileSize(pAttrFile, NULL);
        uint8_t* pAttr = (uint8_t*)SMemAlloc(nSize, SFILE_FILE, 0x55f, 0);
        if (SFileReadFileEx2(pAttrFile, pAttr, nSize, NULL, NULL, 0, NULL) != 0 && nSize > 7) {
            DWORD nExpected = 8;
            uint32_t nHasCrc = ((uint32_t*)pAttr)[1] & 1;
            if (nHasCrc != 0) {
                nExpected = nCount * 4 + 8;
            }
            uint32_t nHasTime = ((uint32_t*)pAttr)[1] & 2;
            if (nHasTime != 0) {
                nExpected += nCount * 8;
            }
            if (nSize == nExpected) {
                uint32_t* pCrc = (uint32_t*)(pAttr + 8);
                if (nHasCrc != 0 && nCount != 0) {
                    for (int i = 0; i != nCount; i++) {
                        pTable[i].crc = pCrc[i];
                    }
                    pCrc = (uint32_t*)(pAttr + nCount * 4 + 8);
                }
                if (nHasTime != 0 && nCount != 0) {
                    FILETIME* pTime = (FILETIME*)pCrc;
                    for (int i = 0; i != nCount; i++) {
                        pTable[i].time = pTime[i];
                    }
                }
            }
        }
        if (pAttr != NULL) {
            SMemFree(pAttr, SFILE_FILE, 0x57f, 0);
        }
        SFileCloseFile(pAttrFile);
    }
    SFILE_LOCK();
    return 1;
}

SFileCritSect::SFileCritSect() {
    CRITSECT_Init(&m_tMutex);
}

// 1.14d mac: 000176a0
void CRITSECT_Init(pthread_mutex_t* pMutex) {
    pthread_mutexattr_t tAttr;
    pthread_mutexattr_init(&tAttr);
    pthread_mutexattr_settype(&tAttr, PTHREAD_MUTEX_RECURSIVE);
    pthread_mutex_init(pMutex, &tAttr);
    pthread_mutexattr_destroy(&tAttr);
}

// What a caller hands SFileReadFileEx2 for an asynchronous read: where in the file to read
// (0x08) and the event to signal when it is done (0x10).
struct SFileOverlapped {
    uint8_t pad00[8];
    uint32_t nOffset;  // 0x08
    uint8_t pad0c[4];
    HANDLE hEvent;     // 0x10
};

static REQUEST* IssueRequest(FILEREC* file, uint32_t offset, void* buffer,
                                              void* bufferbegin, IDirectSoundBuffer* soundbuffer,
                                              uint32_t soundbufferoffset, AUDIOSTREAM* stream,
                                              uint32_t bytestoread, int32_t requiredms, int32_t urgent,
                                              HANDLE event, BOOL autodelrequest, BOOL triggerreadthread,
                                              void* asyncparam);
static uint32_t InternalReadUnaligned(uint32_t nUnused, uint32_t nOffset, FILEREC* pFile,
                                             void* pDestination, uint32_t nBytes);

// 1.14d mac: 00012ac1
// Reads from an open file. A synchronous read of a disk file goes straight to the disk. An
// archive file is read through its read-ahead buffer; what is left is read directly or, for a
// CD or an asynchronous read, queued in chunks for the I/O thread, which is waited for unless
// the read is asynchronous.
int Storm::Source::SFile::SFileReadFileEx2(FILEREC* handle, void* buffer, uint32_t bytestoread, uint32_t* bytesread,
                     OVERLAPPED* overlapped, int overlappedpriority, TASYNCPARAMBLOCK* asyncparam) {
    SFileOverlapped* pOverlapped = (SFileOverlapped*)overlapped;
    uint8_t* pDest = (uint8_t*)buffer;
    if (bytesread != NULL) {
        *bytesread = 0;
    }
    if (buffer == NULL) {
        SErrSetLastError(0x57);
        return 0;
    }
    SFILE_LOCK();
    if (bytestoread == 0) {
        if (pOverlapped != NULL && pOverlapped->hEvent != 0) {
            SetEvent(pOverlapped->hEvent);
        }
        SFILE_UNLOCK();
        return 1;
    }
    if (handle->handle != 0 && pOverlapped == NULL) {
        BOOL bResult = SyncReadFile(handle, -1, buffer, bytestoread, (uint32_t*)bytesread);
        SFILE_UNLOCK();
        return bResult;
    }
    if (handle->readaheadbuffer != NULL) {
        uint32_t nConsumed = handle->readaheadoffset;
        if (nConsumed < handle->readaheadbytes && pOverlapped == NULL) {
            uint32_t nCached = handle->readaheadbytes - nConsumed;
            if (bytestoread < nCached) {
                nCached = bytestoread;
            }
            if (0 < (int)nCached) {
                memmove(buffer, (uint8_t*)handle->readaheadbuffer + nConsumed, nCached);
                nConsumed = handle->readaheadoffset;
            }
            handle->location = handle->location + nCached;
            handle->readaheadoffset = nConsumed + nCached;
            if (bytesread != NULL) {
                *bytesread = nCached;
            }
            if (nCached == bytestoread) {
                if (handle->crcavail != 0 && handle->crcstate == 4 &&
                    handle->crc != handle->block->crc) {
                    SErrDisplayError(0x85100083, handle->name, SERR_LINECODE_FILE, NULL, 0, 1);
                }
                SFILE_UNLOCK();
                return 1;
            }
            bytestoread -= nCached;
            pDest = (uint8_t*)buffer + nCached;
        }
    }
    uint32_t nReadLen = bytestoread;
    uint8_t* pReadBase = pDest;
    if (pOverlapped == NULL) {
        uint32_t nSector = handle->archive->sectorsize;
        uint32_t nToBoundary = nSector - ((nSector - 1) & handle->location);
        uint32_t nLimit = READAHEAD;
        if (nToBoundary < READAHEAD + 1) {
            nLimit = nToBoundary;
        }
        if (bytestoread < nLimit) {
            pReadBase = (uint8_t*)handle->readaheadbuffer;
            nReadLen = nLimit;
        }
    }
    if (nReadLen == 0) {
        if (pOverlapped != NULL && pOverlapped->hEvent != 0) {
            SetEvent(pOverlapped->hEvent);
        }
        SFILE_UNLOCK();
        return 1;
    }
    uint32_t* pPos = pOverlapped != NULL ? &pOverlapped->nOffset : &handle->location;
    uint32_t nOffset = *pPos;
    ARCHIVEREC* pArchive = handle->archive;
    if (handle->handle == 0 && pArchive->nArchiveType == 0) {
        nReadLen = InternalReadUnaligned(nReadLen, nOffset, handle, pReadBase, nReadLen);
        if (handle->crcavail != 0 && handle->crcstate == 2 &&
            handle->crcexpected == handle->block->sizefile) {
            STORM_Crc32(NULL, 0, &handle->crc, 4);
            handle->crcstate = 4;
        }
        if (pOverlapped != NULL && pOverlapped->hEvent != 0) {
            SetEvent(pOverlapped->hEvent);
        }
    } else {
        uint32_t nChunkSize = 0x100000;
        if (pArchive != NULL &&
            ((uint32_t)(pArchive->nArchiveType - 2) < 2 || (pArchive->nArchiveType == 1 && pOverlapped != NULL))) {
            nChunkSize = s_nDataChunkSize;
        }
        CreateCdThread();
        HANDLE hEvent = pOverlapped != NULL ? pOverlapped->hEvent : CreateEventA(0, 1, 0, NULL);
        uint32_t nRequests = ((nReadLen - 1) + nChunkSize) / nChunkSize;
        REQUEST* pRequest = NULL;
        uint32_t nQueued = 0;
        if (nRequests != 0) {
            int32_t nReqPriority = pOverlapped != NULL ? overlappedpriority : 1;
            int32_t nTimeoutMs = pOverlapped == NULL ? 0 : 0x7fffffff;
            uint32_t nPos = 0;
            for (uint32_t nIndex = 0; nIndex < nRequests; nIndex++) {
                uint32_t nThis = nChunkSize < nReadLen ? nChunkSize : nReadLen;
                bool bLast = nIndex == nRequests - 1;
                nQueued += bLast ? 0 : nThis;
                pRequest = IssueRequest(handle, nOffset + nPos, pReadBase + nPos, pReadBase, NULL, 0, NULL, nThis,
                                        nTimeoutMs, nReqPriority, bLast ? hEvent : 0, pOverlapped != NULL || !bLast,
                                        bLast, bLast ? asyncparam : NULL);
                nReadLen -= nChunkSize;
                nPos += nChunkSize;
            }
        }
        SFILE_UNLOCK();
        if (pOverlapped != NULL) {
            return 1;
        }
        WaitForSingleObject(hEvent, 0xffffffff);
        SFILE_LOCK();
        CloseHandle(hEvent);
        nReadLen = nQueued + pRequest->bytesread;
        if (pRequest != NULL) {
            delete pRequest;
        }
    }
    uint32_t nGot = nReadLen;
    if (bytestoread < nReadLen) {
        nGot = bytestoread;
    }
    if (pReadBase != pDest) {
        if (0 < (int)nGot) {
            memmove(pDest, pReadBase, nGot);
        }
        handle->readaheadoffset = nGot;
        handle->readaheadbytes = nReadLen;
    }
    if (pOverlapped == NULL) {
        handle->location += nGot;
    }
    if (bytesread != NULL) {
        *bytesread = *bytesread + nGot;
    }
    if (nGot != bytestoread) {
        SErrSetLastError(0x26);
        SFILE_UNLOCK();
        return 0;
    }
    if (handle->crcavail != 0 && handle->crcstate == 4 &&
        handle->crc != handle->block->crc) {
        SErrDisplayError(0x85100083, handle->name, SERR_LINECODE_FILE, NULL, 0, 1);
    }
    SFILE_UNLOCK();
    return 1;
}

// 1.14d mac: 00014e4e
// Sets the priority of the queued requests that read into a buffer. A request that becomes
// urgent absorbs the request just before it when the two are one contiguous read.
void SFilePrioritizeRequest(void* buffer, int overlappedpriority) {
    if (buffer == NULL) {
        SErrSetLastError(0x57);
        return;
    }
    SFILE_LOCK();
    REQUEST* pRequest = s_tRequestQueue.Head();
    REQUEST* pPrevRequest = NULL;
    while (pRequest != NULL) {
        REQUEST* pMatched = pPrevRequest;
        if (pRequest->bufferbegin == buffer) {
            int nOldPriority = pRequest->urgent;
            pRequest->urgent = overlappedpriority;
            pMatched = pRequest;
            if (0 < overlappedpriority && pPrevRequest != NULL && nOldPriority < 1 &&
                pPrevRequest->bufferbegin == buffer) {
                if (pPrevRequest->bytestoread + pPrevRequest->location == pRequest->location &&
                    pPrevRequest->bytestoread + pRequest->bytestoread < 0x100001 && pPrevRequest->autodelrequest != 0 &&
                    pRequest->bytesread == 0 && pPrevRequest->bytesread == 0 &&
                    pPrevRequest->soundbuffer == NULL && pRequest->soundbuffer == NULL &&
                    pPrevRequest->stream == NULL && pRequest->stream == NULL &&
                    pPrevRequest->event == 0 && pPrevRequest->asyncparam == NULL) {
                    pRequest->location = pPrevRequest->location;
                    pRequest->approxarchivelocation = pPrevRequest->approxarchivelocation;
                    pRequest->requiredcompletiontime = pPrevRequest->requiredcompletiontime;
                    pRequest->buffer = pPrevRequest->buffer;
                    pRequest->bytestoread = pRequest->bytestoread + pPrevRequest->bytestoread;
                    delete pPrevRequest;
                }
            }
        }
        pRequest = s_tRequestQueue.Next(pRequest);
        pPrevRequest = pMatched;
    }
    SFILE_UNLOCK();
    if (0 < overlappedpriority) {
        SetEvent(s_hCdEvent);
    }
}

// 1.14d mac: 0001505d
// Queues a read for the I/O thread.
static REQUEST* IssueRequest(FILEREC* file, uint32_t offset, void* buffer,
                                              void* bufferbegin, IDirectSoundBuffer* soundbuffer,
                                              uint32_t soundbufferoffset, AUDIOSTREAM* stream,
                                              uint32_t bytestoread, int32_t requiredms, int32_t urgent,
                                              HANDLE event, BOOL autodelrequest, BOOL triggerreadthread,
                                              void* asyncparam) {
    REQUEST* pRequest;
    if (buffer == NULL && soundbuffer == NULL) {
        SErrSetLastError(0x57);
        pRequest = NULL;
    } else {
        SFILE_LOCK();
        pRequest = s_tRequestQueue.NewNode(LIST_LINK_BEFORE, 0, 0);
        uint32_t nTick = GetTickCount();
        pRequest->event = event;
        pRequest->file = file;
        pRequest->location = offset;
        if (file->handle == 0) {
            offset = (offset >> 1) + file->block->offset;
        }
        pRequest->approxarchivelocation = offset;
        pRequest->requiredcompletiontime = nTick + requiredms;
        pRequest->urgent = urgent;
        pRequest->buffer = buffer;
        pRequest->bufferbegin = bufferbegin;
        pRequest->soundbuffer = soundbuffer;
        pRequest->soundbufferoffset = soundbufferoffset;
        pRequest->stream = stream;
        pRequest->bytestoread = bytestoread;
        pRequest->autodelrequest = autodelrequest;
        pRequest->asyncparam = asyncparam;
        if (file != NULL) {
            file->refcount++;
        }
        if (stream != NULL) {
            stream->refcount++;
        }
        SFILE_UNLOCK();
        if (triggerreadthread != 0) {
            SetEvent(s_hCdEvent);
        }
    }
    return pRequest;
}

// 1.14d mac: 0001516c
// Reads from an archive file the sector way: the unaligned head and tail through the
// archive's one-sector cache, the aligned middle straight into the destination; the file's
// CRC runs along while the reads are in order.
static uint32_t InternalReadUnaligned(uint32_t nUnused, uint32_t nOffset, FILEREC* pFile,
                                             void* pDestination, uint32_t nBytes) {
    uint8_t* pOutput = (uint8_t*)pDestination;
    uint32_t nFileSize = pFile->block->sizefile;
    uint32_t nResult = 0;
    uint32_t nRemaining = nFileSize - nOffset;
    if (nOffset <= nFileSize && nRemaining != 0) {
        if (nBytes < nRemaining) {
            nRemaining = nBytes;
        }
        if (pFile->crcavail != 0 && nOffset == 0) {
            STORM_Crc32(NULL, 0, &pFile->crc, 1);
            pFile->crcexpected = 0;
            pFile->crcstate = 2;
        }
        ARCHIVEREC* pArchive = pFile->archive;
        uint32_t nSector = pArchive->sectorsize;
        uint32_t nHead;
        uint8_t* pDest;
        if ((nOffset & (nSector - 1)) == 0) {
            nHead = 0;
            pDest = pOutput;
        } else {
            if (pFile->crcavail != 0 && pFile->crcstate != 1 && pFile->crcexpected != nOffset) {
                pFile->crcstate = 1;
                nSector = pArchive->sectorsize;
            }
            uint32_t nSectorBytes = InternalReadAlignedSector(pFile, -nSector & nOffset);
            uint32_t nSectorSize = pFile->archive->sectorsize;
            uint32_t nInSector = (nSectorSize - 1) & nOffset;
            nHead = nSectorSize - nInSector;
            if (nRemaining < nHead) {
                nHead = nRemaining;
            }
            if (0 < (int)nHead) {
                memmove(pOutput, (uint8_t*)pFile->archive->sectorbuffer + nInSector, nHead);
            }
            if (pFile->crcavail != 0 && pFile->crcstate == 2) {
                STORM_Crc32(pOutput, nHead, &pFile->crc, 2);
                pFile->crcexpected = pFile->crcexpected + nHead;
            }
            pArchive = pFile->archive;
            if (nSectorBytes != pArchive->sectorsize || (nRemaining -= nHead, nRemaining == 0)) {
                uint32_t nSkip = (pArchive->sectorsize - 1) & nOffset;
                uint32_t nAvailable = nSectorBytes - nSkip;
                if (nSectorBytes < nSkip) {
                    return 0;
                }
                if (nAvailable <= nHead) {
                    return nAvailable;
                }
                return nHead;
            }
            nOffset += nHead;
            pDest = pOutput + nHead;
        }
        uint32_t nMiddle = 0;
        uint32_t nTail = 0;
        if (nRemaining != 0) {
            if (pFile->crcavail != 0 && pFile->crcstate != 1 && pFile->crcexpected != nOffset) {
                pFile->crcstate = 1;
                nSector = pArchive->sectorsize;
            }
            nMiddle = -nSector & nRemaining;
            uint32_t nRead = InternalReadAligned(pFile, nOffset, pDest, nMiddle);
            if (pFile->crcavail != 0 && pFile->crcstate == 2) {
                STORM_Crc32(pDest, nRead, &pFile->crc, 2);
                pFile->crcexpected = pFile->crcexpected + nRead;
            }
            if (nMiddle != nRead || (nRemaining -= nMiddle, nRemaining == 0)) {
                return nRead + nHead;
            }
            if (pFile->crcavail != 0 && pFile->crcstate != 1 &&
                pFile->crcexpected != nOffset + nMiddle) {
                pFile->crcstate = 1;
            }
            nTail = InternalReadAlignedSector(pFile, nOffset + nMiddle);
            if (0 < (int)nRemaining) {
                memmove(pDest + nMiddle, pFile->archive->sectorbuffer, nRemaining);
            }
            if (nRemaining < nTail) {
                nTail = nRemaining;
            }
            if (pFile->crcavail != 0 && pFile->crcstate == 2) {
                STORM_Crc32(pDest + nMiddle, nTail, &pFile->crc, 2);
                pFile->crcexpected = pFile->crcexpected + nTail;
            }
        }
        nResult = nMiddle + nHead + nTail;
    }
    return nResult;
}

// 1.14d mac: 00017484 AUDIOSTREAM::~AUDIOSTREAM[D2]
AUDIOSTREAM::~AUDIOSTREAM() {
    if (file != NULL) {
        if (--file->refcount == 0) {
            delete file;
        }
    }
    if (soundbuffer != NULL && soundbufferlocal != 0) {
        soundbuffer->Release();
    }
    m_link.Unlink();
}

// 1.14d mac: 000174ec REQUEST::~REQUEST[D2]
REQUEST::~REQUEST() {
    if (file != NULL) {
        if (--file->refcount == 0) {
            delete file;
        }
    }
    if (stream != NULL) {
        if (--stream->refcount == 0) {
            delete stream;
        }
    }
    m_link.Unlink();
}

// 1.14d mac: 003f05a4
static uint32_t s_nWaveChunkSize;
// The Storm option block (SSystem): the third dword is the size of one wave streaming chunk,
// the fourth asks for reads cut at sector boundaries.
extern uint32_t gnSSystemWaveBufferSize;
extern uint32_t gnSSystemAsyncReadSize;

struct SFileDsBufferDesc {
    uint32_t dwSize;
    uint32_t dwFlags;
    uint32_t dwBufferBytes;
    uint32_t dwReserved;
    void* pWaveFormat;
};

struct SFileWaveFormat {
    uint16_t wFormatTag;
    uint16_t nChannels;
    uint32_t nSamplesPerSec;
    uint32_t nAvgBytesPerSec;
    uint16_t nBlockAlign;
    uint16_t wBitsPerSample;
    uint16_t cbSize;
};

// 1.14d mac: 00012465
// Starts streaming a RIFF wave file out of an MPQ through a DirectSound buffer, the caller's
// or one made here.
BOOL Storm::Source::SFile::SFileDdaBeginEx(FILEREC* handle, uint32_t buffersize, uint32_t flags, uint32_t offset,
                     int32_t volume, int32_t pan, IDirectSoundBuffer* soundbuffer) {
    IDirectSoundBuffer* pBuffer = soundbuffer;
    DWORD dwErrCode;
    if (buffersize == 0) {
        dwErrCode = 0x57;
    } else if (s_pDirectSound == NULL) {
        dwErrCode = STORM_ERROR_NOT_INITIALIZED;
    } else {
        SFILE_LOCK();
        if (handle->dda != 0) {
            SFileDdaEnd(handle);
        }
        if (((s_dwDirectAccessFlags | flags) & 1) == 0 && (handle->handle != 0 || handle->archive == NULL)) {
            SErrSetLastError(STORM_ERROR_NOT_IN_ARCHIVE);
            SFILE_UNLOCK();
            return 0;
        }
        s_nWaveChunkSize = gnSSystemWaveBufferSize;
        if (s_nWaveChunkSize == 0) {
            gnSSystemWaveBufferSize = 0x4000;
            s_nWaveChunkSize = 0x4000;
        }
        if (s_pWaveBuffer == NULL) {
            s_pWaveBuffer = SMemAlloc(s_nWaveChunkSize, SFILE_FILE, 0xba3, 0);
        }
        ARCHIVEREC* pArchive = handle->archive;
        if (pArchive != NULL && (uint32_t)pArchive->nArchiveType < 2) {
            pArchive->nArchiveType = 2;
        }
        SFILE_UNLOCK();
        uint32_t nChunk = s_nWaveChunkSize;
        uint32_t nRemainder = (nChunk - 1) & buffersize;
        if (nRemainder != 0) {
            buffersize = (buffersize + nChunk) - nRemainder;
        }
        SFileSetFilePointer(handle, 0, NULL, 0);
        uint32_t nBufferSize = nChunk * 2;
        if (nChunk * 2 <= buffersize) {
            nBufferSize = buffersize;
        }
        int32_t aRiffHeader[3];
        if (SFileReadFileEx2(handle, aRiffHeader, 0xc, NULL, NULL, 0, NULL) != 0 && aRiffHeader[0] == 0x46464952 &&
            aRiffHeader[2] == 0x45564157) {
            int aChunk[2];
            aChunk[1] = 0;
            aChunk[0] = 0;
            uint32_t nFound = FindChunk(handle, 0x20746d66, aChunk);
            uint32_t nFormatSize = aChunk[0];
            SFileWaveFormat tFormat;
            if (nFound != 0 && nFormatSize > 0xf &&
                SFileReadFileEx2(handle, &tFormat, 0x10, NULL, NULL, 0, NULL) != 0 &&
                SFileSetFilePointer(handle, nFormatSize - 0x10, NULL, 1) != 0xFFFFFFFF) {
                tFormat.cbSize = 0;
                nFound = FindChunk(handle, 0x61746164, aChunk);
                int nDataOffset = aChunk[1];
                uint32_t nDataSize = aChunk[0];
                if (nFound != 0) {
                    uint32_t nStartPos = offset == 0 ? 0 : offset % nDataSize;
                    bool bOwnBuffer = pBuffer == NULL;
                    if (bOwnBuffer) {
                        SFileDsBufferDesc tDesc;
                        tDesc.dwReserved = 0;
                        tDesc.dwFlags = (flags & 0x60) | 0x80;
                        tDesc.dwSize = 0x14;
                        tDesc.pWaveFormat = &tFormat;
                        tDesc.dwBufferBytes = nBufferSize;
                        s_pDirectSound->CreateSoundBuffer(&tDesc, &pBuffer);
                        if (pBuffer == NULL) {
                            return 0;
                        }
                    }
                    if (volume != 0 && volume != 0x7fffffff) {
                        pBuffer->SetVolume(volume);
                    }
                    if (pan != 0 && pan != 0x7fffffff) {
                        pBuffer->SetPan(pan);
                    }
                    SFILE_LOCK();
                    AUDIOSTREAM* pStream = s_tStreamList.NewNode(LIST_LINK_BEFORE, 0, 0);
                    pStream->file = handle;
                    pStream->soundbuffersize = nBufferSize;
                    pStream->bytespersecond = tFormat.nAvgBytesPerSec;
                    pStream->loop = (flags >> 0x12) & 1;
                    pStream->fillstatus = FILL_UNREQUESTED;
                    pStream->waveheadersize = nDataOffset;
                    pStream->wavedatasize = nDataSize;
                    pStream->startingoffset = nStartPos;
                    pStream->playcursor = nStartPos;
                    pStream->writecursor = nStartPos;
                    pStream->volume = volume;
                    pStream->pan = pan;
                    pStream->soundbuffer = pBuffer;
                    pStream->soundbufferlocal = bOwnBuffer;
                    pStream->fillvalue = (tFormat.wBitsPerSample == 8) << 7;
                    pStream->refcount = 1;
                    if (handle != NULL) {
                        handle->refcount++;
                    }
                    pBuffer->SetCurrentPosition(0);
                    handle->dda = 1;
                    SFILE_UNLOCK();
                    CreateCdThread();
                    SetEvent(s_hCdEvent);
                    return 1;
                }
            }
        }
        dwErrCode = 0xd;
    }
    SErrSetLastError(dwErrCode);
    return 0;
}

typedef blast_out PFNBLASTWRITE;
typedef blast_in PFNBLASTREAD;

// What the blast decompressor's callbacks share: the destination (buffer, running offset) and
// the source (data at 0x0C, size at 0x14).
struct SFileBlastContext {
    uint8_t* pOutput;     // 0x00
    int nOutOffset;       // 0x04
    uint32_t nOutLimit;   // 0x08
    void* pInput;         // 0x0C
    uint32_t n10;         // 0x10
    uint32_t nInSize;     // 0x14
};

// 1.14d mac: 00015661
// Reads whole sectors, starting on a sector boundary, into pDstBuf: loads the sector offset table
// of a compressed file on first use, decrypts, and decompresses sector by sector. Returns the
// bytes made.
static uint32_t InternalReadAligned(FILEREC* file, uint32_t location, void* buffer,
                                                uint32_t bytes) {
    uint8_t* pDstBuf = (uint8_t*)buffer;
    ARCHIVEREC* pArchive = file->archive;
    uint32_t nResult;
    if ((location & (pArchive->sectorsize - 1)) != 0) {
        SErrSetLastError(0x57);
        return 0;
    }
    nResult = 0;
    if (bytes == 0) {
        return 0;
    }
    BLOCKENTRY* pBlock = file->block;
    uint8_t cCompress = (uint8_t)(pBlock->flags >> 8);
    if (cCompress != 0 && file->sectoroffsettablevalid == 0) {
        uint32_t nTableRead = 0;
        if (!ReadFileChecked(pBlock->offset, &pArchive->lastlocation, pArchive->handle, file->sectoroffsettable,
                                   file->sectors * 4 + 4, &nTableRead, pArchive->archivename)) {
            return 0;
        }
        if ((file->block->flags & MPQ_ENCRYPTED) != 0) {
            Decrypt(file->sectoroffsettable, nTableRead, file->key - 1);
        }
        uint32_t nIndex = 0;
        while (true) {
            if (file->sectors <= nIndex) {
                file->sectoroffsettablevalid = 1;
                pBlock = file->block;
                cCompress = (uint8_t)(pBlock->flags >> 8);
                break;
            }
            if (file->sectoroffsettable[nIndex] > file->sectoroffsettable[nIndex + 1]) {
                return 0;
            }
            nIndex++;
        }
    }

    uint8_t* pReadBuffer = pDstBuf;
    uint32_t nToRead = bytes;
    uint32_t nBaseOffset = location;
    if (cCompress != 0) {
        uint32_t nSector = file->archive->sectorsize;
        nBaseOffset = file->sectoroffsettable[location / nSector];
        nToRead = file->sectoroffsettable[(bytes + location) / nSector] - nBaseOffset;
        pReadBuffer = (uint8_t*)SMemAlloc(nToRead + 4, SFILE_FILE, 0x360, 0x10000000);
        pBlock = file->block;
    }
    nResult = bytes;
    uint32_t nBytesGot = 0;
    pArchive = file->archive;
    ReadFileChecked(pBlock->offset + nBaseOffset, &pArchive->lastlocation, pArchive->handle, pReadBuffer,
                          nToRead, &nBytesGot, pArchive->archivename);
    uint32_t dwFlags = file->block->flags;
    if (nBytesGot < nToRead) {
        if ((uint8_t)(dwFlags >> 8) == 0) {
            nResult = nBytesGot;
        } else {
            uint32_t nSector = file->archive->sectorsize;
            nResult = 0;
            uint32_t nIndex = location / nSector + 1;
            while (nIndex <= file->sectors) {
                if (nBytesGot < file->sectoroffsettable[nIndex] - nBaseOffset) {
                    break;
                }
                nResult += nSector;
                nIndex++;
            }
        }
    }
    if ((dwFlags & MPQ_ENCRYPTED) != 0) {
        uint32_t nSectors = file->sectors;
        uint32_t nSector = file->archive->sectorsize;
        uint32_t nIndex = location / nSector;
        if (nIndex < nSectors) {
            int nPos = 0;
            int nCountdown = -(int)(((nResult - 1) + nSector) / nSector);
            do {
                if (nCountdown == 0) {
                    break;
                }
                uint32_t nLength;
                if ((uint8_t)(file->block->flags >> 8) == 0) {
                    uint32_t nSectorSize = file->archive->sectorsize;
                    uint32_t nLeft = nResult - nPos;
                    if (nSectorSize < nLeft) {
                        nLeft = nSectorSize;
                    }
                    nLength = nLeft;
                    if (nIndex == nSectors - 1) {
                        uint32_t nTail = (nSectorSize - 1) & file->block->sizefile;
                        if (nTail != 0) {
                            nLength = nTail;
                            if (nLeft < nTail) {
                                nLength = nLeft;
                            }
                        }
                    }
                } else {
                    nLength = file->sectoroffsettable[nIndex + 1] - file->sectoroffsettable[nIndex];
                }
                Decrypt((uint32_t*)(pReadBuffer + nPos), nLength & 0xfffffffc, file->key + nIndex);
                nPos += nLength;
                nCountdown++;
                nIndex++;
                nSectors = file->sectors;
            } while (nIndex < nSectors);
        }
        dwFlags = file->block->flags;
    }
    if ((uint8_t)(dwFlags >> 8) != 0) {
        uint32_t nSectors = file->sectors;
        uint32_t nSector = file->archive->sectorsize;
        uint32_t nIndex = location / nSector;
        if (nIndex < nSectors) {
            int nCountdown = -(int)(((nResult - 1) + nSector) / nSector);
            int nSrcPos = 0;
            int nDstPos = 0;
            do {
                if (nCountdown == 0) {
                    break;
                }
                uint32_t nCompressedLen = file->sectoroffsettable[nIndex + 1] - file->sectoroffsettable[nIndex];
                bool bLast = nIndex == nSectors - 1;
                nIndex++;
                ARCHIVEREC* pMpq;
                uint32_t nExpected;
                if (bLast) {
                    pMpq = file->archive;
                    nExpected = pMpq->sectorsize;
                    uint32_t nFileSize = file->block->sizefile;
                    if (nFileSize == 0 || (nFileSize & (nExpected - 1)) != 0) {
                        nExpected = (nExpected - 1) & nFileSize;
                    }
                } else {
                    pMpq = file->archive;
                    nExpected = pMpq->sectorsize;
                }
                if (nCompressedLen < nExpected) {
                    uint32_t nMethod = file->block->flags & MPQ_COMPRESSEDMASK;
                    if (nMethod == MPQ_COMPRESSED_SCOMP) {
                        if (file->crcavail != 0 && file->crcstate != 1 &&
                            0x3f < pReadBuffer[nSrcPos]) {
                            file->crcstate = 1;
                        }
                        uint32_t nDestSize = nExpected;
                        if (SCompDecompress(pDstBuf + nDstPos, &nDestSize, pReadBuffer + nSrcPos, nCompressedLen,
                                            (uint32_t)pMpq->archivename) == 0) {
                            SErrDisplayError(0x85100083, file->archive->archivename, SERR_LINECODE_FILE, NULL, 0, 1);
                        }
                    } else if (nMethod == MPQ_COMPRESSED_PKWARE) {
                        pthread_mutex_lock(&s_tQueueLock.m_tMutex);
                        SFileBlastContext tContext;
                        tContext.pInput = pReadBuffer + nSrcPos;
                        tContext.nOutOffset = 0;
                        tContext.nOutLimit = 0xffffffff;
                        tContext.n10 = 0;
                        tContext.pOutput = pDstBuf + nDstPos;
                        tContext.nInSize = nCompressedLen;
                        blast((PFNBLASTREAD)SFILE_DecompressReadCallback, &tContext,
                              (PFNBLASTWRITE)SFILE_DecompressWriteCallback, &tContext);
                        pthread_mutex_unlock(&s_tQueueLock.m_tMutex);
                    }
                } else if (pReadBuffer != pDstBuf && 0 < (int)nExpected) {
                    memmove(pDstBuf + nDstPos, pReadBuffer + nSrcPos, nExpected);
                }
                nSrcPos += nCompressedLen;
                nDstPos += nExpected;
                nCountdown++;
                nSectors = file->sectors;
            } while (nIndex < nSectors);
        }
    }
    if (pReadBuffer != pDstBuf) {
        SMemFree(pReadBuffer, SFILE_FILE, 0x3cd, 0);
    }
    return nResult;
}

// What a request's completion pointer names: the function to call when a read is done.
struct SFileCompletion {
    void (*pfnComplete)(void* pBuffer, int nBytes, SFileCompletion* pCompletion);
};

// 1.14d mac: 00015e0c
// The I/O thread. Each pass signals the events left by cancelled requests, tops up the
// DirectSound streams (starting, refilling and finishing them), then picks the next request
// by urgency (a stream about to run dry, an urgent read, one that is due, else the nearest
// on the disc) and performs it, pacing plain reads to the byte budget.
static DWORD CdThreadProc(LPVOID pParam) {
    uint32_t nLastTick = GetTickCount();
    if (s_bCdThreadExit != 0) {
        s_bCdThreadExit = 0;
        return 0;
    }
    ARCHIVEREC* pLastArchive = NULL;
    uint32_t dwLastReadPos = 0;
    while (true) {
        uint32_t nNow = GetTickCount();
        uint32_t nDelay = 0;
        if (s_nAsyncBudget != 0) {
            nDelay = (s_nDataChunkSize * 1000) / s_nAsyncBudget;
        }
        SFILE_LOCK();
        SFileEventNode* pSignal = s_tCompletionList.Head();
        while (pSignal != NULL) {
            SetEvent(pSignal->hEvent);
            pSignal = s_tCompletionList.DeleteNode(pSignal);
        }
        if (s_bCdThreadDraining == 0) {
            AUDIOSTREAM* pStream = s_tStreamList.Head();
            while (pStream != NULL) {
                int nType = pStream->fillstatus;
                if (nType == 3) {
                    goto stream_end;
                }
                if (nType == FILL_PLAYING) {
                    if (pStream->wavedatasize + pStream->waveheadersize <= pStream->file->location) {
                        goto stream_end;
                    }
                    goto stream_refill;
                }
                goto stream_start;
            stream_end:
                if (pStream->loop == 0) {
                    int nPos = GetStreamPosition(pStream);
                    if (nPos != -1) {
                        if (pStream->playcursor < pStream->wavedatasize) {
                            if (s_nWaveChunkSize <= (uint32_t)(nPos - pStream->nextwrite) % pStream->soundbuffersize) {
                                DWORD nLockSize = pStream->soundbuffersize - pStream->nextwrite;
                                if (s_nWaveChunkSize < nLockSize) {
                                    nLockSize = s_nWaveChunkSize;
                                }
                                void* pLockPtr = NULL;
                                int nLock = pStream->soundbuffer->Lock(pStream->nextwrite, nLockSize, &pLockPtr, &nLockSize,
                                                                   NULL, NULL, 0);
                                if (nLock >= 0) {
                                    memset(pLockPtr, pStream->fillvalue, nLockSize);
                                    pStream->soundbuffer->Unlock();
                                    pStream->writecursor = pStream->writecursor + nLockSize;
                                    pStream->bytespastend = pStream->bytespastend + nLockSize;
                                    uint32_t nWrite = pStream->nextwrite + nLockSize;
                                    pStream->nextwrite = nWrite;
                                    if (pStream->soundbuffersize <= nWrite) {
                                        pStream->nextwrite = nWrite - pStream->soundbuffersize;
                                    }
                                }
                            }
                            pStream->fillstatus = 3;
                        } else {
                            pStream->soundbuffer->Stop();
                            pStream->fillstatus = 4;
                        }
                    }
                } else {
                    pStream->file->location = pStream->waveheadersize;
                    pStream->writecursor = 0;
                    pStream->bytespastend = 0;
                    nType = pStream->fillstatus;
                    goto stream_dispatch;
                }
                goto stream_next;
            stream_start:
                nType = pStream->fillstatus;
            stream_dispatch:
                if (nType == FILL_UNREQUESTED) {
                    uint32_t nInitialPos = pStream->startingoffset;
                    uint32_t nFileOffset = pStream->waveheadersize + nInitialPos;
                    FILEREC* pFile = pStream->file;
                    pFile->location = nFileOffset;
                    uint32_t nTotal = pStream->wavedatasize - nInitialPos;
                    if (pStream->soundbuffersize < nTotal) {
                        nTotal = pStream->soundbuffersize;
                    }
                    uint32_t nDone = 0;
                    if (gnSSystemAsyncReadSize != 0) {
                        nDone = s_nWaveChunkSize;
                        if (nTotal <= s_nWaveChunkSize) {
                            nDone = nTotal;
                        }
                        uint32_t nMisalign = (pFile->archive->sectorsize - 1) & (nDone + nFileOffset);
                        if (nMisalign == 0 || nDone <= nMisalign) {
                            nMisalign = 0;
                        }
                        nDone -= nMisalign;
                        IssueRequest(pFile, nFileOffset, NULL, NULL, pStream->soundbuffer, 0, pStream, nDone, 0, -2, 0, 1,
                                     0, NULL);
                        pFile = pStream->file;
                        nFileOffset = pFile->location + nDone;
                        pFile->location = nFileOffset;
                    }
                    if (nDone < nTotal) {
                        int nDelayMs = 0;
                        do {
                            uint32_t nThis = nTotal - nDone;
                            if (s_nWaveChunkSize < nThis) {
                                nThis = s_nWaveChunkSize;
                            }
                            IssueRequest(pFile, nFileOffset, NULL, NULL, pStream->soundbuffer, nDone, pStream, nThis,
                                         nDelayMs, -2, 0, 1, 0, NULL);
                            pFile = pStream->file;
                            nFileOffset = nThis + pFile->location;
                            pFile->location = nFileOffset;
                            nDelayMs += (s_nWaveChunkSize * 1000) / pStream->bytespersecond;
                            nDone += s_nWaveChunkSize;
                        } while (nDone < nTotal);
                    }
                    pStream->fillstatus = FILL_REQUESTED;
                    pStream->nextwrite = nDone % pStream->soundbuffersize;
                } else if (nType == FILL_PLAYING) {
                    goto stream_refill;
                }
                goto stream_next;
            stream_refill: {
                int nPos = GetStreamPosition(pStream);
                if (nPos != -1) {
                    uint32_t nWrite = pStream->nextwrite;
                    uint32_t nBufSize = pStream->soundbuffersize;
                    if (s_nWaveChunkSize <= (uint32_t)(nPos - nWrite) % nBufSize) {
                        uint32_t nLock = nBufSize - nWrite;
                        if (s_nWaveChunkSize < nLock) {
                            nLock = s_nWaveChunkSize;
                        }
                        FILEREC* pFile = pStream->file;
                        uint32_t nFilePos = pFile->location;
                        uint32_t nLength = (pStream->wavedatasize + pStream->waveheadersize) - nFilePos;
                        if (nLock < nLength) {
                            nLength = nLock;
                        }
                        if (gnSSystemAsyncReadSize != 0) {
                            uint32_t nTail = (pFile->archive->sectorsize - 1) & (nLength + nFilePos);
                            if (nTail != 0 && nTail < nLength) {
                                nLength -= nTail;
                            }
                        }
                        IssueRequest(pFile, nFilePos, NULL, NULL, pStream->soundbuffer, nWrite, pStream, nLength,
                                     ((nBufSize + s_nWaveChunkSize * -2) * 1000) / pStream->bytespersecond, -2, 0, 1,
                                     0, NULL);
                        pStream->file->location += nLength;
                        uint32_t nNewWrite = pStream->nextwrite + s_nWaveChunkSize;
                        pStream->nextwrite = nNewWrite;
                        if (pStream->soundbuffersize <= nNewWrite) {
                            pStream->nextwrite = nNewWrite - pStream->soundbuffersize;
                        }
                    }
                }
            }
            stream_next:
                pStream = s_tStreamList.Next(pStream);
            }
        }

        // Pick the next request.
        int nNow2 = GetTickCount();
        REQUEST* pRequest = s_tRequestQueue.Head();
        REQUEST* pBest = NULL;
        if (pRequest != NULL) {
            uint32_t nBestSeek = 0xffffffff;
            int nBest = 0x7fffffff;
            bool bDue = false;
            bool bPriority = false;
            bool bStream = false;
            do {
                TSLink<REQUEST>* pPrevLink = pRequest->m_link.m_prevlink;
                REQUEST* pPrev =
                    pPrevLink == &s_tRequestQueue.m_terminator ? NULL : (REQUEST*)pPrevLink;
                if (pRequest->bufferbegin == NULL || pPrev == NULL ||
                    pRequest->bufferbegin != pPrev->bufferbegin) {
                    int nDue = pRequest->requiredcompletiontime - nNow2;
                    if (nDue < 1000 && pRequest->stream != NULL && (!bStream || nDue < nBest)) {
                        bStream = true;
                        nBest = nDue;
                        pBest = pRequest;
                    }
                    if (!bStream) {
                        int nRequestPriority = pRequest->urgent;
                        if (0 < nRequestPriority && (!bPriority || nDue < nBest)) {
                            bPriority = true;
                            nBest = nDue;
                            pBest = pRequest;
                        }
                        if (!bPriority) {
                            if (nDue < 1000 && nDue < nBest) {
                                bDue = true;
                                pBest = pRequest;
                                nBest = nDue;
                            }
                            if (!bDue && (pBest == NULL || pBest->urgent <= nRequestPriority)) {
                                uint32_t nSeek = 0;
                                if (s_bSeekOptimization != 0) {
                                    ARCHIVEREC* pArchive = pRequest->file->archive;
                                    uint32_t nBase = 0;
                                    if (pArchive != NULL) {
                                        nBase = dwLastReadPos - pArchive->sectorsize;
                                        if (dwLastReadPos < pArchive->sectorsize || nBase == 0) {
                                            nBase = 0;
                                        }
                                    }
                                    nSeek = 0xfffffffe;
                                    if (pArchive == pLastArchive) {
                                        uint32_t nSeekPos = pRequest->approxarchivelocation;
                                        nSeek = nSeekPos - nBase;
                                        if (nSeekPos < nBase) {
                                            nSeek = nSeekPos + 0x8000000;
                                        }
                                    }
                                }
                                if (pBest != NULL && nRequestPriority <= pBest->urgent && nBestSeek <= nSeek) {
                                    if (nSeek != nBestSeek) {
                                        goto next_request;
                                    }
                                    if (nBest <= nDue) {
                                        goto next_request;
                                    }
                                }
                                nBest = nDue;
                                pBest = pRequest;
                                nBestSeek = nSeek;
                            }
                        }
                    }
                }
            next_request:
                pRequest = s_tRequestQueue.Next(pRequest);
            } while (pRequest != NULL);
            if (pBest != NULL) {
                if (!bPriority && !bStream && !bDue && nNow - nLastTick < nDelay) {
                    nDelay = (nLastTick - nNow) + nDelay;
                    SFILE_UNLOCK();
                    goto wait;
                }
                dwLastReadPos = pBest->approxarchivelocation;
                pLastArchive = pBest->file->archive;
                s_pCurrentRequest = pBest;
                s_tRequestQueue.UnlinkNode(pBest);
                SFILE_UNLOCK();

                // Perform it.
                REQUEST* pCurrent = s_pCurrentRequest;
                void** ppDest = &pCurrent->buffer;
                if (pCurrent->soundbuffer != NULL) {
                    ppDest = &s_pWaveBuffer;
                }
                void* pDest = *ppDest;
                if (pDest == NULL) {
                    pCurrent->bytesread = 0;
                } else {
                    FILEREC* pFile = pCurrent->file;
                    if (pFile->handle == 0) {
                        uint32_t nRead = InternalReadUnaligned((uint32_t)(uintptr_t)pDest, pCurrent->location, pFile,
                                                                pDest, pCurrent->bytestoread);
                        pCurrent = s_pCurrentRequest;
                        pCurrent->bytesread = nRead;
                        pFile = pCurrent->file;
                        if (pFile->crcavail != 0 && pFile->crcstate == 2 &&
                            pFile->crcexpected == pFile->block->sizefile) {
                            STORM_Crc32(NULL, 0, &pFile->crc, 4);
                            pCurrent = s_pCurrentRequest;
                            pCurrent->file->crcstate = 4;
                        }
                    } else {
                        SyncReadFile(pFile, pCurrent->location, pDest, pCurrent->bytestoread,
                                           &pCurrent->bytesread);
                        pCurrent = s_pCurrentRequest;
                    }
                }
                if (pCurrent->soundbuffer != NULL) {
                    if (pCurrent->bytesread == 0) {
                        if (pCurrent->bytestoread != 0) {
                            pCurrent->soundbuffer->Stop();
                            if (s_pCurrentRequest->stream != NULL) {
                                s_pCurrentRequest->stream->fillstatus = 4;
                            }
                        }
                    } else {
                        SFILE_LOCK();
                        DWORD nLockedSize;
                        int nLock = pCurrent->soundbuffer->Lock(pCurrent->soundbufferoffset, s_nWaveChunkSize,
                                                            &pCurrent->buffer, &nLockedSize, NULL, NULL, 0);
                        if (nLock >= 0 && nLockedSize == s_nWaveChunkSize) {
                            uint32_t nCopy = pCurrent->bytesread;
                            if (nLockedSize <= pCurrent->bytesread) {
                                nCopy = nLockedSize;
                            }
                            if (0 < (int)nCopy) {
                                memmove(pCurrent->buffer, s_pWaveBuffer, nCopy);
                            }
                            if (nCopy < nLockedSize) {
                                memset((uint8_t*)pCurrent->buffer + nCopy, pCurrent->stream->fillvalue,
                                       nLockedSize - nCopy);
                            }
                            pCurrent->soundbuffer->Unlock();
                            AUDIOSTREAM* pParent = pCurrent->stream;
                            uint32_t nBytePos = (pCurrent->location - pParent->waveheadersize) + nLockedSize;
                            pParent->writecursor = nBytePos;
                            uint32_t nDataSize = pParent->wavedatasize;
                            if (nDataSize <= nBytePos && nBytePos - nDataSize != 0) {
                                pParent->bytespastend = nBytePos - nDataSize;
                            }
                            if (pParent->fillstatus == FILL_REQUESTED) {
                                if (0x10000 < nDataSize) {
                                    nDataSize = 0x10000;
                                }
                                if (pParent->soundbuffersize <= nDataSize) {
                                    nDataSize = pParent->soundbuffersize;
                                }
                                if (nDataSize <= (pCurrent->location - pParent->waveheadersize) + pCurrent->bytestoread) {
                                    pParent->soundbuffer->Play(0, 0, 1);
                                    pCurrent->stream->fillstatus = FILL_PLAYING;
                                }
                            }
                        }
                        SFILE_UNLOCK();
                    }
                }
                SFileCompletion* pCompletion = (SFileCompletion*)s_pCurrentRequest->asyncparam;
                if (pCompletion != NULL && pCompletion->pfnComplete != NULL) {
                    FILEREC* pFile = s_pCurrentRequest->file;
                    if (pFile->crcavail != 0 && pFile->crcstate == 4 &&
                        pFile->crc != pFile->block->crc) {
                        SErrDisplayError(0x85100083, pFile->name, SERR_LINECODE_FILE, NULL, 0, 1);
                        pCompletion = (SFileCompletion*)s_pCurrentRequest->asyncparam;
                    }
                    pCompletion->pfnComplete(s_pCurrentRequest->bufferbegin,
                                             (int)s_pCurrentRequest->buffer +
                                                 (s_pCurrentRequest->bytesread -
                                                  (int)s_pCurrentRequest->bufferbegin),
                                             pCompletion);
                }
                HANDLE hEvent = s_pCurrentRequest->event;
                SFILE_LOCK();
                REQUEST* pDone = s_pCurrentRequest;
                if (pDone->autodelrequest != 0 && pDone != NULL) {
                    delete pDone;
                }
                s_pCurrentRequest = NULL;
                SFILE_UNLOCK();
                if (hEvent != 0) {
                    SetEvent(hEvent);
                }
                nLastTick = nNow;
                if (s_bCdThreadExit == 1) {
                    s_bCdThreadExit = 0;
                    return 0;
                }
                continue;
            }
        }
        // Nothing to do: sleep a quarter second or until woken.
        SFILE_UNLOCK();
        nDelay = 0xfa;
    wait:
        WaitForSingleObject(s_hCdEvent, nDelay);
        if (s_bCdThreadExit != 0) {
            s_bCdThreadExit = 0;
            return 0;
        }
    }
}

// The out-of-line instantiations of stpl.h's list templates this file's object holds, one
// set per record type (archive, request, file, completion event, stream), by the qualified
// name the compare tool pairs them with. The calls inside the file inline them; the originals
// are weak copies the linker kept from here.

template void TSLink<ARCHIVEREC>::Unlink();
template TSLink<ARCHIVEREC>* TSLink<ARCHIVEREC>::NextLink(int);
template void TSExplicitList<ARCHIVEREC,0>::UnlinkAll();
template void TSExplicitList<ARCHIVEREC,0>::LinkNode(ARCHIVEREC*, uint32_t, ARCHIVEREC*);
template ARCHIVEREC* TSExplicitList<ARCHIVEREC,0>::NewNode(uint32_t, uint32_t, uint32_t);
template ARCHIVEREC* TSExplicitList<ARCHIVEREC,0>::DeleteNode(ARCHIVEREC*);
template TSExplicitList<ARCHIVEREC,0>::~TSExplicitList();

template void TSLink<REQUEST>::Unlink();
template TSLink<REQUEST>* TSLink<REQUEST>::NextLink(int);
template void TSExplicitList<REQUEST,0>::UnlinkAll();
template void TSExplicitList<REQUEST,0>::LinkNode(REQUEST*, uint32_t, REQUEST*);
template REQUEST* TSExplicitList<REQUEST,0>::NewNode(uint32_t, uint32_t, uint32_t);
template REQUEST* TSExplicitList<REQUEST,0>::DeleteNode(REQUEST*);
template TSExplicitList<REQUEST,0>::~TSExplicitList();

template void TSLink<FILEREC>::Unlink();
template TSLink<FILEREC>* TSLink<FILEREC>::NextLink(int);
template void TSExplicitList<FILEREC,0>::UnlinkAll();
template void TSExplicitList<FILEREC,0>::LinkNode(FILEREC*, uint32_t, FILEREC*);
template FILEREC* TSExplicitList<FILEREC,0>::NewNode(uint32_t, uint32_t, uint32_t);
template FILEREC* TSExplicitList<FILEREC,0>::DeleteNode(FILEREC*);
template TSExplicitList<FILEREC,0>::~TSExplicitList();

template void TSLink<SFileEventNode>::Unlink();
template TSLink<SFileEventNode>* TSLink<SFileEventNode>::NextLink(int);
template void TSExplicitList<SFileEventNode,0>::UnlinkAll();
template void TSExplicitList<SFileEventNode,0>::LinkNode(SFileEventNode*, uint32_t, SFileEventNode*);
template SFileEventNode* TSExplicitList<SFileEventNode,0>::NewNode(uint32_t, uint32_t, uint32_t);
template SFileEventNode* TSExplicitList<SFileEventNode,0>::DeleteNode(SFileEventNode*);
template TSExplicitList<SFileEventNode,0>::~TSExplicitList();

template void TSLink<AUDIOSTREAM>::Unlink();
template TSLink<AUDIOSTREAM>* TSLink<AUDIOSTREAM>::NextLink(int);
template void TSExplicitList<AUDIOSTREAM,0>::UnlinkAll();
template void TSExplicitList<AUDIOSTREAM,0>::LinkNode(AUDIOSTREAM*, uint32_t, AUDIOSTREAM*);
template AUDIOSTREAM* TSExplicitList<AUDIOSTREAM,0>::NewNode(uint32_t, uint32_t, uint32_t);
template AUDIOSTREAM* TSExplicitList<AUDIOSTREAM,0>::DeleteNode(AUDIOSTREAM*);
template TSExplicitList<AUDIOSTREAM,0>::~TSExplicitList();

// 1.14d mac: 00016a2e TSExplicitList<ARCHIVEREC,0>::~TSExplicitList[D2]
// 1.14d mac: 000170de TSExplicitList<ARCHIVEREC,0>::UnlinkAll
// 1.14d mac: 00016d72 TSLink<ARCHIVEREC>::Unlink
// 1.14d mac: 00016db2 TSLink<ARCHIVEREC>::NextLink
// 1.14d mac: 00016b6a TSExplicitList<ARCHIVEREC,0>::LinkNode
// 1.14d mac: 00016a50 TSExplicitList<REQUEST,0>::~TSExplicitList[D2]
// 1.14d mac: 00017020 TSExplicitList<REQUEST,0>::UnlinkAll
// 1.14d mac: 00017068 TSLink<REQUEST>::Unlink
// 1.14d mac: 000170a8 TSLink<REQUEST>::NextLink
// 1.14d mac: 0001719c TSExplicitList<REQUEST,0>::LinkNode
// 1.14d mac: 00017126 TSExplicitList<REQUEST,0>::NewNode
// 1.14d mac: 00017210 TSExplicitList<REQUEST,0>::DeleteNode
// 1.14d mac: 00016a8e TSExplicitList<FILEREC,0>::~TSExplicitList[D2]
// 1.14d mac: 00016fd8 TSExplicitList<FILEREC,0>::UnlinkAll
// 1.14d mac: 00016cfc TSLink<FILEREC>::Unlink
// 1.14d mac: 00016d3c TSLink<FILEREC>::NextLink
// 1.14d mac: 00016c88 TSExplicitList<FILEREC,0>::LinkNode
// 1.14d mac: 00016bde TSExplicitList<FILEREC,0>::NewNode
// 1.14d mac: 00016ab0 TSExplicitList<SFileEventNode,0>::~TSExplicitList[D2]
// 1.14d mac: 00016f1a TSExplicitList<SFileEventNode,0>::UnlinkAll
// 1.14d mac: 00016f62 TSLink<SFileEventNode>::Unlink
// 1.14d mac: 00016fa2 TSLink<SFileEventNode>::NextLink
// 1.14d mac: 0001762c TSExplicitList<SFileEventNode,0>::LinkNode
// 1.14d mac: 000175b6 TSExplicitList<SFileEventNode,0>::NewNode
// 1.14d mac: 00017546 TSExplicitList<SFileEventNode,0>::DeleteNode
// 1.14d mac: 00016ad2 TSExplicitList<AUDIOSTREAM,0>::~TSExplicitList[D2]
// 1.14d mac: 00016ed2 TSExplicitList<AUDIOSTREAM,0>::UnlinkAll
// 1.14d mac: 00016de8 TSLink<AUDIOSTREAM>::Unlink
// 1.14d mac: 00016e28 TSLink<AUDIOSTREAM>::NextLink
// 1.14d mac: 00016e5e TSExplicitList<AUDIOSTREAM,0>::LinkNode
// 1.14d mac: 00016af4 TSExplicitList<AUDIOSTREAM,0>::NewNode
// 1.14d mac: 00017700 _GLOBAL__I_a

#endif  // D2_OS_MAC
