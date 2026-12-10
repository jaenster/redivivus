// MPQAPI.cpp: the Mopaq-API archive writer, as linked into the Mac Diablo II 1.00 installer
// (0x100120c4-0x10014b23). The file name is attested: every SMemAlloc/SMemFree passes __FILE__
// "MPQAPI.cpp", and each such statement below sits on the line the binary passes (204..1377).
// The 37 functions are those of the Windows 1.00 INSTALL.EXE's copy (tools/DiabInst/Mopaq2000/MPQAPI.cpp)
// one for one, in its source order, which Metrowerks emits unchanged; the line gaps inside each
// function match too, except where the byte swaps below were inserted. After them, at
// 0x10014870-0x10014b23, Metrowerks put the out-of-line template members and implicit constructors
// and destructors of the object (stpl.h marks each with its address; the list is at the end).
//
// Differences from the Windows copy, function by function:
// - all: one PowerPC calling convention (no __stdcall/__fastcall); Storm's Win32 layer stands in for
//   the Win32 calls (CreateFile, DeleteFile, ReadFile, ...); memcpy is Storm's CopyMemory; nodes are
//   freed with the global delete Storm exports (no sapi.h allocator).
// - ~_ARCHIVE: SMemFree on lines 204/205 (Win 189/190); clears pBlockTbl before pHashTbl.
// - setup_mpq_file_hdr: swaps every header field from little-endian after each read, before the
//   signature test.
// - setup_archive: swaps the block and hash tables to host order after decrypting them; lines 348/370
//   (Win 318/337).
// - WriteBlockTable, WriteHashTable: swap the table to little-endian before encrypting and writing it,
//   and back after (the table stays encrypted in memory, as on Windows).
// - VerifyArchive: Storm's list walk (stpl.h), with a delete path that is never taken.
// - WriteArchiveHeader: swaps every header field to little-endian before the write.
// - get_free_block: tests the flags twice.
// - add_free_block(archive, offset, size): the recursion is a real call (Windows turned it into a loop).
// - remove_file_from_list: the list walk, which deletes the matching entry and stops.
// - write_list_file: the "\r\n" terminator is a local static, set on the first call; both loops are
//   list walks; lines 840/866 (Win 771/797).
// - read_list_file: line 901 (Win 832).
// - read_file: swaps the sector offset table to host order after decrypting it; lines 939..1026
//   (Win 870..954).
// - ProcessBuffer: stores the sector offsets little-endian; line 1047 (Win 973).
// - EncryptBuffer: reads the sector offsets as little-endian.
// - AddFile: lines 1357/1374/1377 (Win 1283/1300/1303).
// - sign_file: reaches the SignFile stub (Sign.cpp), which always fails.
// - MPQCreateArchive: a null name returns (HARCHIVE)-1 with no error set (Windows: SetLastError
//   ERROR_INVALID_PARAMETER, NULL); maxFiles is not raised to 16; CreateFile fails with 0 and that
//   returns (HARCHIVE)-1, as does a failed setup_archive (Windows: NULL). The read-only flag error
//   still returns NULL.
// - MPQCreateFileFromMemory: ValidateFlags masks the parameter itself.
// - The rest (RoundUpToNextPowerOf2, CompactBlockTable, GetFileName, SetupHashEntry, HashName,
//   HashCheckName, HashAddEntry, add_free_block(archive, block), get_free_space, AllocateFileBlock,
//   WriteBlock, ReadBlock, add_file_to_list, remove_list_file, remove_file, ValidateFlags,
//   MPQDeleteFile, MPQCloseArchive): no difference.
// The bugs of the Windows copy are all here (each marked "Bug kept:").
//
// The on-disk structures are little-endian; the swaps are written with compat/Endian.h (and
// SwapDwordsLE, the original's out-of-line helper), so they are the identity on a little-endian host.
// Every on-disk, hash and cipher quantity is a fixed 32-bit (or 16-bit) type.
#include "mpqapi.h"
#include "stpl.h"
#include <string.h>

// Windows' min and max (windef.h), which the Windows copy uses.
#define max(a, b) (((a) > (b)) ? (a) : (b))
#define min(a, b) (((a) < (b)) ? (a) : (b))









// On disk, little-endian.
typedef struct _ARCHIVEHEADER {
    uint32_t signature;
    uint32_t headersize;
    uint32_t filesize;
    uint16_t version;
    uint16_t sectorsizeid;
    uint32_t hashoffset;
    uint32_t blockoffset;
    uint32_t hashcount;
    uint32_t blockcount;
} ARCHIVEHEADER;

typedef struct _HASHENTRY {
    uint32_t hashcheck[2];
    uint32_t lcid;
    uint32_t block;
} HASHENTRY;

typedef struct _BLOCKENTRY {
    uint32_t offset;
    uint32_t sizealloc;
    uint32_t sizefile;
    uint32_t flags;
} BLOCKENTRY;

static_assert(sizeof(unsigned) == 4, "the hash and cipher work on 32-bit words");
static_assert(sizeof(_ARCHIVEHEADER) == 0x20 && sizeof(_HASHENTRY) == 0x10 && sizeof(_BLOCKENTRY) == 0x10,
              "on-disk sizes");

// 0x10c bytes on the Mac.
struct _LISTFILEENTRY : TSLinkedNode<_LISTFILEENTRY> {
    char filename[MAX_PATH];
};
typedef _LISTFILEENTRY LISTFILEENTRY;

// 0x154 bytes on the Mac (offsets below); the same layout as the Windows copy.
struct _ARCHIVE : TSLinkedNode<_ARCHIVE> {
    /*0x008*/ HANDLE ioMPQ;
    /*0x00c*/ unsigned dwFlags;
    /*0x010*/ char szArchiveName[MAX_PATH];
    /*0x114*/ unsigned dwHeaderOffset;
    /*0x118*/ unsigned dwNextFileStart;
    /*0x11c*/ unsigned dwBlockTblEntries;
    /*0x120*/ DWORD dwBlockTblSize;
    /*0x124*/ unsigned dwBlockOffset;
    /*0x128*/ _BLOCKENTRY *pBlockTbl;
    /*0x12c*/ unsigned dwHashTblEntries;
    /*0x130*/ DWORD dwHashTblSize;
    /*0x134*/ unsigned dwHashOffset;
    /*0x138*/ _HASHENTRY *pHashTbl;
    /*0x13c*/ TSList<_LISTFILEENTRY> filelist;
    /*0x148*/ BOOL filelistsuppress;
    /*0x14c*/ unsigned dwArchiveSize;
    /*0x150*/ unsigned sdwSigOffset;

    ~_ARCHIVE();
};
typedef _ARCHIVE ARCHIVE;

template <>
struct TSTypeName<_LISTFILEENTRY> {
    static constexpr const char *name = "_LISTFILEENTRY";
};
template <>
struct TSTypeName<_ARCHIVE> {
    static constexpr const char *name = "_ARCHIVE";
};

// What a HARCHIVE points at, from the global operator new (4 bytes on the Mac).
typedef struct _ARCHIVEHANDLE {
    ARCHIVE *archive;
    _ARCHIVEHANDLE(ARCHIVE *newarchive) { archive = newarchive; }
} *ARCHIVEHANDLE;

// 1.00 Mac: 1001afe4
static uint32_t sgLcid;
// 1.00 Mac: 1001f8d0
static const char sgszSigName[] = "(signature)";
// 1.00 Mac: 1001f8dc
static const char sgszListName[] = "(listfile)";
// Bug kept (Mac only, not reproducible here): the application has no fragment init routine and the
// object's static initializer is not linked, so on the Mac this list is never constructed and stays
// zero-filled. The first LinkNode then writes the archive pointer to address 0, and so does the last
// Unlink; the list still works. Here the constructor runs.
// 1.00 Mac: 10021800
static TSList<ARCHIVE> archivelist;

static BOOL read_list_file(ARCHIVE *archive);
static BOOL read_file(ARCHIVE *archive, const char *filename, unsigned char **outbuffer, unsigned *outsize, unsigned *flags, BOOL extrazerobyte);
static BOOL remove_file(ARCHIVE *archive, const char *pszName);

// 1.00 Mac: 100120c4
static unsigned RoundUpToNextPowerOf2(unsigned number) {
    unsigned newnumber = 1;
    while (newnumber < number)
        newnumber <<= 1;
    return newnumber;
}

// The members' destructors then unlink the file list and the archive's own link.
// 1.00 Mac: 100120e0
_ARCHIVE::~_ARCHIVE() {




































    if (pBlockTbl) SMemFree(pBlockTbl, __FILE__, __LINE__, 0);
    if (pHashTbl) SMemFree(pHashTbl, __FILE__, __LINE__, 0);
    pBlockTbl = NULL;
    pHashTbl = NULL;
    filelist.Clear();
}

// Finds the archive header: from offset 0 in steps of 0x200, or, when the flags do not open an
// existing archive, a fresh header at offset 0.
// 1.00 Mac: 10012238
static BOOL setup_mpq_file_hdr(HANDLE handle, unsigned flags, _ARCHIVEHEADER *pHdr, unsigned *offset) {
    *offset = 0;
    unsigned filelen = GetFileSize(handle, NULL);
    if ((flags & MPQAPI_ARCHIVE_OPEN_EXISTING) && !filelen)
        return FALSE;

    if (flags & (MPQAPI_ARCHIVE_OPEN_EXISTING | MPQAPI_ARCHIVE_OPEN_ALWAYS | MPQAPI_ARCHIVE_FLAG_40)) {
        DWORD bytesread;
        do {
            SetFilePointer(handle, *offset, NULL, FILE_BEGIN);
            bytesread = 0;
            ReadFile(handle, pHdr, sizeof(_ARCHIVEHEADER), &bytesread, NULL);
            if (bytesread != sizeof(_ARCHIVEHEADER))
                break;

            pHdr->signature    = SwapLE32(pHdr->signature);
            pHdr->headersize   = SwapLE32(pHdr->headersize);
            pHdr->filesize     = SwapLE32(pHdr->filesize);
            pHdr->version      = SwapLE16(pHdr->version);
            pHdr->sectorsizeid = SwapLE16(pHdr->sectorsizeid);
            pHdr->hashoffset   = SwapLE32(pHdr->hashoffset);
            pHdr->blockoffset  = SwapLE32(pHdr->blockoffset);
            pHdr->hashcount    = SwapLE32(pHdr->hashcount);
            pHdr->blockcount   = SwapLE32(pHdr->blockcount);

            if ((pHdr->signature == SIGNATURE) && !(flags & MPQAPI_ARCHIVE_FLAG_40)) {
                if (pHdr->version > VERSION) {
                    SetLastError(MPQAPI_ERROR_BAD_ARCHIVE_HEADER);
                    return FALSE;
                }
                return TRUE;
            }
            else
                *offset += 0x200;
        } while ((pHdr->signature != SIGNATURE) && ((filelen -= bytesread) != 0));

        if (flags & MPQAPI_ARCHIVE_OPEN_EXISTING) {
            SetLastError(MPQAPI_ERROR_INVALID_ARCHIVE);
            return FALSE;
        }
    }

    memset(pHdr, 0, sizeof(_ARCHIVEHEADER));
    pHdr->signature    = SIGNATURE;
    pHdr->headersize   = sizeof(_ARCHIVEHEADER);
    pHdr->sectorsizeid = SECTORSIZEID;
    pHdr->version      = VERSION;
    return TRUE;
}

// Reads the header and both tables into the archive object. The block table gets 100 spare entries;
// the list file is read when the archive is opened, and kept up to date on a new archive only with
// flag 1.
// Bug kept: the first file starts at the lower of the two table offsets, so data behind the tables
// is overwritten.
// 1.00 Mac: 10012420
static BOOL setup_archive(ARCHIVE *p, const char *filename, HANDLE handle, unsigned flags, unsigned minHashEntries) {
    _ARCHIVEHEADER hdr;
    unsigned offset;
    memset(&hdr, 0, sizeof(hdr));
    if (!setup_mpq_file_hdr(handle, flags, &hdr, &offset))
        return FALSE;

    SStrCopy(p->szArchiveName, filename, sizeof(p->szArchiveName));
    p->ioMPQ          = handle;
    p->dwFlags        = flags;
    p->dwHeaderOffset = offset;

    p->dwBlockTblEntries = max(max(hdr.hashcount, hdr.blockcount), minHashEntries);
    p->dwBlockTblEntries += 100;
    p->dwBlockTblSize    = p->dwBlockTblEntries * sizeof(_BLOCKENTRY);































































    p->pBlockTbl = (_BLOCKENTRY *)SMemAlloc(p->dwBlockTblSize, __FILE__, __LINE__, 0);
    memset(p->pBlockTbl, 0, p->dwBlockTblSize);
    if (hdr.blockcount) {
        SetFilePointer(p->ioMPQ, p->dwHeaderOffset + hdr.blockoffset, NULL, FILE_BEGIN);
        DWORD bytes = hdr.blockcount * sizeof(_BLOCKENTRY);
        ReadFile(p->ioMPQ, p->pBlockTbl, bytes, &bytes, NULL);
        Decrypt((unsigned *)p->pBlockTbl, hdr.blockcount * sizeof(_BLOCKENTRY), Hash("(block table)", HASH_ENCRYPTKEY));
        SwapDwordsLE((DWORD *)p->pBlockTbl, p->dwBlockTblEntries * (sizeof(_BLOCKENTRY) / sizeof(DWORD)));
    }

    p->dwHashTblEntries = hdr.hashcount ? hdr.hashcount : minHashEntries;
    p->dwHashTblSize    = p->dwHashTblEntries * sizeof(_HASHENTRY);










    p->pHashTbl = (_HASHENTRY *)SMemAlloc(p->dwHashTblSize, __FILE__, __LINE__, 0);
    memset(p->pHashTbl, 0xFF, p->dwHashTblSize);
    if (hdr.hashcount) {
        SetFilePointer(p->ioMPQ, p->dwHeaderOffset + hdr.hashoffset, NULL, FILE_BEGIN);
        ReadFile(p->ioMPQ, p->pHashTbl, p->dwHashTblSize, &p->dwHashTblSize, NULL);
        Decrypt((unsigned *)p->pHashTbl, p->dwHashTblSize, Hash("(hash table)", HASH_ENCRYPTKEY));
        SwapDwordsLE((DWORD *)p->pHashTbl, p->dwHashTblEntries * (sizeof(_HASHENTRY) / sizeof(DWORD)));
    }

    p->dwNextFileStart = max(sizeof(_ARCHIVEHEADER), min(hdr.hashoffset, hdr.blockoffset));

    if (p->dwFlags & (MPQAPI_ARCHIVE_OPEN_EXISTING | MPQAPI_ARCHIVE_OPEN_ALWAYS))
        read_list_file(p);
    else if (!(p->dwFlags & MPQAPI_ARCHIVE_FLAG_1))
        p->filelistsuppress = TRUE;
    return TRUE;
}

// Drops the unused entries at the end of the block table, then every empty entry inside it,
// renumbering the hash entries behind each one.
// Bug kept: the first loop has no lower bound; a table with no file in it runs off its start.
// 1.00 Mac: 100126f4
static void CompactBlockTable(ARCHIVE *archive) {
    _BLOCKENTRY *pBlk;

    pBlk = archive->pBlockTbl + archive->dwBlockTblEntries - 1;
    while (!pBlk->offset) {
        pBlk--;
        archive->dwBlockTblEntries--;
        archive->dwBlockTblSize -= sizeof(_BLOCKENTRY);
    }

    if (archive->dwBlockTblEntries == 1)
        return;

    pBlk = archive->pBlockTbl;
    for (unsigned entry = 0; entry < archive->dwBlockTblEntries; ) {
        if (pBlk->offset || pBlk->sizealloc) {
            pBlk++;
            entry++;
            continue;
        }

        memmove(pBlk, pBlk + 1, (archive->dwBlockTblEntries - entry - 1) * sizeof(_BLOCKENTRY));
        archive->dwBlockTblSize -= sizeof(_BLOCKENTRY);
        archive->dwBlockTblEntries--;

        _HASHENTRY *hash = archive->pHashTbl;
        for (unsigned hashentry = 0; hashentry < archive->dwHashTblEntries; hashentry++, hash++) {
            if ((hash->block == HASH_BLOCK_UNUSED) || (hash->block == HASH_BLOCK_FREED))
                continue;
            if (hash->block > entry)
                hash->block--;
        }
    }
}

// Swaps the block table to little-endian, encrypts it in place, writes it at the file pointer and
// swaps it back (still encrypted).
// 1.00 Mac: 1001282c
static BOOL WriteBlockTable(ARCHIVE *archive) {
    SwapDwordsLE((DWORD *)archive->pBlockTbl, archive->dwBlockTblEntries * (sizeof(_BLOCKENTRY) / sizeof(DWORD)));
    Encrypt((unsigned *)archive->pBlockTbl, archive->dwBlockTblSize, Hash("(block table)", HASH_ENCRYPTKEY));
    BOOL result = WriteFile(archive->ioMPQ, archive->pBlockTbl, archive->dwBlockTblSize, &archive->dwBlockTblSize, NULL);
    SwapDwordsLE((DWORD *)archive->pBlockTbl, archive->dwBlockTblEntries * (sizeof(_BLOCKENTRY) / sizeof(DWORD)));
    return result;
}

// 1.00 Mac: 100128b8
static BOOL WriteHashTable(ARCHIVE *archive) {
    SwapDwordsLE((DWORD *)archive->pHashTbl, archive->dwHashTblEntries * (sizeof(_HASHENTRY) / sizeof(DWORD)));
    Encrypt((unsigned *)archive->pHashTbl, archive->dwHashTblSize, Hash("(hash table)", HASH_ENCRYPTKEY));
    BOOL result = WriteFile(archive->ioMPQ, archive->pHashTbl, archive->dwHashTblSize, &archive->dwHashTblSize, NULL);
    SwapDwordsLE((DWORD *)archive->pHashTbl, archive->dwHashTblEntries * (sizeof(_HASHENTRY) / sizeof(DWORD)));
    return result;
}

// 1.00 Mac: 10012944
static BOOL VerifyArchive(HARCHIVE handle) {
    TSITERATE_BEGIN(ARCHIVE, archivelist, node)
        if (node == ((_ARCHIVEHANDLE *)handle)->archive)
            return TRUE;
    TSITERATE_END(ARCHIVE, node)
    return FALSE;
}

// 1.00 Mac: 10012a04
static BOOL WriteArchiveHeader(ARCHIVE *archive, unsigned dwNewHeaderOffset) {
    SetFilePointer(archive->ioMPQ, dwNewHeaderOffset, NULL, FILE_BEGIN);

    _ARCHIVEHEADER Header;
    DWORD bytes;
    Header.signature    = SIGNATURE;
    Header.headersize   = sizeof(_ARCHIVEHEADER);
    Header.filesize     = archive->dwArchiveSize;
    Header.version      = VERSION;
    Header.sectorsizeid = SECTORSIZEID;
    Header.hashoffset   = archive->dwHashOffset;
    Header.blockoffset  = archive->dwBlockOffset;
    Header.hashcount    = archive->dwHashTblEntries;
    Header.blockcount   = archive->dwBlockTblEntries;

    Header.signature    = SwapLE32(Header.signature);
    Header.headersize   = SwapLE32(Header.headersize);
    Header.filesize     = SwapLE32(Header.filesize);
    Header.version      = SwapLE16(Header.version);
    Header.sectorsizeid = SwapLE16(Header.sectorsizeid);
    Header.hashoffset   = SwapLE32(Header.hashoffset);
    Header.blockoffset  = SwapLE32(Header.blockoffset);
    Header.hashcount    = SwapLE32(Header.hashcount);
    Header.blockcount   = SwapLE32(Header.blockcount);
    return WriteFile(archive->ioMPQ, &Header, sizeof(Header), &bytes, NULL);
}

// The name after the last ':' and the last '\'.
// 1.00 Mac: 10012b10
static const char *GetFileName(const char *szFullPath) {
    const char *pszTemp;

    const char *pszName = szFullPath;
    while ((pszTemp = strchr(pszName, ':')) != NULL)
        pszName = pszTemp + 1;
    while ((pszTemp = strchr(pszName, '\\')) != NULL)
        pszName = pszTemp + 1;
    return pszName;
}

// 1.00 Mac: 10012b74
static void SetupHashEntry(_HASHENTRY *hashentry, const char *filename, uint32_t lcid) {
    hashentry->hashcheck[0] = Hash(filename, HASH_CHECK0);
    hashentry->hashcheck[1] = Hash(filename, HASH_CHECK1);
    hashentry->lcid  = lcid;
    hashentry->block = 0;
}

// The name's hash entry, or the first never-used entry on its probe chain, or 0xFFFFFFFE when the
// table is full.
// 1.00 Mac: 10012be0
static unsigned HashName(ARCHIVE *archive, const char *filename, uint32_t lcid) {
    unsigned hashindex  = Hash(filename, HASH_INDEX);
    unsigned entry      = hashindex & (archive->dwHashTblEntries - 1);
    unsigned firstentry = entry;
    _HASHENTRY hashentry;

    SetupHashEntry(&hashentry, filename, lcid);
    while (archive->pHashTbl[entry].block != HASH_BLOCK_UNUSED) {
        if ((archive->pHashTbl[entry].hashcheck[0] == hashentry.hashcheck[0]) &&
            (archive->pHashTbl[entry].hashcheck[1] == hashentry.hashcheck[1]) &&
            (archive->pHashTbl[entry].lcid == hashentry.lcid))
            return entry;

        entry = (entry + 1) & (archive->dwHashTblEntries - 1);
        if (entry == firstentry)
            return 0xFFFFFFFE;
    }
    return entry;
}

// The name's hash entry when it holds a file, else HASH_ENTRY_UNUSED (or 0xFFFFFFFE: table full).
// 1.00 Mac: 10012cbc
static unsigned HashCheckName(ARCHIVE *archive, const char *filename, uint32_t lcid) {
    unsigned hashoffset = HashName(archive, filename, lcid);
    if ((hashoffset == HASH_ENTRY_UNUSED) || (hashoffset == 0xFFFFFFFE))
        return hashoffset;
    if ((archive->pHashTbl[hashoffset].block == HASH_BLOCK_UNUSED) ||
        (archive->pHashTbl[hashoffset].block == HASH_BLOCK_FREED))
        return HASH_ENTRY_UNUSED;

    return hashoffset;
}

// 1.00 Mac: 10012d2c
static BOOL HashAddEntry(ARCHIVE *archive, const char *filename, unsigned blockindex, uint32_t lcid) {
    unsigned hashoffset;
    _HASHENTRY newentry;
    hashoffset = HashName(archive, filename, lcid);
    if (hashoffset == 0xFFFFFFFE)
        return FALSE;
    if ((archive->pHashTbl[hashoffset].block != HASH_BLOCK_UNUSED) &&
        (archive->pHashTbl[hashoffset].block != HASH_BLOCK_FREED))
        return FALSE;

    SetupHashEntry(&newentry, filename, lcid);
    archive->pHashTbl[hashoffset].hashcheck[0] = newentry.hashcheck[0];
    archive->pHashTbl[hashoffset].hashcheck[1] = newentry.hashcheck[1];
    archive->pHashTbl[hashoffset].lcid  = lcid;
    archive->pHashTbl[hashoffset].block = blockindex;
    return TRUE;
}

// The first block entry with no flags, no allocation and no file size.
// 1.00 Mac: 10012df8
static _BLOCKENTRY *get_free_block(ARCHIVE *archive, unsigned *pdwBlockIndex) {
    _BLOCKENTRY *pBlk = archive->pBlockTbl;
    for (unsigned i = 0; i < archive->dwBlockTblEntries; i++, pBlk++) {
        if (pBlk->flags) continue;
        if (pBlk->sizealloc) continue;
        if (pBlk->flags) continue;      // tested twice in the Mac code (0x10012e10, 0x10012e28)
        if (pBlk->sizefile) continue;

        if (pdwBlockIndex) *pdwBlockIndex = i;
        return pBlk;
    }
    return NULL;
}

// Returns a freed range to the free list, merged with a free range it touches, or to the end of
// the data.
// 1.00 Mac: 10012e64
static void add_free_block(ARCHIVE *archive, unsigned dwOffset, unsigned dwSize) {
    _BLOCKENTRY *pBlk = archive->pBlockTbl;
    for (unsigned i = archive->dwBlockTblEntries; i--; pBlk++) {
        if (!pBlk->offset) continue;
        if (pBlk->flags) continue;
        if (pBlk->sizefile) continue;

        if ((pBlk->offset == dwOffset) && (pBlk->sizealloc == dwSize)) return;
        if (pBlk->offset + pBlk->sizealloc == dwOffset) {
            dwOffset = pBlk->offset;
            dwSize += pBlk->sizealloc;
        }
        else if (dwOffset + dwSize == pBlk->offset) {
            dwSize += pBlk->sizealloc;
        }
        else
            continue;

        memset(pBlk, 0, sizeof(_BLOCKENTRY));
        add_free_block(archive, dwOffset, dwSize);
        return;
    }

    if (dwOffset + dwSize == archive->dwNextFileStart) {
        archive->dwNextFileStart = dwOffset;
        return;
    }

    pBlk = get_free_block(archive, NULL);
    if (!pBlk) return;

    pBlk->offset    = dwOffset;
    pBlk->sizealloc = dwSize;
    pBlk->sizefile  = 0;
    pBlk->flags     = 0;
}

// 1.00 Mac: 10012f80
static void add_free_block(ARCHIVE *archive, _BLOCKENTRY *block) {
    unsigned offset = block->offset;
    unsigned size   = block->sizealloc;
    memset(block, 0, sizeof(_BLOCKENTRY));
    add_free_block(archive, offset, size);
}

// Space for a file: carved from the front of the first free range that is large enough (an
// emptied range's entry is cleared), else taken at the end of the data.
// 1.00 Mac: 10012fe0
static unsigned get_free_space(ARCHIVE *archive, unsigned spaceneeded, unsigned *spaceallocated) {
    _BLOCKENTRY *pBlk = archive->pBlockTbl;
    for (unsigned i = archive->dwBlockTblEntries; i--; pBlk++) {
        if (!pBlk->offset) continue;
        if (pBlk->flags) continue;
        if (pBlk->sizefile) continue;
        if (pBlk->sizealloc < spaceneeded) continue;

        *spaceallocated = spaceneeded;
        unsigned dwOffset = pBlk->offset;
        pBlk->offset += spaceneeded;
        if (!(pBlk->sizealloc -= spaceneeded))
            memset(pBlk, 0, sizeof(_BLOCKENTRY));
        return dwOffset;
    }

    *spaceallocated = spaceneeded;
    unsigned dwOffset = archive->dwNextFileStart;
    archive->dwNextFileStart += spaceneeded;
    return dwOffset;
}

// A block entry for a new file and its space.
// Bug kept: with no free entry it returns 0, a valid index; AddFile tests for 0xFFFFFFFF.
// 1.00 Mac: 100130a0
static unsigned AllocateFileBlock(ARCHIVE *archive, unsigned spaceneeded, unsigned filesize, unsigned fileflags) {
    unsigned blockIndex;
    _BLOCKENTRY *pBlk = get_free_block(archive, &blockIndex);
    if (!pBlk)
        return 0;

    spaceneeded = max(spaceneeded, 1);
    unsigned spaceallocated = 0;
    pBlk->offset    = get_free_space(archive, spaceneeded, &spaceallocated);
    pBlk->sizealloc = spaceallocated;
    pBlk->sizefile  = filesize;
    pBlk->flags     = fileflags | MPQ_ALLOCATED;
    return blockIndex;
}

// 1.00 Mac: 10013138
static BOOL WriteBlock(ARCHIVE *archive, const _BLOCKENTRY *block, unsigned char *filebuffer) {
    DWORD bytes;
    SetFilePointer(archive->ioMPQ, block->offset + archive->dwHeaderOffset, NULL, FILE_BEGIN);
    if (!WriteFile(archive->ioMPQ, filebuffer, block->sizealloc, &bytes, NULL))
        return FALSE;
    if (bytes != block->sizealloc) return FALSE;
    return TRUE;
}

// 1.00 Mac: 100131e0
static BOOL ReadBlock(ARCHIVE *archive, const _BLOCKENTRY *block, unsigned char *readbuffer) {
    DWORD bytes;
    SetFilePointer(archive->ioMPQ, block->offset + archive->dwHeaderOffset, NULL, FILE_BEGIN);
    if (!ReadFile(archive->ioMPQ, readbuffer, block->sizealloc, &bytes, NULL))
        return FALSE;
    if (bytes != block->sizealloc) return FALSE;
    return TRUE;
}

// 1.00 Mac: 10013288
static void remove_file_from_list(ARCHIVE *archive, const char *pszFile) {
    TSITERATE_BEGIN(LISTFILEENTRY, archive->filelist, entry)
        if (!_stricmp(entry->filename, pszFile))
            TSITERATE_DELETE_AND_STOP(LISTFILEENTRY, entry);
    TSITERATE_END(LISTFILEENTRY, entry)
}

// 1.00 Mac: 1001335c
static void add_file_to_list(ARCHIVE *archive, const char *pszFile) {
    if (archive->filelistsuppress)
        return;
    if (!_stricmp(pszFile, sgszListName))
        return;

    remove_file_from_list(archive, pszFile);

    LISTFILEENTRY *entry = archive->filelist.NewNode(2);
    SStrCopy(entry->filename, pszFile, sizeof(entry->filename));
}

// 1.00 Mac: 10013424
static void remove_list_file(ARCHIVE *archive) {
    archive->filelist.Clear();
    archive->filelistsuppress = TRUE;
}

// Stores the file list as "(listfile)", one name and "\r\n" each, or deletes it when the list is
// empty.
// 1.00 Mac: 100134a8
static void write_list_file(HARCHIVE handle, ARCHIVE *archive) {
    // Data 0x1001afe0, with its first-call guard at 0x1001afdc.
    static const char *terminator = "\r\n";

    if (archive->filelist.IsEmpty()) {
        MPQDeleteFile(handle, sgszListName);
        return;
    }

    unsigned length = 0;
    unsigned terminatorlen = SStrLen(terminator);
    TSITERATE_BEGIN(LISTFILEENTRY, archive->filelist, entry)
        length += SStrLen(entry->filename) + terminatorlen;
    TSITERATE_END(LISTFILEENTRY, entry)

    ++length;











































































































    unsigned char *listfilebuffer = (unsigned char *)SMemAlloc(length, __FILE__, __LINE__, 0);
    char *curr = (char *)listfilebuffer;
    unsigned bytesleft = length;
    TSITERATE_BEGIN(LISTFILEENTRY, archive->filelist, entry)
        unsigned copied = SStrCopy(curr, entry->filename, bytesleft);
        bytesleft -= copied;
        curr += copied;
        copied = SStrCopy(curr, terminator, bytesleft);
        curr += copied;
        bytesleft -= copied;
    TSITERATE_END(LISTFILEENTRY, entry)














    MPQCreateFileFromMemory(handle, sgszListName, MPQ_ENCRYPTED | MPQ_ENCRYPTED_FIXLOC | MPQ_COMPRESSED_SCOMP | MPQAPI_FILE_FLAG_1, listfilebuffer, length - 1);
    SMemFree(listfilebuffer, __FILE__, __LINE__, 0);
}

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmaybe-uninitialized" // listsize: read_file's `if (size)` (Bug kept)
#endif
// Reads "(listfile)" into the file list: names up to ';', '\r' or '\n', stopping at a '*'.
// 1.00 Mac: 100136e4
static BOOL read_list_file(ARCHIVE *archive) {
    const char *listbuffer;
    unsigned listsize;
    if (!read_file(archive, sgszListName, (unsigned char **)&listbuffer, &listsize, NULL, TRUE))
        return FALSE;

    unsigned index = 0;
    while (index < listsize && listbuffer[index]) {
        if (strchr("*", listbuffer[index]))
            break;

        char filename[MAX_PATH + 1];
        int filenamelength = (int)strcspn(listbuffer + index, ";\r\n");
        SStrCopy(filename, listbuffer + index, min(sizeof(filename), (unsigned)filenamelength + 1));

        LISTFILEENTRY *entry = archive->filelist.NewNode(2);
        SStrCopy(entry->filename, filename, sizeof(entry->filename));

        index += filenamelength;
        if (index > listsize)
            break;
        index += (unsigned)strspn(listbuffer + index, ";\r\n");
    }
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic pop
#endif
    SMemFree((void *)listbuffer, __FILE__, __LINE__, 0);
    return TRUE;
}

// Reads a file out of the archive: decrypts the sector offset table and the sectors, then
// decompresses each sector. Only the list file is read with it.
// Bug kept: the sector count comes from the allocated (compressed) size, not the file size. A
// compressed file of more than one sector is misread: SCompDecompress rejects the sectors without
// writing, so the buffer keeps whatever Storm's SMemAlloc left in it (it clears memory only with
// flag 8). On the disc's "Diablo II Sounds" the 2328 names of the list file are lost this way, and
// the list the installer writes back holds only its own members plus what that memory held.
// Bug kept: the key is always that of "(listfile)", whatever the name.
// Bug kept: the offset table is decrypted (and swapped) and used even for a file that is neither
// encrypted nor compressed.
// 1.00 Mac: 1001384c
static BOOL read_file(ARCHIVE *archive, const char *filename, unsigned char **outbuffer, unsigned *outsize, unsigned *flags, BOOL extrazerobyte) {
    unsigned entry = HashCheckName(archive, filename, sgLcid);
    if (entry == HASH_ENTRY_UNUSED || entry == 0xFFFFFFFE) {
        SetLastError(MPQAPI_ERROR_FILE_NOT_FOUND);
        return FALSE;
    }

    _HASHENTRY *hash = &archive->pHashTbl[entry];
    _BLOCKENTRY *block = &archive->pBlockTbl[hash->block];

    if (!(block->flags & MPQ_ALLOCATED)) {
        SetLastError(MPQAPI_ERROR_FILE_NOT_FOUND);
        return FALSE;
    }

    if (flags)
        *flags = block->flags;

    unsigned offset = block->offset;
    unsigned size = block->sizealloc;
    unsigned filesize = block->sizefile;
    unsigned sectors = (size + (SECTORSIZE - 1)) / SECTORSIZE;
    unsigned sectoroffsetsize = (sectors + 1) * sizeof(uint32_t);


    unsigned char *allocbuffer = (unsigned char *)SMemAlloc(size, __FILE__, __LINE__, 0);
    if (!ReadBlock(archive, block, allocbuffer)) {
        SMemFree(allocbuffer, __FILE__, __LINE__, 0);
        return FALSE;
    }

    unsigned char *filebuffer;
    if (extrazerobyte) {
        filebuffer = (unsigned char *)SMemAlloc(filesize + 1, __FILE__, __LINE__, 0);
        filebuffer[filesize] = 0;
    }
    else
        filebuffer = (unsigned char *)SMemAlloc(filesize, __FILE__, __LINE__, 0);

    unsigned dwEncryptionKey = Hash(sgszListName, HASH_ENCRYPTKEY);
    if (block->flags & MPQ_ENCRYPTED_FIXLOC)
        dwEncryptionKey = (dwEncryptionKey + offset) ^ block->sizefile;

    uint32_t *sectoroffsettable = (uint32_t *)allocbuffer;
    unsigned char *buffer = allocbuffer + sectoroffsetsize;
    Decrypt(sectoroffsettable, sectoroffsetsize, dwEncryptionKey + -1);
    SwapDwordsLE(sectoroffsettable, sectors + 1);

    if (block->flags & MPQ_ENCRYPTED) {
        unsigned location = 0;
        unsigned sector = 0;
        while (sector < sectors) {
            unsigned processbytes;
            if (block->flags & MPQ_COMPRESSEDMASK)
                processbytes = *(sectoroffsettable + sector + 1) - sectoroffsettable[sector];
            else {
                processbytes = min(SECTORSIZE, size - location);
                if (sector == sectors - 1 && (block->sizefile & (SECTORSIZE - 1)))
                    processbytes = min(processbytes, block->sizefile & (SECTORSIZE - 1));
            }
            Decrypt((unsigned *)(buffer + location), processbytes & ~3, dwEncryptionKey + sector);

            ++sector;
            location += processbytes;
        }
    }

    unsigned sector = 0;
    int destloc = 0, srcloc = 0;
    while (sector < sectors) {
        unsigned sourcebytes = *(sectoroffsettable + sector + 1) - sectoroffsettable[sector];
        unsigned targetbytes = (sector == sectors - 1)
                                 ? ((block->sizefile && !(block->sizefile & (SECTORSIZE - 1)))
                                      ? SECTORSIZE
                                      : (block->sizefile & (SECTORSIZE - 1)))
                                 : SECTORSIZE;

        if (targetbytes > sourcebytes) {
            DWORD destsize = targetbytes;
            SCompDecompress((uint32_t *)(filebuffer + destloc), &destsize, (uint32_t *)(buffer + srcloc), sourcebytes);
        }
        else
            CopyMemory(filebuffer + destloc, buffer + srcloc, sourcebytes);

        destloc += targetbytes;
        srcloc += sourcebytes;
        ++sector;
    }
















    SMemFree(allocbuffer, __FILE__, __LINE__, 0);

    if (size)       // Bug kept: tests the block size, not outsize; a 0-byte block leaves it unset
        *outsize = filesize;

    if (buffer)
        *outbuffer = filebuffer;
    else
        SMemFree(filebuffer, __FILE__, __LINE__, 0);

    return TRUE;
}

// Splits the data into sectors of 4096 bytes; with a compression flag each sector is compressed
// (flag 0x100: the old PKWARE Compress, otherwise SComp's PKWARE implode) behind a table of
// little-endian sector offsets. Returns the stored size.
// 1.00 Mac: 10013bd4
static unsigned ProcessBuffer(unsigned char *pSrcBuffer, unsigned char **ppDstBuffer, unsigned dwSrcSize, unsigned dwEncryptionKey, unsigned dwFlags) {
    (void)dwEncryptionKey;
    unsigned sectoroffsetsize = ((dwSrcSize + (SECTORSIZE - 1)) / SECTORSIZE + 1) * sizeof(uint32_t);

    unsigned sector = 0;
    unsigned char *pSrcLoc = pSrcBuffer;
    unsigned dwSrcLeft = dwSrcSize;





    unsigned char *pDstBuffer = *ppDstBuffer = (unsigned char *)SMemAlloc(dwSrcSize + sectoroffsetsize, __FILE__, __LINE__, 0);
    DWORD dwDstSize = (dwFlags & MPQ_COMPRESSEDMASK) ? sectoroffsetsize : 0;
    unsigned char *pDstLoc = pDstBuffer + dwDstSize;

    while (dwSrcLeft) {
        unsigned srcbytes = min(dwSrcLeft, SECTORSIZE);
        DWORD dstbytes = srcbytes;

        if (dwFlags & MPQ_COMPRESSEDMASK) {
            if (dwFlags & MPQ_COMPRESSED_PKWARE)
                dstbytes = Compress(pDstLoc, pSrcLoc, srcbytes);
            else
                SCompCompress(pDstLoc, &dstbytes, (uint32_t *)pSrcLoc, srcbytes, SCOMP_TYPE_PKWARE, 0, 0);

            ((uint32_t *)pDstBuffer)[sector] = SwapLE32(dwDstSize);
        }
        else
            CopyMemory(pDstLoc, pSrcLoc, srcbytes);

        dwSrcLeft -= srcbytes;
        dwDstSize += dstbytes;
        pSrcLoc += srcbytes;
        pDstLoc += dstbytes;
        ++sector;
    }

    if (dwFlags & MPQ_COMPRESSEDMASK)
        ((uint32_t *)pDstBuffer)[sector] = SwapLE32(dwDstSize);

    return dwDstSize;
}

// Encrypts each sector with key + sector number, then the offset table with key - 1.
// 1.00 Mac: 10013d38
static void EncryptBuffer(unsigned char *pbSrc, unsigned dwSize, unsigned dwEncryptionKey, BOOL bCompressed, unsigned dwOrigSize) {
    unsigned sectoroffsetsize = ((dwOrigSize + (SECTORSIZE - 1)) / SECTORSIZE + 1) * sizeof(uint32_t);

    unsigned char *pbCurr = pbSrc;

    int sector = 0;
    unsigned dwBytesLeft = dwSize;
    while (dwBytesLeft) {
        unsigned dwBytesEncrypted = 0;
        if (bCompressed) {
            unsigned dwOffset = SwapLE32(((uint32_t *)pbSrc)[sector]);
            if (dwOffset == dwSize) break;

            dwBytesEncrypted = SwapLE32(*((uint32_t *)pbSrc + sector + 1)) - dwOffset;
            pbCurr = pbSrc + dwOffset;
            Encrypt((unsigned *)pbCurr, dwBytesEncrypted & ~3, dwEncryptionKey + sector);
        }
        else {
            dwBytesEncrypted = min(dwBytesLeft, SECTORSIZE);
            Encrypt((unsigned *)pbCurr, dwBytesEncrypted & ~3, dwEncryptionKey + sector);
            pbCurr += dwBytesEncrypted;
        }
        dwBytesLeft -= dwBytesEncrypted;
        ++sector;
    }

    if (bCompressed)
        Encrypt((unsigned *)pbSrc, sectoroffsetsize, dwEncryptionKey + -1);
}





















































































































































































































// Stores a file from memory: processes (compresses) it, allocates its block, encrypts it, writes it,
// and enters it in the hash table and the file list.
// 1.00 Mac: 10013e24
static BOOL AddFile(ARCHIVE *archive, const char *szRelativePath, unsigned dwFlags, unsigned char *pbInput, unsigned dwInputSize, BOOL signature) {
    {
        unsigned hashentry = HashCheckName(archive, szRelativePath, sgLcid);
        if (hashentry != HASH_ENTRY_UNUSED) {
            if (hashentry == 0xFFFFFFFE) {
                SetLastError(MPQAPI_ERROR_HASH_TABLE_FULL);
                return FALSE;
            }
            if (!(dwFlags & MPQAPI_FILE_FLAG_1)) {
                SetLastError(MPQAPI_ERROR_HASH_COLLISION);
                return FALSE;
            }
            remove_file(archive, szRelativePath);
        }
    }

    unsigned dwOutputSize = dwInputSize;

    const char *szName = GetFileName(szRelativePath);
    unsigned dwEncryptionKey = Hash(szName, HASH_ENCRYPTKEY);

    unsigned char *pDstBuffer;
    if (dwInputSize < 4)
        dwFlags &= ~MPQ_COMPRESSEDMASK;

    dwOutputSize = ProcessBuffer(pbInput, &pDstBuffer, dwInputSize, dwEncryptionKey, dwFlags);

    unsigned blockindex = AllocateFileBlock(archive, dwOutputSize, dwInputSize, dwFlags);
    if (blockindex == 0xFFFFFFFF) {
        SetLastError(MPQAPI_ERROR_BLOCK_TABLE_FULL);
        if (pDstBuffer)
            SMemFree(pDstBuffer, __FILE__, __LINE__, 0);
        return FALSE;
    }

    if (dwFlags & MPQ_ENCRYPTED_FIXLOC)
        dwEncryptionKey = (dwEncryptionKey + archive->pBlockTbl[blockindex].offset) ^ dwInputSize;

    if (dwFlags & MPQ_ENCRYPTED)
        EncryptBuffer(pDstBuffer, dwOutputSize, dwEncryptionKey, dwFlags & MPQ_COMPRESSEDMASK, dwInputSize);






    if (!WriteBlock(archive, &archive->pBlockTbl[blockindex], pDstBuffer)) {
        SetLastError(MPQAPI_ERROR_FILE_IO);
        SMemFree(pDstBuffer, __FILE__, __LINE__, 0);
        return FALSE;
    }
    SMemFree(pDstBuffer, __FILE__, __LINE__, 0);

    if (signature)
        archive->sdwSigOffset = archive->pBlockTbl[blockindex].offset;

    if (!HashAddEntry(archive, szRelativePath, blockindex, sgLcid))
        return FALSE;

    add_file_to_list(archive, szRelativePath);
    return TRUE;
}

// Deletes a file's hash entry and frees its block; deleted entries at the end of a probe chain
// become unused again.
// 1.00 Mac: 10014058
static BOOL remove_file(ARCHIVE *archive, const char *pszName) {
    unsigned entry = HashCheckName(archive, pszName, sgLcid);
    if (entry == HASH_ENTRY_UNUSED || entry == 0xFFFFFFFE) {
        SetLastError(MPQAPI_ERROR_FILE_NOT_FOUND);
        return FALSE;
    }

    _HASHENTRY *pHash = &archive->pHashTbl[entry];
    _BLOCKENTRY *pBlk = &archive->pBlockTbl[pHash->block];
    if (!(pBlk->flags & MPQ_ALLOCATED)) {
        SetLastError(MPQAPI_ERROR_FILE_NOT_FOUND);
        return FALSE;
    }
    pHash->block = HASH_BLOCK_FREED;
    add_free_block(archive, pBlk);

    unsigned nextentry = (entry + 1) & (archive->dwHashTblEntries - 1);
    if (archive->pHashTbl[nextentry].block != HASH_BLOCK_UNUSED)
        return TRUE;

    do {
        archive->pHashTbl[entry].block = HASH_BLOCK_UNUSED;
        entry = (entry > 0) ? entry - 1 : archive->dwHashTblEntries - 1;
    } while (archive->pHashTbl[entry].block == HASH_BLOCK_FREED);

    return TRUE;
}

// Would sign the archive in place over the 72-byte "(signature)" file; the Mac SignFile is a stub
// that fails.
// 1.00 Mac: 10014198
static BOOL sign_file(ARCHIVE *archive, const char *keyfile) {
    unsigned dwSigLen = SIGNATURELENGTH;
    if (!SignFile(archive->ioMPQ, archive->dwHeaderOffset, archive->sdwSigOffset, &dwSigLen, 0, keyfile))
        return FALSE;
    return TRUE;
}

// Keeps the compression, encryption and allocation flags, and 0x40000000.
// Bug kept: the mask drops MPQAPI_FILE_FLAG_1, so AddFile never sees the replace flag; the callers
// remove the old file before.
// 1.00 Mac: 100141f0
static void ValidateFlags(unsigned *flags) {
    static const unsigned validflags = MPQ_COMPRESSED_PKWARE | MPQ_COMPRESSED_SCOMP | MPQ_ENCRYPTED |
                                       MPQ_ENCRYPTED_FIXLOC | 0x40000000 | MPQ_ALLOCATED;
    *flags &= validflags;
}

// Opens an archive (flag 4, or 0x20/0x40), or creates one: maxFiles, rounded up to a power of two,
// sizes a new hash table. Fails with MPQAPI_INVALID_HARCHIVE, or NULL for a bad flag combination.
// 1.00 Mac: 10014208
HARCHIVE MPQCreateArchive(LPCSTR archiveName, DWORD dwFlags, DWORD maxFiles) {
    if (!archiveName)
        return MPQAPI_INVALID_HARCHIVE;

    if ((dwFlags & MPQAPI_ARCHIVE_READ_ONLY) && !(dwFlags & MPQAPI_ARCHIVE_OPEN_EXISTING)) {
        SetLastError(MPQAPI_ERROR_INVALID_FLAGS);
        return NULL;
    }

    unsigned minFiles = RoundUpToNextPowerOf2(maxFiles);

    HANDLE handle;
    {
        unsigned opentype;
        if (dwFlags & (MPQAPI_ARCHIVE_OPEN_EXISTING | MPQAPI_ARCHIVE_FLAG_40))
            opentype = OPEN_EXISTING;
        else if (dwFlags & MPQAPI_ARCHIVE_OPEN_ALWAYS)
            opentype = OPEN_ALWAYS;
        else
            opentype = (dwFlags & MPQAPI_ARCHIVE_CREATE_ALWAYS) ? CREATE_ALWAYS : CREATE_NEW;

        handle = CreateFile(archiveName,
                            GENERIC_READ | ((dwFlags & MPQAPI_ARCHIVE_READ_ONLY) ? 0 : GENERIC_WRITE),
                            FILE_SHARE_READ,
                            NULL,
                            opentype,
                            0,
                            NULL);
        if (!handle)
            return MPQAPI_INVALID_HARCHIVE;
    }

    InitializeHashSource();

    ARCHIVE *archive = archivelist.NewNode(0, 0, 0);
    if (!setup_archive(archive, archiveName, handle, dwFlags, minFiles)) {
        CloseHandle(handle);
        delete archive;
        return MPQAPI_INVALID_HARCHIVE;
    }

    archivelist.LinkNode(archive, 1, NULL);
    return (HARCHIVE) new _ARCHIVEHANDLE(archive);
}

// 1.00 Mac: 1001442c
BOOL MPQCreateFileFromMemory(HARCHIVE hArchive, LPCSTR szRelativePath, DWORD dwFlags, LPBYTE pbInput, DWORD dwInputSize) {
    if (!VerifyArchive(hArchive)) return FALSE;
    if (!dwInputSize) return FALSE;
    if (!pbInput) return FALSE;
    if (!szRelativePath) return FALSE;

    ARCHIVE *archive = ((_ARCHIVEHANDLE *)hArchive)->archive;
    if (dwFlags & MPQAPI_FILE_FLAG_1)
        remove_file(archive, szRelativePath);

    ValidateFlags(&dwFlags);
    return AddFile(archive, szRelativePath, dwFlags, pbInput, dwInputSize, FALSE);
}

// 1.00 Mac: 10014504
BOOL MPQDeleteFile(HARCHIVE handle, LPCSTR pathName) {
    if (!VerifyArchive(handle)) return FALSE;
    ARCHIVE *archive = ((_ARCHIVEHANDLE *)handle)->archive;

    if (!_stricmp(pathName, sgszListName))
        remove_list_file(archive);

    if (!remove_file(archive, pathName))
        return FALSE;
    remove_file_from_list(archive, pathName);
    return TRUE;
}

// Writes the file list, the hash and block tables and the header, signs the archive when a key file
// is given (which always fails here), and closes it. An archive with nothing but the header is cut
// back to the header, and deleted when it starts the file.
// Bug kept: the signature file "(signature)" is deleted from the current directory after signing.
// 1.00 Mac: 100145a0
BOOL MPQCloseArchive(HARCHIVE handle, LPCSTR keyfile) {
    BOOL success = TRUE;
    DWORD error = 0;

    if (!VerifyArchive(handle))
        return FALSE;
    ARCHIVE *archive = ((_ARCHIVEHANDLE *)handle)->archive;

    MPQDeleteFile(handle, sgszSigName);

    if (keyfile) {
        unsigned char szBuf[SIGNATURELENGTH];
        memset(szBuf, 0, sizeof(szBuf));
        if (!AddFile(archive, sgszSigName, 0, szBuf, sizeof(szBuf), TRUE)) {
            error = MPQAPI_ERROR_SIGNATURE;
            success = FALSE;
        }
    }
    write_list_file(handle, archive);

    if (archive->dwNextFileStart == sizeof(_ARCHIVEHEADER)) {
        SetFilePointer(archive->ioMPQ, archive->dwHeaderOffset, NULL, FILE_BEGIN);
        SetEndOfFile(archive->ioMPQ);
        CloseHandle(archive->ioMPQ);
        if (!archive->dwHeaderOffset)
            DeleteFile(archive->szArchiveName);
        delete (_ARCHIVEHANDLE *)handle;
        delete archive;
        return TRUE;
    }

    CompactBlockTable(archive);

    archive->dwHashOffset = archive->dwNextFileStart + archive->dwHeaderOffset;
    if (SetFilePointer(archive->ioMPQ, archive->dwHashOffset, NULL, FILE_BEGIN) == INVALID_SET_FILE_POINTER) {
        error = MPQAPI_ERROR_FILE_IO;
        success = FALSE;
    }

    archive->dwHashOffset -= archive->dwHeaderOffset;
    if (!WriteHashTable(archive)) {
        error = MPQAPI_ERROR_FILE_IO;
        success = FALSE;
    }
    if ((archive->dwBlockOffset = SetFilePointer(archive->ioMPQ, 0, NULL, FILE_CURRENT)) == INVALID_SET_FILE_POINTER) {
        error = MPQAPI_ERROR_FILE_IO;
        success = FALSE;
    }

    archive->dwBlockOffset -= archive->dwHeaderOffset;
    if (!WriteBlockTable(archive)) {
        error = MPQAPI_ERROR_FILE_IO;
        success = FALSE;
    }

    archive->dwArchiveSize = SetFilePointer(archive->ioMPQ, 0, NULL, FILE_CURRENT) - archive->dwHeaderOffset;

    if (!SetEndOfFile(archive->ioMPQ)) {
        error = MPQAPI_ERROR_FILE_IO;
        success = FALSE;
    }
    if (!WriteArchiveHeader(archive, archive->dwHeaderOffset)) {
        error = MPQAPI_ERROR_FILE_IO;
        success = FALSE;
    }

    if (keyfile) {
        if (!sign_file(archive, keyfile)) {
            error = MPQAPI_ERROR_SIGNATURE;
            success = FALSE;
        }
        DeleteFile(sgszSigName);
    }

    CloseHandle(archive->ioMPQ);

    delete (_ARCHIVEHANDLE *)handle;
    delete archive;

    if (!success)
        SetLastError(error);

    return success;
}

// The template instances and implicit members Metrowerks emitted here (defined in stpl.h, or by
// the compiler):
//   10014870  _ARCHIVE::_ARCHIVE (implicit: zeroes the node link, constructs the file list)
//   100148a0  _LISTFILEENTRY::~_LISTFILEENTRY (implicit, deleting; remove_file_from_list and
//             write_list_file call it)
//   10014910  TSList<_LISTFILEENTRY>::LinkNode
//   100149e8  _LISTFILEENTRY::_LISTFILEENTRY (implicit: zeroes the node link)
//   100149f8  TSLink<_ARCHIVE>::Unlink
//   10014a44  TSGetLink<_LISTFILEENTRY>
//   10014a48  TSLink<_LISTFILEENTRY>::~TSLink
//   10014ad8  TSLink<_LISTFILEENTRY>::Unlink
