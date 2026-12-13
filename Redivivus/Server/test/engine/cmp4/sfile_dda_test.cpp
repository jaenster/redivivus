// Redivivus' own code, not recovered from any Blizzard binary.
//
// Storm's DirectSound streaming (SFileDda*, SFILE.CPP) against a DirectSound of the test's own:
// SFileDdaBeginEx parses the RIFF chunks of a WAVE file stored in a hand-built MPQ, asks the
// device for a buffer of the rounded size, and the CD thread (CheckAudioStreams) fills it in
// 0x4000-byte chunks, starts it once the first chunk is in, pads the tail with silence (0x80 for
// 8-bit, 0 for 16-bit), loops when asked to and stops when the play cursor passes the end. The
// expected bytes are the WAVE's samples; the sizes and flags are the 1.14d constants.
#include "Source/D2Sound/DSoundInterfaces.h"
#include "Source/Storm/Source/SFile.h"
#include "Source/Storm/Source/SFile.data.h"
#include "Source/Storm/D2MPQFileStrc.h"
#include "Source/Storm/WindowHandle.h"
#include "Redivivus/Server/test/engine/cmp4/cmp4_mpq.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <vector>

namespace cmp4_dda {

namespace F = Storm::Source::SFile;
using namespace cmp4_mpq;

// A sound buffer that keeps its bytes and counts what Storm asked of it. The CD thread writes
// between Lock and Unlock, so the test reads under the same critical section.
struct FakeBuffer : IDirectSoundBuffer {
    CRITICAL_SECTION cs;
    std::vector<uint8_t> v;
    volatile LONG nPlayCursor = 0;
    volatile LONG nPlays = 0;
    volatile LONG nStops = 0;
    volatile LONG nReleases = 0;
    volatile LONG nLocks = 0;
    LONG nVolume = 0;
    LONG nPan = 0;
    LONG nSetVolume = 0;
    LONG nSetPan = 0;
    LONG nDeviceVolume = -1234;
    LONG nDevicePan = 77;
    DWORD nSetPosition = 0xFFFFFFFF;

    explicit FakeBuffer(uint32_t nSize) : v(nSize, 0x11) {
        InitializeCriticalSection(&cs);
    }
    ~FakeBuffer() {
        DeleteCriticalSection(&cs);
    }
    HRESULT __stdcall QueryInterface(GUID *, void **) override { return -1; }
    ULONG __stdcall AddRef() override { return 1; }
    ULONG __stdcall Release() override { nReleases++; return 0; }
    HRESULT __stdcall GetCaps(void *) override { return 0; }
    HRESULT __stdcall GetCurrentPosition(DWORD * pPlay, DWORD * pWrite) override {
        *pPlay = (DWORD)nPlayCursor;
        if (pWrite) {
            *pWrite = (DWORD)nPlayCursor;
        }
        return 0;
    }
    HRESULT __stdcall GetFormat() override { return 0; }
    HRESULT __stdcall GetVolume(LONG * p) override { *p = nDeviceVolume; return 0; }
    HRESULT __stdcall GetPan(LONG * p) override { *p = nDevicePan; return 0; }
    HRESULT __stdcall GetFrequency() override { return 0; }
    HRESULT __stdcall GetStatus(DWORD * p) override { *p = 0; return 0; }
    HRESULT __stdcall Initialize() override { return 0; }
    HRESULT __stdcall Lock(DWORD nOffset, DWORD nBytes, void ** pp1, DWORD * pn1, void ** pp2, DWORD * pn2, DWORD) override {
        if (nOffset + nBytes > v.size()) {
            return -1;
        }
        EnterCriticalSection(&cs);
        nLocks++;
        *pp1 = &v[nOffset];
        *pn1 = nBytes;
        if (pp2) {
            *pp2 = nullptr;
        }
        if (pn2) {
            *pn2 = 0;
        }
        return 0;
    }
    HRESULT __stdcall Play(DWORD, DWORD, DWORD nFlags) override {
        // DSBPLAY_LOOPING (1): the buffer is circular.
        if (nFlags == 1) {
            nPlays++;
        }
        return 0;
    }
    HRESULT __stdcall SetCurrentPosition(DWORD n) override { nSetPosition = n; return 0; }
    HRESULT __stdcall SetFormat(void *) override { return 0; }
    HRESULT __stdcall SetVolume(LONG n) override { nVolume = n; nSetVolume++; return 0; }
    HRESULT __stdcall SetPan(LONG n) override { nPan = n; nSetPan++; return 0; }
    HRESULT __stdcall SetFrequency() override { return 0; }
    HRESULT __stdcall Stop() override { nStops++; return 0; }
    HRESULT __stdcall Unlock(void *, DWORD, void *, DWORD) override {
        LeaveCriticalSection(&cs);
        return 0;
    }
    HRESULT __stdcall Restore() override { return 0; }

    std::vector<uint8_t> Bytes(uint32_t nFrom, uint32_t nLen) {
        EnterCriticalSection(&cs);
        std::vector<uint8_t> r(v.begin() + nFrom, v.begin() + nFrom + nLen);
        LeaveCriticalSection(&cs);
        return r;
    }
};

// A device that hands out one prepared buffer and keeps the description it was asked for.
struct FakeDevice : IDirectSound {
    FakeBuffer * pNext = nullptr;
    int nCreates = 0;
    DWORD dwFlags = 0;
    DWORD dwBufferBytes = 0;
    WAVEFORMATEX tFormat = {};

    HRESULT __stdcall QueryInterface(GUID *, void **) override { return -1; }
    ULONG __stdcall AddRef() override { return 1; }
    ULONG __stdcall Release() override { return 0; }
    HRESULT __stdcall CreateSoundBuffer(void * pDesc, void ** pp, void *) override {
        const DSBUFFERDESC * d = (const DSBUFFERDESC *)pDesc;
        nCreates++;
        dwFlags = d->dwFlags;
        dwBufferBytes = d->dwBufferBytes;
        tFormat = *d->lpwfxFormat;
        *pp = pNext;
        return pNext ? 0 : -1;
    }
    HRESULT __stdcall GetCaps(void *) override { return 0; }
    HRESULT __stdcall DuplicateSoundBuffer() override { return 0; }
    HRESULT __stdcall SetCooperativeLevel(HWND, DWORD) override { return 0; }
    HRESULT __stdcall Compact() override { return 0; }
    HRESULT __stdcall GetSpeakerConfig() override { return 0; }
    HRESULT __stdcall SetSpeakerConfig() override { return 0; }
    HRESULT __stdcall Initialize() override { return 0; }
};

template<class Pred>
bool WaitFor(Pred pred) {
    for (int i = 0; i < 1000; i++) {
        if (pred()) {
            return true;
        }
        Sleep(5);
    }
    return pred();
}

bool AllAre(const std::vector<uint8_t> & v, uint8_t b) {
    for (size_t i = 0; i < v.size(); i++) {
        if (v[i] != b) {
            return false;
        }
    }
    return true;
}

const char kPath[] = "cmp4_dda.mpq";

// The archive: an 8-bit mono and a 16-bit stereo WAVE, a WAVE without a data chunk, and a file
// that is no WAVE at all.
struct Archive {
    std::vector<uint8_t> vPcm8 = Pattern(0x3000, 9);
    std::vector<uint8_t> vPcm16 = Pattern(0x2800, 21);
    D2ArchiveStrc * p = nullptr;
    Archive() {
        std::vector<Entry> v;
        v.push_back(Make("dda\\mono8.wav", Wave(1, 22050, 8, vPcm8, true)));
        v.push_back(Make("dda\\stereo16.wav", Wave(2, 44100, 16, vPcm16, false), kExists | kEncrypted));
        v.push_back(Make("dda\\nodata.wav", Wave(1, 11025, 8, vPcm8, true, false)));
        v.push_back(Make("dda\\plain.bin", Pattern(64, 3)));
        if (WriteFile(kPath, BuildMpq(v, 16, 3))) {
            F::SFileOpenArchive((char *)kPath, 0x6100, 0, &p);
        }
    }
    ~Archive() {
        if (p) {
            F::SFileCloseArchive(p);
        }
        remove(kPath);
    }
    D2MPQFileStrc * Open(const char * sz) {
        void * h = nullptr;
        return F::SFileOpenFileEx(p, (char *)sz, 0, &h) ? (D2MPQFileStrc *)h : nullptr;
    }
};

// The stream settings the case changes, put back afterwards: no sector-aligned async reads, and
// the 0x4000-byte chunk SFileDdaBeginEx defaults to.
struct StreamGlobals {
    uint32_t nAsync = gnSSystemAsyncReadSize;
    uint32_t nWave = gnSSystemWaveBufferSize;
    StreamGlobals() {
        gnSSystemAsyncReadSize = 0;
        gnSSystemWaveBufferSize = 0x4000;
    }
    ~StreamGlobals() {
        gnSSystemAsyncReadSize = nAsync;
        gnSSystemWaveBufferSize = nWave;
    }
};

// Ends every stream and forgets the device before the case's buffers go away, also when a REQUIRE
// leaves the case early.
struct DdaScope {
    ~DdaScope() {
        F::SFileDdaDestroy();
    }
};

}  // namespace cmp4_dda

using namespace cmp4_dda;

TEST_CASE("storm: SFileDda streams a WAVE from an MPQ into a DirectSound buffer") {
    StreamGlobals g;
    Archive a;
    REQUIRE(a.p != nullptr);
    D2MPQFileStrc * h = a.Open("dda\\mono8.wav");
    REQUIRE(h != nullptr);

    // No device yet: 0x85100071. A zero buffer size is ERROR_INVALID_PARAMETER first.
    CHECK(!F::SFileDdaBeginEx(h, 0, 0, 0, 0, 0, nullptr));
    CHECK(Storm::WindowHandle::SErrGetLastError() == 0x57u);
    CHECK(!F::SFileDdaBeginEx(h, 0x5000, 0, 0, 0, 0, nullptr));
    CHECK(Storm::WindowHandle::SErrGetLastError() == 0x85100071u);
    CHECK(!F::SFileDdaInitialize(nullptr));
    CHECK(Storm::WindowHandle::SErrGetLastError() == 0x57u);

    FakeDevice ds;
    FakeBuffer buf(0x8000);
    DdaScope scope;
    ds.pNext = &buf;
    CAPTURE(gnSSystemWaveBufferSize);
    REQUIRE(F::SFileDdaInitialize(&ds));

    // 0x5000 rounds up to a multiple of the 0x4000 chunk, at least two chunks: 0x8000.
    REQUIRE(F::SFileDdaBeginEx(h, 0x5000, 0, 0, -600, 300, nullptr));
    CHECK(ds.nCreates == 1);
    CHECK(ds.dwBufferBytes == 0x8000u);
    // DSBCAPS_GETCURRENTPOSITION2 (0x80) when neither 0x20 nor 0x40 is asked for.
    CHECK(ds.dwFlags == 0x80u);
    CHECK(ds.tFormat.wFormatTag == 1);
    CHECK(ds.tFormat.nChannels == 1);
    CHECK(ds.tFormat.nSamplesPerSec == 22050u);
    CHECK(ds.tFormat.nAvgBytesPerSec == 22050u);
    CHECK(ds.tFormat.nBlockAlign == 1);
    CHECK(ds.tFormat.wBitsPerSample == 8);
    CHECK(ds.tFormat.cbSize == 0);
    CHECK(buf.nVolume == -600);
    CHECK(buf.nPan == 300);
    CHECK(buf.nSetPosition == 0u);
    CHECK(h->bStreamActive == 1);

    // The first chunk holds all 0x3000 samples and 0x1000 bytes of 8-bit silence; once it is in,
    // the buffer plays, and the second chunk is silence too.
    REQUIRE(WaitFor([&] { return buf.nPlays > 0; }));
    REQUIRE(WaitFor([&] { return buf.Bytes(0x7FF0, 0x10)[0xF] == 0x80; }));
    CHECK(buf.Bytes(0, 0x3000) == a.vPcm8);
    CHECK(AllAre(buf.Bytes(0x3000, 0x5000), 0x80));
    CHECK(buf.nStops == 0);

    // With the play cursor at 0 nothing has played yet.
    uint32_t nCur = 0xDEAD, nEnd = 0xDEAD;
    CHECK(F::SFileDdaGetPos(h, &nCur, &nEnd));
    CHECK(nCur == 0u);
    CHECK(nEnd == 0x3000u);

    int32_t nVol = 1, nPan = 1;
    CHECK(F::SFileDdaGetVolume(h, &nVol, &nPan));
    CHECK(nVol == -600);
    CHECK(nPan == 300);
    // 0x7fffffff leaves a setting alone; a changed volume goes to the buffer.
    CHECK(F::SFileDdaSetVolume(h, -100, 0x7fffffff));
    CHECK(buf.nVolume == -100);
    CHECK(buf.nSetPan == 1);
    CHECK(F::SFileDdaGetVolume(h, &nVol, &nPan));
    CHECK(nVol == -100);
    CHECK(nPan == 300);

    // The cursor past the samples: the CD thread stops the buffer, and the stream reports done.
    buf.nPlayCursor = 0x3000;
    REQUIRE(WaitFor([&] { return buf.nStops > 0; }));
    CHECK(!F::SFileDdaGetPos(h, &nCur, &nEnd));
    CHECK(Storm::WindowHandle::SErrGetLastError() == 0x85100072u);
    CHECK(nEnd == 0x3000u);

    CHECK(F::SFileDdaEnd(h));
    CHECK(h->bStreamActive == 0);
    // Storm made the buffer, so it releases it.
    CHECK(WaitFor([&] { return buf.nReleases == 1; }));
    CHECK(!F::SFileDdaGetVolume(h, &nVol, &nPan));
    CHECK(Storm::WindowHandle::SErrGetLastError() == 0x85100072u);
    CHECK(nVol == 0);
    CHECK(!F::SFileDdaSetVolume(h, 5, 5));
    CHECK(!F::SFileDdaGetPos(h, &nCur, &nEnd));
    CHECK(nEnd == 0u);
    F::SFileCloseFile(h);

    // Not a WAVE, and a WAVE without data: 0xd (ERROR_INVALID_DATA), and no buffer is made.
    D2MPQFileStrc * hPlain = a.Open("dda\\plain.bin");
    REQUIRE(hPlain != nullptr);
    CHECK(!F::SFileDdaBeginEx(hPlain, 0x4000, 0, 0, 0, 0, nullptr));
    CHECK(Storm::WindowHandle::SErrGetLastError() == 0xdu);
    F::SFileCloseFile(hPlain);
    D2MPQFileStrc * hNoData = a.Open("dda\\nodata.wav");
    REQUIRE(hNoData != nullptr);
    CHECK(!F::SFileDdaBeginEx(hNoData, 0x4000, 0, 0, 0, 0, nullptr));
    CHECK(Storm::WindowHandle::SErrGetLastError() == 0xdu);
    F::SFileCloseFile(hNoData);
    CHECK(ds.nCreates == 1);

    CHECK(F::SFileDdaDestroy());
    // SFileDdaDestroy forgets the device.
    D2MPQFileStrc * hAgain = a.Open("dda\\mono8.wav");
    REQUIRE(hAgain != nullptr);
    CHECK(!F::SFileDdaBeginEx(hAgain, 0x5000, 0, 0, 0, 0, nullptr));
    CHECK(Storm::WindowHandle::SErrGetLastError() == 0x85100071u);
    F::SFileCloseFile(hAgain);
}

TEST_CASE("storm: SFileDda loops a 16-bit WAVE in a caller's buffer and frees streams on destroy") {
    StreamGlobals g;
    Archive a;
    REQUIRE(a.p != nullptr);
    FakeDevice ds;
    FakeBuffer buf(0x8000);
    FakeBuffer buf2(0x8000);
    DdaScope scope;
    REQUIRE(F::SFileDdaInitialize(&ds));

    D2MPQFileStrc * h = a.Open("dda\\stereo16.wav");
    REQUIRE(h != nullptr);
    // Flag 0x40000 loops; a buffer of the caller's is used as given, volume and pan left alone.
    REQUIRE(F::SFileDdaBeginEx(h, 0x8000, 0x40000, 0, 0x7fffffff, 0, &buf));
    CHECK(ds.nCreates == 0);
    CHECK(buf.nSetVolume == 0);
    CHECK(buf.nSetPan == 0);
    // Volume never set: read from the buffer.
    int32_t nVol = 0, nPan = 1;
    CHECK(F::SFileDdaGetVolume(h, &nVol, &nPan));
    CHECK(nVol == -1234);
    CHECK(nPan == 0);

    // The whole 0x2800 bytes, 16-bit silence (0) behind them; at the end of the samples the
    // looping stream rewinds and writes them again into the second chunk.
    REQUIRE(WaitFor([&] { return buf.nPlays > 0; }));
    REQUIRE(WaitFor([&] { return buf.Bytes(0x4000, 0x2800) == a.vPcm16; }));
    CHECK(buf.Bytes(0, 0x2800) == a.vPcm16);
    CHECK(AllAre(buf.Bytes(0x2800, 0x1800), 0));
    CHECK(AllAre(buf.Bytes(0x6800, 0x1800), 0));
    CHECK(buf.nStops == 0);

    // A second begin on a streaming file ends the first stream; flags 0x20 and 0x40 go into the
    // buffer description (0x80 | 0x20 | 0x40).
    ds.pNext = &buf2;
    REQUIRE(F::SFileDdaBeginEx(h, 0x8000, 0x60, 0, 0, 0, nullptr));
    CHECK(ds.nCreates == 1);
    CHECK(ds.dwFlags == 0xE0u);
    CHECK(ds.tFormat.nChannels == 2);
    CHECK(ds.tFormat.nBlockAlign == 4);
    CHECK(ds.tFormat.nAvgBytesPerSec == 44100u * 4);
    CHECK(ds.tFormat.wBitsPerSample == 16);
    // The caller's buffer is not Storm's to release.
    CHECK(buf.nReleases == 0);
    REQUIRE(WaitFor([&] { return buf2.nPlays > 0; }));

    // Volume and pan on the running stream: 0x7fffffff leaves a value alone, an equal value is not
    // sent again, a new one is.
    int nSetVolume = buf2.nSetVolume, nSetPan = buf2.nSetPan;
    CHECK(F::SFileDdaSetVolume(h, 0x7fffffff, 0x7fffffff));
    CHECK(buf2.nSetVolume == nSetVolume);
    CHECK(buf2.nSetPan == nSetPan);
    CHECK(F::SFileDdaSetVolume(h, -100, 50));
    CHECK(buf2.nSetVolume == nSetVolume + 1);
    CHECK(buf2.nSetPan == nSetPan + 1);
    CHECK(F::SFileDdaSetVolume(h, -100, 50));
    CHECK(buf2.nSetVolume == nSetVolume + 1);
    CHECK(buf2.nSetPan == nSetPan + 1);
    CHECK(F::SFileDdaGetVolume(h, &nVol, nullptr));
    CHECK(nVol == -100);
    CHECK(F::SFileDdaGetVolume(h, nullptr, &nPan));
    CHECK(nPan == 50);
    // An open file without a stream, and a null handle (CheckFileHandle accepts any handle): the
    // walk ends without a match, 0x85100072.
    D2MPQFileStrc * h2 = a.Open("dda\\mono8.wav");
    REQUIRE(h2 != nullptr);
    nVol = 7;
    nPan = 7;
    CHECK(!F::SFileDdaGetVolume(h2, &nVol, &nPan));
    CHECK(Storm::WindowHandle::SErrGetLastError() == 0x85100072u);
    CHECK(nVol == 0);
    CHECK(nPan == 0);
    CHECK(!F::SFileDdaSetVolume(h2, 1, 1));
    CHECK(Storm::WindowHandle::SErrGetLastError() == 0x85100072u);
    CHECK(!F::SFileDdaGetVolume(nullptr, &nVol, &nPan));
    CHECK(!F::SFileDdaSetVolume(nullptr, 1, 1));
    CHECK(Storm::WindowHandle::SErrGetLastError() == 0x85100072u);
    F::SFileCloseFile(h2);

    // SFileDdaDestroy drops the open stream and releases the buffer Storm made.
    CHECK(F::SFileDdaDestroy());
    CHECK(WaitFor([&] { return buf2.nReleases == 1; }));
    uint32_t nCur = 1, nEnd = 1;
    CHECK(!F::SFileDdaGetPos(h, &nCur, &nEnd));
    CHECK(Storm::WindowHandle::SErrGetLastError() == 0x85100072u);
    F::SFileCloseFile(h);
}
