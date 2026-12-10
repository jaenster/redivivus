// ptc.cpp (attested: "C:\Src\Battle.net\Patcher\bnupdate\ptc.cpp" at .data 0x42b500, lines 359,
// 362, 364, 369, 388-391): the applier of the .ptc binary delta that every patched file of a patch
// archive is stored as. 2003 BNUpdate 0x4072c0-0x407b30, between progress.cpp and result.cpp; the
// +inf initialiser 0x407a60/0x407a70 comes from common.h. Function names are ours.
//
// Doubt (units.tsv): PtcGetInfo 0x407a80 sits after this unit's +inf initialiser and could be the
// first function of result.cpp; it is kept here because it reads the PTC header through
// PtcReadHeader.
//
// The format, as the code below reads it:
//
//   0x00  PTCHEADER (24 bytes, bnupdate.h): header size 0x18, version 4, flags (1: the new file is
//         stored whole after the header), CRC-32 and size of the old file, size and FILETIME of the
//         new one.
//   0x18  DWORD opsize, DWORD fixupsize
//   0x20  the op stream (opsize bytes), then the fixup stream (fixupsize bytes)
//
// Before the ops run, a copy of the old file is turned into WORD differences in place, from the top
// down: the WORD at i becomes WORD[i] - WORD[i - 2] for i = size - 2, size - 4, ... down to 2 (so on
// an odd size the WORDs sit at odd offsets and byte 0 is never touched).
//
// Each op is a WORD: type op & 0xc000, length op & 0x3fff (bytes). Types 0x4000 and 0x8000 first
// move the read position in the old file by a signed varint. Every type moves that position on by
// the length, as it moves the write position.
//   0x0000  copy `length` bytes that follow the op in the op stream
//   0x4000  copy `length` bytes of the old file
//   0x8000  per WORD: new WORD = difference WORD of the old file + the new file's previous WORD
//   0xc000  `length` zero bytes
//
// The fixups then add 16-bit values to WORDs of the new file: a signed varint gives the first
// value; while it is not 0, an absolute offset and offset steps (unsigned varints, ended by a 0)
// name the WORDs it is added to. Then, until a 0, an unsigned varint is added to the value and an
// absolute offset and its steps follow in the same way.
//
// Varints, by the first byte b0:
//   0xxxxxxx                   7 bits
//   10xxxxxx b1                (b0 & 0x3f) | b1 << 6                                   14 bits
//   110xxxxx b1 b2             (b0 & 0x1f) | b1 << 5 | b2 << 13                        21 bits
//   111xxxxx b1 b2 b3          (b0 & 0x1f) | b1 << 5 | b2 << 13 | b3 << 21             29 bits
// The signed form sign-extends from the top bit of each width.
//
// Nothing is bounds-checked against the buffers: the stream is trusted once the header and the old
// file's CRC match.
#include "bnupdate/bnupdate.h"

// The applier's state. The op and fixup functions take no arguments and work on these.
static const BYTE *s_source;            // 2003 BNUpdate: 0x430e90 the old file
static BYTE *s_delta;                   // 2003 BNUpdate: 0x430e98 its WORD-difference copy
static DWORD s_sourceSize;              // 2003 BNUpdate: 0x430ea0
static DWORD s_deltaSize;               // 2003 BNUpdate: 0x430ea8 written, never read
static BYTE *s_ops;                     // 2003 BNUpdate: 0x430eb0
static DWORD s_opSize;                  // 2003 BNUpdate: 0x430eb4
static DWORD s_fixupPos;                // 2003 BNUpdate: 0x430eb8 the fixup size, then the read position
static BYTE *s_fixups;                  // 2003 BNUpdate: 0x430ebc
static BYTE *s_output;                  // 2003 BNUpdate: 0x430ec4 the new file

static void PtcReadHeader(const BYTE *patch, PTCHEADER *header);
static void PtcApplyOps();
static void PtcApplyFixups();
static void PtcAddShort(short *dest, short value);
static DWORD PtcReadVarint(const BYTE *stream, DWORD *cursor);

// The signed varint of the op and fixup streams. It has no address: the binary has it inline in
// PtcApplyOps and PtcApplyFixups.
static inline int PtcReadSignedVarint(const BYTE *stream, DWORD *cursor) {
    DWORD pos = *cursor;
    BYTE first = stream[pos];
    int value;
    if (!(first & 0x80)) {
        value = (int)((DWORD)(first & 0x7f) << 25) >> 25;
        pos += 1;
    } else if (!(first & 0x40)) {
        value = (int)(((DWORD)(first & 0x3f) | (DWORD)stream[pos + 1] << 6) << 18) >> 18;
        pos += 2;
    } else {
        DWORD bits = (DWORD)(first & 0x1f) | (DWORD)stream[pos + 1] << 5 | (DWORD)stream[pos + 2] << 13;
        if (first & 0x20) {
            bits |= (DWORD)stream[pos + 3] << 21;
            value = (int)(bits << 3) >> 3;
            pos += 4;
        } else {
            value = (int)(bits << 11) >> 11;
            pos += 3;
        }
    }
    *cursor = pos;
    return value;
}

// The CRC of the old file. Its body is a jump to Crc32.
// 2003 BNUpdate: 0x4072c0
static DWORD PtcCrc32(const BYTE *data, DWORD bytes) {
    return Crc32(data, bytes);
}












































































































































































































































// Apply the delta `patch` (`patchsize` bytes) to the old file `source` (`sourcesize` bytes) into
// `dest`, which holds the header's destsize bytes (PtcGetInfo). FALSE when the header is not a
// version-4 header for exactly this old file.
// 2003 BNUpdate: 0x4072d0
BOOL ApplyPatch(const BYTE *patch, DWORD patchsize, BYTE *dest, const BYTE *source, DWORD sourcesize) {
    PTCHEADER header;

    s_ops = (BYTE *)patch;
    s_source = source;
    PtcReadHeader(patch, &header);
    if (header.headersize != sizeof(PTCHEADER))
        return FALSE;
    if (header.version != 4)
        return FALSE;
    if (header.sourcesize != sourcesize)
        return FALSE;
    if (header.crc != PtcCrc32(source, header.sourcesize))
        return FALSE;

    if (header.flags == 1) {
        memcpy(dest, patch + sizeof(PTCHEADER), header.destsize);
        return TRUE;
    }
    if (patchsize == sizeof(PTCHEADER))
        return TRUE;

    s_opSize = *(const DWORD *)(patch + 0x18);
    s_fixupPos = *(const DWORD *)(patch + 0x1c);
    s_ops = (BYTE *)SMemAlloc(s_opSize, __FILE__, __LINE__, 0);
    memcpy(s_ops, patch + 0x20, s_opSize);

    s_fixups = (BYTE *)SMemAlloc(s_fixupPos, __FILE__, __LINE__, 0);
    memcpy(s_fixups, patch + 0x20 + s_opSize, s_fixupPos);
    s_output = (BYTE *)SMemAlloc(header.destsize + 1, __FILE__, __LINE__, 0);
    s_sourceSize = header.sourcesize;
    s_source = source;
    s_deltaSize = header.sourcesize;

    s_delta = (BYTE *)SMemAlloc(header.sourcesize, __FILE__, __LINE__, 0);
    memcpy(s_delta, s_source, s_sourceSize);
    // Bug kept: the bound is unsigned, so an old file of 0 or 1 bytes starts the loop near 4 GB and
    // writes outside the copy (such a file cannot pass the size and CRC checks of a real patch).
    for (DWORD pos = s_sourceSize - 2; pos >= 2; pos -= 2)
        *(WORD *)(s_delta + pos) -= *(WORD *)(s_delta + pos - 2);

    if (s_opSize)
        PtcApplyOps();
    if (s_fixupPos)
        PtcApplyFixups();
    memcpy(dest, s_output, header.destsize);







    SMemFree(s_delta, __FILE__, __LINE__, 0);
    SMemFree(s_output, __FILE__, __LINE__, 0);
    SMemFree(s_ops, __FILE__, __LINE__, 0);
    SMemFree(s_fixups, __FILE__, __LINE__, 0);
    return TRUE;
}

// Copy the 24-byte header out of the (unaligned) patch, field by field.
// 2003 BNUpdate: 0x407530
static void PtcReadHeader(const BYTE *patch, PTCHEADER *header) {
    const PTCHEADER *source = (const PTCHEADER *)patch;
    header->headersize = source->headersize;
    header->version = source->version;
    header->flags = source->flags;
    header->crc = source->crc;
    header->sourcesize = source->sourcesize;
    header->destsize = source->destsize;
    header->filetime.dwLowDateTime = source->filetime.dwLowDateTime;
    header->filetime.dwHighDateTime = source->filetime.dwHighDateTime;
}

// Run the op stream into s_output.
// 2003 BNUpdate: 0x407570
static void PtcApplyOps() {
    DWORD outpos = 0;
    DWORD oppos = 0;
    int sourcepos = 0;

    while (oppos < s_opSize) {
        DWORD op = *(WORD *)(s_ops + oppos);
        DWORD type = op & 0xc000;
        DWORD length = op & 0x3fff;
        oppos += 2;
        if (type == 0x4000 || type == 0x8000)
            sourcepos += PtcReadSignedVarint(s_ops, &oppos);

        switch (type) {
        case 0x0000:
            memcpy(s_output + outpos, s_ops + oppos, length);
            sourcepos += length;
            outpos += length;
            oppos += length;
            break;
        case 0x4000:
            memcpy(s_output + outpos, s_source + sourcepos, length);
            outpos += length;
            sourcepos += length;
            break;
        case 0x8000:
            // Bug kept: the first WORD of the output adds the WORD before the buffer when the stream
            // starts with this op, and an odd length never reaches 0 and runs off the buffers.
            if (length) {
                do {
                    *(WORD *)(s_output + outpos) =
                        (WORD)(*(WORD *)(s_delta + sourcepos) + *(WORD *)(s_output + outpos - 2));
                    outpos += 2;
                    sourcepos += 2;
                    length -= 2;
                } while (length);
            }
            break;
        case 0xc000:
            memset(s_output + outpos, 0, length);
            outpos += length;
            sourcepos += length;
            break;
        }
    }
}

// Run the fixup stream over s_output. s_fixupPos is the stream's size on entry and its read
// position from here on.
// 2003 BNUpdate: 0x407730
static void PtcApplyFixups() {
    DWORD offset;
    DWORD step;

    s_fixupPos = 0;
    int value = PtcReadSignedVarint(s_fixups, &s_fixupPos);
    if (value) {
        offset = PtcReadVarint(s_fixups, &s_fixupPos);
        PtcAddShort((short *)(s_output + offset), (short)value);
        while ((step = PtcReadVarint(s_fixups, &s_fixupPos)) != 0) {
            offset += step;
            PtcAddShort((short *)(s_output + offset), (short)value);
        }
    }
    while ((step = PtcReadVarint(s_fixups, &s_fixupPos)) != 0) {
        value += step;
        offset = PtcReadVarint(s_fixups, &s_fixupPos);
        PtcAddShort((short *)(s_output + offset), (short)value);
        while ((step = PtcReadVarint(s_fixups, &s_fixupPos)) != 0) {
            offset += step;
            PtcAddShort((short *)(s_output + offset), (short)value);
        }
    }
}

// 2003 BNUpdate: 0x4079e0
static void PtcAddShort(short *dest, short value) {
    *dest += value;
}

// The unsigned varint at stream[*cursor]; *cursor moves past it.
// 2003 BNUpdate: 0x4079f0
static DWORD PtcReadVarint(const BYTE *stream, DWORD *cursor) {
    DWORD pos = *cursor;
    BYTE first = stream[pos];
    DWORD value;
    if (!(first & 0x80)) {
        value = first & 0x7f;
        pos += 1;
    } else if (!(first & 0x40)) {
        value = (DWORD)(first & 0x3f) | (DWORD)stream[pos + 1] << 6;
        pos += 2;
    } else {
        value = (DWORD)(first & 0x1f) | (DWORD)stream[pos + 1] << 5 | (DWORD)stream[pos + 2] << 13;
        if (first & 0x20) {
            value |= (DWORD)stream[pos + 3] << 21;
            pos += 4;
        } else {
            pos += 3;
        }
    }
    *cursor = pos;
    return value;
}

// The new file's size, whether it is stored whole and its time, from a patch's header. Every output
// is zeroed first; a NULL argument is ERROR_INVALID_PARAMETER. Accepts any version up to 4, where
// ApplyPatch accepts only 4, and tests only bit 0 of the flags, where ApplyPatch wants exactly 1.
// 2003 BNUpdate: 0x407a80
BOOL PtcGetInfo(const BYTE *patch, DWORD patchsize, DWORD *destsize, BOOL *wholefile, FILETIME *filetime) {
    PTCHEADER header;

    if (destsize)
        *destsize = 0;
    if (wholefile)
        *wholefile = FALSE;
    VALIDATEBEGIN;
    VALIDATE(patch);
    VALIDATE(destsize);
    VALIDATE(wholefile);
    VALIDATE(filetime);
    VALIDATEEND;

    if (!patch || patchsize < sizeof(PTCHEADER))
        return FALSE;
    PtcReadHeader(patch, &header);
    if (header.headersize != sizeof(PTCHEADER) || header.version > 4)
        return FALSE;
    *destsize = header.destsize;
    *wholefile = header.flags & 1;
    *filetime = header.filetime;
    return TRUE;
}

// Open questions:
// - PtcApplyOps and PtcApplyFixups leave no meaningful value in eax; they are written void.
// - Whether PtcGetInfo opens result.cpp instead (units.tsv).
