// Font.cpp (name ours): the installer's text engine, a renderer for StarCraft .fnt bitmap fonts
// (SetupDat\Font\font16.fnt, font16x.fnt and font32.fnt from InstallerResources.mpq).
// 1.00 Mac 0x1000e778-0x1000f48f, 14 functions.
//
// No __FILE__ or other string names the unit; it has no string pool at all. It is placed as a unit
// of its own after StarInstallerPage.cpp because:
// - its functions form a closed call graph: nothing here calls into the page code, and the first
//   function (TextDrawGlyph 0x1000e778) is called only from TextDrawLine 0x1000edac, so the page's
//   last function (InstallerWindowDestroy, ending at 0x1000e777) is where the unit starts;
// - file I/O is injected: FontLoad and FontFree call the load/free procedures the page passes in
//   (FontFileLoadCallback/FontFileFreeCallback, which carry the page's __FILE__), so this code
//   never calls SMemAlloc/SMemFree itself, as a generic module would be written;
// - its small data (0x1001afb8-0x1001afc0) follows the page's (0x1001af90-0x1001afb4), and its
//   initialised data (g_TextWordWrap 0x1001f6ea, the character map 0x1001f6eb) follows the page's
//   local initialisers (0x1001f630-0x1001f6e9);
// - the Windows installer has the same renderer as a unit of its own (tools/DiabInst/Source/
//   Font.cpp). The two match function for function: TextDrawGlyph = BlitGlyph, TextBlitGlyphRLE =
//   BlitRle, FontLoad, FontFree, TextGetCharWidth = CharWidth, TextResetClip, TextSetFont =
//   FontSelect, TextSetColor, TextFindLineEnd = TextFitLine, TextDrawLine = TextDrawRun,
//   TextDrawLines, TextAdjustVertical = TextAlignY, TextDrawInRect = TextDraw. The Mac adds
//   TextSetSurface (the surface is three globals, not a struct), the MacRoman to PC character map
//   and the byte-order fix-up in FontLoad, and lacks TextWidth and TextPrintf.
// Against that, the large zero-initialised data is not in code order: this unit's state is at
// 0x10020388-0x100203ef and the page's font pointers follow at 0x100203f0. The boundary is
// therefore medium confidence; the unit could also be a separate C file of the same group.
//
// The text rectangles here are {left, top, right, bottom} of 16-bit values (the Windows layout),
// not QuickDraw Rects: x is compared with +0 and +4, y with +2 and +6.
#include "StarInstaller.h"

// The clip and dirty rectangles' layout.
struct TextRect {
/*0x00*/ SInt16 left;
/*0x02*/ SInt16 top;
/*0x04*/ SInt16 right;
/*0x06*/ SInt16 bottom;
};
typedef struct TextRect TextRect;

static void TextDrawGlyph(UInt8 *dst, const UInt8 *src);
static void TextBlitGlyphRLE(UInt8 *dst, const UInt8 *src, SInt32 width, SInt32 rows, SInt32 skip);
static void TextResetClip(void);
static const char *TextFindLineEnd(const char *text);
static const char *TextDrawLine(const char *text, const char *end);
static const char *TextDrawLines(const char *text);
static void TextAdjustVertical(SInt32 *y);

// Set while TextDrawInRect measures the text: TextDrawLine then moves the pen without drawing.
// 1.00 Mac: 1001afb8
Boolean g_TextMeasuring;
// 1.00 Mac: 1001afbc
FontHeader *g_TextFont;
// The colour table colour code 1 goes back to.
// 1.00 Mac: 1001afc0
UInt8 *g_TextSavedColorMap;
// Nonzero: TextFindLineEnd breaks lines between words. Never cleared by the installer.
// 1.00 Mac: 1001f6ea
UInt8 g_TextWordWrap = 1;

// The fonts are PC fonts: Mac Roman text is mapped to the DOS code page 437 glyph positions before
// a glyph is looked up. Characters with no CP437 counterpart become '?'.
// 1.00 Mac: 1001f6eb
static const UInt8 s_MacToPcCharMap[256] = {
    0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0a, 0x0b, 0x0c, 0x0d, 0x0e, 0x0f,
    0x10, 0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17, 0x18, 0x19, 0x1a, 0x1b, 0x1c, 0x1d, 0x1e, 0x1f,
    0x20, 0x21, 0x22, 0x23, 0x24, 0x25, 0x26, 0x27, 0x28, 0x29, 0x2a, 0x2b, 0x2c, 0x2d, 0x2e, 0x2f,
    0x30, 0x31, 0x32, 0x33, 0x34, 0x35, 0x36, 0x37, 0x38, 0x39, 0x3a, 0x3b, 0x3c, 0x3d, 0x3e, 0x3f,
    0x40, 0x41, 0x42, 0x43, 0x44, 0x45, 0x46, 0x47, 0x48, 0x49, 0x4a, 0x4b, 0x4c, 0x4d, 0x4e, 0x4f,
    0x50, 0x51, 0x52, 0x53, 0x54, 0x55, 0x56, 0x57, 0x58, 0x59, 0x5a, 0x5b, 0x5c, 0x5d, 0x5e, 0x5f,
    0x60, 0x61, 0x62, 0x63, 0x64, 0x65, 0x66, 0x67, 0x68, 0x69, 0x6a, 0x6b, 0x6c, 0x6d, 0x6e, 0x6f,
    0x70, 0x71, 0x72, 0x73, 0x74, 0x75, 0x76, 0x77, 0x78, 0x79, 0x7a, 0x7b, 0x7c, 0x7d, 0x7e, 0x7f,
    0x8e, 0x8f, 0x80, 0x90, 0xa5, 0x99, 0x9a, 0xa0, 0x85, 0x83, 0x84, 0xc6, 0x86, 0x87, 0x82, 0x8a,
    0x88, 0x89, 0xa1, 0x8d, 0x8c, 0x8b, 0xa4, 0xa2, 0x95, 0x93, 0x94, 0xe4, 0xa3, 0x97, 0x96, 0x81,
    0x3f, 0xf8, 0xbd, 0x9c, 0xf5, 0x3f, 0xf4, 0xe1, 0xa9, 0xb8, 0x3f, 0xef, 0xf9, 0x3f, 0x92, 0x9d,
    0xb0, 0xf1, 0x3f, 0x3f, 0xbe, 0xe6, 0x3f, 0x3f, 0x3f, 0x3f, 0x3f, 0xa6, 0xa7, 0x3f, 0x91, 0x9b,
    0xa8, 0xad, 0xaa, 0x3f, 0x9f, 0x3f, 0x3f, 0xae, 0xaf, 0x3f, 0xff, 0xb7, 0xc7, 0xe5, 0x3f, 0x3f,
    0x3f, 0x3f, 0x3f, 0x3f, 0x3f, 0x3f, 0xf6, 0x3f, 0x98, 0x3f, 0x3f, 0x3f, 0x3f, 0x3f, 0x3f, 0x3f,
    0x3f, 0xfa, 0x3f, 0x3f, 0x3f, 0xb6, 0xd2, 0xb5, 0xd3, 0xd4, 0xd6, 0xd7, 0xd8, 0xde, 0xe0, 0xe2,
    0x3f, 0xe3, 0xe9, 0xea, 0xeb, 0xd5, 0x3f, 0x3f, 0xee, 0x3f, 0x3f, 0x3f, 0xf7, 0x3f, 0x3f, 0x3f
};

// Pixels to skip from the end of one glyph row to the start of the next (pitch - width).
// 1.00 Mac: 10020388
SInt32 g_GlyphSkip;
// 1.00 Mac: 1002038c
SInt32 g_GlyphRows;
// 1.00 Mac: 10020390
SInt32 g_GlyphWidth;
// The current colour table: glyph colour index 0..7 to palette index.
// 1.00 Mac: 10020394
UInt8 *g_TextColorMap;
// 1.00 Mac: 10020398
UInt8 g_TextColorTables[6][8];
// 1.00 Mac: 100203c8
SInt32 g_TextPenY;
// 1.00 Mac: 100203cc
SInt32 g_TextPenX;
// What the last TextDrawInRect touched.
// 1.00 Mac: 100203d0
TextRect g_TextDirtyRect;
// 1.00 Mac: 100203d8
TextRect g_TextClipRect;
// The font's maxHeight: the line height.
// 1.00 Mac: 100203e0
UInt8 g_TextFontHeight;
// 1.00 Mac: 100203e1
UInt8 g_TextMaxWidth;
// Pixels between two glyphs.
// 1.00 Mac: 100203e2
UInt8 g_TextSpacing;
// Pixels between two lines.
// 1.00 Mac: 100203e3
UInt8 g_TextLineGap;
// 1.00 Mac: 100203e4
UInt8 g_TextTabWidth;
// kTextFlag*.
// 1.00 Mac: 100203e5
UInt8 g_TextFlags;
// 1.00 Mac: 100203e6
SInt16 g_TextSurfaceHeight;
// Bytes per row of the surface. The original keeps this SInt16 in a 4-byte slot.
// 1.00 Mac: 100203e8
SInt16 g_TextSurfacePitch;
// 1.00 Mac: 100203ec
UInt8 *g_TextSurfaceBits;

// Draws one glyph at dst with the size TextBlitGlyphRLE needs taken from the globals.
// 1.00 Mac: 1000e778
static void TextDrawGlyph(UInt8 *dst, const UInt8 *src) {
    TextBlitGlyphRLE(dst, src, g_GlyphWidth, g_GlyphRows, g_GlyphSkip);
}

// Each code byte is a transparent run (code >> 3, which may run on into the next row) followed by
// one pixel of colour (code & 7) through the current colour table. A run with colour 0 draws
// nothing; a code with no run always draws its pixel.
// 1.00 Mac: 1000e7b0
static void TextBlitGlyphRLE(UInt8 *dst, const UInt8 *src, SInt32 width, SInt32 rows, SInt32 skip) {
    const UInt8 *colors = g_TextColorMap;
    SInt32 run = 0;
    SInt16 color = 0;
    do {
        SInt32 left = width;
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

// Loads a font through loadProc and fixes it up in place: the magic and the glyph offsets are
// little-endian on disk; each offset becomes a pointer into the block, 0 becomes NULL.
// The fix-up writes a pointer into each 4-byte offset slot, so it only works where a pointer is 4
// bytes (as on the PowerPC); FontHeader's glyphs[] has the host's pointer size.
// 1.00 Mac: 1000e830
FontHeader *FontLoad(const char *filename, FONTLOADPROC loadProc) {
    UInt32 size;
    FontHeader *font = (FontHeader *)loadProc(filename, &size);
    if (font == NULL)
        return NULL;
    font->magic = SwapLE32(font->magic);
    FontGlyph **glyph = font->glyphs;
    SInt32 count = font->highChar - font->lowChar + 1;
    if (count != 0) {
        do {
            UInt32 offset = SwapLE32(*(UInt32 *)glyph);
            *glyph = offset != 0 ? (FontGlyph *)((UInt8 *)font + offset) : NULL;
            glyph++;
        } while (--count);
    }
    return font;
}

// 1.00 Mac: 1000e8b8
void FontFree(FontHeader *font, FONTFREEPROC freeProc) {
    if (font != NULL)
        freeProc(font);
}

// The advance of one character after the Mac Roman to PC mapping: control characters are 0, a
// tab a full tab stop, a space half the font width, a character the font lacks 0 (the Windows
// installer stops with a fatal error there).
// 1.00 Mac: 1000e8e8
UInt32 TextGetCharWidth(UInt8 ch) {
    UInt8 c = s_MacToPcCharMap[ch];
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
        return g_TextTabWidth;

    case ' ':
        return g_TextFont->maxWidth / 2;
    }
    if (c < g_TextFont->lowChar || c > g_TextFont->highChar)
        return 0;
    FontGlyph *glyph = g_TextFont->glyphs[c - g_TextFont->lowChar];
    if (glyph == NULL)
        return 0;
    return glyph->width + g_TextSpacing + glyph->xOffset;
}

// 1.00 Mac: 1000e998
static void TextResetClip(void) {
    g_TextClipRect.left = 0;
    g_TextClipRect.top = 0;
    g_TextClipRect.right = 0x7fff;
    g_TextClipRect.bottom = 0x7fff;
}

// The 8-bit surface text is drawn into: base address, bytes per row, rows.
// 1.00 Mac: 1000e9b8
void TextSetSurface(UInt8 *bits, SInt16 pitch, SInt16 height) {
    g_TextSurfaceBits = bits;
    g_TextSurfacePitch = pitch;
    g_TextSurfaceHeight = height;
}

// Makes font current and resets the text state to its defaults: colour table 0, line gap 3,
// spacing 1, flags 0x11, the whole surface as the clip.
// 1.00 Mac: 1000e9d4
void TextSetFont(FontHeader *font) {
    if (g_TextFont == font)
        return;
    g_TextFont = font;
    if (font == NULL)
        return;
    g_TextColorMap = g_TextColorTables[0];
    g_TextSavedColorMap = g_TextColorTables[0];
    g_TextMaxWidth = g_TextFont->maxWidth;
    g_TextFontHeight = g_TextFont->maxHeight;
    g_TextTabWidth = (UInt8)(g_TextFont->maxWidth << 1);
    g_TextLineGap = 3;
    g_TextFlags = 0x11;
    g_TextSpacing = 1;
    TextResetClip();
}

// 1 goes back to the previous colour table; 2-7 select tables 0-5 and remember the current one.
// 1.00 Mac: 1000ea74
void TextSetColor(UInt8 code) {
    if (code == kTextColorRestore) {
        g_TextColorMap = g_TextSavedColorMap;
        return;
    }
    g_TextSavedColorMap = g_TextColorMap;
    switch (code) {
    case 2:
        g_TextColorMap = g_TextColorTables[0];
        break;
    case 3:
        g_TextColorMap = g_TextColorTables[1];
        break;
    case 4:
        g_TextColorMap = g_TextColorTables[2];
        break;
    case 5:
        g_TextColorMap = g_TextColorTables[3];
        break;
    case 6:
        g_TextColorMap = g_TextColorTables[4];
        break;
    case 7:
        g_TextColorMap = g_TextColorTables[5];
        break;
    }
}

// Measures one line from the pen (g_TextPenX advances) and returns where the next line starts:
// after a '\n', at a '\f', or at the character (the word, when wrapping) that would pass the clip's
// right edge. When wrapping, colour codes and '\r' are skipped too.
// 1.00 Mac: 1000eb14
static const char *TextFindLineEnd(const char *text) {
    if (!g_TextWordWrap) {
        char c;
        for (; (c = *text) != 0; text++) {
            if (c == ' ')
                g_TextPenX += g_TextFont->maxWidth / 2;
            else if (c == kTextTab) {
                g_TextPenX -= (g_TextPenX - g_TextClipRect.left) % g_TextTabWidth;
                g_TextPenX += g_TextTabWidth;
            }
            else if (c == kTextLineFeed)
                return text + 1;
            else if (c == kTextFormFeed)
                return text;
            else if (c != 0x1a && c != kTextRightAlign && c != kTextCenter) {
                g_TextPenX += TextGetCharWidth(c);
                if (g_TextPenX > g_TextClipRect.right)
                    return text;
            }
        }
        return text;
    }

    while (*text) {
        char c;
        for (; (c = *text) != 0; text++) {
            if ((UInt8)c < 8)
                continue;
            if (c == ' ')
                g_TextPenX += g_TextFont->maxWidth / 2;
            else if (c == kTextTab) {
                g_TextPenX -= (g_TextPenX - g_TextClipRect.left) % g_TextTabWidth;
                g_TextPenX += g_TextTabWidth;
            }
            else if (c == kTextLineFeed)
                return text + 1;
            else if (c == kTextFormFeed)
                return text;
            else if (c != 0x1a && c != '\r' && c != kTextRightAlign && c != kTextCenter)
                break;
        }
        SInt32 wordX = g_TextPenX;
        if (wordX > g_TextClipRect.right)
            return text;
        const char *word = text;
        for (; (c = *text) != 0; text++) {
            if (c == ' ' || c == kTextTab || c == kTextLineFeed || c == kTextFormFeed || c == 0x1a
                || c == kTextRightAlign || c == kTextCenter)
                break;
            g_TextPenX += TextGetCharWidth(c);
        }
        if (g_TextPenX > g_TextClipRect.right) {
            g_TextPenX = wordX;
            return word;
        }
    }
    return text;
}

// Draws the characters up to end at the pen. In the measuring pass only the pen and the dirty
// bottom move. 0x12 and 0x13 shift the rest of the line right or to the centre: the pixels move,
// the pen stays at the measured end.
// Colour codes are ignored while colour table 3 is current.
// There is no range check before the glyph lookup (TextGetCharWidth has one): a character below
// the font's lowChar that is not a control code reads in front of the glyph table.
// 1.00 Mac: 1000edac
static const char *TextDrawLine(const char *text, const char *end) {
    UInt8 *dst = g_TextPenY * g_TextSurfacePitch + g_TextSurfaceBits + g_TextPenX;
    SInt32 advance;
    for (; text < end; text++) {
        char c = *text;
        if (c == 0 || c == kTextFormFeed)
            break;
        if ((UInt8)c < 8) {
            if (!g_TextMeasuring && g_TextColorMap != g_TextColorTables[3])
                TextSetColor(c);
            continue;
        }
        if (c == kTextLineFeed)
            continue;
        if (c == kTextTab) {
            dst -= g_TextPenX;
            g_TextPenX -= (g_TextPenX - g_TextClipRect.left) % g_TextTabWidth;
            g_TextPenX += g_TextTabWidth;
            dst += g_TextPenX;
            continue;
        }
        if (c == '\r' || c == 0x1a)
            continue;
        if (c == ' ') {
            advance = g_TextFont->maxWidth / 2;
            g_TextPenX += advance;
            dst += advance;
            continue;
        }
        if (c == kTextRightAlign) {
            TextFindLineEnd(text);
            dst += g_TextClipRect.right - g_TextPenX;
            continue;
        }
        if (c == kTextCenter) {
            TextFindLineEnd(text);
            dst += (g_TextClipRect.right - g_TextPenX) >> 1;
            continue;
        }
        FontGlyph *glyph = g_TextFont->glyphs[s_MacToPcCharMap[(UInt8)c] - g_TextFont->lowChar];
        if (glyph == NULL)
            continue;
        if (!g_TextMeasuring) {
            g_GlyphRows = glyph->height;
            g_GlyphWidth = glyph->width;
            g_GlyphSkip = g_TextSurfacePitch - g_GlyphWidth;
            TextDrawGlyph(dst + glyph->yOffset * g_TextSurfacePitch + glyph->xOffset, glyph->data);
        }
        SInt32 bottom = g_TextPenY + (glyph->yOffset + glyph->height - 1);
        g_TextDirtyRect.bottom = (SInt16)(g_TextDirtyRect.bottom > bottom ? g_TextDirtyRect.bottom : bottom);
        advance = glyph->xOffset + (glyph->width + g_TextSpacing);
        g_TextPenX += advance;
        dst += advance;
    }
    return text;
}

// Draws line by line from the pen until the text, a form feed or the clip's bottom ends it,
// aligning each line per g_TextFlags. Returns where it stopped (after a form feed).
// Right alignment subtracts the line's indent from the clip's right edge as well (as in the
// Windows installer): it is flush right only for lines that start at the clip's left edge.
// 1.00 Mac: 1000f020
static const char *TextDrawLines(const char *text) {
    g_TextDirtyRect.left = 0x7fff;
    g_TextDirtyRect.right = 0;
    g_TextDirtyRect.top = (SInt16)g_TextPenY;
    g_TextDirtyRect.bottom = (SInt16)g_TextPenY;
    while (*text) {
        SInt32 start = g_TextPenX;
        const char *end = TextFindLineEnd(text);
        SInt32 width = g_TextPenX - start;
        if (g_TextFlags & kTextFlagCenter) {
            g_TextPenX = start + (g_TextClipRect.right - start) / 2 - width / 2;
            g_TextDirtyRect.right = (SInt16)(g_TextDirtyRect.right > g_TextPenX + width
                                                 ? g_TextDirtyRect.right : g_TextPenX + width);
            g_TextDirtyRect.left = (SInt16)(g_TextDirtyRect.left < g_TextPenX ? g_TextDirtyRect.left : g_TextPenX);
        }
        else if (g_TextFlags & kTextFlagRight) {
            g_TextDirtyRect.right = g_TextClipRect.right;
            g_TextPenX = g_TextClipRect.right - width;
            g_TextPenX -= start - g_TextClipRect.left;
            g_TextDirtyRect.left = (SInt16)(g_TextDirtyRect.left < g_TextPenX ? g_TextDirtyRect.left : g_TextPenX);
        }
        else {
            g_TextDirtyRect.right = (SInt16)(g_TextDirtyRect.right > g_TextPenX ? g_TextDirtyRect.right : g_TextPenX);
            g_TextPenX = start;
            g_TextDirtyRect.left = (SInt16)(g_TextDirtyRect.left < start ? g_TextDirtyRect.left : start);
        }
        text = TextDrawLine(text, end);
        g_TextPenX = g_TextClipRect.left;
        g_TextPenY += g_TextLineGap + g_TextFont->maxHeight;
        g_TextDirtyRect.bottom = (SInt16)(g_TextDirtyRect.bottom + g_TextLineGap - 1);
        if ((UInt8)*text == kTextFormFeed)
            return text + 1;
        if (g_TextPenY + g_TextFontHeight > g_TextClipRect.bottom)
            break;
    }
    g_TextDirtyRect.bottom = (SInt16)(g_TextDirtyRect.bottom - (g_TextLineGap - 1));
    g_TextPenY -= g_TextLineGap;
    return text;
}

// Moves *y so the measured text ends at the clip's bottom, or (kTextFlagVCenter) sits centred in
// the space below *y. g_TextPenY is where the measuring pass ended.
// 1.00 Mac: 1000f248
static void TextAdjustVertical(SInt32 *y) {
    SInt32 used = g_TextPenY - *y;
    SInt32 space = g_TextClipRect.bottom - *y;
    if (g_TextFlags & kTextFlagVCenter) {
        space /= 2;
        used /= 2;
    }
    *y += space - used;
}

// Draws text from (x, y) inside the clip rectangle, which is first clamped to the surface. With
// flag 0x20 or 0x40 a measuring pass moves y first (0x40 alone: bottom-aligned). g_TextDirtyRect
// gets what was touched, grown by 2 and kept in the clip. The result is the text that did not
// fit, or NULL.
// 1.00 Mac: 1000f298
const char *TextDrawInRect(SInt32 x, SInt32 y, const char *text) {
    if (g_TextClipRect.left < 0)
        g_TextClipRect.left = 0;
    if (g_TextClipRect.top < 0)
        g_TextClipRect.top = 0;
    if (g_TextClipRect.right >= g_TextSurfacePitch)
        g_TextClipRect.right = (SInt16)(g_TextSurfacePitch - 1);
    if (g_TextClipRect.bottom >= g_TextSurfaceHeight)
        g_TextClipRect.bottom = (SInt16)(g_TextSurfaceHeight - 1);
    g_TextDirtyRect.left = (SInt16)x;
    g_TextDirtyRect.right = (SInt16)x;
    g_TextDirtyRect.top = (SInt16)y;
    g_TextDirtyRect.bottom = (SInt16)y;
    if (x >= g_TextClipRect.left && y >= g_TextClipRect.top && x <= g_TextClipRect.right
        && y + g_TextFontHeight <= g_TextClipRect.bottom) {
        g_TextPenX = x;
        g_TextPenY = y;
        if (g_TextFlags & (kTextFlagVCenter | kTextFlagMeasure)) {
            g_TextMeasuring = true;
            TextDrawLines(text);
            g_TextMeasuring = false;
            TextAdjustVertical(&y);
        }
        g_TextPenX = x;
        g_TextPenY = y;
        text = TextDrawLines(text);
    }
    g_TextDirtyRect.left -= 2;
    if (g_TextDirtyRect.left < g_TextClipRect.left)
        g_TextDirtyRect.left = g_TextClipRect.left;
    g_TextDirtyRect.top -= 2;
    if (g_TextDirtyRect.top < g_TextClipRect.top)
        g_TextDirtyRect.top = g_TextClipRect.top;
    g_TextDirtyRect.right += 2;
    if (g_TextDirtyRect.right > g_TextClipRect.right)
        g_TextDirtyRect.right = g_TextClipRect.right;
    g_TextDirtyRect.bottom += 2;
    if (g_TextDirtyRect.bottom > g_TextClipRect.bottom)
        g_TextDirtyRect.bottom = g_TextClipRect.bottom;
    return *text ? text : NULL;
}
