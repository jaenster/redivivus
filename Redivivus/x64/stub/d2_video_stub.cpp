// Bink and Smacker without FFmpeg: the build was configured without FFmpeg's headers
// (REDIVIVUS_FFMPEG_INCLUDE unset), so the video shims of d2_bink.cpp / d2_smack.cpp are not
// compiled and these take their place. Every open finds no video, so the game goes on as it
// does for a missing file and skips the cinematic; nothing else is ever reached with a handle.
// Same entry points and signatures as d2_x64deps.h.
#include "Redivivus/x64/d2_x64deps.h"

extern "C" {

void* __stdcall BinkOpen(void* hFile, uint32_t dwFlags) {
    (void)hFile;
    (void)dwFlags;
    return nullptr;
}
void __stdcall BinkClose(void* pBink) { (void)pBink; }
int32_t __stdcall BinkDoFrame(void* pBink) { (void)pBink; return 0; }
void __stdcall BinkNextFrame(void* pBink) { (void)pBink; }
int32_t __stdcall BinkWait(void* pBink) { (void)pBink; return 0; }
int32_t __stdcall BinkCopyToBuffer(void* pBink, void* pDest, int32_t nDestPitch, uint32_t nDestHeight,
                                   uint32_t nDestX, uint32_t nDestY, uint32_t dwFlags) {
    (void)pBink; (void)pDest; (void)nDestPitch; (void)nDestHeight; (void)nDestX; (void)nDestY; (void)dwFlags;
    return 0;
}
int32_t __stdcall BinkSetSoundSystem(void* (__stdcall* pfnOpen)(uint32_t), uint32_t dwParam) {
    (void)pfnOpen; (void)dwParam;
    return 0;
}
void* __stdcall BinkOpenDirectSound(uint32_t dwParam) { (void)dwParam; return nullptr; }
uint32_t __stdcall BinkDDSurfaceType(void* pDDSurface) { (void)pDDSurface; return (uint32_t)-1; }

void* __stdcall SmackOpen(const char* szName, uint32_t dwFlags, uint32_t dwExtraBuf) {
    (void)szName; (void)dwFlags; (void)dwExtraBuf;
    return nullptr;
}
void __stdcall SmackClose(void* pSmack) { (void)pSmack; }
int32_t __stdcall SmackDoFrame(void* pSmack) { (void)pSmack; return 0; }
void __stdcall SmackNextFrame(void* pSmack) { (void)pSmack; }
int32_t __stdcall SmackWait(void* pSmack) { (void)pSmack; return 0; }
void __stdcall SmackToBuffer(void* pSmack, uint32_t nLeft, uint32_t nTop, uint32_t nPitch, uint32_t nDestHeight,
                             void* pBuffer, uint32_t dwFlags) {
    (void)pSmack; (void)nLeft; (void)nTop; (void)nPitch; (void)nDestHeight; (void)pBuffer; (void)dwFlags;
}

}  // extern "C"
