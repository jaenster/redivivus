// ddraw.h for the native behaviour test (ours): the DirectDraw interface pointers DiabInst's
// compat/storm.h names in the SDraw declarations. Opaque; nothing uses them.
#pragma once
#include "windows.h"

typedef struct IDirectDraw *LPDIRECTDRAW;
typedef struct IDirectDrawSurface *LPDIRECTDRAWSURFACE;
typedef struct IDirectDrawPalette *LPDIRECTDRAWPALETTE;
