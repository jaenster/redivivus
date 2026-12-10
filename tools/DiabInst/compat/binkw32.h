// Ours, not original: the eight binkw32.dll entry points INSTALL.EXE imports (IAT 0x43f398-0x43f3b4),
// declared from how the 1.00 code calls them. No RAD header or code is used. The DLL comes from the
// disc; binkw32.def names the exports for the import library the build makes.
#pragma once
#include <windows.h>

// The start of the movie record BinkOpen returns: only the fields the installer reads.
struct BINK {
/*0x00*/ UINT Width;
/*0x04*/ UINT Height;
/*0x08*/ UINT Frames;
/*0x0c*/ UINT FrameNum;
};
typedef BINK *HBINK;

extern "C" {
HBINK __stdcall BinkOpen(const char *name, UINT flags);
int __stdcall BinkWait(HBINK bink);
int __stdcall BinkDoFrame(HBINK bink);
int __stdcall BinkCopyToBuffer(HBINK bink, void *dest, int destpitch, UINT destheight, UINT destx, UINT desty,
                               UINT flags);
void __stdcall BinkNextFrame(HBINK bink);
void __stdcall BinkClose(HBINK bink);
int __stdcall BinkSetSoundSystem(void *open, UINT param);
int __stdcall BinkDDSurfaceType(void *surface);
}
