#include "pch.h"
#include "mpqapi.h"
#include "md5.h"

void Decrypt(unsigned *data, unsigned bytes, unsigned key);
void Encrypt(unsigned *data, unsigned bytes, unsigned key);
unsigned Hash(const char *filename, int hashtype);
void InitializeHashSource();
unsigned Compress(unsigned char *dstdata, unsigned char *srcdata, unsigned bytes);
bool Decompress(unsigned char *dest, unsigned char *source, unsigned sourcebytes);
bool SignFile(void *file, unsigned startinglocation, unsigned signaturelocation, unsigned *signaturelength, unsigned companyid, const char *privatekeyfilename);
void CheckWav(const char *filename, void *handle, unsigned *start, unsigned *end, bool *stereo);




















static unsigned long sgLcidTbl[45] = {
    0x0409, 0x0409, 0x0406, 0x0413, 0x0413, 0x0813, 0x0809, 0x0C09, 0x1009,
    0x1409, 0x040B, 0x040C, 0x040C, 0x080C, 0x0C0C, 0x100C, 0x0407, 0x0407,
    0x0807, 0x0C07, 0x1007, 0x1407, 0x0408, 0x040D, 0x040E, 0x0410, 0x0410,
    0x0810, 0x0411, 0x0412, 0x0412, 0x0412, 0x0414, 0x0415, 0x0416, 0x0816,
    0x0416, 0x0419, 0x040A, 0x040A, 0x080A, 0x040A, 0x041D, 0x041D, 0x081D,
};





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
} HASHENTRY, *HASHENTRYPTR;







typedef struct _BLOCKENTRYFILE {
    unsigned offset;
    unsigned sizealloc;
    unsigned sizefile;
    unsigned flags;
} *BLOCKENTRYFILEPTR;
typedef struct _BLOCKENTRY {
    unsigned offset;
    unsigned sizealloc;
    unsigned sizefile;
    unsigned flags;
    _FILETIME time;
    unsigned crc;
    MD5 md5;
} BLOCKENTRY, *BLOCKENTRYPTR;


struct LISTFILEENTRY : TSLinkedNode<LISTFILEENTRY> {
    char filename[260];
};

struct ARCHIVE : TSLinkedNode<ARCHIVE> {
    void *ioMPQ;
    unsigned dwFlags;
    unsigned dwAttribFlags;
    char szArchiveName[260];
    unsigned dwHeaderOffset;
    unsigned dwNextFileStart;
    unsigned dwBlockTblEntries;
    unsigned dwBlockTblSize;
    unsigned dwBlockOffset;
    _BLOCKENTRY *pBlockTbl;
    unsigned dwHashTblEntries;
    unsigned dwHashTblSize;
    unsigned dwHashOffset;
    _HASHENTRY *pHashTbl;
    TSList<LISTFILEENTRY, TSGetLink<LISTFILEENTRY> > filelist;
    bool filelistsuppress;
    unsigned dwArchiveSize;
    unsigned sdwSigOffset;

    ~ARCHIVE();
    const ARCHIVE &operator=(const ARCHIVE &source);
};













typedef struct _ARCHIVEHANDLE {
    ARCHIVE *archive;
    _ARCHIVEHANDLE(ARCHIVE *newarchive) { archive = newarchive; }
} *ARCHIVEHANDLE;



static TSList<ARCHIVE, TSGetLink<ARCHIVE> > archivelist;
static const char sgszSigName[] = "(signature)";
static const char sgszListName[] = "(listfile)";
static const char sgszAttribName[] = "(attributes)";
static unsigned long sgLcid;
static unsigned scomp_compression = SCOMP_TYPE_PKWARE;
static unsigned scomp_optimization;


static unsigned RoundUpToNextPowerOf2(unsigned number);
static bool setup_mpq_file_hdr(void *handle, unsigned flags, _ARCHIVEHEADER *pHdr, unsigned *offset, unsigned padding);
static void BlockEntryFileToMem(_BLOCKENTRY *pBlockTbl, unsigned dwBlockTblEntries);
static void BlockEntryMemToFile(_BLOCKENTRY *pBlockTbl, unsigned dwBlockTblEntries);
static bool ReadAdditionalAttributes(ARCHIVE *archive, _BLOCKENTRY *pBlockTbl, unsigned dwBlockTblEntries);
static bool WriteAdditionalAttributes(_HARCHIVE *handle, unsigned attrib, _BLOCKENTRY *pBlockTbl, unsigned dwBlockTblEntries);
static bool setup_archive(ARCHIVE *p, const char *filename, void *handle, unsigned flags, unsigned attribFlags, unsigned minHashEntries, unsigned padding);
static void CompactBlockTable(ARCHIVE *archive);
static bool WriteBlockTable(ARCHIVE *archive);
static bool WriteHashTable(ARCHIVE *archive);
static bool VerifyArchive(_HARCHIVE *handle);
static bool WriteArchiveHeader(ARCHIVE *archive, unsigned dwNewHeaderOffset);
static const char *GetFileName(const char *szFullPath);
static void SetupHashEntry(_HASHENTRY *hashentry, const char *filename, unsigned long lcid);
static unsigned HashName(ARCHIVE *archive, const char *filename, unsigned long lcid);
static unsigned HashCheckName(ARCHIVE *archive, const char *filename, unsigned long lcid);
static bool HashAddEntry(ARCHIVE *archive, const char *filename, unsigned blockindex, unsigned long lcid);
static _BLOCKENTRY *get_free_block(ARCHIVE *archive, unsigned *pdwBlockIndex);
static void add_free_block(ARCHIVE *archive, unsigned dwOffset, unsigned dwSize);
static void add_free_block(ARCHIVE *archive, _BLOCKENTRY *block);
static unsigned AllocateFileBlock(ARCHIVE *archive, unsigned spaceneeded, unsigned filesize, unsigned fileflags);
static bool WriteBlock(ARCHIVE *archive, const _BLOCKENTRY *block, unsigned char *filebuffer);
static bool ReadBlock(ARCHIVE *archive, const _BLOCKENTRY *block, unsigned char *readbuffer);
static void remove_file_from_list(ARCHIVE *archive, const char *pszFile);
static void add_file_to_list(ARCHIVE *archive, const char *pszFile);
static void remove_list_file(ARCHIVE *archive);
static void write_list_file(_HARCHIVE *handle, ARCHIVE *archive);
static bool read_list_file(ARCHIVE *archive);
static bool read_file(ARCHIVE *archive, const char *filename, unsigned char **outbuffer, unsigned *outsize, unsigned *flags, bool extrazerobyte);
static unsigned ProcessBuffer(unsigned char *pSrcBuffer, unsigned char **ppDstBuffer, unsigned dwSrcSize, unsigned dwEncryptionKey, unsigned dwFlags, unsigned dwAttribFlags, unsigned &dwCrc, MD5 &md5);
static unsigned ProcessFile(void *hSrcFile, unsigned char **ppDstBuffer, unsigned flags, unsigned dwAttribFlags, unsigned dwStart, unsigned dwEnd, bool bStereo, unsigned compressflags, unsigned &dwCrc, MD5 &md5);
static unsigned ProcessFileStream(void *hSrcFile, unsigned flags, unsigned dwAttribFlags, unsigned dwStart, unsigned dwEnd, bool bStereo, unsigned compressflags, unsigned &dwCrc, MD5 &md5, void *hDestFile);
static void EncryptBuffer(unsigned char *pbSrc, unsigned dwSize, unsigned dwEncryptionKey, bool bCompressed, unsigned dwOrigSize);
static bool LinkFile(ARCHIVE *archive, const char *szCurrName, const char *szLinkName);
static bool AddFileStream(ARCHIVE *archive, void *hSrcFile, unsigned dwFlags, unsigned dwStart, unsigned dwEnd, bool bStereo, unsigned compressFlags, unsigned dwFileSize, unsigned dwEncryptionKey, _FILETIME qwTime, bool bAttribFile, const char *szRelativePath);
static bool AddFileMemory(ARCHIVE *archive, void *hSrcFile, unsigned dwFlags, unsigned dwStart, unsigned dwEnd, bool bStereo, unsigned compressFlags, unsigned dwFileSize, unsigned dwEncryptionKey, _FILETIME qwTime, bool bAttribFile, const char *szRelativePath);
static bool AddFile(ARCHIVE *archive, const char *szFullPath, const char *szRelativePath, unsigned dwFlags, bool wavfile, unsigned compressflags);
static bool AddFile(ARCHIVE *archive, const char *szRelativePath, unsigned dwFlags, unsigned char *pbInput, unsigned dwInputSize, bool signature);
static bool remove_file(ARCHIVE *archive, const char *pszName);
static bool sign_file(ARCHIVE *archive, const char *keyfile);
static bool MoveFile(ARCHIVE *archive, unsigned sourceoffset, unsigned destoffset, unsigned sizealloc, unsigned sizefile, unsigned key, unsigned flags);
static bool TryMoveFile(ARCHIVE *archive, const char *filename, bool *success, void *);
static _BLOCKENTRY *GetFirstBlock(ARCHIVE *archive);
static _BLOCKENTRY *GetNextBlock(ARCHIVE *archive, unsigned offset);
static void ValidateFlags(unsigned *flags);
static void CheckTables(ARCHIVE *archive);
static bool ReHash(ARCHIVE *archive, const char *filename, bool *success, void *param);
static bool ForEachFile(ARCHIVE *archive, bool (*filefcn)(ARCHIVE *, const char *, bool *, void *), void *param);











static unsigned RoundUpToNextPowerOf2 (unsigned number)
{

    unsigned newnumber = 1;
    for (int i = 0; (i < 31) && (newnumber < number); i++)
        newnumber <<= 1;
    if (newnumber < number)
        newnumber = 0xFFFFFFFF;
    return newnumber;
}







ARCHIVE::~ARCHIVE ()
{
    SMemFree(pBlockTbl, __FILE__, __LINE__, 0);
    SMemFree(pHashTbl, __FILE__, __LINE__, 0);
    pBlockTbl = NULL;
    pHashTbl  = NULL;

    filelist.Clear();
}


const ARCHIVE & ARCHIVE::operator= (const ARCHIVE &source)
{
    ioMPQ         = source.ioMPQ;
    dwFlags       = source.dwFlags;
    dwAttribFlags = source.dwAttribFlags;
    SStrCopySafe(szArchiveName, source.szArchiveName, sizeof(szArchiveName));

    dwHeaderOffset    = source.dwHeaderOffset;
    dwNextFileStart   = source.dwNextFileStart;
    dwBlockTblEntries = source.dwBlockTblEntries;
    dwBlockTblSize    = source.dwBlockTblSize;
    dwBlockOffset     = source.dwBlockOffset;
    pBlockTbl = (_BLOCKENTRY *)SMemAlloc(dwBlockTblSize, __FILE__, __LINE__, 0);
    memcpy(pBlockTbl, source.pBlockTbl, dwBlockTblSize);

    dwHashTblEntries = source.dwHashTblEntries;
    dwHashTblSize    = source.dwHashTblSize;
    dwHashOffset     = source.dwHashOffset;
    pHashTbl = (_HASHENTRY *)SMemAlloc(dwHashTblSize, __FILE__, __LINE__, 0);
    memcpy(pHashTbl, source.pHashTbl, dwHashTblSize);

    for (LISTFILEENTRY *entry = ((ARCHIVE &)source).filelist.Head(), *entrynext_node = NULL; LIST_IS_TERM(entry) ? 0 : (entrynext_node = ((ARCHIVE &)source).filelist.RawNext(entry), 1); entry = entrynext_node) {
        LISTFILEENTRY *newentry = filelist.NewNode(2);
        memcpy(newentry, entry, sizeof(LISTFILEENTRY));
    }
    filelistsuppress = source.filelistsuppress;

    dwArchiveSize = source.dwArchiveSize;
    sdwSigOffset  = source.sdwSigOffset;

    return *this;
}






static bool setup_mpq_file_hdr (HANDLE handle, unsigned flags, _ARCHIVEHEADER *pHdr, unsigned *offset, unsigned padding)
{
    BC_ASSERT(pHdr);
    BC_ASSERT(offset);
    *offset = 0;






    unsigned filelen = GetFileSize(handle, NULL);
    if ((flags & MPQAPI_ARCHIVE_OPEN_EXISTING) && !filelen)
        return false;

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
                    return false;
                }
                return true;
            }
            else
                *offset += 0x200;


        } while ((pHdr->signature != SIGNATURE) && ((filelen -= bytesread) != 0));


        if (flags & MPQAPI_ARCHIVE_OPEN_EXISTING) {
            SetLastError(MPQAPI_ERROR_INVALID_ARCHIVE);
            return false;
        }
    }



    if (padding) {
        DWORD bytes, count;
        BYTE buf[512] = {0};



        padding = (padding + 511) & ~511;


        count = padding / 512;
        while (count--) {

            if (!WriteFile(handle, buf, 512, &bytes, NULL) || (bytes != 512)) {
                SetLastError(MPQAPI_ERROR_FILE_IO);
                return false;
            }
        }
        *offset = padding;
    }

    memset(pHdr, 0, sizeof(_ARCHIVEHEADER));
    pHdr->signature    = SIGNATURE;
    pHdr->headersize   = sizeof(_ARCHIVEHEADER);
    pHdr->sectorsizeid = SECTORSIZEID;
    pHdr->version      = VERSION;
    return true;
}






static void BlockEntryFileToMem (_BLOCKENTRY *pBlockTbl, unsigned dwBlockTblEntries)
{
    _BLOCKENTRYFILE *pFile = (_BLOCKENTRYFILE *)pBlockTbl + dwBlockTblEntries - 1;
    _BLOCKENTRY     *pMem  = pBlockTbl + dwBlockTblEntries - 1;
    unsigned i;




    for (i = 1; i < dwBlockTblEntries; i++, pMem--, pFile--) {
        memmove(pMem, pFile, sizeof(_BLOCKENTRYFILE));
        pMem->time.dwHighDateTime = 0;
        pMem->time.dwLowDateTime  = 0;
        pMem->crc = 0;
        pMem->md5 = MD5(0, 0, 0, 0);
    }

    if (dwBlockTblEntries) {
        pMem->time.dwHighDateTime = 0;
        pMem->time.dwLowDateTime  = 0;
        pMem->crc = 0;
        pMem->md5 = MD5(0, 0, 0, 0);
    }
}



static void BlockEntryMemToFile (_BLOCKENTRY *pBlockTbl, unsigned dwBlockTblEntries)
{
    _BLOCKENTRYFILE *pFile = (_BLOCKENTRYFILE *)pBlockTbl + 1;
    _BLOCKENTRY     *pMem  = pBlockTbl + 1;
    unsigned i;




    for (i = 1; i < dwBlockTblEntries; i++, pFile++, pMem++)
        memmove(pFile, pMem, sizeof(_BLOCKENTRYFILE));
}







static bool ReadAdditionalAttributes (ARCHIVE *archive, _BLOCKENTRY *pBlockTbl, unsigned dwBlockTblEntries)
{
    unsigned char *pBuf, *p;
    unsigned len, expect, ver, attrib;
    bool ret = false;

    if (!read_file(archive,
                   sgszAttribName,
                   &pBuf, &len,
                   NULL, false))
        return ret;
    expect = 8;
    if (len >= expect) {
        p      = pBuf;
        ver    = *(unsigned *)p;
        attrib = *((unsigned *)p + 1);
        p += expect;
        if (attrib & MPQAPI_ATTRIB_CRC)
            expect += dwBlockTblEntries * sizeof(unsigned);
        if (attrib & MPQAPI_ATTRIB_FILETIME)
            expect += dwBlockTblEntries * sizeof(FILETIME);
        if (attrib & MPQAPI_ATTRIB_MD5)
            expect += dwBlockTblEntries * sizeof(MD5);

        if (len == expect) {
            unsigned i = 0;

            if (attrib & MPQAPI_ATTRIB_CRC)
                for (i = 0; i < dwBlockTblEntries; i++, p += sizeof(unsigned))
                    pBlockTbl[i].crc = *(unsigned *)p;
            if (attrib & MPQAPI_ATTRIB_FILETIME)
                for (i = 0; i < dwBlockTblEntries; i++, p += sizeof(FILETIME))
                    pBlockTbl[i].time = *(FILETIME *)p;
            if (attrib & MPQAPI_ATTRIB_MD5)
                for (i = 0; i < dwBlockTblEntries; i++, p += sizeof(MD5))
                    pBlockTbl[i].md5 = *(MD5 *)p;
            ret = true;
        }
    }
    SMemFree(pBuf, __FILE__, __LINE__, 0);
    return ret;
}





static bool WriteAdditionalAttributes (HARCHIVE handle, unsigned attrib, _BLOCKENTRY *pBlockTbl, unsigned dwBlockTblEntries)
{
    unsigned char *pBuf, *p;
    unsigned len;
    unsigned i;
    bool ret;
    FILETIME zero;
    LCID lcid;

    zero.dwHighDateTime = 0;
    zero.dwLowDateTime  = 0;

















    len = 8;
    if (attrib & MPQAPI_ATTRIB_CRC)
        len += dwBlockTblEntries * sizeof(unsigned);


    if (attrib & MPQAPI_ATTRIB_FILETIME)
        len += dwBlockTblEntries * sizeof(FILETIME);


    if (attrib & MPQAPI_ATTRIB_MD5)
        len += dwBlockTblEntries * sizeof(MD5);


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
        for (i = 0; i < dwBlockTblEntries; i++, p += sizeof(MD5))
            *(MD5 *)p = pBlockTbl ? pBlockTbl[i].md5 : MD5(0, 0, 0, 0);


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









static bool setup_archive (ARCHIVE *p, const char *filename, HANDLE handle, unsigned flags, unsigned attribFlags, unsigned minHashEntries, unsigned padding)
{
    _ARCHIVEHEADER Header;
    unsigned headeroffset;

    memset(&Header, 0, sizeof(Header));

    if (!setup_mpq_file_hdr(handle, flags, &Header, &headeroffset, padding))
        return false;

    SStrCopySafe(p->szArchiveName, filename, sizeof(p->szArchiveName));
    p->ioMPQ          = handle;
    p->dwFlags        = flags;
    p->dwAttribFlags  = attribFlags;
    p->dwHeaderOffset = headeroffset;






    p->dwBlockTblEntries = max(max(Header.hashcount, Header.blockcount), minHashEntries);

    p->dwBlockTblEntries += 100;
    p->dwBlockTblSize = p->dwBlockTblEntries * sizeof(_BLOCKENTRY);
    p->pBlockTbl = (_BLOCKENTRY *)SMemAlloc(p->dwBlockTblSize, __FILE__, __LINE__, 0);
    memset(p->pBlockTbl, 0, p->dwBlockTblSize);


    if (Header.blockcount) {
        SetFilePointer(p->ioMPQ, p->dwHeaderOffset + Header.blockoffset, NULL, FILE_BEGIN);



        DWORD bytes = Header.blockcount * sizeof(_BLOCKENTRYFILE);
        ReadFile(p->ioMPQ, p->pBlockTbl, bytes, &bytes, NULL);
        Decrypt((unsigned *)p->pBlockTbl, Header.blockcount * sizeof(_BLOCKENTRYFILE), Hash("(block table)", HASH_ENCRYPTKEY));




        BlockEntryFileToMem(p->pBlockTbl, p->dwBlockTblEntries);
    }

    p->dwHashTblEntries = Header.hashcount ? Header.hashcount : minHashEntries;
    p->dwHashTblSize = p->dwHashTblEntries * sizeof(_HASHENTRY);
    p->pHashTbl = (_HASHENTRY *)SMemAlloc(p->dwHashTblSize, __FILE__, __LINE__, 0);
    memset(p->pHashTbl, 0xFF, p->dwHashTblSize);


    if (Header.hashcount) {

        SetFilePointer(p->ioMPQ, p->dwHeaderOffset + Header.hashoffset, NULL, FILE_BEGIN);



        ReadFile(p->ioMPQ, p->pHashTbl, p->dwHashTblSize, (LPDWORD)&p->dwHashTblSize, NULL);
        Decrypt((unsigned *)p->pHashTbl, p->dwHashTblSize, Hash("(hash table)", HASH_ENCRYPTKEY));
    }




    p->dwNextFileStart = max(sizeof(_ARCHIVEHEADER), min(Header.hashoffset, Header.blockoffset));


    if (attribFlags)
        if (Header.blockcount)
            ReadAdditionalAttributes(p, p->pBlockTbl, Header.blockcount);

    if (p->dwFlags & (MPQAPI_ARCHIVE_OPEN_EXISTING | MPQAPI_ARCHIVE_OPEN_ALWAYS))
        read_list_file(p);
    if (!(p->dwFlags & MPQAPI_ARCHIVE_FLAG_80))
        p->filelistsuppress = true;





    return true;
}



static void CompactBlockTable (ARCHIVE *archive)
{
    _BLOCKENTRY *pBlk;

    pBlk = archive->pBlockTbl + archive->dwBlockTblEntries - 1;
    while (!pBlk->offset) {
        pBlk--;
        archive->dwBlockTblEntries--;
        archive->dwBlockTblSize -= sizeof(_BLOCKENTRY);
    }

    if (archive->dwBlockTblEntries <= 1) {


        if (archive->dwAttribFlags) {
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
        archive->dwBlockTblEntries--;
        archive->dwBlockTblSize -= sizeof(_BLOCKENTRY);


        _HASHENTRY *hash = archive->pHashTbl;
        for (unsigned hashentry = 0;
             hashentry < archive->dwHashTblEntries;
             hashentry++, hash++) {

            if ((hash->block == HASH_BLOCK_UNUSED) || (hash->block == HASH_BLOCK_FREED)) continue;
            if (hash->block > entry) hash->block--;
        }
    }



    if (archive->dwAttribFlags) {
        memset(archive->pBlockTbl + archive->dwBlockTblEntries, 0, sizeof(_BLOCKENTRY));
        archive->dwBlockTblEntries++;
        archive->dwBlockTblSize += sizeof(_BLOCKENTRY);
    }
}


static bool WriteBlockTable (ARCHIVE *archive)
{

    _BLOCKENTRY *pBlockTbl = (_BLOCKENTRY *)SMemAlloc(archive->dwBlockTblSize, __FILE__, __LINE__, 0);
    memcpy(pBlockTbl, archive->pBlockTbl, archive->dwBlockTblSize);
    BlockEntryMemToFile(pBlockTbl, archive->dwBlockTblEntries);

    DWORD bytes = archive->dwBlockTblEntries * sizeof(_BLOCKENTRYFILE);
    Encrypt((unsigned *)pBlockTbl, bytes, Hash("(block table)", HASH_ENCRYPTKEY));



    bool ret = WriteFile(archive->ioMPQ, pBlockTbl, bytes, &bytes, NULL);




    SMemFree(pBlockTbl, __FILE__, __LINE__, 0);
    return ret;
}


static bool WriteHashTable (ARCHIVE *archive)
{
    Encrypt((unsigned *)archive->pHashTbl, archive->dwHashTblSize, Hash("(hash table)", HASH_ENCRYPTKEY));





    return WriteFile(archive->ioMPQ,
                     archive->pHashTbl,
                     archive->dwHashTblSize,
                     (LPDWORD)&archive->dwHashTblSize,
                     NULL);
}


static bool VerifyArchive (HARCHIVE handle)
{
    for (ARCHIVE *node = archivelist.Head(), *nodenext_node = NULL; LIST_IS_TERM(node) ? 0 : (nodenext_node = archivelist.RawNext(node), 1); node = nodenext_node)
        if (node == ((_ARCHIVEHANDLE *)handle)->archive)
            return true;
    return false;
}


static bool WriteArchiveHeader (ARCHIVE *archive, unsigned dwNewHeaderOffset)
{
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






static const char *GetFileName (const char *szFullPath)
{
    const char *pszTemp;

    const char *pszName = szFullPath;
    while ((pszTemp = strchr(pszName, ':')) != NULL)
        pszName = pszTemp + 1;
    while ((pszTemp = strchr(pszName, '\\')) != NULL)
        pszName = pszTemp + 1;
    return pszName;
}


static void SetupHashEntry (_HASHENTRY *hashentry, const char *filename, LCID lcid)
{
    hashentry->hashcheck[0] = Hash(filename, HASH_CHECK0);
    hashentry->hashcheck[1] = Hash(filename, HASH_CHECK1);
    hashentry->lcid  = lcid;
    hashentry->block = 0;
}




static unsigned HashName (ARCHIVE *archive, const char *filename, LCID lcid)
{
    unsigned hashindex  = Hash(filename, HASH_INDEX);
    unsigned entry      = hashindex & (archive->dwHashTblEntries - 1);
    unsigned firstentry = entry;
    _HASHENTRY hashentry;

    SetupHashEntry(&hashentry, filename, lcid);
    while (archive->pHashTbl[entry].block != HASH_BLOCK_UNUSED) {



        if ((archive->pHashTbl[entry].hashcheck[0] == hashentry.hashcheck[0]) &&
            (archive->pHashTbl[entry].hashcheck[1] == hashentry.hashcheck[1]) && (archive->pHashTbl[entry].lcid == hashentry.lcid))
            return entry;


        entry = (entry + 1) & (archive->dwHashTblEntries - 1);



        if (entry == firstentry)
            return 0xFFFFFFFE;
    }
    return entry;
}


static unsigned HashCheckName (ARCHIVE *archive, const char *filename, LCID lcid)
{
    unsigned hashoffset = HashName(archive, filename, lcid);
    if ((hashoffset == HASH_ENTRY_UNUSED) || (hashoffset == 0xFFFFFFFE))
        return hashoffset;
    if ((archive->pHashTbl[hashoffset].block == HASH_BLOCK_UNUSED) ||
        (archive->pHashTbl[hashoffset].block == HASH_BLOCK_FREED))
        return HASH_ENTRY_UNUSED;

    return hashoffset;
}





static bool HashAddEntry (ARCHIVE *archive, const char *filename, unsigned blockindex, LCID lcid)
{
    unsigned hashoffset; _HASHENTRY newentry;
    hashoffset = HashName(archive, filename, lcid);
    if (hashoffset == 0xFFFFFFFE)
        return false;
    if ((archive->pHashTbl[hashoffset].block != HASH_BLOCK_UNUSED) &&
        (archive->pHashTbl[hashoffset].block != HASH_BLOCK_FREED))
        return false;



    SetupHashEntry(&newentry, filename, lcid);
    archive->pHashTbl[hashoffset].hashcheck[0] = newentry.hashcheck[0];
    archive->pHashTbl[hashoffset].hashcheck[1] = newentry.hashcheck[1];
    archive->pHashTbl[hashoffset].lcid  = lcid;
    archive->pHashTbl[hashoffset].block = blockindex;
    return true;
}






static _BLOCKENTRY *get_free_block (ARCHIVE *archive, unsigned *pdwBlockIndex)
{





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


static void add_free_block (ARCHIVE *archive, unsigned dwOffset, unsigned dwSize)
{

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

    BC_ASSERT(dwOffset + dwSize <= archive->dwNextFileStart);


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


static void add_free_block (ARCHIVE *archive, _BLOCKENTRY *block)
{
    unsigned offset = block->offset;
    unsigned size   = block->sizealloc;
    memset(block, 0, sizeof(_BLOCKENTRY));
    add_free_block(archive, offset, size);
}










































static unsigned AllocateFileBlock (ARCHIVE *archive, unsigned spaceneeded, unsigned filesize, unsigned fileflags)
{





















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
    } else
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


static bool WriteBlock (ARCHIVE *archive, const _BLOCKENTRY *block, unsigned char *filebuffer)
{
    DWORD bytes;
    SetFilePointer(archive->ioMPQ, block->offset + archive->dwHeaderOffset, NULL, FILE_BEGIN);
    if (!WriteFile(archive->ioMPQ, filebuffer, block->sizealloc, &bytes, NULL))
        return false;
    BC_ASSERT(bytes == block->sizealloc);
    if (bytes != block->sizealloc) return false;
    return true;
}


static bool ReadBlock (ARCHIVE *archive, const _BLOCKENTRY *block, unsigned char *readbuffer)
{
    DWORD bytes;
    SetFilePointer(archive->ioMPQ, block->offset + archive->dwHeaderOffset, NULL, FILE_BEGIN);
    if (!ReadFile(archive->ioMPQ, readbuffer, block->sizealloc, &bytes, NULL))
        return false;
    BC_ASSERT(bytes == block->sizealloc);
    if (bytes != block->sizealloc) return false;
    return true;
}






static void remove_file_from_list (ARCHIVE *archive, const char *pszFile)
{
    for (LISTFILEENTRY *entry = archive->filelist.Head(), *entrynext_node = NULL; LIST_IS_TERM(entry) ? 0 : (entrynext_node = archive->filelist.RawNext(entry), 1); entry = entrynext_node) {
        if (!_stricmp(entry->filename, pszFile)) {
            archive->filelist.DeleteNode(entry);
            break;
        }
    }
}


static void add_file_to_list (ARCHIVE *archive, const char *pszFile)
{
    if (archive->filelistsuppress)
        return;


    if (!_stricmp(pszFile, sgszListName))
        return;
    if (!_stricmp(pszFile, sgszAttribName))
        return;

    remove_file_from_list(archive, pszFile);

    LISTFILEENTRY *entry = archive->filelist.NewNode(2);
    SStrCopySafe(entry->filename, pszFile, sizeof(entry->filename));
}


static void remove_list_file (ARCHIVE *archive)
{
    archive->filelist.Clear();
    archive->filelistsuppress = true;
}


static void write_list_file (_HARCHIVE *handle, ARCHIVE *archive)
{
  static const char *terminator = "\r\n";


  if (archive->filelistsuppress || archive->filelist.IsEmpty()) {
    MPQDeleteFile(handle, sgszListName);
    return;
  }


  unsigned length = 0;
  unsigned terminatorlen = SStrLen(terminator);

  for (LISTFILEENTRY *entry = archive->filelist.Head(), *entrynext_node = nullptr; LIST_IS_TERM(entry) ? 0 : (entrynext_node = archive->filelist.RawNext(entry), 1); entry = entrynext_node)
    length += (unsigned)SStrLen(entry->filename) + terminatorlen;



  ++length;
  unsigned char *listfilebuffer = (unsigned char *)SMemAlloc(length, __FILE__, __LINE__, 0);
  char *curr = (char *)listfilebuffer;
  unsigned __int64 bytesleft = length;

  for (LISTFILEENTRY *entry = archive->filelist.Head(), *entrynext_node = nullptr; LIST_IS_TERM(entry) ? 0 : (entrynext_node = archive->filelist.RawNext(entry), 1); entry = entrynext_node) {
    curr = SStrCopyAdv(curr, entry->filename, bytesleft);
    curr = SStrCopyAdv(curr, terminator, bytesleft);
  }
  --bytesleft;

  BC_ASSERT(bytesleft == 0);
  --length;





  static const unsigned listflags = MPQ_ENCRYPTED | MPQ_ENCRYPTED_FIXLOC | MPQ_COMPRESSED_SCOMP | MPQAPI_FILE_FLAG_1;
  unsigned long lcid = sgLcid;
  sgLcid = 0;
  MPQCreateFileFromMemory(handle, sgszListName, listflags, listfilebuffer, length);
  sgLcid = lcid;
  SMemFree(listfilebuffer, __FILE__, __LINE__, 0);
}


static bool read_list_file (ARCHIVE *archive)
{
  const char *listbuffer;
  unsigned listsize;
  if (!read_file(archive, sgszListName, (unsigned char **)&listbuffer, &listsize, NULL, true))
    return false;


  unsigned index = 0;
  while (index < listsize && listbuffer[index]) {


    if (strchr("*", listbuffer[index]))
      break;


    char filename[MAX_PATH + 1];
    int filenamelength = strcspn(listbuffer + index, ";\r\n");
    SStrCopySafe(filename, listbuffer + index, min(sizeof(filename), filenamelength + 1));


    LISTFILEENTRY *entry = archive->filelist.NewNode(2);
    SStrCopySafe(entry->filename, filename, sizeof(entry->filename));


    index += filenamelength;
    if (index > listsize)
      break;
    index += (unsigned)strspn(listbuffer + index, ";\r\n");
  }

  SMemFree((void *)listbuffer, __FILE__, __LINE__, 0);
  return true;
}











static bool read_file (ARCHIVE *archive, const char *filename, unsigned char **outbuffer, unsigned *outsize, unsigned *flags, bool extrazerobyte)
{

  unsigned entry = HashCheckName(archive, filename, sgLcid);
  if (entry == HASH_ENTRY_UNUSED || entry == 0xFFFFFFFE) {
    SetLastError(MPQAPI_ERROR_FILE_NOT_FOUND);
    return false;
  }

  _HASHENTRY *hash = &archive->pHashTbl[entry];
  _BLOCKENTRY *block = &archive->pBlockTbl[hash->block];

  if (!(block->flags & MPQ_ALLOCATED)) {
    SetLastError(MPQAPI_ERROR_FILE_NOT_FOUND);
    return false;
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
    return false;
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
      else
      {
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
      unsigned long destsize = targetbytes;

      SCompDecompress(filebuffer + destloc, &destsize, buffer + srcloc, sourcebytes);



    }
    else {

      memcpy(filebuffer + destloc, buffer + srcloc, sourcebytes);
    }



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

  return true;
}










static unsigned ProcessBuffer (unsigned char *pSrcBuffer, unsigned char **ppDstBuffer, unsigned dwSrcSize, unsigned dwEncryptionKey, unsigned dwFlags, unsigned dwAttribFlags, unsigned &dwCrc, MD5 &md5)
{



  unsigned sectoroffsetsize = ((dwSrcSize + (SECTORSIZE - 1)) / SECTORSIZE + 1) * sizeof(unsigned);

  unsigned sector = 0;
  unsigned char *pSrcLoc = pSrcBuffer;
  unsigned dwSrcLeft = dwSrcSize;
  unsigned char *pDstBuffer = *ppDstBuffer =
      (unsigned char *)SMemAlloc(dwSrcSize + sectoroffsetsize, __FILE__, __LINE__, 0);
  unsigned dwDstSize = (dwFlags & MPQ_COMPRESSEDMASK) ? sectoroffsetsize : 0;
  unsigned char *pDstLoc = pDstBuffer + dwDstSize;
  MD5_CTX md5ctx;

  if (dwAttribFlags & MPQAPI_ATTRIB_CRC)
    CrcBuffer(NULL, 0, (unsigned long *)&dwCrc, 1);


  if (dwAttribFlags & MPQAPI_ATTRIB_MD5)
    MD5Init(&md5ctx);


  while (dwSrcLeft) {
    unsigned srcbytes = min(dwSrcLeft, SECTORSIZE);
    unsigned long dstbytes = srcbytes;

    if (dwAttribFlags & MPQAPI_ATTRIB_CRC)
      CrcBuffer(pSrcLoc, srcbytes, (unsigned long *)&dwCrc, 2);


    if (dwAttribFlags & MPQAPI_ATTRIB_MD5)
      MD5Update(&md5ctx, pSrcLoc, srcbytes);



    if (dwFlags & MPQ_COMPRESSEDMASK) {
      if (dwFlags & MPQ_COMPRESSED_PKWARE) {

        dstbytes = Compress(pDstLoc, pSrcLoc, srcbytes);
      } else {

        unsigned dwType = scomp_compression;










        SCompCompress(pDstLoc,
                      &dstbytes,
                      pSrcLoc,
                      srcbytes,
                      dwType,
                      SCOMP_HINT_NONE,
                      scomp_optimization);
      }


      ((unsigned *)pDstBuffer)[sector] = dwDstSize;
    } else
      memcpy(pDstLoc, pSrcLoc, srcbytes);

    dwSrcLeft -= srcbytes;
    dwDstSize += dstbytes;
    pSrcLoc += srcbytes;
    pDstLoc += dstbytes;
    ++sector;
  }

  if (dwFlags & MPQ_COMPRESSEDMASK)
    ((unsigned *)pDstBuffer)[sector] = dwDstSize;

  if (dwAttribFlags & MPQAPI_ATTRIB_CRC)
    CrcBuffer(NULL, 0, (unsigned long *)&dwCrc, 4);


  if (dwAttribFlags & MPQAPI_ATTRIB_MD5)
    MD5Final((unsigned char *)md5.val, &md5ctx);


  return dwDstSize;
}











static unsigned ProcessFile (void *hSrcFile, unsigned char **ppDstBuffer, unsigned flags, unsigned dwAttribFlags, unsigned dwStart, unsigned dwEnd, bool bStereo, unsigned compressflags, unsigned &dwCrc, MD5 &md5)
{


  unsigned dwOrigSize = GetFileSize(hSrcFile, NULL);
  unsigned sectoroffsetsize = ((dwOrigSize + (SECTORSIZE - 1)) / SECTORSIZE + 1) * sizeof(unsigned);

  unsigned sector = 0;
  unsigned dwSrcSize = dwOrigSize;
  unsigned char pBuffer[SECTORSIZE];
  unsigned dwDstSize = (flags & MPQ_COMPRESSEDMASK) ? sectoroffsetsize : 0;

  *ppDstBuffer = (unsigned char *)SMemAlloc(dwOrigSize + sectoroffsetsize, __FILE__, __LINE__, 0);
  SetFilePointer(hSrcFile, 0, NULL, FILE_BEGIN);

  MD5_CTX md5ctx;

  if (dwAttribFlags & MPQAPI_ATTRIB_CRC)
    CrcBuffer(NULL, 0, (unsigned long *)&dwCrc, 1);


  if (dwAttribFlags & MPQAPI_ATTRIB_MD5)
    MD5Init(&md5ctx);


  unsigned char *pDstLoc = *ppDstBuffer + dwDstSize;
  while (dwSrcSize) {
    unsigned srcbytes = min(dwSrcSize, SECTORSIZE);
    unsigned long dstbytes = srcbytes;


    unsigned long bytesread;
    ReadFile(hSrcFile, pBuffer, srcbytes, &bytesread, NULL);
    BC_ASSERT(bytesread == srcbytes);

    if (dwAttribFlags & MPQAPI_ATTRIB_CRC)
      CrcBuffer(pBuffer, srcbytes, (unsigned long *)&dwCrc, 2);


    if (dwAttribFlags & MPQAPI_ATTRIB_MD5)
      MD5Update(&md5ctx, pBuffer, srcbytes);



    if (flags & MPQ_COMPRESSEDMASK) {
      if (flags & MPQ_COMPRESSED_PKWARE)
        dstbytes = Compress(pDstLoc, pBuffer, srcbytes);
      else {

        unsigned dwType = scomp_compression;
        if ((dwOrigSize - dwSrcSize) >= dwStart &&
            (dwOrigSize - dwSrcSize + srcbytes - 1) <= dwEnd)

          dwType = (bStereo ? 0x80 : 0x40) | 0x01;




        SCompCompress(pDstLoc,
                      &dstbytes,
                      pBuffer,
                      srcbytes,
                      dwType,
                      SCOMP_HINT_NONE,
                      compressflags);
      }


      ((unsigned *)*ppDstBuffer)[sector] = dwDstSize;
    } else
      memcpy(pDstLoc, pBuffer, srcbytes);

    dwSrcSize -= srcbytes;
    dwDstSize += dstbytes;
    pDstLoc += dstbytes;
    ++sector;
  }

  if (flags & MPQ_COMPRESSEDMASK)
    ((unsigned *)*ppDstBuffer)[sector] = dwDstSize;

  if (dwAttribFlags & MPQAPI_ATTRIB_CRC)
    CrcBuffer(NULL, 0, (unsigned long *)&dwCrc, 4);


  if (dwAttribFlags & MPQAPI_ATTRIB_MD5)
    MD5Final((unsigned char *)md5.val, &md5ctx);


  return dwDstSize;
}











static unsigned ProcessFileStream (void *hSrcFile, unsigned flags, unsigned dwAttribFlags, unsigned dwStart, unsigned dwEnd, bool bStereo, unsigned compressflags, unsigned &dwCrc, MD5 &md5, void *hDestFile)
{


  unsigned dwOrigSize = GetFileSize(hSrcFile, NULL);
  unsigned sectoroffsetsize = ((dwOrigSize + (SECTORSIZE - 1)) / SECTORSIZE + 1) * sizeof(unsigned);

  unsigned sector = 0;
  unsigned dwSrcSize = dwOrigSize;
  unsigned char pBuffer[SECTORSIZE];
  unsigned dwDstSize = (flags & MPQ_COMPRESSEDMASK) ? sectoroffsetsize : 0;

  SetFilePointer(hSrcFile, 0, NULL, FILE_BEGIN);

  MD5_CTX md5ctx;

  if (dwAttribFlags & MPQAPI_ATTRIB_CRC)
    CrcBuffer(NULL, 0, (unsigned long *)&dwCrc, 1);


  if (dwAttribFlags & MPQAPI_ATTRIB_MD5)
    MD5Init(&md5ctx);



  unsigned dwSectorOffset = SetFilePointer(hDestFile, 0, NULL, FILE_CURRENT);


  unsigned sectorTableSize = dwDstSize;
  unsigned *sectorTable = (unsigned *)SMemAlloc(sectorTableSize, __FILE__, __LINE__, SMEM_FLAG_ZEROMEMORY);
  unsigned long written;
  WriteFile(hDestFile, sectorTable, dwDstSize, &written, NULL);

  BC_ASSERT(written == dwDstSize);


  unsigned dwDataOffset = SetFilePointer(hDestFile, 0, NULL, FILE_CURRENT);

  unsigned char data[SECTORSIZE];

  while (dwSrcSize) {
    unsigned srcbytes = min(dwSrcSize, SECTORSIZE);
    unsigned long dstbytes = srcbytes;


    unsigned long bytesread;
    ReadFile(hSrcFile, pBuffer, srcbytes, &bytesread, NULL);
    BC_ASSERT(bytesread == srcbytes);

    if (dwAttribFlags & MPQAPI_ATTRIB_CRC)
      CrcBuffer(pBuffer, srcbytes, (unsigned long *)&dwCrc, 2);


    if (dwAttribFlags & MPQAPI_ATTRIB_MD5)
      MD5Update(&md5ctx, pBuffer, srcbytes);



    if (flags & MPQ_COMPRESSEDMASK) {
      if (flags & MPQ_COMPRESSED_PKWARE) {

        dstbytes = Compress(data, pBuffer, srcbytes);
      } else {

        unsigned dwType = scomp_compression;
        if ((dwOrigSize - dwSrcSize) >= dwStart &&
            (dwOrigSize - dwSrcSize + srcbytes - 1) <= dwEnd)

          dwType = (bStereo ? 0x80 : 0x40) | 0x01;




        SCompCompress(data,
                      &dstbytes,
                      pBuffer,
                      srcbytes,
                      dwType,
                      SCOMP_HINT_NONE,
                      compressflags);
      }


      WriteFile(hDestFile, data, dstbytes, &written, NULL);
      BC_ASSERT(written == dstbytes);
      if (written != dstbytes)
        return 0;

      dwDataOffset += written;



      sectorTable[sector] = dwDstSize;
    } else {
      WriteFile(hDestFile, pBuffer, srcbytes, &written, NULL);
      BC_ASSERT(written == srcbytes);
      if (written != srcbytes)
        return 0;
    }

    dwSrcSize -= srcbytes;
    dwDstSize += dstbytes;
    ++sector;
  }

  if (flags & MPQ_COMPRESSEDMASK)
    sectorTable[sector] = dwDstSize;


  if (dwAttribFlags & MPQAPI_ATTRIB_CRC)
    CrcBuffer(NULL, 0, (unsigned long *)&dwCrc, 4);


  if (dwAttribFlags & MPQAPI_ATTRIB_MD5)
    MD5Final((unsigned char *)md5.val, &md5ctx);


  SetFilePointer(hDestFile, dwSectorOffset, NULL, FILE_BEGIN);
  WriteFile(hDestFile, sectorTable, sectorTableSize, &written, NULL);

  BC_ASSERT(sectorTableSize == written);
  if (sectorTableSize != written)
    return 0;


  SetFilePointer(hDestFile, 0, NULL, FILE_END);

  SMemFree(sectorTable, __FILE__, __LINE__, 0);

  return dwDstSize;
}





static void EncryptBuffer (unsigned char *pbSrc, unsigned dwSize, unsigned dwEncryptionKey, bool bCompressed, unsigned dwOrigSize)
{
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





static bool LinkFile (ARCHIVE *archive, const char *szCurrName, const char *szLinkName)
{


  unsigned hashentry = HashCheckName(archive, szLinkName, sgLcid);
  if (hashentry != HASH_ENTRY_UNUSED) {
    if (hashentry == 0xFFFFFFFE)
      SetLastError(MPQAPI_ERROR_HASH_TABLE_FULL);
    else
      SetLastError(MPQAPI_ERROR_HASH_COLLISION);
    return false;
  }


  const char *szName = GetFileName(szLinkName);
  unsigned dwEncryptionKey = Hash(szName, HASH_ENCRYPTKEY);



  hashentry = HashCheckName(archive, szCurrName, sgLcid);
  if (hashentry == HASH_ENTRY_UNUSED || hashentry == 0xFFFFFFFE) {
    SetLastError(MPQAPI_ERROR_FILE_NOT_FOUND);
    return false;
  }

  _HASHENTRY *pHash = &archive->pHashTbl[hashentry];
  unsigned blockindex = pHash->block;
  if (blockindex == HASH_BLOCK_UNUSED || blockindex == HASH_BLOCK_FREED) {
    SetLastError(MPQAPI_ERROR_BLOCK_TABLE_FULL);
    return false;
  }


  if (!HashAddEntry(archive, szLinkName, blockindex, sgLcid)) {
    SetLastError(MPQAPI_ERROR_HASH_TABLE_FULL);
    return false;
  }


  add_file_to_list(archive, szLinkName);
  return true;
}












static bool AddFileStream (ARCHIVE *archive, void *hSrcFile, unsigned dwFlags, unsigned dwStart, unsigned dwEnd, bool bStereo, unsigned compressFlags, unsigned dwFileSize, unsigned dwEncryptionKey, _FILETIME qwTime, bool bAttribFile, const char *szRelativePath)
{
  unsigned dwCrc = 0;
  MD5 md5(0, 0, 0, 0);


  unsigned blockindex = AllocateFileBlock(archive, 0, dwFileSize, dwFlags);
  if (blockindex == 0xFFFFFFFF)
    return false;


  SetFilePointer(archive->ioMPQ, archive->pBlockTbl[blockindex].offset + archive->dwHeaderOffset, NULL, FILE_BEGIN);

  unsigned dwCompSize = ProcessFileStream(hSrcFile,
                                          dwFlags,
                                          bAttribFile ? 0 : archive->dwAttribFlags,
                                          dwStart,
                                          dwEnd,
                                          bStereo,
                                          compressFlags,
                                          dwCrc,
                                          md5,
                                          archive->ioMPQ);

  bool closeresult = CloseHandle(hSrcFile);
  BC_ASSERT(closeresult);



















  archive->pBlockTbl[blockindex].time = qwTime;
  archive->pBlockTbl[blockindex].crc = bAttribFile ? 0 : dwCrc;
  archive->pBlockTbl[blockindex].md5 = bAttribFile ? MD5(0, 0, 0, 0) : md5;


  archive->pBlockTbl[blockindex].sizealloc = dwCompSize;
  archive->dwNextFileStart += dwCompSize;


  if (!HashAddEntry(archive, szRelativePath, blockindex, sgLcid)) {
    SetLastError(MPQAPI_ERROR_HASH_TABLE_FULL);
    return false;
  }


  add_file_to_list(archive, szRelativePath);

  return true;
}












static bool AddFileMemory (ARCHIVE *archive, void *hSrcFile, unsigned dwFlags, unsigned dwStart, unsigned dwEnd, bool bStereo, unsigned compressFlags, unsigned dwFileSize, unsigned dwEncryptionKey, _FILETIME qwTime, bool bAttribFile, const char *szRelativePath)
{
  unsigned dwCrc = 0;
  MD5 md5(0, 0, 0, 0);

  unsigned char *pbFileBuffer;
  unsigned dwCompSize = ProcessFile(hSrcFile,
                                    &pbFileBuffer,
                                    dwFlags,
                                    bAttribFile ? 0 : archive->dwAttribFlags,
                                    dwStart,
                                    dwEnd,
                                    bStereo,
                                    compressFlags,
                                    dwCrc,
                                    md5);
  bool closeresult = CloseHandle(hSrcFile);
  BC_ASSERT(closeresult);


  unsigned blockindex = AllocateFileBlock(archive, dwCompSize, dwFileSize, dwFlags);
  if (blockindex == 0xFFFFFFFF) {
    SMemFree(pbFileBuffer, __FILE__, __LINE__, 0);
    return false;
  }

  if (dwFlags & MPQ_ENCRYPTED) {

    if (dwFlags & MPQ_ENCRYPTED_FIXLOC)
      dwEncryptionKey = (dwEncryptionKey + archive->pBlockTbl[blockindex].offset) ^ dwFileSize;

    EncryptBuffer(pbFileBuffer,
                  dwCompSize,
                  dwEncryptionKey,
                  (dwFlags & MPQ_COMPRESSEDMASK) != 0,
                  dwFileSize);
  }


  archive->pBlockTbl[blockindex].time = qwTime;
  archive->pBlockTbl[blockindex].crc = bAttribFile ? 0 : dwCrc;
  archive->pBlockTbl[blockindex].md5 = bAttribFile ? MD5(0, 0, 0, 0) : md5;

  if (!WriteBlock(archive, &archive->pBlockTbl[blockindex], pbFileBuffer)) {
    SetLastError(MPQAPI_ERROR_FILE_IO);
    SMemFree(pbFileBuffer, __FILE__, __LINE__, 0);
    return false;
  }
  SMemFree(pbFileBuffer, __FILE__, __LINE__, 0);


  if (!HashAddEntry(archive, szRelativePath, blockindex, sgLcid)) {
    SetLastError(MPQAPI_ERROR_HASH_TABLE_FULL);
    return false;
  }


  add_file_to_list(archive, szRelativePath);

  return true;
}








static bool AddFile (ARCHIVE *archive, const char *szFullPath, const char *szRelativePath, unsigned dwFlags, bool wavfile, unsigned compressflags)
{

  bool bAttribFile = !_stricmp(szRelativePath, sgszAttribName);


  {
    unsigned hashentry = HashCheckName(archive, szRelativePath, sgLcid);
    if (hashentry != HASH_ENTRY_UNUSED) {
      if (hashentry == 0xFFFFFFFE)
        SetLastError(MPQAPI_ERROR_HASH_TABLE_FULL);
      else
        SetLastError(MPQAPI_ERROR_HASH_COLLISION);
      return false;
    }
  }


  const char *szName = GetFileName(szRelativePath);
  unsigned dwEncryptionKey = Hash(szName, HASH_ENCRYPTKEY);

  wchar_t szFullPathWideString[MAX_PATH];
  MultiByteToWideChar(CP_UTF8, 0, szFullPath, -1, szFullPathWideString, MAX_PATH);

  void *hSrcFile = CreateFileW(szFullPathWideString,
                               GENERIC_READ,
                               FILE_SHARE_READ,
                               NULL,
                               OPEN_EXISTING,
                               FILE_FLAG_SEQUENTIAL_SCAN,
                               NULL);
  if (hSrcFile == INVALID_HANDLE_VALUE) return false;



  unsigned dwFileSize = GetFileSize(hSrcFile, NULL);


  if (dwFileSize < 4)
    dwFlags &= ~MPQ_COMPRESSEDMASK;

  unsigned dwStart = 0xFFFFFFFF, dwEnd = 0;
  bool bStereo = false;
  if (wavfile && (dwFlags & MPQ_COMPRESSED_SCOMP))
    CheckWav(szFullPath, hSrcFile, &dwStart, &dwEnd, &bStereo);


  _FILETIME qwTime;
  if (!GetFileTime(hSrcFile, NULL, NULL, &qwTime)) {
    qwTime.dwHighDateTime = 0;
    qwTime.dwLowDateTime = 0;
  }

  if (dwFlags & MPQAPI_FILE_FLAG_2)
    return AddFileStream(archive,
                         hSrcFile,
                         dwFlags,
                         dwStart,
                         dwEnd,
                         bStereo,
                         compressflags,
                         dwFileSize,
                         dwEncryptionKey,
                         qwTime,
                         bAttribFile,
                         szRelativePath);
  else
    return AddFileMemory(archive,
                         hSrcFile,
                         dwFlags,
                         dwStart,
                         dwEnd,
                         bStereo,
                         compressflags,
                         dwFileSize,
                         dwEncryptionKey,
                         qwTime,
                         bAttribFile,
                         szRelativePath);

}








static bool AddFile(ARCHIVE *archive, const char *szRelativePath, unsigned dwFlags, unsigned char *pbInput, unsigned dwInputSize, bool signature)
{

    bool bAttribFile = !_stricmp(szRelativePath, sgszAttribName);




    {
        unsigned hashentry = HashCheckName(archive, szRelativePath, sgLcid);
        if (hashentry != HASH_ENTRY_UNUSED) {
            if (hashentry == 0xFFFFFFFE) {
                SetLastError(MPQAPI_ERROR_HASH_TABLE_FULL);
                return false;
            }
            if (!(dwFlags & MPQAPI_FILE_FLAG_1)) {
                SetLastError(MPQAPI_ERROR_HASH_COLLISION);
                return false;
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
    MD5 md5(0, 0, 0, 0);
    dwOutputSize = ProcessBuffer(pbInput,
                                 &pDstBuffer,
                                 dwInputSize,
                                 dwEncryptionKey,
                                 dwFlags,
                                 bAttribFile ? 0 : archive->dwAttribFlags,
                                 dwCrc,
                                 md5);

    unsigned blockindex = AllocateFileBlock(archive, dwOutputSize, dwInputSize, dwFlags);
    if (blockindex == 0xFFFFFFFF) {
        SetLastError(MPQAPI_ERROR_BLOCK_TABLE_FULL);
        SMemFree(pDstBuffer, __FILE__, __LINE__, 0);
        return false;
    }


    if (dwFlags & MPQ_ENCRYPTED_FIXLOC)
        dwEncryptionKey = (dwEncryptionKey + archive->pBlockTbl[blockindex].offset) ^ dwInputSize;

    if (dwFlags & MPQ_ENCRYPTED)
        EncryptBuffer(pDstBuffer, dwOutputSize, dwEncryptionKey, dwFlags & MPQ_COMPRESSEDMASK, dwInputSize);





    archive->pBlockTbl[blockindex].time.dwHighDateTime = 0;
    archive->pBlockTbl[blockindex].time.dwLowDateTime = 0;
    archive->pBlockTbl[blockindex].crc = bAttribFile ? 0 : dwCrc;
    archive->pBlockTbl[blockindex].md5 = bAttribFile ? MD5(0, 0, 0, 0) : md5;

    if (!WriteBlock(archive, &archive->pBlockTbl[blockindex], pDstBuffer)) {
        SetLastError(MPQAPI_ERROR_FILE_IO);
        SMemFree(pDstBuffer, __FILE__, __LINE__, 0);
        return false;
    }
    SMemFree(pDstBuffer, __FILE__, __LINE__, 0);

    if (signature)
        archive->sdwSigOffset = archive->pBlockTbl[blockindex].offset;


    if (!HashAddEntry(archive, szRelativePath, blockindex, sgLcid))
        return false;


    add_file_to_list(archive, szRelativePath);
    return true;
}


static bool remove_file(ARCHIVE *archive, const char *pszName)
{
    unsigned entry = HashCheckName(archive, pszName, sgLcid);
    if (entry == HASH_ENTRY_UNUSED || entry == 0xFFFFFFFE) {
        SetLastError(MPQAPI_ERROR_FILE_NOT_FOUND);
        return false;
    }

    _HASHENTRY *pHash = &archive->pHashTbl[entry];
    _BLOCKENTRY *pBlk = &archive->pBlockTbl[pHash->block];
    if (!(pBlk->flags & MPQ_ALLOCATED)) {
        SetLastError(MPQAPI_ERROR_FILE_NOT_FOUND);
        return false;
    }
    pHash->block = HASH_BLOCK_FREED;
    add_free_block(archive, pBlk);

    // A deleted entry followed by a free one can itself be freed, and so can the deleted run before it.
    unsigned nextentry = (entry + 1) & (archive->dwHashTblEntries - 1);
    if (archive->pHashTbl[nextentry].block != HASH_BLOCK_UNUSED)
        return true;


    do {
        archive->pHashTbl[entry].block = HASH_BLOCK_UNUSED;
        entry = (entry > 0) ? entry - 1 : archive->dwHashTblEntries - 1;
    } while (archive->pHashTbl[entry].block == HASH_BLOCK_FREED);

    return true;
}






static bool sign_file(ARCHIVE *archive, const char *keyfile)
{
    BC_ASSERT(archive->sdwSigOffset);
    unsigned dwSigLen = SIGNATURELENGTH;
    if (!SignFile(archive->ioMPQ,
                  archive->dwHeaderOffset,
                  archive->sdwSigOffset,
                  &dwSigLen,
                  0,
                  keyfile))
        return false;
    return true;
}













static bool MoveFile(ARCHIVE *archive, unsigned sourceoffset, unsigned destoffset, unsigned sizealloc, unsigned sizefile, unsigned key, unsigned flags)
{
    if (flags & MPQ_COMPRESSEDMASK) {
        BYTE buffer[SECTORSIZE];

        unsigned sectors = (sizefile + (SECTORSIZE - 1)) / SECTORSIZE;
        unsigned sectoroffsetsize = (sectors + 1) * sizeof(unsigned);
        unsigned *sectoroffsettable = (unsigned *)SMemAlloc(sectoroffsetsize, __FILE__, __LINE__, 0);
        DWORD bytesread;


        SetFilePointer(archive->ioMPQ, sourceoffset + archive->dwHeaderOffset, NULL, FILE_BEGIN);
        ReadFile(archive->ioMPQ, sectoroffsettable, sectoroffsetsize, &bytesread, NULL);
        if (bytesread != sectoroffsetsize) {
            SetLastError(MPQAPI_ERROR_FILE_IO);
            SMemFree(sectoroffsettable, __FILE__, __LINE__, 0);
            return false;
        }

        unsigned srckey, dstkey;
        if (!(flags & 0xF0000)) {
            srckey = dstkey = 0;
        }
        else if (flags & MPQ_ENCRYPTED_FIXLOC) {
            srckey = (key + sourceoffset) ^ sizefile;
            dstkey = (key + destoffset) ^ sizefile;
        }
        else {
            srckey = key;
            dstkey = key;
        }


        {
            unsigned revertkey = srckey;
            if (srckey != dstkey) {
                Decrypt(sectoroffsettable, sectoroffsetsize, srckey + -1);
                Encrypt(sectoroffsettable, sectoroffsetsize, dstkey + -1);
                revertkey = dstkey;
            }
            SetFilePointer(archive->ioMPQ, destoffset + archive->dwHeaderOffset, NULL, FILE_BEGIN);



            WriteFile(archive->ioMPQ,
                      sectoroffsettable,
                      sectoroffsetsize,
                      &bytesread,
                      NULL);
            if (sectoroffsetsize != bytesread) {
                SetLastError(MPQAPI_ERROR_FILE_IO);
                SMemFree(sectoroffsettable, __FILE__, __LINE__, 0);
                return false;
            }

            // The table is used below to walk the sectors, so it has to be plain again.
            if (revertkey)
                Decrypt(sectoroffsettable, sectoroffsetsize, revertkey + -1);
        }



        int sector = 0;
        int location = 0;
        while (sectors) {
            unsigned bytes = *(sectoroffsettable + sector + 1) - sectoroffsettable[sector];


            SetFilePointer(archive->ioMPQ,
                           sourceoffset + sectoroffsetsize + location + archive->dwHeaderOffset,
                           NULL,
                           FILE_BEGIN);
            ReadFile(archive->ioMPQ, buffer, bytes, &bytesread, NULL);
            if (bytesread != bytes) {
                SetLastError(MPQAPI_ERROR_FILE_IO);
                SMemFree(sectoroffsettable, __FILE__, __LINE__, 0);
                return false;
            }

            if (srckey != dstkey) {
                Decrypt((unsigned *)buffer, bytes & ~3, srckey + sector);
                Encrypt((unsigned *)buffer, bytes & ~3, dstkey + sector);
            }

            SetFilePointer(archive->ioMPQ,
                           destoffset + sectoroffsetsize + location + archive->dwHeaderOffset,
                           NULL,
                           FILE_BEGIN);
            WriteFile(archive->ioMPQ, buffer, bytes, &bytesread, NULL);
            if (bytesread != bytes) {
                SetLastError(MPQAPI_ERROR_FILE_IO);
                SMemFree(sectoroffsettable, __FILE__, __LINE__, 0);
                return false;
            }

            location += bytes;
            sector++;
            sectors--;
        }
        SMemFree(sectoroffsettable, __FILE__, __LINE__, 0);
        return true;
    }

    BYTE buffer[SECTORSIZE];
    DWORD bytesread;

    unsigned location = 0;
    unsigned sector = 0;
    while (sizealloc) {

        unsigned srckey = 0, dstkey = 0;
        if (flags & MPQ_ENCRYPTED_FIXLOC) {
            srckey = (key + sourceoffset) ^ sizefile;
            dstkey = (key + destoffset) ^ sizefile;
        }

        unsigned bytes = min(sizealloc, sizeof(buffer));

        SetFilePointer(archive->ioMPQ,
                       sourceoffset + location + archive->dwHeaderOffset,
                       NULL,
                       FILE_BEGIN);
        ReadFile(archive->ioMPQ, buffer, bytes, &bytesread, NULL);
        if (bytesread != bytes) {
            SetLastError(MPQAPI_ERROR_FILE_IO);
            return false;
        }

        if (srckey != dstkey) {
            Decrypt((unsigned *)buffer, bytes & ~3, srckey + sector);
            Encrypt((unsigned *)buffer, bytes & ~3, dstkey + sector);
        }

        SetFilePointer(archive->ioMPQ,
                       destoffset + location + archive->dwHeaderOffset,
                       NULL,
                       FILE_BEGIN);
        WriteFile(archive->ioMPQ, buffer, bytes, &bytesread, NULL);
        if (bytesread != bytes) {
            SetLastError(MPQAPI_ERROR_FILE_IO);
            return false;
        }

        sector++;
        location += bytes;
        sizealloc -= bytes;
    }
    return true;
}


static bool TryMoveFile(ARCHIVE *archive, const char *filename, bool *success, void *)
{
    unsigned hashoffset = HashCheckName(archive, filename, sgLcid);
    if (hashoffset == 0xFFFFFFFE) {
        SetLastError(MPQAPI_ERROR_HASH_TABLE_FULL);
        if (success) *success = false;
        return false;
    }


    if (hashoffset == HASH_ENTRY_UNUSED) {
        for (int index = 0; index < sizeof(sgLcidTbl) / sizeof(sgLcidTbl[0]); index++) {
            hashoffset = HashCheckName(archive, filename, sgLcidTbl[index]);
            if (hashoffset != HASH_ENTRY_UNUSED)
                break;
        }


        if (hashoffset == HASH_ENTRY_UNUSED) {
            SetLastError(MPQAPI_ERROR_FILE_NOT_FOUND);
            if (success) *success = false;
            return false;
        }
    }

    _HASHENTRY *hashentry = &archive->pHashTbl[hashoffset];
    unsigned long lcid = hashentry->lcid;
    _BLOCKENTRY *block = &archive->pBlockTbl[hashentry->block];
    if (!(block->flags & MPQ_ALLOCATED)) {
        SetLastError(MPQAPI_ERROR_FILE_NOT_FOUND);
        if (success) *success = false;
        return false;
    }

    // Find the lowest empty block at or below this file that it fits into or overlaps.
    unsigned offset = 0xFFFFFFFF;
    _BLOCKENTRY *checkblock = archive->pBlockTbl;
    for (unsigned i = archive->dwBlockTblEntries; i--; checkblock++) {
        if (checkblock->offset > block->offset) continue;


        if (!checkblock->offset) continue;
        if (checkblock->flags) continue;
        if (checkblock->sizefile) continue;
        if ((checkblock->offset + checkblock->sizealloc < block->offset) && (checkblock->sizealloc < block->sizealloc))
            continue;


        offset = checkblock->offset;


        checkblock->offset += min(block->sizealloc, checkblock->sizealloc);
        checkblock->sizealloc -= min(block->sizealloc, checkblock->sizealloc);


        if (!checkblock->sizealloc)
            memset(checkblock, 0, sizeof(_BLOCKENTRY));

        break;
    }


    if (offset == 0xFFFFFFFF)
        return true;

    unsigned key = 0;
    if (block->flags & 0xF0000)
        key = Hash(GetFileName(filename), HASH_ENCRYPTKEY);

    unsigned sourceoffset = block->offset;
    unsigned sizealloc = block->sizealloc;
    unsigned sizefile = block->sizefile;
    unsigned flags = block->flags;
    unsigned overlap = (offset + sizealloc > sourceoffset) ? offset + sizealloc - sourceoffset : 0;


    hashentry->block = HASH_BLOCK_FREED;
    memset(block, 0, sizeof(_BLOCKENTRY));
    add_free_block(archive, sourceoffset + overlap, sizealloc - overlap);


    if (!MoveFile(archive, sourceoffset, offset, sizealloc,
                  sizefile, key, flags)) {
        if (success) *success = false;
        return false;
    }


    unsigned blockoffset;
    _BLOCKENTRY *pBlk = get_free_block(archive, &blockoffset);
    if (!pBlk) {
        SetLastError(MPQAPI_ERROR_BLOCK_TABLE_FULL);
        if (success) *success = false;
        return false;
    }
    pBlk->offset = offset;
    pBlk->sizealloc = sizealloc;
    pBlk->sizefile = sizefile;
    pBlk->flags = flags | MPQ_ALLOCATED;


    if (!HashAddEntry(archive, filename, blockoffset, lcid))
        if (success) *success = false;

    return true;
}


static _BLOCKENTRY *GetFirstBlock(ARCHIVE *archive)
{
    _BLOCKENTRY *foundblock = NULL;
    _BLOCKENTRY *block = archive->pBlockTbl;
    unsigned lowest = 0xFFFFFFFF;
    for (unsigned index = 0; index < archive->dwBlockTblEntries; index++, block++) {
        if (!block->offset) continue;
        if (!block->sizealloc) continue;
        if (block->offset < lowest) {
            lowest = block->offset;
            foundblock = block;
        }
    }
    return foundblock;
}


static _BLOCKENTRY *GetNextBlock(ARCHIVE *archive, unsigned offset)
{
    _BLOCKENTRY *foundblock = NULL;
    _BLOCKENTRY *block = archive->pBlockTbl;
    unsigned delta = 0xFFFFFFFF;
    for (unsigned index = 0; index < archive->dwBlockTblEntries; index++, block++) {
        if (!block->offset) continue;
        if (!block->sizealloc) continue;
        if ((block->offset > offset) && (block->offset - offset < delta)) {
            delta = block->offset - offset;
            foundblock = block;
        }
    }
    return foundblock;
}







static void ValidateFlags(unsigned *flags)
{
    static const unsigned validflags = MPQ_COMPRESSED_PKWARE
                              | MPQ_COMPRESSED_SCOMP
                              | MPQ_ENCRYPTED
                              | MPQ_ENCRYPTED_FIXLOC
                              | MPQ_ALLOCATED;




    *flags &= validflags;
}


static void CheckTables(ARCHIVE *archive)
{
    _BLOCKENTRY *block, *next;
    unsigned blockindex;
    block = GetFirstBlock(archive);
    if (block && block->offset > sizeof(_ARCHIVEHEADER))
        add_free_block(archive, sizeof(_ARCHIVEHEADER), block->offset - sizeof(_ARCHIVEHEADER));

    // Every gap between used blocks, and the gap after the last one, becomes a free block.


    for (; block; block = next) {
        next = GetNextBlock(archive, block->offset);
        if (!next) {
            if (archive->dwNextFileStart > block->offset + block->sizealloc)
                add_free_block(archive, block->offset + block->sizealloc, archive->dwNextFileStart - (block->offset + block->sizealloc));


            break;
        }
        if (next->offset - block->offset > block->sizealloc)
            add_free_block(archive, block->offset + block->sizealloc, next->offset - (block->offset + block->sizealloc));


    }


    // A block that is marked used but that no hash entry points to is released.


    block = archive->pBlockTbl;

    for (blockindex = 0; blockindex < archive->dwBlockTblEntries; blockindex++, block++) {
        if (!block->offset) continue;
        if (!(block->flags & MPQ_ALLOCATED)) continue;

        ValidateFlags(&block->flags);


        {
            _HASHENTRY *pHash = archive->pHashTbl;
            unsigned entries = archive->dwHashTblEntries;
            for (; entries; entries--, pHash++) {
                if (pHash->block == blockindex)
                    break;
            }
            if (entries) continue;
        }


        add_free_block(archive, block);
    }
}


static bool ReHash(ARCHIVE *archive, const char *filename, bool *success, void *param)
{
    *success = true;
    ARCHIVE *newarchive = (ARCHIVE *)param;

    unsigned hashindex = HashName(archive, filename, 0);
    if (hashindex == 0xFFFFFFFE)
        return false;
    if ((archive->pHashTbl[hashindex].block == HASH_BLOCK_UNUSED) ||
        (archive->pHashTbl[hashindex].block == HASH_BLOCK_FREED))
    {
        *success = false;
        return false;
    }

    if (!HashAddEntry(newarchive,
                      filename,
                      archive->pHashTbl[hashindex].block,
                      archive->pHashTbl[hashindex].lcid)) {
        *success = false;
        return false;
    }
    return true;
}



static bool ForEachFile(ARCHIVE *archive, bool (*filefcn)(ARCHIVE *, const char *, bool *, void *), void *param)
{
    if (archive->filelist.IsEmpty())
        return false;

    bool success = true;
    for (LISTFILEENTRY *entry = archive->filelist.Head(), *entrynext_node = NULL; LIST_IS_TERM(entry) ? 0 : (entrynext_node = archive->filelist.RawNext(entry), 1); entry = entrynext_node) {
        if (!filefcn(archive, entry->filename,
                     &success, param))
            break;
    }

    return success;
}












HARCHIVE MPQCreateArchive(const char *archiveName, unsigned dwFlags, unsigned minFiles, unsigned dwAttribFlags, unsigned padding)
{
    VALIDATEBEGIN
    VALIDATE(archiveName)
    VALIDATEEND

    if (!archiveName)
        return NULL;


    if ((dwFlags & MPQAPI_ARCHIVE_READ_ONLY) && !(dwFlags & MPQAPI_ARCHIVE_OPEN_EXISTING)) {
        SetLastError(MPQAPI_ERROR_INVALID_FLAGS);
        return NULL;
    }



    minFiles = max(minFiles, 16);
    minFiles = RoundUpToNextPowerOf2(minFiles);

    HANDLE handle;
    {
        unsigned opentype;
        if (dwFlags & (MPQAPI_ARCHIVE_OPEN_EXISTING | MPQAPI_ARCHIVE_FLAG_40))
            opentype = OPEN_EXISTING;
        else if (dwFlags & MPQAPI_ARCHIVE_OPEN_ALWAYS)
            opentype = OPEN_ALWAYS;
        else if (dwFlags & MPQAPI_ARCHIVE_CREATE_ALWAYS)
            opentype = CREATE_ALWAYS;
        else
            opentype = CREATE_NEW;

        wchar_t archiveNameWideString[MAX_PATH];
        MultiByteToWideChar(CP_UTF8, 0, archiveName, -1, archiveNameWideString, MAX_PATH);

        handle = CreateFileW(archiveNameWideString,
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

    ARCHIVE *archive = archivelist.NewNode(0);
    if (!setup_archive(archive, archiveName, handle, dwFlags, dwAttribFlags, minFiles, padding)) {
        CloseHandle(handle);
        delete archive;
        return NULL;
    }

    archivelist.LinkNode(archive, 1, NULL);
    return (HARCHIVE)new (__FILE__, __LINE__) _ARCHIVEHANDLE(archive);
}





bool MPQAddFile(HARCHIVE hMPQ, const char *szFullPath, const char *szRelativePath, unsigned dwFlags)
{
    if (!VerifyArchive(hMPQ)) return false;
    ARCHIVE *archive = ((_ARCHIVEHANDLE *)hMPQ)->archive;
    if (dwFlags & MPQAPI_FILE_FLAG_1)
        remove_file(archive, szRelativePath);

    ValidateFlags(&dwFlags);
    return AddFile(archive,
                   szFullPath,
                   szRelativePath,
                   dwFlags,
                   false,
                   scomp_optimization);
}






bool MPQAddWavFile(HARCHIVE handle, const char *szFullPath, const char *szRelativePath, unsigned dwFlags, unsigned compressiontype)
{
    if (!VerifyArchive(handle)) return false;
    ARCHIVE *archive = ((_ARCHIVEHANDLE *)handle)->archive;
    if (dwFlags & MPQAPI_FILE_FLAG_1)
        remove_file(archive, szRelativePath);

    unsigned compressflags;

    switch (compressiontype) {
        case MPQAPI_WAV_COMPRESSION_SIZE:
            compressflags = 1;
            break;
        case MPQAPI_WAV_COMPRESSION_NORMAL:
            compressflags = 3;
            break;
        case MPQAPI_WAV_COMPRESSION_QUALITY:
            compressflags = 2;
            break;
        case MPQAPI_WAV_COMPRESSION_NONE:
        default:
            compressflags = 0;
            break;
    }

    if (dwFlags & MPQ_COMPRESSEDMASK) {
        dwFlags &= ~MPQ_COMPRESSEDMASK;
        dwFlags |= MPQ_COMPRESSED_SCOMP;
    }

    ValidateFlags(&dwFlags);
    return AddFile(archive,
                   szFullPath,
                   szRelativePath,
                   dwFlags,
                   true,
                   compressflags);
}






bool MPQCreateFileFromMemory(HARCHIVE hArchive, const char *szRelativePath, unsigned dwFlags, unsigned char *pbInput, unsigned dwInputSize)
{
    if (!VerifyArchive(hArchive)) return false;
    if (!dwInputSize) return false;
    if (!pbInput) return false;
    if (!szRelativePath) return false;

    ARCHIVE *archive = ((_ARCHIVEHANDLE *)hArchive)->archive;
    if (dwFlags & MPQAPI_FILE_FLAG_1)
        remove_file(archive, szRelativePath);

    ValidateFlags(&dwFlags);
    return AddFile(archive, szRelativePath, dwFlags, pbInput, dwInputSize, false);
}







bool MPQReadFileToMemory(HARCHIVE handle, const char *relativepath, unsigned char *buffer, unsigned buffersize, unsigned *byteswritten, unsigned *dwFlags)
{
    if (!VerifyArchive(handle)) return false;
    if (!relativepath) return false;
    if (!buffer) return false;

    unsigned char *tempbuffer;
    unsigned tempsize;

    ARCHIVE *archive = ((_ARCHIVEHANDLE *)handle)->archive;
    if (!read_file(archive, relativepath, &tempbuffer, &tempsize,
                   dwFlags, false))
        return false;

    unsigned written = min(buffersize, tempsize);
    memcpy(buffer, tempbuffer, written);
    SMemFree(tempbuffer, __FILE__, __LINE__, 0);

    if (byteswritten)
        *byteswritten = written;

    return true;
}


bool MPQFileExists(HARCHIVE handle, const char *relPath)
{
    if (!VerifyArchive(handle)) return false;
    ARCHIVE *archive = ((_ARCHIVEHANDLE *)handle)->archive;

    unsigned dwEntry = HashCheckName(archive, relPath, sgLcid);
    if (dwEntry == HASH_ENTRY_UNUSED || dwEntry == 0xFFFFFFFE)
        return false;


    _HASHENTRY *pHash = &archive->pHashTbl[dwEntry];
    _BLOCKENTRY *pBlk = &archive->pBlockTbl[pHash->block];
    return (pBlk->flags & MPQ_ALLOCATED) ? true : false;
}


unsigned MPQGetFileSize(HARCHIVE handle, const char *relPath)
{
    if (!VerifyArchive(handle)) return 0xFFFFFFFF;
    ARCHIVE *archive = ((_ARCHIVEHANDLE *)handle)->archive;

    unsigned dwEntry = HashCheckName(archive, relPath, sgLcid);
    if (dwEntry == HASH_ENTRY_UNUSED || dwEntry == 0xFFFFFFFE)
        return 0xFFFFFFFF;

    _HASHENTRY *pHash = &archive->pHashTbl[dwEntry];
    _BLOCKENTRY *pBlk = &archive->pBlockTbl[pHash->block];
    if (!(pBlk->flags & MPQ_ALLOCATED)) return 0xFFFFFFFF;
    return pBlk->sizefile;
}


bool MPQGetFileTime(HARCHIVE handle, const char *relPath, unsigned __int64 *filetime)
{
    if (!VerifyArchive(handle)) return false;
    ARCHIVE *archive = ((_ARCHIVEHANDLE *)handle)->archive;

    unsigned dwEntry = HashCheckName(archive, relPath, sgLcid);
    if (dwEntry == HASH_ENTRY_UNUSED || dwEntry == 0xFFFFFFFE)
        return false;

    _HASHENTRY *pHash = &archive->pHashTbl[dwEntry];
    _BLOCKENTRY *pBlk = &archive->pBlockTbl[pHash->block];
    if (!(pBlk->flags & MPQ_ALLOCATED)) return false;
    *filetime = pBlk->time.dwLowDateTime | ((unsigned __int64)pBlk->time.dwHighDateTime << 32);
    return true;
}


unsigned MPQGetFileCrc(HARCHIVE handle, const char *relPath)
{
    if (!VerifyArchive(handle)) return 0;
    ARCHIVE *archive = ((_ARCHIVEHANDLE *)handle)->archive;

    unsigned dwEntry = HashCheckName(archive, relPath, sgLcid);
    if (dwEntry == HASH_ENTRY_UNUSED || dwEntry == 0xFFFFFFFE)
        return 0;

    _HASHENTRY *pHash = &archive->pHashTbl[dwEntry];
    _BLOCKENTRY *pBlk = &archive->pBlockTbl[pHash->block];
    if (!(pBlk->flags & MPQ_ALLOCATED)) return 0;
    return pBlk->crc;
}


unsigned MPQSetFileCrc(HARCHIVE handle, const char *relPath, const unsigned crc)
{
    if (!VerifyArchive(handle)) return 0;
    ARCHIVE *archive = ((_ARCHIVEHANDLE *)handle)->archive;

    unsigned dwEntry = HashCheckName(archive, relPath, sgLcid);
    if (dwEntry == HASH_ENTRY_UNUSED || dwEntry == 0xFFFFFFFE)
        return 0;

    _HASHENTRY *pHash = &archive->pHashTbl[dwEntry];
    _BLOCKENTRY *pBlk = &archive->pBlockTbl[pHash->block];
    if (!(pBlk->flags & MPQ_ALLOCATED)) return 0;

    pBlk->crc = crc; return crc;
}


unsigned MPQCalcFileCrc(const char *relPath)
{

    wchar_t relPathWideString[MAX_PATH];
    MultiByteToWideChar(CP_UTF8, 0, relPath, -1, relPathWideString, MAX_PATH);

    HANDLE hSrcFile = CreateFileW(relPathWideString,
                                  GENERIC_READ,
                                  FILE_SHARE_READ,
                                  NULL,
                                  OPEN_EXISTING,
                                  FILE_FLAG_SEQUENTIAL_SCAN,
                                  NULL);
    if (hSrcFile == INVALID_HANDLE_VALUE) return 0;

    unsigned long dwCrc = 0;
    unsigned dwFileSize = GetFileSize(hSrcFile, NULL);
    if (dwFileSize != INVALID_FILE_SIZE) {

        unsigned char *pbFileBuffer = (unsigned char *)SMemAlloc(4096, __FILE__, __LINE__, 0);
        unsigned long dwSize;
        unsigned long dwActual;
        CrcBuffer(NULL, 0, &dwCrc, 1);
        while (dwFileSize > 0) {
            dwSize = min(dwFileSize, 4096);
            ReadFile(hSrcFile, pbFileBuffer, dwSize, &dwActual, NULL);
            if (dwSize != dwActual) {
                SMemFree(pbFileBuffer, __FILE__, __LINE__, 0);
                CloseHandle(hSrcFile);
                return 0;
            }
            CrcBuffer(pbFileBuffer, dwSize, &dwCrc, 2);
            dwFileSize -= dwSize;
        }
        CrcBuffer(NULL, 0, &dwCrc, 4);

        SMemFree(pbFileBuffer, __FILE__, __LINE__, 0);

    }
    CloseHandle(hSrcFile);
    return dwCrc;
}


bool MPQGetFileMD5(HARCHIVE handle, const char *relPath, _MPQMD5 *md5)
{
    if (!VerifyArchive(handle)) return false;
    ARCHIVE *archive = ((_ARCHIVEHANDLE *)handle)->archive;

    unsigned dwEntry = HashCheckName(archive, relPath, sgLcid);
    if (dwEntry == HASH_ENTRY_UNUSED || dwEntry == 0xFFFFFFFE)
        return false;

    _HASHENTRY *pHash = &archive->pHashTbl[dwEntry];
    _BLOCKENTRY *pBlk = &archive->pBlockTbl[pHash->block];
    if (!(pBlk->flags & MPQ_ALLOCATED)) return false;

    (MD5 &)md5 = pBlk->md5;
    return true;
}


bool MPQSetFileMD5(HARCHIVE handle, const char *relPath, const _MPQMD5 *md5)
{
    if (!VerifyArchive(handle)) return false;
    ARCHIVE *archive = ((_ARCHIVEHANDLE *)handle)->archive;

    unsigned dwEntry = HashCheckName(archive, relPath, sgLcid);
    if (dwEntry == HASH_ENTRY_UNUSED || dwEntry == 0xFFFFFFFE)
        return false;

    _HASHENTRY *pHash = &archive->pHashTbl[dwEntry];
    _BLOCKENTRY *pBlk = &archive->pBlockTbl[pHash->block];
    if (!(pBlk->flags & MPQ_ALLOCATED)) return false;

    pBlk->md5 = (const MD5 &)*md5;
    return true;
}


bool MPQCalcFileMD5(const char *relPath, _MPQMD5 *result)
{
    wchar_t relPathWideString[MAX_PATH];
    MultiByteToWideChar(CP_UTF8, 0, relPath, -1, relPathWideString, MAX_PATH);

    HANDLE hSrcFile = CreateFileW(relPathWideString,
                                  GENERIC_READ,
                                  FILE_SHARE_READ,
                                  NULL,
                                  OPEN_EXISTING,
                                  FILE_FLAG_SEQUENTIAL_SCAN,
                                  NULL);
    if (hSrcFile == INVALID_HANDLE_VALUE) return false;

    MD5_CTX md5ctx;

    bool valid = false;
    unsigned dwFileSize = GetFileSize(hSrcFile, NULL);
    if (dwFileSize != INVALID_FILE_SIZE) {

        unsigned char *pbFileBuffer = (unsigned char *)SMemAlloc(4096, __FILE__, __LINE__, 0);
        unsigned long dwSize;
        unsigned long dwActual;
        MD5Init(&md5ctx);
        while (dwFileSize > 0) {
            dwSize = min(dwFileSize, 4096);
            ReadFile(hSrcFile, pbFileBuffer, dwSize, &dwActual, NULL);
            if (dwSize != dwActual) {
                SMemFree(pbFileBuffer, __FILE__, __LINE__, 0);
                CloseHandle(hSrcFile);
                return false;
            }
            MD5Update(&md5ctx, pbFileBuffer, dwSize);
            dwFileSize -= dwSize;
        }
        MD5Final((unsigned char *)result->val, &md5ctx);
        valid = true;

        SMemFree(pbFileBuffer, __FILE__, __LINE__, 0);

    }
    CloseHandle(hSrcFile);
    return valid;
}



unsigned MPQGetMaxFiles(HARCHIVE handle)
{
    if (!VerifyArchive(handle)) return 0xFFFFFFFF;
    ARCHIVE *archive = ((_ARCHIVEHANDLE *)handle)->archive;
    return archive->dwHashTblEntries;
}


bool MPQHardlinkFiles(HARCHIVE handle, const char *linksFromTo)
{
    if (!VerifyArchive(handle)) return false;
    ARCHIVE *archive = ((_ARCHIVEHANDLE *)handle)->archive;
    const char *linkFromTo = linksFromTo;
    while (*linkFromTo) {
        const char *linkfrom = linkFromTo;
        while (*linkFromTo++)
            ;
        const char *linkto = linkFromTo;
        while (*linkFromTo++)
            ;
        if (!LinkFile(archive, linkfrom, linkto))
            return false;
    }
    return true;
}


bool MPQIncreaseMaxFiles(HARCHIVE handle, unsigned maxfiles)
{
    if (!VerifyArchive(handle)) return false;
    ARCHIVE *archive = ((_ARCHIVEHANDLE *)handle)->archive;

    // Rehashing needs every name, so it only works with a list file.
    if (archive->filelist.IsEmpty()) {
        if (!archive->filelistsuppress)
            SetLastError(MPQAPI_ERROR_NO_LISTFILE);
        return false;
    }

    maxfiles = RoundUpToNextPowerOf2(maxfiles);
    if (maxfiles <= archive->dwHashTblEntries)
        return true;


    ARCHIVE *newarchive = archivelist.NewNode(0);
    *newarchive = *archive;


    SMemFree(newarchive->pHashTbl, __FILE__, __LINE__, 0);
    newarchive->dwHashTblEntries = maxfiles;
    newarchive->dwHashTblSize = maxfiles * sizeof(_HASHENTRY);
    newarchive->pHashTbl = (_HASHENTRY *)SMemAlloc(newarchive->dwHashTblSize, __FILE__, __LINE__, 0);
    memset(newarchive->pHashTbl, 0xFF, newarchive->dwHashTblSize);


    if (!ForEachFile(archive, ReHash, newarchive)) {
        delete newarchive;
        return false;
    }


    archivelist.LinkNode(newarchive, 2, archive);
    archivelist.UnlinkNode(archive);
    delete archive;
    ((_ARCHIVEHANDLE *)handle)->archive = newarchive;

    return true;
}


bool MPQDeleteFile(HARCHIVE handle, const char *pathName)
{
    if (!VerifyArchive(handle)) return false;
    ARCHIVE *archive = ((_ARCHIVEHANDLE *)handle)->archive;


    if (!_stricmp(pathName, sgszListName))
        remove_list_file(archive);

    if (!remove_file(archive, pathName))
        return false;
    remove_file_from_list(archive, pathName);
    return true;
}


bool MPQSetLocale(unsigned long lcid)
{
    sgLcid = lcid;
    return true;
}


bool MPQSetCompressionType(unsigned compression_type)
{
    bool valid = false;
    switch (compression_type) {
        case SCOMP_TYPE_HUFFMAN:
        case MPQAPI_COMPRESSION_ZLIB:
        case SCOMP_TYPE_PKWARE:
            valid = true;
            scomp_compression = compression_type;
            break;
    }


    return valid;
}


bool MPQSetOptimizationType(unsigned optimization_type)
{
    bool valid = false;
    switch (optimization_type) {
        case SCOMP_OPT_DEFAULT:
        case SCOMP_OPT_COMPRESSION:
        case SCOMP_OPT_SPEED:
            valid = true;
            scomp_optimization = optimization_type;
            break;
    }


    return valid;
}



bool MPQCompactArchive(HARCHIVE handle)
{
    if (!VerifyArchive(handle)) return false;
    ARCHIVE *archive = ((_ARCHIVEHANDLE *)handle)->archive;

    // Compacting moves files by name, so it needs the list file.

    if (archive->filelist.IsEmpty()) {
        SetLastError(MPQAPI_ERROR_NO_LISTFILE);
        return false;
    }


    CheckTables(archive);


    return ForEachFile(archive, TryMoveFile, NULL);
}


bool MPQCloseArchive(HARCHIVE handle, const char *keyfile)
{
    bool success = true;
    unsigned error = 0;


    if (!VerifyArchive(handle)) {
        error = MPQAPI_ERROR_INVALID_ARCHIVE; success = false;
        return false;
    }
    ARCHIVE *archive = ((_ARCHIVEHANDLE *)handle)->archive;


    MPQDeleteFile(handle, sgszSigName);
    MPQDeleteFile(handle, sgszAttribName);


    if (keyfile) {
        unsigned char szBuf[SIGNATURELENGTH];
        memset(szBuf, 0, sizeof(szBuf));
        if (!AddFile(archive, sgszSigName, 0, szBuf, sizeof(szBuf), true)) {
            error = MPQAPI_ERROR_SIGNATURE; success = false;
        }
    }
    write_list_file(handle, archive);


    // Nothing but the header is left: truncate, and delete the file if the archive is all it held.
    if (archive->dwNextFileStart == sizeof(_ARCHIVEHEADER)) {
        SetFilePointer(archive->ioMPQ, archive->dwHeaderOffset, NULL, FILE_BEGIN);
        SetEndOfFile(archive->ioMPQ);
        CloseHandle(archive->ioMPQ);
        if (!archive->dwHeaderOffset) {

            wchar_t szArchiveNameWideString[MAX_PATH];
            MultiByteToWideChar(CP_UTF8, 0, archive->szArchiveName, -1, szArchiveNameWideString, MAX_PATH);

            DeleteFileW(szArchiveNameWideString);
        }
        delete (_ARCHIVEHANDLE *)handle;
        delete archive;
        return true;
    }


    CompactBlockTable(archive);


    if (archive->dwAttribFlags) {

        if (!WriteAdditionalAttributes(handle, archive->dwAttribFlags, archive->pBlockTbl, archive->dwBlockTblEntries)) {
            error = MPQAPI_ERROR_FILE_IO; success = false;
        }
    }

    archive->dwHashOffset = archive->dwNextFileStart + archive->dwHeaderOffset;
    if (SetFilePointer(archive->ioMPQ, archive->dwHashOffset, NULL, FILE_BEGIN) == INVALID_SET_FILE_POINTER) {
        error = MPQAPI_ERROR_FILE_IO; success = false;
    }

    archive->dwHashOffset -= archive->dwHeaderOffset;
    if (!WriteHashTable(archive)) { error = MPQAPI_ERROR_FILE_IO; success = false; }
    if ((archive->dwBlockOffset = SetFilePointer(archive->ioMPQ, 0, NULL, FILE_CURRENT)) == INVALID_SET_FILE_POINTER) {
        error = MPQAPI_ERROR_FILE_IO; success = false;
    }

    archive->dwBlockOffset -= archive->dwHeaderOffset;
    if (!WriteBlockTable(archive)) { error = MPQAPI_ERROR_FILE_IO; success = false; }


    archive->dwArchiveSize = SetFilePointer(archive->ioMPQ, 0, NULL, FILE_CURRENT) - archive->dwHeaderOffset;


    if (!SetEndOfFile(archive->ioMPQ)) { error = MPQAPI_ERROR_FILE_IO; success = false; }
    if (!WriteArchiveHeader(archive, archive->dwHeaderOffset)) { error = MPQAPI_ERROR_FILE_IO; success = false; }

    if (keyfile) {
        if (!sign_file(archive, keyfile)) { error = MPQAPI_ERROR_SIGNATURE; success = false; }
        OsDeleteFile(sgszSigName);
    }

    CloseHandle(archive->ioMPQ);

    delete (_ARCHIVEHANDLE *)handle;
    delete archive;

    if (!success) SetLastError(error);

    return success;

}

#if defined(_WIN64)
static_assert(sizeof(_ARCHIVEHEADER) == 32, "_ARCHIVEHEADER");
static_assert(sizeof(_HASHENTRY) == 16, "_HASHENTRY");
static_assert(sizeof(_BLOCKENTRYFILE) == 16, "_BLOCKENTRYFILE");
static_assert(sizeof(_BLOCKENTRY) == 44, "_BLOCKENTRY");
static_assert(sizeof(LISTFILEENTRY) == 280, "LISTFILEENTRY");
static_assert(sizeof(ARCHIVE) == 384, "ARCHIVE");
static_assert(sizeof(_ARCHIVEHANDLE) == 8, "_ARCHIVEHANDLE");
#endif
