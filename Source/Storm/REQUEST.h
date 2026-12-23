#pragma once
#if defined(D2_MODULE_LIBRARIES) && defined(D2_MODULE_STRICT) && !defined(D2_GATE_FROM_ROOT) && !defined(D2_SEES_Storm)
#error "Storm header included by a module that may not use Storm (original DLL import graph; see module-gates.tsv)"
#endif
#if defined(D2_MODULE_LIBRARIES) && defined(D2_MODULE_STRICT) && !defined(D2_GATE_FROM_ROOT) && !defined(D2_MODULE_Storm) && !defined(D2_LOADS_Storm)
#error "internal Storm header included from another module; include Storm's public header (see module-gates.tsv)"
#endif

#include <cstdint>
#include <cstddef>
#include <cstdio>
#include <cstdarg>
#include "Source/D2Headers/d2_platform.h"
#include "Source/Storm/AUDIOSTREAM.h"

// Forward declarations
struct D2StormAsyncCompletionStrc;

// Storm's queued file read. The name is the 1.14d type tag .?AUREQUEST@@ it is allocated with.
// Packed to 4 on every 64-bit target, Windows included: the pointer after nStreamPos then sits at +0x4c.
#if !defined(_WIN32) || defined(_WIN64)
#pragma pack(push, 4)
#endif
struct REQUEST : TSLinkedNode<REQUEST> {
    /* 0x08 */ HANDLE hCompletionEvent; // caller's completion event HANDLE; SetEvent on completion or cancellation
    /* 0x0C */ struct FILEREC * pFile; // file record the request reads; SFILE_ReleaseFileHandle drops its nRefCount (+0x144) and frees it at 0 (asm 0041a04a)
    /* 0x10 */ int nFilePos; // base file position / chunk start offset
    /* 0x14 */ uint32_t nSeekFilePos; // absolute file byte position used for seek-order scheduling (CheckRequests)
    /* 0x18 */ int dwDueTick; // GetTickCount() + caller timeout (IssueRequest 00419852-00419861); CheckRequests ranks by due tick minus now (0041a514)
    /* 0x1C */ int bUrgent; // nonzero caps the scheduler's time-to-due at 1000 ms (0041a51a); set by IssueRequest (0041986d) and SetRequestUrgentByBuffer (0041a919)
    /* 0x20 */ void * pChunkWritePtr; // write position of the current chunk
    /* 0x24 */ void * pReadBufferBase; // start of the caller's buffer (IssueRequest)
    /* 0x28 */ struct IDirectSoundBuffer * pStream; // IDirectSoundBuffer; +0x2c=Lock, +0x4c=Unlock, +0x48=Stop
    /* 0x2C */ uint32_t nStreamPos; // stream read position param
    /* 0x30 */ struct AUDIOSTREAM * pParentStream; // owning audio stream record; index 0xf = its pStream, 0x12 byte = bIs16Bit
    /* 0x34 */ int nBytesToRead; // requested byte count; read length passed to the read at 0041a6a1/0041a70a
    /* 0x38 */ uint32_t bAutoFree; // nonzero: CdThreadProc releases and SMemFrees the request after completion (0041a7e2-0041a7f9)
    /* 0x3C */ uint32_t nChunkBytesRead; // bytes read for the current chunk (CdThreadProc)
    /* 0x40 */ struct D2StormAsyncCompletionStrc * pCompletion; // optional completion object; IssueRequest stores its last argument here

    ~REQUEST();
};
#if !defined(_WIN32) || defined(_WIN64)
#pragma pack(pop)
#endif
