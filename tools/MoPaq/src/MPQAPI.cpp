// MPQAPI.cpp: the Mopaq-API archive writer, as linked into BNUpdate 2.72 (2003-10-16; 0x420a00-0x42302f,
// C:\Src\Tools\MoPaq\src\MPQAPI.cpp). Only the functions BNUpdate links are here; blank lines stand
// for the rest, so the lines passed to SMemAlloc and SMemFree are the binary's. Source order follows
// those lines (and the 2024 descendant's order); the binary emits the functions in a different
// order, given in each function's comment. Internals are __cdecl, the API is __stdcall.
#include <windows.h>
#include <string.h>
#include "mpqimports.h"
#include "common/stpl.h"
#include "mpqapi.h"
#include "md5.h"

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

// A block entry as the file holds it, and as memory holds it: with the attributes behind it.
typedef struct _BLOCKENTRYFILE {
    unsigned offset;
    unsigned sizealloc;
    unsigned sizefile;
    unsigned flags;
} BLOCKENTRYFILE;

typedef struct _MPQMD5 {
    unsigned val[4];
} MPQMD5;

typedef struct _BLOCKENTRY {
    /*0x00*/ unsigned offset;
    /*0x04*/ unsigned sizealloc;
    /*0x08*/ unsigned sizefile;
    /*0x0c*/ unsigned flags;
    /*0x10*/ FILETIME time;
    /*0x18*/ unsigned crc;
    /*0x1c*/ MPQMD5 md5;
} BLOCKENTRY;

struct _LISTFILEENTRY : TSLink<_LISTFILEENTRY> {
    char filename[MAX_PATH];
};
typedef _LISTFILEENTRY LISTFILEENTRY;

struct _ARCHIVE : TSLink<_ARCHIVE>, CSMemObject {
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

#if defined(__i386__)
static_assert(sizeof(_BLOCKENTRY) == 0x2c, "_BLOCKENTRY");
static_assert(sizeof(LISTFILEENTRY) == 0x10c, "LISTFILEENTRY");
static_assert(sizeof(ARCHIVE) == 0x154, "ARCHIVE");
#endif

static TSList<ARCHIVE> archivelist;                         // 0x43b48c
static const char sgszSigName[] = "(signature)";
static const char sgszListName[] = "(listfile)";
static const char sgszAttribName[] = "(attributes)";
static unsigned long sgLcid;                                // 0x43b498
static unsigned scomp_compression = SCOMP_TYPE_PKWARE;      // 0x42e91c
static unsigned attrib_flags = MPQAPI_ATTRIB_CRC;           // 0x42e920 (name ours)
static unsigned scomp_optimization;                         // 0x43b49c

static unsigned RoundUpToNextPowerOf2(unsigned number);
static BOOL setup_mpq_file_hdr(HANDLE handle, unsigned flags, _ARCHIVEHEADER *pHdr, unsigned *offset, unsigned padding);
static void BlockEntryFileToMem(_BLOCKENTRY *pBlockTbl, unsigned dwBlockTblEntries);
static void BlockEntryMemToFile(_BLOCKENTRY *pBlockTbl, unsigned dwBlockTblEntries);
static BOOL ReadAdditionalAttributes(ARCHIVE *archive, _BLOCKENTRY *pBlockTbl, unsigned dwBlockTblEntries);
static BOOL WriteAdditionalAttributes(HARCHIVE handle, _BLOCKENTRY *pBlockTbl, unsigned dwBlockTblEntries);
static BOOL setup_archive(ARCHIVE *p, const char *filename, HANDLE handle, unsigned flags, unsigned minHashEntries, BOOL readAttributes, unsigned padding);
static void CompactBlockTable(ARCHIVE *archive, BOOL attributes);
static BOOL WriteBlockTable(ARCHIVE *archive);
static BOOL WriteHashTable(ARCHIVE *archive);
static BOOL VerifyArchive(HARCHIVE handle);
static BOOL WriteArchiveHeader(ARCHIVE *archive, unsigned dwNewHeaderOffset);
static const char *GetFileName(const char *szFullPath);
static void SetupHashEntry(_HASHENTRY *hashentry, const char *filename, unsigned long lcid);
static unsigned HashName(ARCHIVE *archive, const char *filename, unsigned long lcid);
static unsigned HashCheckName(ARCHIVE *archive, const char *filename, unsigned long lcid);
static BOOL HashAddEntry(ARCHIVE *archive, const char *filename, unsigned blockindex, unsigned long lcid);
static _BLOCKENTRY *get_free_block(ARCHIVE *archive, unsigned *pdwBlockIndex);
static void add_free_block(ARCHIVE *archive, unsigned dwOffset, unsigned dwSize);
static void add_free_block(ARCHIVE *archive, _BLOCKENTRY *block);
static unsigned AllocateFileBlock(ARCHIVE *archive, unsigned spaceneeded, unsigned filesize, unsigned fileflags);
static BOOL WriteBlock(ARCHIVE *archive, const _BLOCKENTRY *block, unsigned char *filebuffer);
static BOOL ReadBlock(ARCHIVE *archive, const _BLOCKENTRY *block, unsigned char *readbuffer);
static void remove_file_from_list(ARCHIVE *archive, const char *pszFile);
static void add_file_to_list(ARCHIVE *archive, const char *pszFile);
static void remove_list_file(ARCHIVE *archive);
static void write_list_file(HARCHIVE handle, ARCHIVE *archive);
static BOOL read_list_file(ARCHIVE *archive);
static BOOL read_file(ARCHIVE *archive, const char *filename, unsigned char **outbuffer, unsigned *outsize, unsigned *flags, BOOL extrazerobyte);
static unsigned ProcessBuffer(unsigned char *pSrcBuffer, unsigned char **ppDstBuffer, unsigned dwSrcSize, unsigned dwEncryptionKey, unsigned dwFlags, unsigned *pdwCrc, MPQMD5 *pMd5);
static void EncryptBuffer(unsigned char *pbSrc, unsigned dwSize, unsigned dwEncryptionKey, unsigned bCompressed, unsigned dwOrigSize);
static BOOL AddFile(ARCHIVE *archive, const char *szRelativePath, unsigned dwFlags, unsigned char *pbInput, unsigned dwInputSize, BOOL signature);
static BOOL remove_file(ARCHIVE *archive, const char *pszName);
static BOOL sign_file(ARCHIVE *archive, const char *keyfile);
static void ValidateFlags(unsigned *flags);

// Attested via the descendant (2024 RoundUpToNextPowerOf2); 2003 has no 31-step limit.
// 2003 BNUpdate: 0x420d80
static unsigned RoundUpToNextPowerOf2(unsigned number) {
    unsigned newnumber = 1;
    while (newnumber < number)
        newnumber <<= 1;
    return newnumber;
}

// The members' destructors unlink the file list and the archive's own link. Attested via the
// descendant (2024 ARCHIVE::~ARCHIVE).
// 2003 BNUpdate: 0x420a40






















































_ARCHIVE::~_ARCHIVE() {
    if (pBlockTbl) SMemFree(pBlockTbl, __FILE__, __LINE__, 0);
    if (pHashTbl) SMemFree(pHashTbl, __FILE__, __LINE__, 0);
    pBlockTbl = NULL;
    pHashTbl = NULL;
    filelist.DeleteAll();
}

// Finds the archive header: from offset 0 in steps of 0x200, or, when the flags do not open an
// existing archive, a fresh header at offset `padding` rounded up to 0x200, the zeros before it
// written. Attested via the descendant (2024 setup_mpq_file_hdr).
// 2003 BNUpdate: 0x421000
static BOOL setup_mpq_file_hdr(HANDLE handle, unsigned flags, _ARCHIVEHEADER *pHdr, unsigned *offset, unsigned padding) {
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

    if (padding) {
        DWORD bytes;
        BYTE buf[512] = {0};
        padding = (padding + 511) & ~511;
        unsigned count = padding / 512;
        while (count--) {
            if (!WriteFile(handle, buf, 512, &bytes, NULL) || (bytes != 512)) {
                SetLastError(MPQAPI_ERROR_FILE_IO);
                return FALSE;
            }
        }
        *offset = padding;
    }

    memset(pHdr, 0, sizeof(_ARCHIVEHEADER));
    pHdr->signature    = SIGNATURE;
    pHdr->headersize   = sizeof(_ARCHIVEHEADER);
    pHdr->sectorsizeid = SECTORSIZEID;
    pHdr->version      = VERSION;
    return TRUE;
}

// Spreads the 16-byte entries read from the file to 44-byte ones in place, from the end, with the
// attributes cleared. Attested via the descendant (2024 BlockEntryFileToMem).
// 2003 BNUpdate: 0x4211c0
static void BlockEntryFileToMem(_BLOCKENTRY *pBlockTbl, unsigned dwBlockTblEntries) {
    _BLOCKENTRYFILE *pFile = (_BLOCKENTRYFILE *)pBlockTbl + dwBlockTblEntries - 1;
    _BLOCKENTRY *pMem = pBlockTbl + dwBlockTblEntries - 1;
    unsigned i;

    for (i = 1; i < dwBlockTblEntries; i++, pMem--, pFile--) {
        memmove(pMem, pFile, sizeof(_BLOCKENTRYFILE));
        pMem->time.dwHighDateTime = 0;
        pMem->time.dwLowDateTime  = 0;
        pMem->crc = 0;
        memset(&pMem->md5, 0, sizeof(pMem->md5));
    }

    if (dwBlockTblEntries) {
        pMem->time.dwHighDateTime = 0;
        pMem->time.dwLowDateTime  = 0;
        pMem->crc = 0;
        memset(&pMem->md5, 0, sizeof(pMem->md5));
    }
}

// The reverse, in place from the front. Attested via the descendant (2024 BlockEntryMemToFile).
// 2003 BNUpdate: 0x422bd0
static void BlockEntryMemToFile(_BLOCKENTRY *pBlockTbl, unsigned dwBlockTblEntries) {
    _BLOCKENTRYFILE *pFile = (_BLOCKENTRYFILE *)pBlockTbl + 1;
    _BLOCKENTRY *pMem = pBlockTbl + 1;
    unsigned i;

    for (i = 1; i < dwBlockTblEntries; i++, pFile++, pMem++)
        memmove(pFile, pMem, sizeof(_BLOCKENTRYFILE));
}

// Reads "(attributes)" (version, flags, then a CRC, a file time and an MD5 array, each present when
// its flag is) into the block table, when its size matches the flags. Attested via the descendant
// (2024 ReadAdditionalAttributes).
// 2003 BNUpdate: 0x421250
static BOOL ReadAdditionalAttributes(ARCHIVE *archive, _BLOCKENTRY *pBlockTbl, unsigned dwBlockTblEntries) {
    unsigned char *pBuf, *p;
    unsigned len, expect, attrib;
    BOOL ret = FALSE;

    if (!read_file(archive, sgszAttribName, &pBuf, &len, NULL, FALSE))
        return ret;
    expect = 8;
    if (len >= expect) {
        p = pBuf;
        attrib = *((unsigned *)p + 1);
        p += expect;
        if (attrib & MPQAPI_ATTRIB_CRC)
            expect += dwBlockTblEntries * sizeof(unsigned);
        if (attrib & MPQAPI_ATTRIB_FILETIME)
            expect += dwBlockTblEntries * sizeof(FILETIME);
        if (attrib & MPQAPI_ATTRIB_MD5)
            expect += dwBlockTblEntries * sizeof(MPQMD5);

        if (len == expect) {
            unsigned i;
            if (attrib & MPQAPI_ATTRIB_CRC)
                for (i = 0; i < dwBlockTblEntries; i++, p += sizeof(unsigned))
                    pBlockTbl[i].crc = *(unsigned *)p;
            if (attrib & MPQAPI_ATTRIB_FILETIME)
                for (i = 0; i < dwBlockTblEntries; i++, p += sizeof(FILETIME))
                    pBlockTbl[i].time = *(FILETIME *)p;
            if (attrib & MPQAPI_ATTRIB_MD5)
                for (i = 0; i < dwBlockTblEntries; i++, p += sizeof(MPQMD5))
                    pBlockTbl[i].md5 = *(MPQMD5 *)p;
            ret = TRUE;
        }
    }











































































    if (pBuf) SMemFree(pBuf, __FILE__, __LINE__, 0);
    return ret;
}

// Stores the attributes of every block entry as "(attributes)", version 100, encrypted and
// compressed, under locale 0. The flags are the global ones plus the file time, which is always
// written (as zeros: nothing here sets it). Attested via the descendant (2024
// WriteAdditionalAttributes, which takes the flags as an argument).
// 2003 BNUpdate: 0x422830
static BOOL WriteAdditionalAttributes(HARCHIVE handle, _BLOCKENTRY *pBlockTbl, unsigned dwBlockTblEntries) {
    unsigned char *pBuf, *p;
    unsigned len;
    unsigned i;
    BOOL ret;
    FILETIME zero;
    MPQMD5 zeromd5;
    unsigned long lcid;
    unsigned attrib = attrib_flags | MPQAPI_ATTRIB_FILETIME;

    zero.dwHighDateTime = 0;
    zero.dwLowDateTime  = 0;
    memset(&zeromd5, 0, sizeof(zeromd5));

    len = 8;
    if (attrib & MPQAPI_ATTRIB_CRC)
        len += dwBlockTblEntries * sizeof(unsigned);
    if (attrib & MPQAPI_ATTRIB_FILETIME)
        len += dwBlockTblEntries * sizeof(FILETIME);
    if (attrib & MPQAPI_ATTRIB_MD5)
        len += dwBlockTblEntries * sizeof(MPQMD5);



















    pBuf = p = (unsigned char *)SMemAlloc(len, __FILE__, __LINE__, 0);
    *(unsigned *)p = 100;
    *((unsigned *)p + 1) = attrib;

    p += 8;
    if (attrib & MPQAPI_ATTRIB_CRC)
        for (i = 0; i < dwBlockTblEntries; i++, p += sizeof(unsigned))
            *(unsigned *)p = pBlockTbl ? pBlockTbl[i].crc : 0;
    if (attrib & MPQAPI_ATTRIB_FILETIME)
        for (i = 0; i < dwBlockTblEntries; i++, p += sizeof(FILETIME))
            *(FILETIME *)p = pBlockTbl ? pBlockTbl[i].time : zero;
    if (attrib & MPQAPI_ATTRIB_MD5)
        for (i = 0; i < dwBlockTblEntries; i++, p += sizeof(MPQMD5))
            *(MPQMD5 *)p = pBlockTbl ? pBlockTbl[i].md5 : zeromd5;

    lcid = sgLcid;
    sgLcid = 0;
    ret = MPQCreateFileFromMemory(handle,
                                  sgszAttribName,
                                  MPQ_ENCRYPTED | MPQ_ENCRYPTED_FIXLOC | MPQ_COMPRESSED_SCOMP | MPQAPI_FILE_FLAG_1,
                                  pBuf,
                                  len);
    sgLcid = lcid;








    SMemFree(pBuf, __FILE__, __LINE__, 0);
    return ret;
}

// Reads the header and both tables into the archive object. The block table gets 100 spare entries,
// widened to the in-memory entries. "(attributes)" is read when asked for, "(listfile)" when the
// archive is opened (flag 4 or 0x20); the list is kept up to date only with flag 0x80. Attested via
// the descendant (2024 setup_archive).
// Bug kept: the first file starts at the lower of the two table offsets, so data behind the tables
// is overwritten.
// 2003 BNUpdate: 0x420da0
static BOOL setup_archive(ARCHIVE *p, const char *filename, HANDLE handle, unsigned flags, unsigned minHashEntries, BOOL readAttributes, unsigned padding) {
    _ARCHIVEHEADER hdr;
    unsigned offset;
    memset(&hdr, 0, sizeof(hdr));
    if (!setup_mpq_file_hdr(handle, flags, &hdr, &offset, padding))
        return FALSE;

    SStrCopy(p->szArchiveName, filename, sizeof(p->szArchiveName));
    p->dwHeaderOffset = offset;
    p->ioMPQ          = handle;
    p->dwFlags        = flags;

    p->dwBlockTblEntries = max(max(hdr.hashcount, hdr.blockcount), minHashEntries) + 100;
    p->dwBlockTblSize    = p->dwBlockTblEntries * sizeof(_BLOCKENTRY);











    p->pBlockTbl = (_BLOCKENTRY *)SMemAlloc(p->dwBlockTblSize, __FILE__, __LINE__, 0);
    memset(p->pBlockTbl, 0, p->dwBlockTblSize);
    if (hdr.blockcount) {
        SetFilePointer(p->ioMPQ, p->dwHeaderOffset + hdr.blockoffset, NULL, FILE_BEGIN);
        DWORD bytes = hdr.blockcount * sizeof(_BLOCKENTRYFILE);
        ReadFile(p->ioMPQ, p->pBlockTbl, bytes, &bytes, NULL);
        Decrypt((unsigned *)p->pBlockTbl, hdr.blockcount * sizeof(_BLOCKENTRYFILE), Hash("(block table)", HASH_ENCRYPTKEY));
        BlockEntryFileToMem(p->pBlockTbl, p->dwBlockTblEntries);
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

    if (readAttributes)
        if (hdr.blockcount)
            ReadAdditionalAttributes(p, p->pBlockTbl, hdr.blockcount);

    if (p->dwFlags & (MPQAPI_ARCHIVE_OPEN_EXISTING | MPQAPI_ARCHIVE_OPEN_ALWAYS))
        read_list_file(p);
    if (!(p->dwFlags & MPQAPI_ARCHIVE_FLAG_80))
        p->filelistsuppress = TRUE;
    return TRUE;
}

// Drops the unused entries at the end of the block table, then every empty entry inside it,
// renumbering the hash entries behind each one; with `attributes`, appends one empty entry for the
// "(attributes)" file about to be written. Attested via the descendant (2024 CompactBlockTable,
// which takes the switch from the archive).
// Bug kept: the first loop has no lower bound; a table with no file in it runs off its start.
// 2003 BNUpdate: 0x4229c0
static void CompactBlockTable(ARCHIVE *archive, BOOL attributes) {
    _BLOCKENTRY *pBlk;

    pBlk = archive->pBlockTbl + archive->dwBlockTblEntries - 1;
    while (!pBlk->offset) {
        pBlk--;
        archive->dwBlockTblEntries--;
        archive->dwBlockTblSize -= sizeof(_BLOCKENTRY);
    }

    if (archive->dwBlockTblEntries <= 1) {
        if (attributes) {
            memset(archive->pBlockTbl + archive->dwBlockTblEntries, 0, sizeof(_BLOCKENTRY));
            archive->dwBlockTblEntries++;
            archive->dwBlockTblSize += sizeof(_BLOCKENTRY);
        }
        return;
    }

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

    if (attributes) {
        memset(archive->pBlockTbl + archive->dwBlockTblEntries, 0, sizeof(_BLOCKENTRY));
        archive->dwBlockTblEntries++;
        archive->dwBlockTblSize += sizeof(_BLOCKENTRY);
    }
}

// Writes an encrypted copy of the block table, narrowed to the file's entries, at the file pointer.
// Attested via the descendant (2024 WriteBlockTable).
// 2003 BNUpdate: 0x422b20
static BOOL WriteBlockTable(ARCHIVE *archive) {


















    _BLOCKENTRY *pBlockTbl = (_BLOCKENTRY *)SMemAlloc(archive->dwBlockTblSize, __FILE__, __LINE__, 0);
    memcpy(pBlockTbl, archive->pBlockTbl, archive->dwBlockTblSize);
    BlockEntryMemToFile(pBlockTbl, archive->dwBlockTblEntries);

    DWORD bytes = archive->dwBlockTblEntries * sizeof(_BLOCKENTRYFILE);
    Encrypt((unsigned *)pBlockTbl, bytes, Hash("(block table)", HASH_ENCRYPTKEY));
    BOOL ret = WriteFile(archive->ioMPQ, pBlockTbl, bytes, &bytes, NULL);







    SMemFree(pBlockTbl, __FILE__, __LINE__, 0);
    return ret;
}

// Encrypts the hash table in place and writes it at the file pointer. Attested via the descendant
// (2024 WriteHashTable).
// 2003 BNUpdate: 0x422c10
static BOOL WriteHashTable(ARCHIVE *archive) {
    Encrypt((unsigned *)archive->pHashTbl, archive->dwHashTblSize, Hash("(hash table)", HASH_ENCRYPTKEY));
    return WriteFile(archive->ioMPQ, archive->pHashTbl, archive->dwHashTblSize, (LPDWORD)&archive->dwHashTblSize, NULL);
}

// Attested via the descendant (2024 VerifyArchive).
// 2003 BNUpdate: 0x421970
static BOOL VerifyArchive(HARCHIVE handle) {
    for (ARCHIVE *node = archivelist.Head(); node; node = node->Next())
        if (node == ((_ARCHIVEHANDLE *)handle)->archive)
            return TRUE;
    return FALSE;
}

// Attested via the descendant (2024 WriteArchiveHeader).
// 2003 BNUpdate: 0x422c60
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
    return WriteFile(archive->ioMPQ, &Header, sizeof(Header), &bytes, NULL);
}

// The name after the last ':' and the last '\'. Attested via the descendant (2024 GetFileName).
// 2003 BNUpdate: 0x4219b0
static const char *GetFileName(const char *szFullPath) {
    const char *pszTemp;

    const char *pszName = szFullPath;
    while ((pszTemp = strchr(pszName, ':')) != NULL)
        pszName = pszTemp + 1;
    while ((pszTemp = strchr(pszName, '\\')) != NULL)
        pszName = pszTemp + 1;
    return pszName;
}

// Attested via the descendant (2024 SetupHashEntry).
// 2003 BNUpdate: 0x4218d0
static void SetupHashEntry(_HASHENTRY *hashentry, const char *filename, unsigned long lcid) {
    hashentry->hashcheck[0] = Hash(filename, HASH_CHECK0);
    hashentry->hashcheck[1] = Hash(filename, HASH_CHECK1);
    hashentry->lcid  = lcid;
    hashentry->block = 0;
}

// The name's hash entry, or the first never-used entry on its probe chain, or 0xFFFFFFFE when the
// table is full. Attested via the descendant (2024 HashName).
// 2003 BNUpdate: 0x421830
static unsigned HashName(ARCHIVE *archive, const char *filename, unsigned long lcid) {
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
// 2003 BNUpdate: 0x4217f0
static unsigned HashCheckName(ARCHIVE *archive, const char *filename, unsigned long lcid) {
    unsigned hashoffset = HashName(archive, filename, lcid);
    if ((hashoffset == HASH_ENTRY_UNUSED) || (hashoffset == 0xFFFFFFFE))
        return hashoffset;
    if ((archive->pHashTbl[hashoffset].block == HASH_BLOCK_UNUSED) ||
        (archive->pHashTbl[hashoffset].block == HASH_BLOCK_FREED))
        return HASH_ENTRY_UNUSED;

    return hashoffset;
}

// Attested via the descendant (2024 HashAddEntry).
// 2003 BNUpdate: 0x421a00
static BOOL HashAddEntry(ARCHIVE *archive, const char *filename, unsigned blockindex, unsigned long lcid) {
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
// 2003 BNUpdate: 0x421b70
static _BLOCKENTRY *get_free_block(ARCHIVE *archive, unsigned *pdwBlockIndex) {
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

// Returns a freed range to the free list, merged with a free range it touches, or to the end of the
// data. Attested via the descendant (2024 add_free_block); the recursion is a loop in the binary.
// 2003 BNUpdate: 0x421ef0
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

// Attested via the descendant (2024 add_free_block).
// 2003 BNUpdate: 0x421ec0
static void add_free_block(ARCHIVE *archive, _BLOCKENTRY *block) {
    unsigned offset = block->offset;
    unsigned size   = block->sizealloc;
    memset(block, 0, sizeof(_BLOCKENTRY));
    add_free_block(archive, offset, size);
}

// A block entry for a new file and its space: a free range of exactly the size needed, else a free
// entry and the space at the end of the data. 0xFFFFFFFF when no entry is free. Attested via the
// descendant (2024 AllocateFileBlock).
// 2003 BNUpdate: 0x421aa0
static unsigned AllocateFileBlock(ARCHIVE *archive, unsigned spaceneeded, unsigned filesize, unsigned fileflags) {
    unsigned blockIndex = 0;
    unsigned dwOffset   = 0;

    _BLOCKENTRY *pBlk = archive->pBlockTbl;
    if (spaceneeded) {
        for (blockIndex = 0; blockIndex < archive->dwBlockTblEntries; pBlk++, blockIndex++) {
            if (!pBlk->offset) continue;
            if (pBlk->flags) continue;
            if (pBlk->sizefile) continue;
            if (pBlk->sizealloc != spaceneeded) continue;

            dwOffset = pBlk->offset;
            memset(pBlk, 0, sizeof(_BLOCKENTRY));
            break;
        }
    }
    else
        blockIndex = archive->dwBlockTblEntries;

    if (blockIndex == archive->dwBlockTblEntries) {
        pBlk = get_free_block(archive, &blockIndex);
        if (!pBlk) return 0xFFFFFFFF;

        dwOffset = archive->dwNextFileStart;
        archive->dwNextFileStart += spaceneeded;
    }

    pBlk->offset    = dwOffset;
    pBlk->sizealloc = spaceneeded;
    pBlk->sizefile  = filesize;
    pBlk->flags     = fileflags | MPQ_ALLOCATED;
    return blockIndex;
}

// Attested via the descendant (2024 WriteBlock).
// 2003 BNUpdate: 0x421cc0
static BOOL WriteBlock(ARCHIVE *archive, const _BLOCKENTRY *block, unsigned char *filebuffer) {
    DWORD bytes;
    SetFilePointer(archive->ioMPQ, block->offset + archive->dwHeaderOffset, NULL, FILE_BEGIN);
    if (!WriteFile(archive->ioMPQ, filebuffer, block->sizealloc, &bytes, NULL))
        return FALSE;
    if (bytes != block->sizealloc) return FALSE;
    return TRUE;
}

// Attested via the descendant (2024 ReadBlock).
// 2003 BNUpdate: 0x421910
static BOOL ReadBlock(ARCHIVE *archive, const _BLOCKENTRY *block, unsigned char *readbuffer) {
    DWORD bytes;
    SetFilePointer(archive->ioMPQ, block->offset + archive->dwHeaderOffset, NULL, FILE_BEGIN);
    if (!ReadFile(archive->ioMPQ, readbuffer, block->sizealloc, &bytes, NULL))
        return FALSE;
    if (bytes != block->sizealloc) return FALSE;
    return TRUE;
}

// Attested via the descendant (2024 remove_file_from_list).
// 2003 BNUpdate: 0x421c30
static void remove_file_from_list(ARCHIVE *archive, const char *pszFile) {
    for (LISTFILEENTRY *entry = archive->filelist.Head(); entry; entry = entry->Next()) {
        if (!_stricmp(entry->filename, pszFile)) {
            archive->filelist.DeleteNode(entry);
            break;
        }
    }
}

// Attested via the descendant (2024 add_file_to_list).
// 2003 BNUpdate: 0x421bc0
static void add_file_to_list(ARCHIVE *archive, const char *pszFile) {
    if (archive->filelistsuppress)
        return;
    if (!_stricmp(pszFile, sgszListName))
        return;
    if (!_stricmp(pszFile, sgszAttribName))
        return;

    remove_file_from_list(archive, pszFile);

    LISTFILEENTRY *entry = archive->filelist.NewNode(STPL_LINK_TAIL, 0, 0);
    SStrCopy(entry->filename, pszFile, sizeof(entry->filename));
}

// Attested via the descendant (2024 remove_list_file).
// 2003 BNUpdate: 0x422530
static void remove_list_file(ARCHIVE *archive) {
    archive->filelist.DeleteAll();
    archive->filelistsuppress = TRUE;
}

// Stores the file list as "(listfile)", one name and "\r\n" each, encrypted and compressed under
// locale 0; deletes it when the list is suppressed or empty. Attested via the descendant (2024
// write_list_file).
// 2003 BNUpdate: 0x422cf0
static void write_list_file(HARCHIVE handle, ARCHIVE *archive) {
    static const char *terminator = "\r\n";

    if (archive->filelistsuppress || archive->filelist.IsEmpty()) {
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
    --length;

    unsigned long lcid = sgLcid;
    sgLcid = 0;
    MPQCreateFileFromMemory(handle, sgszListName, MPQ_ENCRYPTED | MPQ_ENCRYPTED_FIXLOC | MPQ_COMPRESSED_SCOMP | MPQAPI_FILE_FLAG_1, listfilebuffer, length);
    sgLcid = lcid;












    SMemFree(listfilebuffer, __FILE__, __LINE__, 0);
}

// Reads "(listfile)" into the file list: names up to ';', '\r' or '\n', stopping at a '*'.
// Attested via the descendant (2024 read_list_file).
// 2003 BNUpdate: 0x421380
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

        LISTFILEENTRY *entry = archive->filelist.NewNode(STPL_LINK_TAIL, 0, 0);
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
// decompresses each sector. Only "(listfile)" and "(attributes)" are read with it. Attested via the
// descendant (2024 read_file).
// Bug kept: the offset table is decrypted and used even for a file that is neither encrypted nor
// compressed.
// 2003 BNUpdate: 0x4214b0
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
    unsigned sectors = (filesize + (SECTORSIZE - 1)) / SECTORSIZE;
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

    const char *lastseparator = SStrChrR(filename, '\\');
    if (lastseparator)
        filename = lastseparator + 1;
    unsigned dwEncryptionKey = Hash(filename, HASH_ENCRYPTKEY);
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
// (flag 0x100: the old PKWARE Compress, otherwise SComp with the global type and optimisation)
// behind a table of sector offsets. Computes the CRC and the MD5 when the global attribute flags ask
// for them. Returns the stored size. Attested via the descendant (2024 ProcessBuffer, which takes the
// attribute flags as an argument).
// 2003 BNUpdate: 0x4222b0
static unsigned ProcessBuffer(unsigned char *pSrcBuffer, unsigned char **ppDstBuffer, unsigned dwSrcSize, unsigned dwEncryptionKey, unsigned dwFlags, unsigned *pdwCrc, MPQMD5 *pMd5) {
    (void)dwEncryptionKey;
    unsigned sectoroffsetsize = ((dwSrcSize + (SECTORSIZE - 1)) / SECTORSIZE + 1) * sizeof(unsigned);
    unsigned sector = 0;
    unsigned char *pSrcLoc = pSrcBuffer;
    unsigned dwSrcLeft = dwSrcSize;






    unsigned char *pDstBuffer = *ppDstBuffer = (unsigned char *)SMemAlloc(dwSrcSize + sectoroffsetsize, __FILE__, __LINE__, 0);
    unsigned dwDstSize = (dwFlags & MPQ_COMPRESSEDMASK) ? sectoroffsetsize : 0;
    unsigned char *pDstLoc = pDstBuffer + dwDstSize;
    MD5_CTX md5ctx;

    if (attrib_flags & MPQAPI_ATTRIB_CRC)
        CrcBuffer(NULL, 0, pdwCrc, 1);
    if (attrib_flags & MPQAPI_ATTRIB_MD5)
        MD5Init(&md5ctx);

    while (dwSrcLeft) {
        unsigned srcbytes = min(dwSrcLeft, SECTORSIZE);
        DWORD dstbytes = srcbytes;

        if (attrib_flags & MPQAPI_ATTRIB_CRC)
            CrcBuffer(pSrcLoc, srcbytes, pdwCrc, 2);
        if (attrib_flags & MPQAPI_ATTRIB_MD5)
            MD5Update(&md5ctx, pSrcLoc, srcbytes);

        if (dwFlags & MPQ_COMPRESSEDMASK) {
            if (dwFlags & MPQ_COMPRESSED_PKWARE)
                dstbytes = Compress(pDstLoc, pSrcLoc, srcbytes);
            else
                SCompCompress(pDstLoc, &dstbytes, pSrcLoc, srcbytes, scomp_compression, 0, scomp_optimization);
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

    if (attrib_flags & MPQAPI_ATTRIB_CRC)
        CrcBuffer(NULL, 0, pdwCrc, 4);
    if (attrib_flags & MPQAPI_ATTRIB_MD5)
        MD5Final((unsigned char *)pMd5->val, &md5ctx);

    return dwDstSize;
}

// Encrypts each sector with key + sector number, then the offset table with key - 1. Attested via
// the descendant (2024 EncryptBuffer).
// 2003 BNUpdate: 0x421d20
static void EncryptBuffer(unsigned char *pbSrc, unsigned dwSize, unsigned dwEncryptionKey, unsigned bCompressed, unsigned dwOrigSize) {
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
// and enters it in the hash table and the file list. "(attributes)" itself gets no CRC or MD5.
// Attested via the descendant (2024 AddFile, the memory overload).
// 2003 BNUpdate: 0x422040
static BOOL AddFile(ARCHIVE *archive, const char *szRelativePath, unsigned dwFlags, unsigned char *pbInput, unsigned dwInputSize, BOOL signature) {
    BOOL bAttribFile = !_stricmp(szRelativePath, sgszAttribName);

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

    unsigned dwCrc = 0;
    MPQMD5 md5;
    memset(&md5, 0, sizeof(md5));
    dwOutputSize = ProcessBuffer(pbInput, &pDstBuffer, dwInputSize, dwEncryptionKey, dwFlags, &dwCrc, &md5);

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

    archive->pBlockTbl[blockindex].time.dwHighDateTime = 0;
    archive->pBlockTbl[blockindex].time.dwLowDateTime = 0;
    archive->pBlockTbl[blockindex].crc = bAttribFile ? 0 : dwCrc;
    if (bAttribFile)
        memset(&archive->pBlockTbl[blockindex].md5, 0, sizeof(MPQMD5));
    else
        archive->pBlockTbl[blockindex].md5 = md5;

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
// 2003 BNUpdate: 0x421df0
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

// Signs the archive in place over the 72-byte "(signature)" file. Attested via the descendant (2024
// sign_file).
// 2003 BNUpdate: 0x422e20
static BOOL sign_file(ARCHIVE *archive, const char *keyfile) {
    unsigned dwSigLen = SIGNATURELENGTH;
    if (!SignFile(archive->ioMPQ, archive->dwHeaderOffset, archive->sdwSigOffset, &dwSigLen, 0, keyfile))
        return FALSE;
    return TRUE;
}

// Keeps the compression, encryption and allocation flags, and 0x40000000. Attested via the
// descendant (2024 ValidateFlags, mask 0x80030300).
// Bug kept: the mask drops MPQAPI_FILE_FLAG_1, so AddFile never sees the replace flag; the callers
// remove the old file before.
// 2003 BNUpdate: 0x421fa0
static void ValidateFlags(unsigned *flags) {
    static const unsigned validflags = MPQ_COMPRESSED_PKWARE | MPQ_COMPRESSED_SCOMP | MPQ_ENCRYPTED |
                                       MPQ_ENCRYPTED_FIXLOC | 0x40000000 | MPQ_ALLOCATED;
    *flags &= validflags;
}

// Opens an archive (flag 4, or 0x20/0x40), or creates one: maxFiles, at least 16 and rounded up to a
// power of two, sizes a new hash table. Attested (2024 MPQCreateArchive, which keeps the attribute
// flags in the archive and opens the name as UTF-8).
// 2003 BNUpdate: 0x420bd0
HARCHIVE MPQAPI MPQCreateArchive(LPCSTR archiveName, DWORD dwFlags, DWORD maxFiles, BOOL readAttributes, DWORD padding) {
    VALIDATEBEGIN
    VALIDATE(archiveName)
    VALIDATEEND

    if (!archiveName)
        return NULL;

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
    if (!setup_archive(archive, archiveName, handle, dwFlags, minFiles, readAttributes, padding)) {
        CloseHandle(handle);
        delete archive;
        return NULL;
    }

    archivelist.LinkNode(archive, STPL_LINK_HEAD);























































































































































































































































































































































































































































    return (HARCHIVE) new (__FILE__, __LINE__) _ARCHIVEHANDLE(archive);
}

// Attested (2024 MPQCreateFileFromMemory).
// 2003 BNUpdate: 0x421fb0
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

// Attested (2024 MPQDeleteFile).
// 2003 BNUpdate: 0x4224c0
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

// Attested (2024 MPQSetLocale).
// 2003 BNUpdate: 0x422580
BOOL MPQAPI MPQSetLocale(LCID lcid) {
    sgLcid = lcid;
    return TRUE;
}

// Writes the file list, the attributes when asked for, the hash and block tables and the header,
// signs the archive when a key file is given, and closes it. "(signature)" and "(attributes)" are
// always deleted first. An archive with nothing but the header is cut back to the header, and deleted
// when it starts the file. Attested (2024 MPQCloseArchive, which takes the attribute switch from the
// archive).
// Bug kept: the signature file "(signature)" is deleted from the current directory after signing.
// 2003 BNUpdate: 0x4225a0
BOOL MPQAPI MPQCloseArchive(HARCHIVE handle, BOOL writeAttributes, LPCSTR keyfile) {
    BOOL success = TRUE;
    DWORD error = 0;

    if (!VerifyArchive(handle))
        return FALSE;
    ARCHIVE *archive = ((_ARCHIVEHANDLE *)handle)->archive;

    MPQDeleteFile(handle, sgszSigName);
    MPQDeleteFile(handle, sgszAttribName);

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

    CompactBlockTable(archive, writeAttributes);

    if (writeAttributes) {
        if (!WriteAdditionalAttributes(handle, archive->pBlockTbl, archive->dwBlockTblEntries)) {
            error = MPQAPI_ERROR_FILE_IO;
            success = FALSE;
        }
    }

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

// Open questions
// - Names that are ours: attrib_flags (0x42e920), readAttributes and writeAttributes, MPQMD5,
//   BLOCKENTRYFILE. The 2024 names are used for everything the descendant has.
// - The archive list's constructor and atexit destructor (0x420a00-0x420a35) come from the
//   definition of archivelist; the list templates are the patcher's common/stpl.h.
// - AddFile: the binary leaves the CRC and the MD5 uninitialised when the attribute flags do not ask
//   for them; they are zeroed here. Nothing reads them unless "(attributes)" is written, and then
//   the flags that select them are the same ones that computed them.
// - WriteAdditionalAttributes always adds the file time (attrib_flags | 2). Whether the source wrote
//   it that way or the compiler folded a constant is not decidable from the binary.
// - No setter for attrib_flags, scomp_compression or scomp_optimization is linked, so in BNUpdate they
//   stay CRC, PKWARE (8) and 0.
