// DiabInst Font.cpp (name ours): the bitmap font text renderer the setup screens draw with. No
// __FILE__ or string names the unit; it lies between Script.cpp and PalWork.cpp in the link, and
// its one initialised variable (g_bWordWrap, 0x444f0c) sits between their strings in .data.
// Fonts are 8-bit run-length glyphs drawn through one of six 8-entry colour tables.
#include <stdarg.h>
#include <stdio.h>
#include "Script.h"


int g_nBlitSkip;
BYTE g_abTextColors[6][8];
int g_nTextX;
int g_nTextY;
BYTE g_bLineHeight;
BYTE g_bTextFlags;
int g_nGlyphRows;
LPBYTE g_pPrevColor;
BYTE g_bTabWidth;
TEXTRECT g_rcTextDirty;
LPBYTE g_pTextColor;
TEXTRECT g_rcTextClip;
BYTE g_bCharSpacing;
BYTE g_bLineGap;
BYTE g_bSpaceWidth;
int g_nGlyphWidth;
FONT *g_pFontBig;                       // the fonts VScript.cpp loads and ScreenStack.cpp frees
FONT *g_pFontMed;
FONT *g_pFontSmall;
TEXTSURFACE *g_pTextSurface;
FONT *g_pFont;
BYTE g_bMeasureOnly;
BYTE g_bWordWrap = 1;

// Draws one glyph at `dst` with the size BlitRle needs taken from the globals.
// 1.00 INSTALL: 0040e830
void BlitGlyph(LPBYTE dst, const BYTE *src) {
    BlitRle(dst, src, g_nGlyphWidth, g_nGlyphRows, g_nBlitSkip);
}

// Each code byte is a transparent run (code >> 3, which may run on into the next row) followed by
// one pixel of colour (code & 7) through the current colour table. A run with colour 0 draws
// nothing; a code with no run always draws its pixel. 1.00 INSTALL: 0040e860
void BlitRle(LPBYTE dst, const BYTE *src, int width, int rows, int skip) {
    const BYTE *colors = g_pTextColor;
    int run = 0;
    short color = 0;
    do {
        int left = width;
        for (;;) {
            if (run >= left) {
                dst += left;
                run -= left;
                break;
            }
            left -= run;
            dst += run;
            if (!color)
                goto fetch;
        draw:
            *dst++ = colors[color];
            if (--left == 0) {
                color = 0;
                run = 0;
                break;
            }
        fetch:
            color = *src++;
            run = color >> 3;
            color &= 7;
            if (!run)
                goto draw;
        }
        dst += skip;
    } while (--rows);
}

// Loads a font through `load` (which returns the file's contents) and turns the glyph offsets
// into pointers. 1.00 INSTALL: 0040e8d0
FONT *FontLoad(LPCSTR name, LPSTR (*load)(LPCSTR name, DWORD *size)) {
    DWORD size;
    FONT *font = (FONT *)load(name, &size);
    FONTGLYPH **glyph = font->m_apGlyphs;
    for (int count = font->m_bLast - font->m_bFirst + 1; count; count--) {
        *glyph = (FONTGLYPH *)((DWORD_PTR)*glyph + (DWORD_PTR)font);
        glyph++;
    }
    return font;
}

// 1.00 INSTALL: 0040e910
void FontFree(FONT *font) {
    SafeFree(font);
}

// The advance of one character: control characters are 0, a tab a full tab stop, a space half the
// font width. A character the font lacks is fatal (string 300).
// Blizzard's bug, kept: the fatal message is the string table entry used as the format.
// 1.00 INSTALL: 0040e930
int CharWidth(char c) {
    char message[0x1000];

    switch (c) {
    case 1:
    case 2:
    case 3:
    case 4:
    case 5:
    case 6:
    case 7:
    case '\n':
    case '\f':
    case '\r':
    case 0x12:
    case 0x13:
    case 0x14:
    case 0x1a:
        return 0;

    case '\t':
        return g_bTabWidth;

    case ' ':
        return g_pFont->m_bWidth >> 1;
    }
    if ((BYTE)c < g_pFont->m_bFirst || (BYTE)c > g_pFont->m_bLast) {
        LoadStr(300, message, sizeof(message));
        FatalError(message, c, c);
    }
    FONTGLYPH *glyph = g_pFont->m_apGlyphs[(BYTE)c - g_pFont->m_bFirst];
    if (!glyph) {
        LoadStr(300, message, sizeof(message));
        FatalError(message, c, c);
    }
    return glyph->m_bLeft + glyph->m_bWidth + g_bCharSpacing;
}

// The width of the widest line. 1.00 INSTALL: 0040ea60
int TextWidth(LPCSTR text) {
    int width = 0;
    int widest = 0;
    for (char c = *text; c; c = *++text) {
        if (c == '\n') {
            if (widest < width)
                widest = width;
            width = 0;
        }
        else
            width += CharWidth(c);
    }
    return widest < width ? width : widest;
}

// 1.00 INSTALL: 0040eaa0
void TextResetClip() {
    g_rcTextClip.left = 0;
    g_rcTextClip.top = 0;
    g_rcTextClip.right = 0x7fff;
    g_rcTextClip.bottom = 0x7fff;
}

// Makes `font` current and resets the text state to its defaults. 1.00 INSTALL: 0040eac0
void FontSelect(FONT *font) {
    if (g_pFont == font)
        return;
    g_pFont = font;
    if (!font)
        return;
    g_pTextColor = g_pPrevColor = g_abTextColors[0];
    g_bSpaceWidth = font->m_bWidth;
    g_bLineHeight = font->m_bHeight;
    g_bTabWidth = font->m_bWidth << 1;
    g_bLineGap = 3;
    g_bTextFlags = 0x11;
    g_bCharSpacing = 1;
    TextResetClip();
}

// 1 goes back to the previous colour table; 2-7 select tables 0-5 and remember the current one.
// 1.00 INSTALL: 0040eb20
void TextSetColor(char code) {
    if (code == 1) {
        g_pTextColor = g_pPrevColor;
        return;
    }
    g_pPrevColor = g_pTextColor;
    switch ((BYTE)code) {
    case 2:
        g_pTextColor = g_abTextColors[0];
        break;
    case 3:
        g_pTextColor = g_abTextColors[1];
        break;
    case 4:
        g_pTextColor = g_abTextColors[2];
        break;
    case 5:
        g_pTextColor = g_abTextColors[3];
        break;
    case 6:
        g_pTextColor = g_abTextColors[4];
        break;
    case 7:
        g_pTextColor = g_abTextColors[5];
        break;
    }
}

// Draws `text` from (x, y) inside the clip rectangle, which is first clamped to the surface. With
// TEXT_BOTTOM or TEXT_VCENTER a measuring pass moves y first. g_rcTextDirty gets what was touched,
// grown by 2 and kept in the clip. The result is the text that did not fit, or 0.
// 1.00 INSTALL: 0040ebb0
LPBYTE TextDraw(int x, int y, LPBYTE text) {
    if (g_rcTextClip.left < 0)
        g_rcTextClip.left = 0;
    if (g_rcTextClip.top < 0)
        g_rcTextClip.top = 0;
    if (g_rcTextClip.right >= g_pTextSurface->m_nPitch)
        g_rcTextClip.right = (short)(g_pTextSurface->m_nPitch - 1);
    if (g_rcTextClip.bottom >= g_pTextSurface->m_nHeight)
        g_rcTextClip.bottom = (short)(g_pTextSurface->m_nHeight - 1);
    g_rcTextDirty.left = (short)x;
    g_rcTextDirty.top = (short)y;
    g_rcTextDirty.right = g_rcTextDirty.left;
    g_rcTextDirty.bottom = g_rcTextDirty.top;
    if (x >= g_rcTextClip.left && y >= g_rcTextClip.top && x <= g_rcTextClip.right
        && g_bLineHeight + y <= g_rcTextClip.bottom) {
        g_nTextX = x;
        g_nTextY = y;
        if (g_bTextFlags & (TEXT_VCENTER | TEXT_BOTTOM)) {
            g_bMeasureOnly = TRUE;
            TextDrawLines(text);
            g_bMeasureOnly = FALSE;
            TextAlignY(&y);
        }
        g_nTextX = x;
        g_nTextY = y;
        text = TextDrawLines(text);
    }
    g_rcTextDirty.left -= 2;
    if (g_rcTextDirty.left < g_rcTextClip.left)
        g_rcTextDirty.left = g_rcTextClip.left;
    g_rcTextDirty.top -= 2;
    if (g_rcTextDirty.top < g_rcTextClip.top)
        g_rcTextDirty.top = g_rcTextClip.top;
    g_rcTextDirty.right += 2;
    if (g_rcTextDirty.right > g_rcTextClip.right)
        g_rcTextDirty.right = g_rcTextClip.right;
    g_rcTextDirty.bottom += 2;
    if (g_rcTextDirty.bottom > g_rcTextClip.bottom)
        g_rcTextDirty.bottom = g_rcTextClip.bottom;
    return *text ? text : NULL;
}

// Draws line by line from the pen until the text, a page break or the clip's bottom ends it,
// aligning each line per g_bTextFlags. Returns where it stopped (after a '\f').
// Blizzard's bug, kept: right alignment subtracts the line's start as well as its width, so it is
// right only for lines that start at the clip's left edge.
// 1.00 INSTALL: 0040ed80
LPBYTE TextDrawLines(LPBYTE text) {
    g_rcTextDirty.left = 0x7fff;
    g_rcTextDirty.right = 0;
    g_rcTextDirty.top = (short)g_nTextY;
    g_rcTextDirty.bottom = g_rcTextDirty.top;
    if (*text) {
        do {
            int start = g_nTextX;
            LPBYTE end = TextFitLine(text);
            int width = g_nTextX - start;
            if (g_bTextFlags & TEXT_CENTER) {
                g_nTextX = (g_rcTextClip.right - start) / 2 - width / 2 + start;
                if (g_rcTextDirty.right <= g_nTextX + width)
                    g_rcTextDirty.right = (short)(g_nTextX + width);
                if (g_rcTextDirty.left >= g_nTextX)
                    g_rcTextDirty.left = (short)g_nTextX;
            }
            else if (g_bTextFlags & TEXT_RIGHT) {
                g_rcTextDirty.right = g_rcTextClip.right;
                g_nTextX = g_rcTextClip.left + g_rcTextClip.right - width - start;
                if (g_rcTextDirty.left >= g_nTextX)
                    g_rcTextDirty.left = (short)g_nTextX;
            }
            else {
                if (g_rcTextDirty.right <= g_nTextX)
                    g_rcTextDirty.right = (short)g_nTextX;
                g_nTextX = start;
                if (g_rcTextDirty.left >= start)
                    g_rcTextDirty.left = (short)start;
            }
            text = TextDrawRun(text, end);
            g_nTextX = g_rcTextClip.left;
            g_nTextY += g_bLineGap + g_pFont->m_bHeight;
            g_rcTextDirty.bottom += g_bLineGap - 1;
            if (*text == '\f')
                return text + 1;
        } while (g_bLineHeight + g_nTextY <= g_rcTextClip.bottom && *text);
    }
    g_rcTextDirty.bottom += 1 - g_bLineGap;
    g_nTextY -= g_bLineGap;
    return text;
}

// Measures one line from the pen (g_nTextX advances) and returns where the next line starts:
// after a '\n', at a '\f', or at the character (word, when wrapping) that would pass the clip's
// right edge. Colour codes are skipped.
// 1.00 INSTALL: 0040ef50
LPBYTE TextFitLine(LPBYTE text) {
    BYTE c = *text;
    if (!g_bWordWrap) {
        while (c) {
            if (c == ' ')
                g_nTextX += g_pFont->m_bWidth >> 1;
            else if (c == '\t')
                g_nTextX += g_bTabWidth - (g_nTextX - g_rcTextClip.left) % g_bTabWidth;
            else if (c == '\n')
                return text + 1;
            else if (c == '\f')
                return text;
            else if (c != 0x1a && c != 0x12 && c != 0x13) {
                g_nTextX += CharWidth(c);
                if (g_nTextX > g_rcTextClip.right)
                    return text;
            }
            c = *++text;
        }
        return text;
    }

    if (!c)
        return text;
    int x = g_nTextX;
    for (;;) {
        do {
            if (c < 8)
                ;
            else if (c == ' ')
                g_nTextX = x += g_pFont->m_bWidth >> 1;
            else if (c == '\t')
                g_nTextX = x += g_bTabWidth - (x - g_rcTextClip.left) % g_bTabWidth;
            else if (c == '\n')
                return text + 1;
            else if (c == '\f')
                return text;
            else if (c != 0x1a && c != '\r' && c != 0x12 && c != 0x13)
                break;
            c = *++text;
        } while (c);
        if (x > g_rcTextClip.right)
            return text;
        int wordx = x;
        LPBYTE word = text;
        for (c = *text; c && c != ' ' && c != '\t' && c != '\n' && c != '\f' && c != 0x1a && c != 0x12 && c != 0x13;
             c = *++text)
            g_nTextX = x = g_nTextX + CharWidth(c);
        if (x > g_rcTextClip.right) {
            g_nTextX = wordx;
            return word;
        }
        c = *text;
        if (!c)
            return text;
    }
}

// Draws the characters up to `end` at the pen. In the measuring pass only the pen and the dirty
// bottom move. 0x12 and 0x13 shift the rest of the line right or to the centre: the pixels move,
// the pen stays at the measured end.
// 1.00 INSTALL: 0040f100
LPBYTE TextDrawRun(LPBYTE text, LPBYTE end) {
    LPBYTE dst = g_nTextY * g_pTextSurface->m_nPitch + g_pTextSurface->m_pBits + g_nTextX;
    int x = g_nTextX;
    int advance;
    for (; text < end; text++) {
        BYTE c = *text;
        if (!c || c == '\f')
            break;
        if (c < 8) {
            if (!g_bMeasureOnly && g_pTextColor != g_abTextColors[3]) {
                TextSetColor(c);
                x = g_nTextX;
            }
            continue;
        }
        if (c == '\n')
            continue;
        if (c == '\t') {
            dst -= x;
            x += g_bTabWidth - (x - g_rcTextClip.left) % g_bTabWidth;
            g_nTextX = x;
            dst += x;
            continue;
        }
        if (c == '\r' || c == 0x1a)
            continue;
        if (c == ' ')
            advance = g_pFont->m_bWidth >> 1;
        else if (c == 0x12) {
            TextFitLine(text);
            x = g_nTextX;
            dst += g_rcTextClip.right - x;
            continue;
        }
        else if (c == 0x13) {
            TextFitLine(text);
            x = g_nTextX;
            dst += (g_rcTextClip.right - x) >> 1;
            continue;
        }
        else {
            FONTGLYPH *glyph = g_pFont->m_apGlyphs[c - g_pFont->m_bFirst];
            if (!g_bMeasureOnly) {
                g_nGlyphRows = glyph->m_bRows;
                g_nGlyphWidth = glyph->m_bWidth;
                g_nBlitSkip = g_pTextSurface->m_nPitch - g_nGlyphWidth;
                BlitGlyph(dst + glyph->m_bTop * g_pTextSurface->m_nPitch + glyph->m_bLeft, glyph->m_abData);
                x = g_nTextX;
            }
            int bottom = glyph->m_bRows - 1 + g_nTextY + glyph->m_bTop;
            if (g_rcTextDirty.bottom <= bottom)
                g_rcTextDirty.bottom = (short)bottom;
            advance = glyph->m_bLeft + glyph->m_bWidth + g_bCharSpacing;
        }
        x += advance;
        g_nTextX = x;
        dst += advance;
    }
    return text;
}

// Moves *y so the measured text ends at the clip's bottom (TEXT_BOTTOM) or sits centred in the
// space below *y (TEXT_VCENTER). 1.00 INSTALL: 0040f2f0
void TextAlignY(int *y) {
    int space = g_rcTextClip.bottom - *y;
    int used = g_nTextY - *y;
    if (g_bTextFlags & TEXT_VCENTER) {
        space /= 2;
        used /= 2;
    }
    *y = *y - used + space;
}

// Blizzard's code measures the formatted text with lstrlenA and does not use the length.
// Blizzard's bug, kept: the text that did not fit is returned as a pointer into this function's
// own buffer.
// 1.00 INSTALL: 0040f330
LPBYTE TextPrintf(int x, int y, LPCSTR format, ...) {
    char text[0x1000];
    va_list args;

    va_start(args, format);
    vsprintf(text, format, args);
    lstrlenA(text);
    LPBYTE rest = TextDraw(x, y, (LPBYTE)text);
    va_end(args);
    return rest;
}
