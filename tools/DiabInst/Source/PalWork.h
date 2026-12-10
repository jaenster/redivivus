// DiabInst PalWork.h (ours): the setup window's palette. pal_create and pal_set_entries are
// attested by their own error texts; the other names are ours.
#pragma once
#include "DiabInst.h"

extern HPALETTE g_hPalette;                                    // 1.00 INSTALL: 01451968

void PalGetSystem(PALETTEENTRY *palette, HDC dc);              // 1.00 INSTALL: 0040f390
void pal_set_entries(PALETTEENTRY *palette);                   // 1.00 INSTALL: 0040f4b0
void PalDelete();                                              // 1.00 INSTALL: 0040f590
void pal_create();                                             // 1.00 INSTALL: 0040f5b0
HPALETTE pal_select(HDC dc);                                   // 1.00 INSTALL: 0040f660
void pal_unselect(HDC dc, HPALETTE palette);                   // 1.00 INSTALL: 0040f6a0
void pal_realize(HWND window);                                 // 1.00 INSTALL: 0040f6d0
