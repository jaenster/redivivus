// DiabInst MediaEx.h (ours): bitmaps as DIB sections, wave sounds, and the two video players
// (Storm SVid for .smk, Bink through DirectDraw). The names are ours.
#pragma once
#include "DiabInst.h"

// An 8-bit DIB section selected into its own memory DC. 0x14 bytes.
struct DIBSURFACE {
/*0x00*/ int m_nWidth;
/*0x04*/ int m_nHeight;
/*0x08*/ LPBYTE m_pBits;
/*0x0c*/ HBITMAP m_hBitmap;
/*0x10*/ HDC m_hDC;
};

extern DIBSURFACE g_BackBuffer;         // 1.00 INSTALL: 01457290 (Explore.cpp): the setup window's back buffer

BOOL GetBitmapInfo(LPCSTR filename, int *width, int *height, int *bitdepth);    // 1.00 INSTALL: 0040f710
void CreateDib(DIBSURFACE *dib, int width, int height);                         // 1.00 INSTALL: 0040f790
BOOL LoadBitmapDib(DIBSURFACE *dib, LPCSTR filename, BOOL setpalette);          // 1.00 INSTALL: 0040f8c0
void FreeDib(DIBSURFACE *dib);                                                  // 1.00 INSTALL: 0040f9d0
BOOL PlayFlic(LPCSTR filenames);                                                // 1.00 INSTALL: 0040fa20
BOOL PlayBink(LPCSTR filenames);                                                // 1.00 INSTALL: 0040ff00
BOOL PlayWave(LPVOID wave, BOOL interruptible, BOOL owned);                     // 1.00 INSTALL: 004108e0
void StopWave();                                                                // 1.00 INSTALL: 00410980
