// MPQAPI.cpp: the Mopaq-API archive writer, as linked into the 1.00 INSTALL.EXE (0x41b130-0x41c959,
// g:\drive3\users\pwyatt\files\dev\mopaq\src\MPQAPI.cpp). Only the functions reachable from
// MPQCreateArchive, MPQCreateFileFromMemory and MPQCloseArchive are linked; blank lines stand for the
// rest. Source order follows the __LINE__ evidence (and the 2024 descendant's order); the binary
// emits the functions in a different order, given in each function's comment.
// The unit is built with /Gr: its own functions are __fastcall, the API is __stdcall.
#include <windows.h>
#include <string.h>
#include "mpqimports.h"
#include "sapi.h"
#include "mpqapi.h"

#ifndef max
#define max(a, b) (((a) > (b)) ? (a) : (b))
#endif
#ifndef min
#define min(a, b) (((a) < (b)) ? (a) : (b))
#endif

typedef struct _ARCHIVEHEADER {
    unsigned signature;
    unsigned headersize;
    unsigned filesize;
    unsigned short version;
    unsigned short sectorsizeid;
    unsigned hashoffset;
    unsigned blockoffset;
    unsigned hashcount;
    unsigned blockcount;
} ARCHIVEHEADER;

typedef struct _HASHENTRY {
    unsigned hashcheck[2];
    unsigned long lcid;
    unsigned block;
} HASHENTRY;

typedef struct _BLOCKENTRY {
    unsigned offset;
    unsigned sizealloc;
    unsigned sizefile;
    unsigned flags;
} BLOCKENTRY;

struct _LISTFILEENTRY : TSLinkedNode<_LISTFILEENTRY> {
    char filename[MAX_PATH];
};
typedef _LISTFILEENTRY LISTFILEENTRY;

struct _ARCHIVE : TSLinkedNode<_ARCHIVE> {
    /*0x008*/ HANDLE ioMPQ;
    /*0x00c*/ unsigned dwFlags;
    /*0x010*/ char szArchiveName[MAX_PATH];
    /*0x114*/ unsigned dwHeaderOffset;
    /*0x118*/ unsigned dwNextFileStart;
    /*0x11c*/ unsigned dwBlockTblEntries;
    /*0x120*/ unsigned dwBlockTblSize;
    /*0x124*/ unsigned dwBlockOffset;
    /*0x128*/ _BLOCKENTRY *pBlockTbl;
    /*0x12c*/ unsigned dwHashTblEntries;
    /*0x130*/ unsigned dwHashTblSize;
    /*0x134*/ unsigned dwHashOffset;
    /*0x138*/ _HASHENTRY *pHashTbl;
    /*0x13c*/ TSList<_LISTFILEENTRY> filelist;
    /*0x148*/ BOOL filelistsuppress;
    /*0x14c*/ unsigned dwArchiveSize;
    /*0x150*/ unsigned sdwSigOffset;

    ~_ARCHIVE();
};
typedef _ARCHIVE ARCHIVE;

typedef struct _ARCHIVEHANDLE : CSMemObject {
    ARCHIVE *archive;
    _ARCHIVEHANDLE(ARCHIVE *newarchive) { archive = newarchive; }
} *ARCHIVEHANDLE;

static TSList<ARCHIVE> archivelist;
static const char sgszSigName[] = "(signature)";
static const char sgszListName[] = "(listfile)";
static const char *const terminator = "\r\n";
static unsigned long sgLcid;

static unsigned __fastcall RoundUpToNextPowerOf2(unsigned number);
static BOOL __fastcall setup_mpq_file_hdr(HANDLE handle, unsigned flags, _ARCHIVEHEADER *pHdr, unsigned *offset);
static BOOL __fastcall setup_archive(ARCHIVE *p, const char *filename, HANDLE handle, unsigned flags, unsigned minHashEntries);
static void __fastcall CompactBlockTable(ARCHIVE *archive);
static BOOL __fastcall WriteBlockTable(ARCHIVE *archive);
static BOOL __fastcall WriteHashTable(ARCHIVE *archive);
static BOOL __fastcall VerifyArchive(HARCHIVE handle);
static BOOL __fastcall WriteArchiveHeader(ARCHIVE *archive, unsigned dwNewHeaderOffset);
static const char *__fastcall GetFileName(const char *szFullPath);
static void __fastcall SetupHashEntry(_HASHENTRY *hashentry, const char *filename, unsigned long lcid);
static unsigned __fastcall HashName(ARCHIVE *archive, const char *filename, unsigned long lcid);
static unsigned __fastcall HashCheckName(ARCHIVE *archive, const char *filename, unsigned long lcid);
static BOOL __fastcall HashAddEntry(ARCHIVE *archive, const char *filename, unsigned blockindex, unsigned long lcid);
static _BLOCKENTRY *__fastcall get_free_block(ARCHIVE *archive, unsigned *pdwBlockIndex);
static void __fastcall add_free_block(ARCHIVE *archive, unsigned dwOffset, unsigned dwSize);
static void __fastcall add_free_block(ARCHIVE *archive, _BLOCKENTRY *block);
static unsigned __fastcall get_free_space(ARCHIVE *archive, unsigned spaceneeded, unsigned *spaceallocated);
static unsigned __fastcall AllocateFileBlock(ARCHIVE *archive, unsigned spaceneeded, unsigned filesize, unsigned fileflags);
static BOOL __fastcall WriteBlock(ARCHIVE *archive, const _BLOCKENTRY *block, unsigned char *filebuffer);
static BOOL __fastcall ReadBlock(ARCHIVE *archive, const _BLOCKENTRY *block, unsigned char *readbuffer);
static void __fastcall remove_file_from_list(ARCHIVE *archive, const char *pszFile);
static void __fastcall add_file_to_list(ARCHIVE *archive, const char *pszFile);
static void __fastcall remove_list_file(ARCHIVE *archive);
static void __fastcall write_list_file(HARCHIVE handle, ARCHIVE *archive);
static BOOL __fastcall read_list_file(ARCHIVE *archive);
static BOOL __fastcall read_file(ARCHIVE *archive, const char *filename, unsigned char **outbuffer, unsigned *outsize, unsigned *flags, BOOL extrazerobyte);
static unsigned __fastcall ProcessBuffer(unsigned char *pSrcBuffer, unsigned char **ppDstBuffer, unsigned dwSrcSize, unsigned dwEncryptionKey, unsigned dwFlags);
static void __fastcall EncryptBuffer(unsigned char *pbSrc, unsigned dwSize, unsigned dwEncryptionKey, BOOL bCompressed, unsigned dwOrigSize);
static BOOL __fastcall AddFile(ARCHIVE *archive, const char *szRelativePath, unsigned dwFlags, unsigned char *pbInput, unsigned dwInputSize, BOOL signature);
static BOOL __fastcall remove_file(ARCHIVE *archive, const char *pszName);
static BOOL __fastcall sign_file(ARCHIVE *archive, const char *keyfile);
static void __fastcall ValidateFlags(unsigned *flags);

// Attested via the descendant (2024 RoundUpToNextPowerOf2); 2000 has no 31-step limit.
// 1.00 INSTALL: 0041b33d
static unsigned __fastcall RoundUpToNextPowerOf2(unsigned number) {
    unsigned newnumber = 1;
    while (newnumber < number)
        newnumber <<= 1;
    return newnumber;
}

// Attested via the descendant (2024 ARCHIVE::~ARCHIVE). The members' destructors unlink the file
// list and the archive's own link.
// 1.00 INSTALL: 0041b164



























































_ARCHIVE::~_ARCHIVE() {
    if (pBlockTbl) SMemFree(pBlockTbl, __FILE__, __LINE__, 0);
    if (pHashTbl) SMemFree(pHashTbl, __FILE__, __LINE__, 0);
    pHashTbl = NULL;
    pBlockTbl = NULL;
    filelist.Clear();
}

// Finds the archive header: from offset 0 in steps of 0x200, or, when the flags do not open an
// existing archive, a fresh header at offset 0. Attested via the descendant (2024
// setup_mpq_file_hdr, without the padding argument).
// 1.00 INSTALL: 0041b52c
static BOOL __fastcall setup_mpq_file_hdr(HANDLE handle, unsigned flags, _ARCHIVEHEADER *pHdr, unsigned *offset) {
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
// flag 1. Attested via the descendant (2024 setup_archive).
// Bug kept: the first file starts at the lower of the two table offsets, so data behind the tables
// is overwritten.
// 1.00 INSTALL: 0041b34b
static BOOL __fastcall setup_archive(ARCHIVE *p, const char *filename, HANDLE handle, unsigned flags, unsigned minHashEntries) {
    _ARCHIVEHEADER hdr;
    unsigned offset;
    memset(&hdr, 0, sizeof(hdr));
    if (!setup_mpq_file_hdr(handle, flags, &hdr, &offset))
        return FALSE;

    SStrCopy(p->szArchiveName, filename, sizeof(p->szArchiveName));
    p->ioMPQ          = handle;
    p->dwHeaderOffset = offset;
    p->dwFlags        = flags;

    p->dwBlockTblEntries = max(max(hdr.hashcount, hdr.blockcount), minHashEntries) + 100;
    p->dwBlockTblSize    = p->dwBlockTblEntries * sizeof(_BLOCKENTRY);


























































    p->pBlockTbl = (_BLOCKENTRY *)SMemAlloc(p->dwBlockTblSize, __FILE__, __LINE__, 0);
    memset(p->pBlockTbl, 0, p->dwBlockTblSize);
    if (hdr.blockcount) {
        SetFilePointer(p->ioMPQ, p->dwHeaderOffset + hdr.blockoffset, NULL, FILE_BEGIN);
        DWORD bytes = hdr.blockcount * sizeof(_BLOCKENTRY);
        ReadFile(p->ioMPQ, p->pBlockTbl, bytes, &bytes, NULL);
        Decrypt((unsigned *)p->pBlockTbl, hdr.blockcount * sizeof(_BLOCKENTRY), Hash("(block table)", HASH_ENCRYPTKEY));
    }

    p->dwHashTblEntries = hdr.hashcount ? hdr.hashcount : minHashEntries;
    p->dwHashTblSize    = p->dwHashTblEntries * sizeof(_HASHENTRY);








    p->pHashTbl = (_HASHENTRY *)SMemAlloc(p->dwHashTblSize, __FILE__, __LINE__, 0);
    memset(p->pHashTbl, 0xFF, p->dwHashTblSize);
    if (hdr.hashcount) {
        SetFilePointer(p->ioMPQ, p->dwHeaderOffset + hdr.hashoffset, NULL, FILE_BEGIN);
        ReadFile(p->ioMPQ, p->pHashTbl, p->dwHashTblSize, (LPDWORD)&p->dwHashTblSize, NULL);
        Decrypt((unsigned *)p->pHashTbl, p->dwHashTblSize, Hash("(hash table)", HASH_ENCRYPTKEY));
    }

    p->dwNextFileStart = max(sizeof(_ARCHIVEHEADER), min(hdr.hashoffset, hdr.blockoffset));

    if (p->dwFlags & (MPQAPI_ARCHIVE_OPEN_EXISTING | MPQAPI_ARCHIVE_OPEN_ALWAYS))
        read_list_file(p);
    else if (!(p->dwFlags & MPQAPI_ARCHIVE_FLAG_1))
        p->filelistsuppress = TRUE;
    return TRUE;
}

// Drops the unused entries at the end of the block table, then every empty entry inside it,
// renumbering the hash entries behind each one. Attested via the descendant (2024 CompactBlockTable).
// Bug kept: the first loop has no lower bound; a table with no file in it runs off its start.
// 1.00 INSTALL: 0041c4a5
static void __fastcall CompactBlockTable(ARCHIVE *archive) {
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

// Encrypts the block table in place and writes it at the file pointer. Attested via the descendant
// (2024 WriteBlockTable, which encrypts a copy).
// 1.00 INSTALL: 0041c590
static BOOL __fastcall WriteBlockTable(ARCHIVE *archive) {
    Encrypt((unsigned *)archive->pBlockTbl, archive->dwBlockTblSize, Hash("(block table)", HASH_ENCRYPTKEY));
    return WriteFile(archive->ioMPQ, archive->pBlockTbl, archive->dwBlockTblSize, (LPDWORD)&archive->dwBlockTblSize, NULL);
}

// Attested via the descendant (2024 WriteHashTable).
// 1.00 INSTALL: 0041c5cc
static BOOL __fastcall WriteHashTable(ARCHIVE *archive) {
    Encrypt((unsigned *)archive->pHashTbl, archive->dwHashTblSize, Hash("(hash table)", HASH_ENCRYPTKEY));
    return WriteFile(archive->ioMPQ, archive->pHashTbl, archive->dwHashTblSize, (LPDWORD)&archive->dwHashTblSize, NULL);
}

// Attested via the descendant (2024 VerifyArchive).
// 1.00 INSTALL: 0041b1dc
static BOOL __fastcall VerifyArchive(HARCHIVE handle) {
    for (ARCHIVE *node = archivelist.Head(); node; node = node->Next())
        if (node == ((_ARCHIVEHANDLE *)handle)->archive)
            return TRUE;
    return FALSE;
}

// Attested via the descendant (2024 WriteArchiveHeader).
// 1.00 INSTALL: 0041c608
static BOOL __fastcall WriteArchiveHeader(ARCHIVE *archive, unsigned dwNewHeaderOffset) {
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
    return WriteFile(archive->ioMPQ, &Header, sizeof(Header), &bytes, NULL);
}

// The name after the last ':' and the last '\'. Attested via the descendant (2024 GetFileName).
// 1.00 INSTALL: 0041bab4
static const char *__fastcall GetFileName(const char *szFullPath) {
    const char *pszTemp;

    const char *pszName = szFullPath;
    while ((pszTemp = strchr(pszName, ':')) != NULL)
        pszName = pszTemp + 1;
    while ((pszTemp = strchr(pszName, '\\')) != NULL)
        pszName = pszTemp + 1;
    return pszName;
}

// Attested via the descendant (2024 SetupHashEntry).
// 1.00 INSTALL: 0041ba3b
static void __fastcall SetupHashEntry(_HASHENTRY *hashentry, const char *filename, unsigned long lcid) {
    hashentry->hashcheck[0] = Hash(filename, HASH_CHECK0);
    hashentry->hashcheck[1] = Hash(filename, HASH_CHECK1);
    hashentry->lcid  = lcid;
    hashentry->block = 0;
}

// The name's hash entry, or the first never-used entry on its probe chain, or 0xFFFFFFFE when the
// table is full. Attested via the descendant (2024 HashName).
// 1.00 INSTALL: 0041b9c5
static unsigned __fastcall HashName(ARCHIVE *archive, const char *filename, unsigned long lcid) {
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
// Attested via the descendant (2024 HashCheckName).
// 1.00 INSTALL: 0041b98f
static unsigned __fastcall HashCheckName(ARCHIVE *archive, const char *filename, unsigned long lcid) {
    unsigned hashoffset = HashName(archive, filename, lcid);
    if ((hashoffset == HASH_ENTRY_UNUSED) || (hashoffset == 0xFFFFFFFE))
        return hashoffset;
    if ((archive->pHashTbl[hashoffset].block == HASH_BLOCK_UNUSED) ||
        (archive->pHashTbl[hashoffset].block == HASH_BLOCK_FREED))
        return HASH_ENTRY_UNUSED;

    return hashoffset;
}

// Attested via the descendant (2024 HashAddEntry).
// 1.00 INSTALL: 0041bae1
static BOOL __fastcall HashAddEntry(ARCHIVE *archive, const char *filename, unsigned blockindex, unsigned long lcid) {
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

// The first block entry with no flags, no allocation and no file size. Attested via the descendant
// (2024 get_free_block).
// 1.00 INSTALL: 0041bbb6
static _BLOCKENTRY *__fastcall get_free_block(ARCHIVE *archive, unsigned *pdwBlockIndex) {
    _BLOCKENTRY *pBlk = archive->pBlockTbl;
    for (unsigned i = 0; i < archive->dwBlockTblEntries; i++, pBlk++) {
        if (pBlk->flags) continue;
        if (pBlk->sizealloc) continue;
        if (pBlk->sizefile) continue;

        if (pdwBlockIndex) *pdwBlockIndex = i;
        return pBlk;
    }
    return NULL;
}

// Returns a freed range to the free list, merged with a free range it touches, or to the end of
// the data. Attested via the descendant (2024 add_free_block); the recursion is a loop in the binary.
// 1.00 INSTALL: 0041be97
static void __fastcall add_free_block(ARCHIVE *archive, unsigned dwOffset, unsigned dwSize) {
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

// Attested via the descendant (2024 add_free_block).
// 1.00 INSTALL: 0041be72
static void __fastcall add_free_block(ARCHIVE *archive, _BLOCKENTRY *block) {
    unsigned offset = block->offset;
    unsigned size   = block->sizealloc;
    memset(block, 0, sizeof(_BLOCKENTRY));
    add_free_block(archive, offset, size);
}

// Space for a file: carved from the front of the first free range that is large enough (an
// emptied range's entry is cleared), else taken at the end of the data. Name inferred; the 2024
// AllocateFileBlock replaced it with an exact-size match.
// 1.00 INSTALL: 0041bbef
static unsigned __fastcall get_free_space(ARCHIVE *archive, unsigned spaceneeded, unsigned *spaceallocated) {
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

// A block entry for a new file and its space. Attested via the descendant (2024 AllocateFileBlock).
// Bug kept: with no free entry it returns 0, a valid index; AddFile tests for 0xFFFFFFFF.
// 1.00 INSTALL: 0041bb60
static unsigned __fastcall AllocateFileBlock(ARCHIVE *archive, unsigned spaceneeded, unsigned filesize, unsigned fileflags) {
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

// Attested via the descendant (2024 WriteBlock).
// 1.00 INSTALL: 0041bc5b
static BOOL __fastcall WriteBlock(ARCHIVE *archive, const _BLOCKENTRY *block, unsigned char *filebuffer) {
    DWORD bytes;
    SetFilePointer(archive->ioMPQ, block->offset + archive->dwHeaderOffset, NULL, FILE_BEGIN);
    if (!WriteFile(archive->ioMPQ, filebuffer, block->sizealloc, &bytes, NULL))
        return FALSE;
    if (bytes != block->sizealloc) return FALSE;
    return TRUE;
}

// Attested via the descendant (2024 ReadBlock).
// 1.00 INSTALL: 0041ba6a
static BOOL __fastcall ReadBlock(ARCHIVE *archive, const _BLOCKENTRY *block, unsigned char *readbuffer) {
    DWORD bytes;
    SetFilePointer(archive->ioMPQ, block->offset + archive->dwHeaderOffset, NULL, FILE_BEGIN);
    if (!ReadFile(archive->ioMPQ, readbuffer, block->sizealloc, &bytes, NULL))
        return FALSE;
    if (bytes != block->sizealloc) return FALSE;
    return TRUE;
}

// Attested via the descendant (2024 remove_file_from_list).
// 1.00 INSTALL: 0041bcf1
static void __fastcall remove_file_from_list(ARCHIVE *archive, const char *pszFile) {
    for (LISTFILEENTRY *entry = archive->filelist.Head(); entry; entry = entry->Next()) {
        if (!_stricmp(entry->filename, pszFile)) {
            archive->filelist.DeleteNode(entry);
            break;
        }
    }
}

// Attested via the descendant (2024 add_file_to_list, which also skips "(attributes)").
// 1.00 INSTALL: 0041bca5
static void __fastcall add_file_to_list(ARCHIVE *archive, const char *pszFile) {
    if (archive->filelistsuppress)
        return;
    if (!_stricmp(pszFile, sgszListName))
        return;

    remove_file_from_list(archive, pszFile);

    LISTFILEENTRY *entry = archive->filelist.NewNode(2);
    SStrCopy(entry->filename, pszFile, sizeof(entry->filename));
}

// Attested via the descendant (2024 remove_list_file).
// 1.00 INSTALL: 0041c246
static void __fastcall remove_list_file(ARCHIVE *archive) {
    archive->filelist.Clear();
    archive->filelistsuppress = TRUE;
}

// Stores the file list as "(listfile)", one name and "\r\n" each, or deletes it when the list is
// empty. Attested via the descendant (2024 write_list_file, which also honours filelistsuppress and
// keeps the locale).
// 1.00 INSTALL: 0041c67b
static void __fastcall write_list_file(HARCHIVE handle, ARCHIVE *archive) {
    if (archive->filelist.IsEmpty()) {
        MPQDeleteFile(handle, sgszListName);
        return;
    }

    unsigned length = 0;
    unsigned terminatorlen = SStrLen(terminator);
    for (LISTFILEENTRY *entry = archive->filelist.Head(); entry; entry = entry->Next())
        length += SStrLen(entry->filename) + terminatorlen;

    ++length;













































































    unsigned char *listfilebuffer = (unsigned char *)SMemAlloc(length, __FILE__, __LINE__, 0);
    char *curr = (char *)listfilebuffer;
    unsigned bytesleft = length;
    for (LISTFILEENTRY *entry = archive->filelist.Head(); entry; entry = entry->Next()) {
        unsigned copied = SStrCopy(curr, entry->filename, bytesleft);
        bytesleft -= copied;
        curr += copied;
        copied = SStrCopy(curr, terminator, bytesleft);
        curr += copied;
        bytesleft -= copied;
    }














    MPQCreateFileFromMemory(handle, sgszListName, MPQ_ENCRYPTED | MPQ_ENCRYPTED_FIXLOC | MPQ_COMPRESSED_SCOMP | MPQAPI_FILE_FLAG_1, listfilebuffer, length - 1);
    SMemFree(listfilebuffer, __FILE__, __LINE__, 0);
}

// Reads "(listfile)" into the file list: names up to ';', '\r' or '\n', stopping at a '*'.
// Attested via the descendant (2024 read_list_file).
// 1.00 INSTALL: 0041b602
static BOOL __fastcall read_list_file(ARCHIVE *archive) {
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






    SMemFree((void *)listbuffer, __FILE__, __LINE__, 0);
    return TRUE;
}

// Reads a file out of the archive: decrypts the sector offset table and the sectors, then
// decompresses each sector. Attested via the descendant (2024 read_file). Only the list file is
// read with it.
// Bug kept: the sector count comes from the allocated (compressed) size, not the file size. A
// compressed file of more than one sector is misread; the list file of the 1.00 disc's D2SFX.MPQ
// (107356 bytes in 14317) reads back as zeros, so the installer drops its names.
// Bug kept: the key is always that of "(listfile)", whatever the name.
// Bug kept: the offset table is decrypted and used even for a file that is neither encrypted nor
// compressed.
// 1.00 INSTALL: 0041b6f6
static BOOL __fastcall read_file(ARCHIVE *archive, const char *filename, unsigned char **outbuffer, unsigned *outsize, unsigned *flags, BOOL extrazerobyte) {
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
    unsigned sectoroffsetsize = (sectors + 1) * sizeof(unsigned);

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

    unsigned *sectoroffsettable = (unsigned *)allocbuffer;
    unsigned char *buffer = allocbuffer + sectoroffsetsize;
    Decrypt(sectoroffsettable, sectoroffsetsize, dwEncryptionKey + -1);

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
            SCompDecompress(filebuffer + destloc, &destsize, buffer + srcloc, sourcebytes);
        }
        else
            memcpy(filebuffer + destloc, buffer + srcloc, sourcebytes);

        destloc += targetbytes;
        srcloc += sourcebytes;
        ++sector;
    }














    SMemFree(allocbuffer, __FILE__, __LINE__, 0);

    if (size)
        *outsize = filesize;

    if (buffer)
        *outbuffer = filebuffer;
    else
        SMemFree(filebuffer, __FILE__, __LINE__, 0);

    return TRUE;
}

// Splits the data into sectors of 4096 bytes; with a compression flag each sector is compressed
// (flag 0x100: the old PKWARE Compress, otherwise SComp's PKWARE implode) behind a table of sector
// offsets. Returns the stored size. Attested via the descendant (2024 ProcessBuffer, which adds the
// CRC and MD5 and takes the SComp type from MPQSetCompressionType).
// 1.00 INSTALL: 0041c112
static unsigned __fastcall ProcessBuffer(unsigned char *pSrcBuffer, unsigned char **ppDstBuffer, unsigned dwSrcSize, unsigned dwEncryptionKey, unsigned dwFlags) {
    (void)dwEncryptionKey;
    unsigned sectoroffsetsize = ((dwSrcSize + (SECTORSIZE - 1)) / SECTORSIZE + 1) * sizeof(unsigned);

    unsigned sector = 0;
    unsigned char *pSrcLoc = pSrcBuffer;
    unsigned dwSrcLeft = dwSrcSize;


    unsigned char *pDstBuffer = *ppDstBuffer = (unsigned char *)SMemAlloc(dwSrcSize + sectoroffsetsize, __FILE__, __LINE__, 0);
    unsigned dwDstSize = (dwFlags & MPQ_COMPRESSEDMASK) ? sectoroffsetsize : 0;
    unsigned char *pDstLoc = pDstBuffer + dwDstSize;

    while (dwSrcLeft) {
        unsigned srcbytes = min(dwSrcLeft, SECTORSIZE);
        DWORD dstbytes = srcbytes;

        if (dwFlags & MPQ_COMPRESSEDMASK) {
            if (dwFlags & MPQ_COMPRESSED_PKWARE)
                dstbytes = Compress(pDstLoc, pSrcLoc, srcbytes);
            else
                SCompCompress(pDstLoc, &dstbytes, pSrcLoc, srcbytes, SCOMP_TYPE_PKWARE, 0, 0);

            ((unsigned *)pDstBuffer)[sector] = dwDstSize;
        }
        else
            memcpy(pDstLoc, pSrcLoc, srcbytes);

        dwSrcLeft -= srcbytes;
        dwDstSize += dstbytes;
        pSrcLoc += srcbytes;
        pDstLoc += dstbytes;
        ++sector;
    }

    if (dwFlags & MPQ_COMPRESSEDMASK)
        ((unsigned *)pDstBuffer)[sector] = dwDstSize;

    return dwDstSize;
}

// Encrypts each sector with key + sector number, then the offset table with key - 1. Attested via
// the descendant (2024 EncryptBuffer).
// 1.00 INSTALL: 0041bd2d
static void __fastcall EncryptBuffer(unsigned char *pbSrc, unsigned dwSize, unsigned dwEncryptionKey, BOOL bCompressed, unsigned dwOrigSize) {
    unsigned sectoroffsetsize = ((dwOrigSize + (SECTORSIZE - 1)) / SECTORSIZE + 1) * sizeof(unsigned);

    unsigned char *pbCurr = pbSrc;

    int sector = 0;
    unsigned dwBytesLeft = dwSize;
    while (dwBytesLeft) {
        unsigned dwBytesEncrypted = 0;
        if (bCompressed) {
            unsigned dwOffset = ((unsigned *)pbSrc)[sector];
            if (dwOffset == dwSize) break;

            dwBytesEncrypted = *((unsigned *)pbSrc + sector + 1) - dwOffset;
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
// and enters it in the hash table and the file list. Attested via the descendant (2024 AddFile, the
// memory overload).
// 1.00 INSTALL: 0041bf96


















































































































































































































static BOOL __fastcall AddFile(ARCHIVE *archive, const char *szRelativePath, unsigned dwFlags, unsigned char *pbInput, unsigned dwInputSize, BOOL signature) {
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
// become unused again. Attested via the descendant (2024 remove_file).
// 1.00 INSTALL: 0041bdd5
static BOOL __fastcall remove_file(ARCHIVE *archive, const char *pszName) {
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

// Signs the archive in place over the 72-byte "(signature)" file. Attested via the descendant (2024
// sign_file).
// 1.00 INSTALL: 0041b1fb
static BOOL __fastcall sign_file(ARCHIVE *archive, const char *keyfile) {
    unsigned dwSigLen = SIGNATURELENGTH;
    if (!SignFile(archive->ioMPQ, archive->dwHeaderOffset, archive->sdwSigOffset, &dwSigLen, 0, keyfile))
        return FALSE;
    return TRUE;
}

// Keeps the compression, encryption and allocation flags, and 0x40000000. Attested via the
// descendant (2024 ValidateFlags, mask 0x80030300).
// Bug kept: the mask drops MPQAPI_FILE_FLAG_1, so AddFile never sees the replace flag; the callers
// remove the old file before.
// 1.00 INSTALL: 0041bf33
static void __fastcall ValidateFlags(unsigned *flags) {
    static const unsigned validflags = MPQ_COMPRESSED_PKWARE | MPQ_COMPRESSED_SCOMP | MPQ_ENCRYPTED |
                                       MPQ_ENCRYPTED_FIXLOC | 0x40000000 | MPQ_ALLOCATED;
    *flags &= validflags;
}

// Opens an archive (flag 4, or 0x20/0x40), or creates one: maxFiles, at least 16 and rounded up to a
// power of two, sizes a new hash table. Attested (the export name; 2024 MPQCreateArchive, which adds
// the attribute flags and the padding and opens the name as UTF-8).
// 1.00 INSTALL: 0041b229
HARCHIVE MPQAPI MPQCreateArchive(LPCSTR archiveName, DWORD dwFlags, DWORD maxFiles) {
    VALIDATEBEGIN
    VALIDATE(archiveName)
    VALIDATEEND

    if ((dwFlags & MPQAPI_ARCHIVE_READ_ONLY) && !(dwFlags & MPQAPI_ARCHIVE_OPEN_EXISTING)) {
        SetLastError(MPQAPI_ERROR_INVALID_FLAGS);
        return NULL;
    }

    unsigned minFiles = RoundUpToNextPowerOf2(max(maxFiles, 16));

    HANDLE handle;
    {
        unsigned opentype;
        if (dwFlags & (MPQAPI_ARCHIVE_OPEN_EXISTING | MPQAPI_ARCHIVE_FLAG_40))
            opentype = OPEN_EXISTING;
        else if (dwFlags & MPQAPI_ARCHIVE_OPEN_ALWAYS)
            opentype = OPEN_ALWAYS;
        else
            opentype = (dwFlags & MPQAPI_ARCHIVE_CREATE_ALWAYS) ? CREATE_ALWAYS : CREATE_NEW;

        handle = CreateFileA(archiveName,
                             GENERIC_READ | ((dwFlags & MPQAPI_ARCHIVE_READ_ONLY) ? 0 : GENERIC_WRITE),
                             FILE_SHARE_READ,
                             NULL,
                             opentype,
                             0,
                             NULL);
        if (handle == INVALID_HANDLE_VALUE)
            return NULL;
    }

    InitializeHashSource();

    ARCHIVE *archive = archivelist.NewNode(0, 0, 0);
    if (!setup_archive(archive, archiveName, handle, dwFlags, minFiles)) {
        CloseHandle(handle);
        delete archive;
        return NULL;
    }

    archivelist.LinkNode(archive, 1, NULL);
    return (HARCHIVE) new _ARCHIVEHANDLE(archive);
}

// Attested (the export name; 2024 MPQCreateFileFromMemory).
// 1.00 INSTALL: 0041bf3a
BOOL MPQAPI MPQCreateFileFromMemory(HARCHIVE hArchive, LPCSTR szRelativePath, DWORD dwFlags, LPBYTE pbInput, DWORD dwInputSize) {
    if (!VerifyArchive(hArchive)) return FALSE;
    if (!dwInputSize) return FALSE;
    if (!pbInput) return FALSE;
    if (!szRelativePath) return FALSE;

    ARCHIVE *archive = ((_ARCHIVEHANDLE *)hArchive)->archive;
    if (dwFlags & MPQAPI_FILE_FLAG_1)
        remove_file(archive, szRelativePath);

    unsigned flags = dwFlags;
    ValidateFlags(&flags);
    return AddFile(archive, szRelativePath, flags, pbInput, dwInputSize, FALSE);
}

// Attested (the export name; 2024 MPQDeleteFile).
// 1.00 INSTALL: 0041c1f4
BOOL MPQAPI MPQDeleteFile(HARCHIVE handle, LPCSTR pathName) {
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
// is given, and closes it. An archive with nothing but the header is cut back to the header, and
// deleted when it starts the file. Attested (the export name; 2024 MPQCloseArchive, which also
// deletes "(attributes)" and writes the attributes).
// Bug kept: the signature file "(signature)" is deleted from the current directory after signing.
// 1.00 INSTALL: 0041c260
BOOL MPQAPI MPQCloseArchive(HARCHIVE handle, LPCSTR keyfile) {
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
            DeleteFileA(archive->szArchiveName);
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
        DeleteFileA(sgszSigName);
    }

    CloseHandle(archive->ioMPQ);

    delete (_ARCHIVEHANDLE *)handle;
    delete archive;

    if (!success)
        SetLastError(error);

    return success;
}
