// Streaming PCM output for the video shims, on waveOut.
//
// The originals played their audio through DirectSound (BinkOpenDirectSound,
// Smacker's SmackSoundUseDirectSound). What the game observes of that is only
// that the sound plays in step with the frames; the device route is private to
// the DLL. waveOut gives the shim the one thing it needs for that - a sample
// clock (waveOutGetPosition) the frame pacing can follow - with far less state
// than a DirectSound streaming buffer, and it mixes with the game's own
// DirectSound output on every Windows since XP.
//
// The modern macOS build plays the same blocks through an SDL3 audio stream on the default
// device, beside the game's own sound; the clock is what the stream has handed the device.
// SDL's audio subsystem stays up from the first stream to the process's exit (d2_pcmout.cpp).
#pragma once

#include <stdint.h>
#if !defined(_WIN32)
struct SDL_AudioStream;
#else
#include <windows.h>
#include <mmsystem.h>
#endif

class D2PcmOut {
public:
    D2PcmOut() = default;
    ~D2PcmOut() { Close(); }
    D2PcmOut(const D2PcmOut&) = delete;
    D2PcmOut& operator=(const D2PcmOut&) = delete;

    // 16-bit signed interleaved PCM at this rate and channel count.
    bool Open(int nSampleRate, int nChannels);
    void Close();
#if !defined(_WIN32)
    bool IsOpen() const { return m_pStream != nullptr; }
#else
    bool IsOpen() const { return m_hWave != nullptr; }
#endif

    // Queues a block; returns false when the device refused it.
    bool Write(const int16_t* pSamples, int nFrames);

    // Samples played so far, as milliseconds; -1 when nothing has been queued
    // or the device is closed.
    double PositionMs() const;
    // True while queued blocks are still playing.
    bool IsPlaying() const;

private:
#if !defined(_WIN32)
    SDL_AudioStream* m_pStream = nullptr;
    int m_nRate = 0;
    int m_nChannels = 0;
    uint64_t m_nQueuedFrames = 0;
#else
    struct Block {
        WAVEHDR hdr;
        Block* pNext;
    };
    void Reap();

    HWAVEOUT m_hWave = nullptr;
    int m_nRate = 0;
    int m_nChannels = 0;
    Block* m_pBlocks = nullptr;
    uint64_t m_nQueuedFrames = 0;
#endif
};
