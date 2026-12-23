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

// Forward declarations
struct FILEREC;
struct IDirectSoundBuffer;
struct StormLinkStrc;

// A record's link into its list, unlinked by its destructor. AUDIOSTREAM and REQUEST derive from it, so it
// is destroyed after their own destructors' bodies and VC8 gives those the C++ EH frames the original has;
// their unwind funclets call this destructor out of line. The bodies are in SFile.cpp.
template<class T>
struct TSLinkedNode {
    /* 0x00 */ StormLinkStrc * m_prevlink; // the previous element's link, or the list's own terminator link
    /* 0x04 */ T * m_next; // the next element; negative = ~&terminator, end of list

    static void operator delete(void * p);
    ~TSLinkedNode();
};

// Storm's audio stream. The name is the 1.14d type tag .?AUAUDIOSTREAM@@ it is allocated with.
struct AUDIOSTREAM : TSLinkedNode<AUDIOSTREAM> {
    /* 0x08 */ struct FILEREC * pMpqFile; // source MPQ file record (compared as HSFILE)
    /* 0x0C */ uint32_t nWritePos; // write cursor into the circular DirectSound buffer; passed to IDirectSoundBuffer::Lock, advanced by bytes written and wrapped by nBufferSize
    /* 0x10 */ uint32_t dwAvgBytesPerSec; // WAVEFORMATEX.nAvgBytesPerSec parsed from the 'fmt ' chunk in SFileDdaBeginEx
    /* 0x14 */ uint32_t nNoCleanupFlag; // nFlags>>0x12 & 1
    /* 0x18 */ int nStreamType;
    /* 0x1C */ uint32_t nBytesPastEnd;
    /* 0x20 */ uint32_t nDataChunkOffset;
    /* 0x24 */ uint32_t nDataChunkSize;
    /* 0x28 */ uint32_t nInitialPos;
    /* 0x2C */ uint32_t nCurrentPos;
    /* 0x30 */ uint32_t nBytePos;
    /* 0x34 */ int lVolume; // DSB SetVolume/GetVolume (vtbl slots 15/6); 0x7fffffff = leave unchanged
    /* 0x38 */ int lPan; // DSB SetPan/GetPan (vtbl slots 16/7); 0x7fffffff = leave unchanged
    /* 0x3C */ struct IDirectSoundBuffer * pStream; // IDirectSoundBuffer created by IDirectSound::CreateSoundBuffer (vtbl+0x0c)
    /* 0x40 */ uint32_t nBufferSize;
    /* 0x44 */ uint32_t bAllocatedStream;
    /* 0x48 */ uint8_t bIs16Bit;
    /* 0x49 */ uint8_t field_0x49[3];
    /* 0x4C */ uint32_t nRefCount; // SFileDdaBeginEx sets 1; ADD [rec+0x4c],-1 / JNZ before every destroy

    ~AUDIOSTREAM();
};
