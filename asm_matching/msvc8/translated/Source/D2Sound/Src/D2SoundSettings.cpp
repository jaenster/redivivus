// The sound settings: the six values D2Sound reads from the registry and their getters and
// setters. The original compiled them as an object of their own, 00514b60..00514d9f on
// Windows, between the music object and the sound effects, with its own copy of the
// language-name table (0072f8fc) and its own .bss block (008817ac..008817c3). The 1.14d Mac
// keeps them apart as well (002e8120..002e849a), between D2SoundFast.cpp and D2SoundSmp.cpp.
// No string names the file; the name is descriptive.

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

static uint32_t g_nSoundMixerType = 0; D2_STATIC_GUARD(g_nSoundMixerType, "g_nSoundMixerType");
static uint32_t g_nSoundMasterVolume = 0; D2_STATIC_GUARD(g_nSoundMasterVolume, "g_nSoundMasterVolume");
static uint32_t g_nSoundMusicVolume = 0; D2_STATIC_GUARD(g_nSoundMusicVolume, "g_nSoundMusicVolume");
static uint32_t g_nSoundPositionalBias = 0; D2_STATIC_GUARD(g_nSoundPositionalBias, "g_nSoundPositionalBias");
static uint32_t g_nSoundNpcSpeech = 0; D2_STATIC_GUARD(g_nSoundNpcSpeech, "g_nSoundNpcSpeech");
static uint32_t g_nSoundOptionsMusic = 0; D2_STATIC_GUARD(g_nSoundOptionsMusic, "g_nSoundOptionsMusic");

namespace D2Sound { namespace Src { namespace D2SoundFast {

// 1.14d mac: 002e8120
// The Mac accepts a "Sound Mixer" value up to 3.
void __stdcall LoadRegistrySettings() {
    uint32_t dwRegValue;
    g_nSoundMusicVolume = 0x32;
    g_nSoundPositionalBias = 0x32;
    g_nSoundMixerType = 0;
    g_nSoundMasterVolume = 100;
    g_nSoundNpcSpeech = 2;
    g_nSoundOptionsMusic = 1;
    int bReadMasterVol = Storm::Source::SReg::SRegLoadValue("Diablo II", "Sound Mixer", 0, (int32_t*)&dwRegValue);
#if !defined(_WIN32) && D2_OS_MAC
#define SOUND_MIXER_TYPE_COUNT 4
#else
#define SOUND_MIXER_TYPE_COUNT 3
#endif
    if (bReadMasterVol && dwRegValue < SOUND_MIXER_TYPE_COUNT) {
      g_nSoundMixerType = dwRegValue;
    }

    bReadMasterVol = Storm::Source::SReg::SRegLoadValue("Diablo II", "Master Volume", 0, (int32_t*)&dwRegValue);
    if (bReadMasterVol && dwRegValue <= 0x64) {
      g_nSoundMasterVolume = dwRegValue;
    }

    bReadMasterVol = Storm::Source::SReg::SRegLoadValue("Diablo II", "Music Volume", 0, (int32_t*)&dwRegValue);
    if (bReadMasterVol && dwRegValue <= 0x64) {
      g_nSoundMusicVolume = dwRegValue;
    }

    bReadMasterVol = Storm::Source::SReg::SRegLoadValue("Diablo II", "Positional Bias", 0, (int32_t*)&dwRegValue);
    if (bReadMasterVol && dwRegValue <= 0x64) {
      g_nSoundPositionalBias = dwRegValue;
    }

    bReadMasterVol = Storm::Source::SReg::SRegLoadValue("Diablo II", "NPC Speech", 0, (int32_t*)&dwRegValue);
    if (bReadMasterVol && dwRegValue < 3) {
      g_nSoundNpcSpeech = dwRegValue;
    }

    bReadMasterVol = Storm::Source::SReg::SRegLoadValue("Diablo II", "Options Music", 0, (int32_t*)&dwRegValue);
    if (!(bReadMasterVol && dwRegValue <= 1)) {
      return;
    }

    g_nSoundOptionsMusic = dwRegValue;
}

// 1.14d mac: 002e829c
int32_t __stdcall GetSoundMixer() {
    return g_nSoundMixerType;
}

// 1.14d mac: 002e82ad D2Sound::Src::D2SoundFast::SetSoundMixer
int32_t __fastcall SetSoundMixer(int32_t nMixerType) {
    Storm::Source::SReg::SRegSaveValue("Diablo II", "Sound Mixer", 0, nMixerType);
    g_nSoundMixerType = nMixerType;
    return nMixerType;
}

// 1.14d mac: 002e82f1
int __stdcall GetMasterVolume() {
    return g_nSoundMasterVolume;
}

int32_t __fastcall SetMasterVolume(int32_t nVolume) {
    Storm::Source::SReg::SRegSaveValue("Diablo II", "Master Volume", 0, nVolume);
    g_nSoundMasterVolume = nVolume;
    return nVolume;
}

// 1.14d mac: 002e8346
int __stdcall GetMusicVolume() {
    return g_nSoundMusicVolume;
}

// 1.14d mac: 002e8357
int32_t __fastcall SetMusicVolume(int32_t nVolume) {
    Storm::Source::SReg::SRegSaveValue("Diablo II", "Music Volume", 0, nVolume);
    g_nSoundMusicVolume = nVolume;
    return nVolume;
}

// 1.14d mac: 002e839b
int __stdcall GetPositionalBias() {
    return g_nSoundPositionalBias;
}

int32_t __fastcall SetPositionalBias(int32_t nBias) {
    Storm::Source::SReg::SRegSaveValue("Diablo II", "Positional Bias", 0, nBias);
    g_nSoundPositionalBias = nBias;
    return nBias;
}

// 1.14d mac: 002e83f0
int __stdcall GetNpcSpeech() {
    return g_nSoundNpcSpeech;
}

int32_t __fastcall SetNpcSpeech(int32_t nNpcSpeech) {
    Storm::Source::SReg::SRegSaveValue("Diablo II", "NPC Speech", 0, nNpcSpeech);
    g_nSoundNpcSpeech = nNpcSpeech;
    return nNpcSpeech;
}

// 1.14d mac: 002e8445
int __stdcall GetOptionsMusic() {
    return g_nSoundOptionsMusic;
}

// 1.14d mac: 002e8456
int32_t __fastcall SetOptionsMusic(int32_t nOptionsMusic) {
    Storm::Source::SReg::SRegSaveValue("Diablo II", "Options Music", 0, nOptionsMusic);
    g_nSoundOptionsMusic = nOptionsMusic;
    return nOptionsMusic;
}

}}} // namespace D2Sound::Src::D2SoundFast