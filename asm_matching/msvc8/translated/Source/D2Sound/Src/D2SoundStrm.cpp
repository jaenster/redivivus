// The music stream: the ambient track tables, the stream buffer and the functions that play
// them. The original compiled them as an object of their own, 00514710..00514b5f on Windows,
// with its own copy of the language-name table (0072f838) ahead of the track tables and its own
// .bss block (00881794..008817ab). The 1.14d Mac binary names the file: FreeMusicBuffer
// (002e9921) and the out-of-line play step (002e9952) are in D2SoundStrm.cpp, and the other
// music functions follow them there (002e98dc..002e9cdf), apart from D2SoundFast.cpp.

#include "Source/D2Sound/Src/D2SoundFast.h"
#include "Source/D2Client/Game/Sound.h"
#include "Source/D2Client/Sound/Sound.h"
#include "Source/D2Hell/D2Hell.h"
#include "Source/D2Sound/D2SoundRoot.h"
#include "Source/D2Sound/Src/D2SoundSmp.h"
#include "Source/Fog/Fog.h"
#include "Source/D2Sound/D2Sound.globals.h"
#include "Source/D2Headers/d2_platform.h"
#include "Source/D2Sound/Sound.data.h"
#include "Source/D2Sound/Src/D2SoundFast.data.h"

#define DEFAULT_SECURITY_COOKIE 0xBB40E64E

namespace D2Sound { namespace Src { namespace D2SoundFast {
// The ambient count belongs to this file alone: the original keeps it file-static, which lets VC8
// keep the count read for the random pick live into the next scan (PlayNextAmbientSound).
static int gnAmbientSoundEntryCount = 0x8; D2_STATIC_GUARD(gnAmbientSoundEntryCount, "D2Sound::Src::D2SoundFast::gnAmbientSoundEntryCount");
D2AmbientSoundEntryStrc gAmbientSoundTable[8] = {
    { (char*)"data\\global\\music\\common\\options.wav", 0x0 },
    { (char*)"data\\global\\music\\act1\\caves.wav", 0x0 },
    { (char*)"data\\global\\music\\act1\\monastery.wav", 0x0 },
    { (char*)"data\\global\\music\\act1\\crypt.wav", 0x0 },
    { (char*)"data\\global\\music\\act2\\harem.wav", 0x0 },
    { (char*)"data\\global\\music\\act2\\tombs.wav", 0x0 },
    { (char*)"data\\global\\music\\act3\\spider.wav", 0x0 },
    { (char*)"data\\global\\music\\act3\\kurastsewer.wav", 0x0 }
}; D2_GLOBAL_GUARD(gAmbientSoundTable, "D2Sound::Src::D2SoundFast::gAmbientSoundTable");
D2AmbientSoundEntryStrc gaAmbientSoundEntryTable[8] = {
    { (char*)"data\\global\\music\\introedit.wav", 0x0 },
    { (char*)"data\\global\\music\\act5\\icecaves.wav", 0x0 },
    { (char*)"data\\global\\music\\act5\\xtemple.wav", 0x0 },
    { (char*)"data\\global\\music\\act2\\desert.wav", 0x0 },
    { (char*)"data\\global\\music\\act2\\sewer.wav", 0x0 },
    { (char*)"data\\global\\music\\act3\\kurast.wav", 0x0 },
    { (char*)"data\\global\\music\\act3\\kurastsewer.wav", 0x0 },
    { (char*)"data\\global\\music\\act4\\diablo.wav", 0x0 }
}; D2_GLOBAL_GUARD(gaAmbientSoundEntryTable, "D2Sound::Src::D2SoundFast::gaAmbientSoundEntryTable");
uint32_t gnAmbientSoundCount = 0x8; D2_GLOBAL_GUARD(gnAmbientSoundCount, "D2Sound::Src::D2SoundFast::gnAmbientSoundCount");
// The music stream buffer belongs to this file alone (00881794, beside its other statics): the
// original keeps it file-static, so VC8 may read it ahead of a store through an entry pointer
// (PlayNextAmbientSound). The Mac reaches it by direct PIC from the same unit too; the tree's
// Mac build still declares it in D2Sound.globals.h, so it stays external there.
#if defined(_WIN32) || !D2_OS_MAC
static D2SoundSmpStrc * gpMusicStreamBuffer = 0; D2_STATIC_GUARD(gpMusicStreamBuffer, "D2Sound::Src::D2SoundFast::gpMusicStreamBuffer");
#else
D2SoundSmpStrc * gpMusicStreamBuffer = 0; D2_GLOBAL_GUARD(gpMusicStreamBuffer, "D2Sound::Src::D2SoundFast::gpMusicStreamBuffer");
#endif
}}} // namespace D2Sound::Src::D2SoundFast
static uint32_t gnMusicEnabled = 0; D2_STATIC_GUARD(gnMusicEnabled, "gnMusicEnabled");
static uint32_t gbSoundFastPathActive = 0; D2_STATIC_GUARD(gbSoundFastPathActive, "gbSoundFastPathActive");
namespace D2Sound { namespace Src { namespace D2SoundFast {
uint32_t gnAmbientSoundLanguageCode = 0; D2_GLOBAL_GUARD(gnAmbientSoundLanguageCode, "D2Sound::Src::D2SoundFast::gnAmbientSoundLanguageCode");
uint32_t gbAmbientSoundLangInitialized = 0; D2_GLOBAL_GUARD(gbAmbientSoundLangInitialized, "D2Sound::Src::D2SoundFast::gbAmbientSoundLangInitialized");

#if !defined(_WIN32) && D2_OS_MAC
// The 1.14d Mac counts the ambient tables at compile time: the two-count check folds away and
// the index check compares against 8.
#define SOUND_AMBIENT_ENTRY_COUNT ((int32_t)(sizeof(gaAmbientSoundEntryTable) / sizeof(gaAmbientSoundEntryTable[0])))
#endif

// 1.14d mac: 002e9c5b
static D2AmbientSoundEntryStrc * sGetAmbientSoundEntry(int32_t nIndex) {
    if (!gbAmbientSoundLangInitialized) {
      gbAmbientSoundLangInitialized = 1;
      gnAmbientSoundLanguageCode = GetLanguageCode();
    }
#if !defined(_WIN32) && D2_OS_MAC
    if (!(nIndex < SOUND_AMBIENT_ENTRY_COUNT)) {
      Fog::Src::ErrorManager::UnrecoverableInternalErrorHalt("", Fog::Src::ErrorManager::GetInstructionPointer(), 0x53);
      exit(-1);
    }

    D2AmbientSoundEntryStrc* pAmbientEntry = gaAmbientSoundEntryTable;
    if (!gnAmbientSoundLanguageCode) {
      pAmbientEntry = gAmbientSoundTable;
    }

    return pAmbientEntry + nIndex;
#else
    if (gnAmbientSoundEntryCount != gnAmbientSoundCount) {
      Fog::Src::ErrorManager::UnrecoverableInternalErrorHalt("", Fog::Src::ErrorManager::GetInstructionPointer(), 0x52);
      exit(-1);
    }

    {
      D2AmbientSoundEntryStrc* pAmbientEntry;
      if (!(nIndex < gnAmbientSoundEntryCount)) {
        Fog::Src::ErrorManager::UnrecoverableInternalErrorHalt("", Fog::Src::ErrorManager::GetInstructionPointer(), 0x53);
        exit(-1);
      }

      pAmbientEntry = gaAmbientSoundEntryTable + nIndex;
      if (gnAmbientSoundLanguageCode) {
        return pAmbientEntry;
      }

      pAmbientEntry = gAmbientSoundTable + nIndex;
      return pAmbientEntry;
    }
#endif
}

}}} // namespace D2Sound::Src::D2SoundFast
namespace D2Sound { namespace Sound {

// The music buffer's setup and teardown sit in this file's address run in both builds
// (00514780/005147b0 between sGetAmbientSoundEntry and the play step; the Mac's 002e9921 in
// the same unit as StopMusic), the only writers of the file-static stream buffer.
void __fastcall InitMusicBuffer(BOOL bSoundInBackground) {
    // Static local variables (originally global data)
    static uint32_t gnMusicBufferSize; D2_STATIC_GUARD_BSS(gnMusicBufferSize, "D2Sound::Sound::InitMusicBuffer::gnMusicBufferSize");

    gnMusicBufferSize = bSoundInBackground;
    IDirectSound* pArchive = GetDirectSoundDevice();
    Storm::Source::SFile::SFileDdaInitialize(pArchive);
    Src::D2SoundFast::gpMusicStreamBuffer = Src::D2SoundSmp::CallSounds(1, gnMusicBufferSize);
}

// 1.14d mac: 002e9921
void __stdcall FreeMusicBuffer() {
    if (Src::D2SoundFast::gpMusicStreamBuffer) {
      Src::D2SoundSmp::Free(Src::D2SoundFast::gpMusicStreamBuffer);
      Src::D2SoundFast::gpMusicStreamBuffer = 0;
    }

    Storm::Source::SFile::SFileDdaDestroy();
}

}} // namespace D2Sound::Sound
namespace D2Sound { namespace Src { namespace D2SoundFast {

#if defined(_WIN32) || !D2_OS_MAC
// The music stream's play step. The Mac keeps it out of line (002e9952, below);
// Windows expands it in PlayNextAmbientSound, and 005147d0 is its uncalled out-of-line copy.
inline BOOL __fastcall PlayMusicFile(char * szFile, int32_t bIsLooping) {
    if (gpMusicStreamBuffer && D2SoundSmp::GetEffectiveVolume() && !D2SoundSmp::IsStreaming(gpMusicStreamBuffer) && szFile) {
      D2SoundSmp::D2SoundSmpReset(gpMusicStreamBuffer);
      D2SoundSmp::SetVolume(gpMusicStreamBuffer, 0x6e);
      if (D2SoundSmp::OpenAndStreamFile(gpMusicStreamBuffer, szFile, 0, bIsLooping)) {
        return 1;
      }
    }

    return 0;
}
#else
}}} // namespace D2Sound::Src::D2SoundFast
namespace D2Sound { namespace Src { namespace D2SoundStrm {

using D2SoundFast::gpMusicStreamBuffer;

// 1.14d mac: 002e9952
BOOL PlayMusicFile(char * szFile, int32_t bIsLooping) {
    if (gpMusicStreamBuffer && D2SoundSmp::GetEffectiveVolume() && !D2SoundSmp::IsStreaming(gpMusicStreamBuffer) && szFile) {
      D2SoundSmp::D2SoundSmpReset(gpMusicStreamBuffer);
      D2SoundSmp::SetVolume(gpMusicStreamBuffer, 0x6e);
      if (D2SoundSmp::OpenAndStreamFile(gpMusicStreamBuffer, szFile, 0, bIsLooping)) {
        return 1;
      }
    }

    return 0;
}

}}} // namespace D2Sound::Src::D2SoundStrm
namespace D2Sound { namespace Src { namespace D2SoundFast {
using D2SoundStrm::PlayMusicFile;
#endif

// 1.14d mac: 002e9ac4
BOOL __stdcall IsAmbientStreaming() {
    if (gpMusicStreamBuffer) {
      uint32_t bIsStreaming;
      bIsStreaming = D2SoundSmp::IsStreaming(gpMusicStreamBuffer);
      if (bIsStreaming) {
        return 1;
      }
    }

    return 0;
}

#if !defined(_WIN32) && D2_OS_MAC
// Inlined on the 1.14d Mac (SetMusicEnabled 002e9a28, PlayNextAmbientSound 002e9af1):
// eight sGetAmbientSoundEntry calls.
void __stdcall ResetAmbientSoundFlags() {
    for (int i = 0; i < SOUND_AMBIENT_ENTRY_COUNT; i++) {
      sGetAmbientSoundEntry(i)->bPlayed = 0;
    }
}
#else
void __stdcall ResetAmbientSoundFlags() {
    int i = 0;
    if (gnAmbientSoundEntryCount <= 0) {
      return;
    }

    DWORD dwLangCode = gnAmbientSoundLanguageCode;

    do {
      D2AmbientSoundEntryStrc* pEntry;
      if (!gbAmbientSoundLangInitialized) {
        gbAmbientSoundLangInitialized = 1;
        dwLangCode = GetLanguageCode();
        gnAmbientSoundLanguageCode = dwLangCode;
      }
      if (gnAmbientSoundEntryCount != gnAmbientSoundCount) {
        Fog::Src::ErrorManager::UnrecoverableInternalErrorHalt("", Fog::Src::ErrorManager::GetInstructionPointer(), 0x52);
        exit(-1);
      }
      if (i >= gnAmbientSoundEntryCount) {
        Fog::Src::ErrorManager::UnrecoverableInternalErrorHalt("", Fog::Src::ErrorManager::GetInstructionPointer(), 0x53);
        exit(-1);
      }

      pEntry = gaAmbientSoundEntryTable + i;
      if (!dwLangCode) {
        pEntry = gAmbientSoundTable + i;
      }

      i++;
      pEntry->bPlayed = 0;
    } while (i < gnAmbientSoundEntryCount);
}
#endif

// 1.14d mac: 002e9a28
void __fastcall SetMusicEnabled(int32_t nEnabled) {
    if (nEnabled && !gnMusicEnabled) {
      ResetAmbientSoundFlags();
      gbSoundFastPathActive = 1;
    }

    gnMusicEnabled = nEnabled;
}

// 1.14d mac: 002e9cce
BOOL __stdcall GetMusicEnabled() {
    return gnMusicEnabled;
}

// 1.14d mac: 002e99e9 D2Sound::Src::D2SoundFast::StopMusic
void __stdcall StopMusic() {
    if (!gpMusicStreamBuffer) {
      return;
    }

    gnMusicEnabled = 0;
    uint32_t bIsStreaming = D2SoundSmp::IsStreaming(gpMusicStreamBuffer);
    if (!bIsStreaming) {
      return;
    }

    D2SoundSmp::Stop(gpMusicStreamBuffer);
}

// 1.14d mac: 002e9a73
void __stdcall FadeOutMusic() {
    if (!gpMusicStreamBuffer) {
      return;
    }

    gnMusicEnabled = 0;
    uint32_t bIsStreaming = D2SoundSmp::IsStreaming(gpMusicStreamBuffer);
    if (!bIsStreaming) {
      return;
    }

    D2SoundSmp::StartFade(gpMusicStreamBuffer, 0, 200);
}

#if !defined(_WIN32) && D2_OS_MAC
// 1.14d mac: 002e9af1
// The ambient count is the compile-time 8 and the play step is PlayMusicFile.
int __stdcall PlayNextAmbientSound() {
    D2AmbientSoundEntryStrc* pAmbientEntry;
    int32_t nAmbientIdx;
    EnterCriticalSection(&gSoundSmpCs);
    if (!gpMusicStreamBuffer || !D2SoundSmp::GetEffectiveVolume() || gpMusicStreamBuffer && D2SoundSmp::IsStreaming(gpMusicStreamBuffer)) {
      LeaveCriticalSection(&gSoundSmpCs);
      return 0;
    }

    bool bResetDone = false;
    while (true) {
      for (nAmbientIdx = 0; nAmbientIdx < SOUND_AMBIENT_ENTRY_COUNT; nAmbientIdx++) {
        if (!sGetAmbientSoundEntry(nAmbientIdx)->bPlayed) {
          goto play_unplayed_track;
        }
      }
      if (bResetDone) {
        gnMusicEnabled = 0;
        LeaveCriticalSection(&gSoundSmpCs);
        return 0;
      }

      ResetAmbientSoundFlags();
      bResetDone = true;
      play_unplayed_track:
      if (gbSoundFastPathActive) {
        pAmbientEntry = sGetAmbientSoundEntry(0);
        gbSoundFastPathActive = 0;
      } else {
        int nRandIdx = rand() % SOUND_AMBIENT_ENTRY_COUNT;
        pAmbientEntry = sGetAmbientSoundEntry(nRandIdx);
        while (pAmbientEntry->bPlayed) {
          nRandIdx++;
          if (nRandIdx >= SOUND_AMBIENT_ENTRY_COUNT) {
            nRandIdx = 0;
          }

          pAmbientEntry = sGetAmbientSoundEntry(nRandIdx);
        }
      }

      pAmbientEntry->bPlayed = 1;
      if (PlayMusicFile(pAmbientEntry->szFilename, 0)) {
        LeaveCriticalSection(&gSoundSmpCs);
        return 1;
      }
    }
}
#else
int __stdcall PlayNextAmbientSound() {
    D2AmbientSoundEntryStrc* pAmbientEntry;
    int32_t nAmbientIdx;
    EnterCriticalSection(&gSoundSmpCs);
    if (!gpMusicStreamBuffer || !D2SoundSmp::GetEffectiveVolume() || gpMusicStreamBuffer && D2SoundSmp::IsStreaming(gpMusicStreamBuffer)) {
      LeaveCriticalSection(&gSoundSmpCs);
      return 0;
    }

    BOOL bResetDone = FALSE;
    while (true) {
      for (nAmbientIdx = 0; nAmbientIdx < gnAmbientSoundEntryCount; nAmbientIdx++) {
        pAmbientEntry = sGetAmbientSoundEntry(nAmbientIdx);
        if (!pAmbientEntry->bPlayed) {
          goto play_unplayed_track;
        }
      }
      if (bResetDone) {
        gnMusicEnabled = 0;
        LeaveCriticalSection(&gSoundSmpCs);
        return 0;
      }

      ResetAmbientSoundFlags();
      bResetDone = TRUE;
      play_unplayed_track:
      if (gbSoundFastPathActive) {
        pAmbientEntry = sGetAmbientSoundEntry(0);
        gbSoundFastPathActive = 0;
      } else {
        int nRandIdx = rand() % gnAmbientSoundEntryCount;
        while (true) {
          if (!gbAmbientSoundLangInitialized) {
            gbAmbientSoundLangInitialized = 1;
            gnAmbientSoundLanguageCode = GetLanguageCode();
          }
          if (gnAmbientSoundEntryCount != gnAmbientSoundCount) {
            Fog::Src::ErrorManager::UnrecoverableInternalErrorHalt("", Fog::Src::ErrorManager::GetInstructionPointer(), 0x52);
            exit(-1);
          }
          if (nRandIdx >= gnAmbientSoundEntryCount) {
            Fog::Src::ErrorManager::UnrecoverableInternalErrorHalt("", Fog::Src::ErrorManager::GetInstructionPointer(), 0x53);
            exit(-1);
          }
          if (gnAmbientSoundLanguageCode) {
            pAmbientEntry = &gaAmbientSoundEntryTable[nRandIdx];
          } else {
            pAmbientEntry = &gAmbientSoundTable[nRandIdx];
          }
          if (!pAmbientEntry->bPlayed) {
            break;
          }
          if (++nRandIdx >= gnAmbientSoundEntryCount) {
            nRandIdx = 0;
          }
        }
      }

      pAmbientEntry->bPlayed = 1;
      if (PlayMusicFile(pAmbientEntry->szFilename, 0)) {
        LeaveCriticalSection(&gSoundSmpCs);
        return 1;
      }
    }
}
#endif

}}} // namespace D2Sound::Src::D2SoundFast