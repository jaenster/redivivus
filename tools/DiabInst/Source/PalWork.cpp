// DiabInst PalWork.cpp (D:\D2\Tools\DiabInst\Source\PalWork.cpp): the setup window's palette. The
// three functions before the unit's first __FILE__ user (0x40f5b0, line 129) belong here by their
// string "pal_set_entries:GetDC", which sits with the unit's "CreatePalette" just before the
// PalWork.cpp path in .data. The rest of the unit follows them.
#include "PalWork.h"
#include "MediaEx.h"

HPALETTE g_hPalette;

// Fills `palette` for the screen: the system's static colours at both ends (half the device's
// colours each), PC_NOCOLLAPSE entries in between with their colours left as they are.
// 1.00 INSTALL: 0040f390
void PalGetSystem(PALETTEENTRY *palette, HDC dc) {
    PALETTEENTRY system[256];

    VALIDATEBEGIN;
    VALIDATE(palette);
    VALIDATE(dc);
    VALIDATEENDVOID;

    int colors = GetDeviceCaps(dc, NUMCOLORS);
    if (colors < 0)
        return;
    int size = GetDeviceCaps(dc, SIZEPALETTE);
    if (size > 256)
        size = 256;
    GetSystemPaletteEntries(dc, 0, size, system);
    int statics = colors / 2;
    int i = 0;
    for (; i < statics; i++) {
        palette[i].peFlags = 0;
        palette[i].peRed = system[i].peRed;
        palette[i].peGreen = system[i].peGreen;
        palette[i].peBlue = system[i].peBlue;
    }
    for (; i < 256 - statics; i++)
        palette[i].peFlags = PC_NOCOLLAPSE;
    for (; i < 256; i++) {
        palette[i].peFlags = 0;
        palette[i].peRed = system[i].peRed;
        palette[i].peGreen = system[i].peGreen;
        palette[i].peBlue = system[i].peBlue;
    }
}

// Sets the logical palette and the screen DIB's colour table from `palette` (after putting the
// system colours in). The name is its own error text's. 1.00 INSTALL: 0040f4b0
void pal_set_entries(PALETTEENTRY *palette) {
    RGBQUAD colors[256];

    VALIDATEBEGIN;
    VALIDATE(g_hPalette);
    VALIDATE(g_hWndSetup);
    VALIDATEENDVOID;

    HDC dc = GetDC(g_hWndSetup);
    if (!dc)
        FatalError("pal_set_entries:GetDC");
    PalGetSystem(palette, dc);
    SetPaletteEntries(g_hPalette, 0, 256, palette);
    for (int i = 0; i < 256; i++) {
        colors[i].rgbRed = palette[i].peRed;
        colors[i].rgbGreen = palette[i].peGreen;
        colors[i].rgbBlue = palette[i].peBlue;
        colors[i].rgbReserved = 0;
    }
    SetDIBColorTable(g_BackBuffer.m_hDC, 0, 256, colors);
    ReleaseDC(g_hWndSetup, dc);
}

// 1.00 INSTALL: 0040f590
void PalDelete() {
    if (g_hPalette) {
        DeleteObject(g_hPalette);
        g_hPalette = NULL;
    }
}






































// Creates the palette, all 256 entries black, once the setup window exists. Both checks are
// Storm-style argument checks: with no window, or a palette already made, nothing happens.
// 1.00 INSTALL: 0040f5b0
void pal_create() {
    VALIDATEBEGIN;
    VALIDATE(g_hWndSetup);
    VALIDATE(!g_hPalette);
    VALIDATEENDVOID;

    HDC dc = GetDC(g_hWndSetup);
    if (!dc)
        FatalError("pal_create:GetDC");

    LOGPALETTE *logpalette = (LOGPALETTE *)SMemAlloc(sizeof(LOGPALETTE) + 255 * sizeof(PALETTEENTRY), __FILE__, __LINE__, SMEM_FLAG_ZEROMEMORY);
    logpalette->palVersion = 0x300;
    logpalette->palNumEntries = 256;
    g_hPalette = CreatePalette(logpalette);
    if (!g_hPalette)
        FatalError("CreatePalette");










    SMemFree(logpalette, __FILE__, __LINE__, 0);
    ReleaseDC(g_hWndSetup, dc);
}

// Selects and realizes the palette into `dc`; returns the palette it replaced, or 0 with
// ERROR_INVALID_PARAMETER when there is no palette. 1.00 INSTALL: 0040f660
HPALETTE pal_select(HDC dc) {
    VALIDATEBEGIN;
    VALIDATE(g_hPalette);
    VALIDATEEND;

    HPALETTE old = SelectPalette(dc, g_hPalette, FALSE);
    RealizePalette(dc);
    return old;
}

// Puts back the palette pal_select returned. 1.00 INSTALL: 0040f6a0
void pal_unselect(HDC dc, HPALETTE palette) {
    VALIDATEBEGIN;
    VALIDATE(dc);
    VALIDATE(palette);
    VALIDATEENDVOID;

    SelectPalette(dc, palette, FALSE);
}

// Realizes the palette for `window`. 1.00 INSTALL: 0040f6d0
void pal_realize(HWND window) {
    VALIDATEBEGIN;
    VALIDATE(window);
    VALIDATEENDVOID;

    HDC dc = GetDC(window);
    pal_unselect(dc, pal_select(dc));
    ReleaseDC(window, dc);
}
