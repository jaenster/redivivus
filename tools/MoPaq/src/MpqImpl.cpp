#include "pch.h"
#include "MpqImpl.h"

namespace Storm {
namespace Mopaq {
























































void MopaqCleanup ()
{
  Hashes::DestroyHashSource();
  File::DestroyExplodeBuffer();
}

namespace Hashes {

  unsigned *s_hashsource;











  void InitializeHashSource ()
  {
    BC_ASSERT(s_hashsource == 0);
    s_hashsource = (unsigned *)SMemAlloc(HASHSOURCE_SIZE, __FILE__, __LINE__, 0);

    unsigned seed = HASHSEED;
    for (int type = 0; type < 0x100; ++type)
      for (int val = 0; val < HASH_NUM_TYPES; ++val) {

        seed = (seed * 125 + 3) % 0x2AAAAB;
        unsigned rand1 = seed & 0xFFFF;
        seed = (seed * 125 + 3) % 0x2AAAAB;
        unsigned rand2 = seed & 0xFFFF;
        (s_hashsource + (val << 8))[type] = (rand1 << 16) | rand2;
      }
  }

  void DestroyHashSource ()
  {
    if (!s_hashsource)
      return;

    SMemFree(s_hashsource, __FILE__, __LINE__, 0);
    s_hashsource = 0;
  }















  unsigned Hash (const char *filename, int hashtype)
  {
    BC_ASSERT(s_hashsource != 0);

    unsigned result = 0x7FED7FED;
    unsigned adjust = 0xEEEEEEEE;

    if (filename)
      while (*filename) {
        char origchar = (char)toupper(*filename++);
        result = (result + adjust) ^ (s_hashsource + (hashtype << 8))[origchar];
        adjust += origchar + result + (adjust << 5) + 3;
      }


    return result;
  }





  void Decrypt (unsigned *data, unsigned bytes, unsigned key)
  {
    unsigned adjust = 0xEEEEEEEE;

    unsigned iter = bytes >> 2;
    while (iter--) {
      adjust += (s_hashsource + (HASH_ENCRYPTDATA << 8))[key & 0xFF];
      adjust += (*data++ ^= adjust + key) + (adjust << 5) + 3;
      key     = (key >> 11) | ((key << 21) ^ 0xFFE00000) + 0x11111111;
    }
  }

}  // namespace Hashes

namespace Archive {




























  unsigned SearchHashTable (ARCHIVE *archive, const char *filename)
  {
    return SearchHashTable(archive,
                           filename,
                           0, 0);
  }


  unsigned SearchHashTable (ARCHIVE        *archive,
                            const char     *filename,
                            unsigned short  languageId,
                            unsigned char   platformId)
  {









    unsigned hashindex  = Hashes::Hash(filename, Hashes::HASH_INDEX);
    unsigned hashcheck0 = Hashes::Hash(filename, Hashes::HASH_CHECK0);
    unsigned hashcheck1 = Hashes::Hash(filename, Hashes::HASH_CHECK1);

    unsigned index = hashindex & (archive->header->hashcount - 1);
    unsigned firstindex = index;
    unsigned foundPlatform = NOBLOCK;
    unsigned foundLanguage = NOBLOCK;
    unsigned foundDefault = NOBLOCK;










    while (archive->hashtable[index].block != NOBLOCK) {
      HASHENTRY *entry = &archive->hashtable[index];



      if ((entry->hashcheck[0] == hashcheck0) &&
          (entry->hashcheck[1] == hashcheck1) &&
          (entry->block != DEALLOCATED)) {




        if ((entry->languageId == languageId) && (entry->platformId == platformId))

          return index;


        else if ((platformId == entry->platformId) && (entry->languageId == 0))
          foundPlatform = index;

        else if ((languageId == entry->languageId) && (entry->platformId == 0))
          foundLanguage = index;

        else if ((entry->platformId == 0) && (entry->languageId == 0))
          foundDefault = index;

      }


      index = (index + 1) & (archive->header->hashcount - 1);
      if (index == firstindex)
        break;
    }

    if (foundPlatform != NOBLOCK)
      return foundPlatform;
    else if (foundLanguage != NOBLOCK)
      return foundLanguage;
    else
      return foundDefault;
  }






  ARCHIVE::ARCHIVE ()
  {
  }






  ARCHIVE::~ARCHIVE ()
  {



    if (IsReopenedArchive())
      return;


    if (view)
      UnmapViewOfFile(view);
    if (map)
      CloseHandle(map);


    if (file != (HOSFILE)INVALID_HANDLE_VALUE && !IsSubArchive())
      OsCloseFile(file);


    SMemFree(sectorbuffer, __FILE__, __LINE__, 0);

    SMemFree(blocktable, __FILE__, __LINE__, 0);
    SMemFree(hashtable, __FILE__, __LINE__, 0);
    SMemFree(header, __FILE__, __LINE__, 0);
  }






  bool ARCHIVE::IsSubArchive ()
  {
    return ownerarchivefile != 0;
  }






  bool ARCHIVE::IsReopenedArchive ()
  {
    return parentArchive != 0;
  }








  bool OpenArchive (const char *archiveName, bool createMapView, ARCHIVE *&archive)
  {





    archive = new(SMemAlloc(sizeof(ARCHIVE), __FILE__, __LINE__, 8)) ARCHIVE;
    SStrCopySafe(archive->archivename, archiveName);


    if (!MpqImpl::OpenArchivePhysical(archive, createMapView)) {
      delete archive;
      archive = 0;
      return false;
    }


    if (!MpqImpl::FindArchiveHeader(archive)) {
      delete archive;
      archive = 0;
      return false;
    }


    archive->sectorsize = 512 << archive->header->sectorsizeid;
    archive->sectorbuffer = (unsigned char *)SMemAlloc(archive->sectorsize, __FILE__, __LINE__, 0);


    unsigned hashbytes = archive->header->hashcount * sizeof(HASHENTRY);
    archive->hashtable = (HASHENTRY *)SMemAlloc(hashbytes, __FILE__, __LINE__, 0);
    memcpy(archive->hashtable, archive->view + archive->startinglocation + archive->header->hashoffset, hashbytes);



    Hashes::Decrypt((unsigned *)archive->hashtable, hashbytes, Hashes::Hash("(hash table)", Hashes::HASH_ENCRYPTKEY));





    archive->blocktable = (BLOCKENTRY *)SMemAlloc(archive->header->blockcount * sizeof(BLOCKENTRY), __FILE__, __LINE__, 0);
    unsigned blockbytes = archive->header->blockcount * sizeof(BLOCKENTRYMPQ);
    memcpy(archive->blocktable, archive->view + archive->startinglocation + archive->header->blockoffset, blockbytes);



    Hashes::Decrypt((unsigned *)archive->blocktable, blockbytes, Hashes::Hash("(block table)", Hashes::HASH_ENCRYPTKEY));





    MpqImpl::BlockEntryFileToMem(archive);



    if (archive->startinglocation)
      for (unsigned block = 0; block < archive->header->blockcount; ++block)
        if (archive->blocktable[block].blk.offset)
          archive->blocktable[block].blk.offset += archive->startinglocation;



    MpqImpl::ReadAdditionalAttributes(archive);

    return true;
  }

}  // namespace Archive

}  // namespace Mopaq
}  // namespace Storm


bool MpqImpl::FindArchiveHeader (Storm::Mopaq::Archive::ARCHIVE *archive)
{

  Storm::Mopaq::Archive::ARCHIVEHEADER *header = 0;
  archive->startinglocation = -512;
  bool found;
  do {
    archive->startinglocation += 512;


    if (archive->startinglocation + sizeof(Storm::Mopaq::Archive::ARCHIVEHEADER) > archive->archivefilesize) {
      SErrSetLastError(ERROR_FILE_INVALID);
      return false;
    }


    header = (Storm::Mopaq::Archive::ARCHIVEHEADER *)(archive->view + archive->startinglocation);
    found = ((header->signature == Storm::Mopaq::Archive::SIGNATURE1) || (header->signature == Storm::Mopaq::Archive::SIGNATURE2)) &&
            (header->headersize >= sizeof(Storm::Mopaq::Archive::ARCHIVEHEADER));

  } while (!found);


  archive->header = (Storm::Mopaq::Archive::ARCHIVEHEADER *)SMemAlloc(sizeof(Storm::Mopaq::Archive::ARCHIVEHEADER), __FILE__, __LINE__, 0);
  memcpy(archive->header, header, sizeof(Storm::Mopaq::Archive::ARCHIVEHEADER));


  archive->endinglocation = archive->startinglocation + archive->header->archivesize;

  return true;
}






bool MpqImpl::OpenArchivePhysical (Storm::Mopaq::Archive::ARCHIVE *archive, bool createMapView)
{



  archive->file = OsCreateFile(archive->archivename,
                               GENERIC_READ,
                               FILE_SHARE_READ,
                               OPEN_EXISTING,
                               0);

  if (archive->file == (HOSFILE)INVALID_HANDLE_VALUE) {
    SErrSetLastError(ERROR_FILE_NOT_FOUND);
    return false;
  }
  archive->archivefilesize = (unsigned)OsGetFileSize(archive->file, 0);


  if (createMapView) {


    archive->map = CreateFileMapping((HANDLE)archive->file,
                                     NULL,
                                     PAGE_READONLY | SEC_COMMIT,
                                     0,
                                     0,
                                     NULL);

    if (!archive->map) {
      SErrSetLastError(ERROR_NOT_ENOUGH_MEMORY);
      return false;
    }


    archive->view = (unsigned char *)MapViewOfFile(archive->map,
                                                   FILE_MAP_READ,
                                                   0,
                                                   0,
                                                   0);

    if (!archive->view) {
      SErrSetLastError(ERROR_NOT_ENOUGH_MEMORY);
      return false;
    }
  }

  return true;
}

void MpqImpl::BlockEntryFileToMem (Storm::Mopaq::Archive::ARCHIVE *archive)
{

  unsigned blockCount = archive->header->blockcount;

  Storm::Mopaq::Archive::BLOCKENTRYMPQ *pFile = (Storm::Mopaq::Archive::BLOCKENTRYMPQ *)archive->blocktable + blockCount - 1;
  Storm::Mopaq::Archive::BLOCKENTRY    *pMem  = archive->blocktable + blockCount - 1;




  for (unsigned i = 0; i < blockCount; ++i, --pMem, --pFile) {
    memcpy(pMem, pFile, sizeof(Storm::Mopaq::Archive::BLOCKENTRYMPQ));
    pMem->time.dwHighDateTime = 0;
    pMem->time.dwLowDateTime = 0;
    pMem->crc = 0;
  }
}

bool MpqImpl::ReadAdditionalAttributes (Storm::Mopaq::Archive::ARCHIVE *archive)
{
  unsigned blockCount = archive->header->blockcount;

  bool success = false;
  unsigned char *pBuf;
  unsigned len;

  if (!MpqImpl::ReadInternalFile(archive, Storm::Mopaq::File::ATTRIBFILE, (char **)&pBuf, &len))
    return false;

  unsigned expect = 8;
  if (len >= expect) {
    unsigned char *p = pBuf;

    unsigned attrib = *(unsigned *)(p + 4);
    p += expect;

    if (attrib & 1)
      expect += blockCount * sizeof(unsigned);
    if (attrib & 2)
      expect += blockCount * sizeof(_FILETIME);

    if (len == expect) {
      unsigned i;
      if (attrib & 1)
        for (i = 0; i < blockCount; ++i, p += 4)
          archive->blocktable[i].crc = *(unsigned *)p;

      if (attrib & 2)
        for (i = 0; i < blockCount; ++i, p += 8)
          archive->blocktable[i].time = *(_FILETIME *)p;

      success = true;
    }
  }
  SMemFree(pBuf, __FILE__, __LINE__, 0);



  return success;
}

namespace Storm {
namespace Mopaq {
namespace File {

  void *s_explodebuffer;

  const char LISTFILE[]      = "(listfile)";
  const char SIGNATUREFILE[] = "(signature)";
  const char ATTRIBFILE[]    = "(attributes)";

}  // namespace File
}  // namespace Mopaq
}  // namespace Storm

void Storm::Mopaq::File::DestroyExplodeBuffer ()
{
  if (!s_explodebuffer)
    return;

  SMemFree(s_explodebuffer, __FILE__, __LINE__, 0);
  s_explodebuffer = 0;
}

bool MpqImpl::ReadInternalFile (Storm::Mopaq::Archive::ARCHIVE *archive, const char *filename, char **contents, unsigned *len)
{


  unsigned hashindex = Storm::Mopaq::Archive::SearchHashTable(archive, filename);
  if (hashindex == Storm::Mopaq::Archive::NOBLOCK)
    return false;

  unsigned blockindex = archive->hashtable[hashindex].block;
  if (blockindex >= archive->header->blockcount)
    return false;

  Storm::Mopaq::Archive::BLOCKENTRY *blockptr = &archive->blocktable[blockindex];

  unsigned  key;
  unsigned  startoffset;
  unsigned  sectors;
  unsigned *sectoroffsettable;


  Storm::Mopaq::File::SetupDecryption(archive,
                                      filename,
                                      blockindex,
                                      key,
                                      startoffset,
                                      sectors,
                                      sectoroffsettable);



  *contents = (char *)SMemAlloc(blockptr->blk.sizefile + 1, __FILE__, __LINE__, 0);
  (*contents)[blockptr->blk.sizefile] = 0;
  *len = blockptr->blk.sizefile;
  for (unsigned sector = 0; sector < sectors; ++sector) {
    unsigned bytes;
    MpqImpl::DecryptSector(archive,
                           blockindex,
                           key,
                           startoffset,
                           sectoroffsettable,
                           sector,
                           &bytes);

    MpqImpl::DecompressSector(archive,
                              *contents + sector * archive->sectorsize,
                              blockindex,
                              sector,
                              sectors,
                              bytes);

  }

  SMemFree(sectoroffsettable, __FILE__, __LINE__, 0);
  return true;
}








void Storm::Mopaq::File::SetupDecryption (Archive::ARCHIVE *archive, const char *filename, unsigned blockindex,
                                           unsigned &key, unsigned &startoffset, unsigned &sectors, unsigned *&sectoroffsettable)
{


  Archive::BLOCKENTRY *blockptr = &archive->blocktable[blockindex];


  const char *lastseparator = SStrChrR(filename, '\\');
  if (lastseparator)
    filename = lastseparator + 1;
  key = Hashes::Hash(filename, Hashes::HASH_ENCRYPTKEY);
  if (blockptr->blk.flags & 0x20000)
    key = (key + (blockptr->blk.offset - archive->startinglocation)) ^ blockptr->blk.sizefile;



  sectors = (blockptr->blk.sizefile + archive->sectorsize - 1) / archive->sectorsize;


  startoffset = blockptr->blk.offset;











  sectoroffsettable = 0;
  if (blockptr->blk.flags & 0xFF00) {
    unsigned bytes = (sectors + 1) * sizeof(unsigned);
    sectoroffsettable = (unsigned *)SMemAlloc(bytes, __FILE__, __LINE__, 0);
    memcpy(sectoroffsettable, archive->view + startoffset, bytes);



    if (blockptr->blk.flags & 0x10000)
      Hashes::Decrypt(sectoroffsettable, bytes, key - 1);



    for (unsigned loop = 0; loop + 1 < sectors; ++loop)
      if (sectoroffsettable[loop] >= sectoroffsettable[loop + 1]) {

        SErrSetLastError(0x85100083);
        break;
      }
  }
}










void MpqImpl::DecryptSector (Storm::Mopaq::Archive::ARCHIVE *archive, unsigned blockindex, unsigned key, unsigned startoffset, unsigned *sectoroffsettable, unsigned sector, unsigned *bytes)
{


  unsigned offset = startoffset;
  if (archive->blocktable[blockindex].blk.flags & 0xFF00) {
    offset += sectoroffsettable[sector];
    *bytes  = sectoroffsettable[sector + 1] - sectoroffsettable[sector];
  }
  else {
    offset += sector * archive->sectorsize;
    *bytes  = min(archive->sectorsize, archive->blocktable[blockindex].blk.sizefile - sector * archive->sectorsize);
  }

  memcpy(archive->sectorbuffer, archive->view + offset, *bytes);


  if (archive->blocktable[blockindex].blk.flags & 0x10000)
    Storm::Mopaq::Hashes::Decrypt((unsigned *)archive->sectorbuffer, *bytes & ~3, key + sector);


}







void MpqImpl::DecompressSector (Storm::Mopaq::Archive::ARCHIVE *archive, void *dest, unsigned blockindex, unsigned sector, unsigned sectors, unsigned bytes)
{


  switch (archive->blocktable[blockindex].blk.flags & 0xFF00) {

    case 0x100:
      MpqImpl::DecompressLzw((unsigned char *)dest, archive->sectorbuffer, bytes);



      break;

    case 0x200: {
      unsigned long decompbytes = (sector + 1 == sectors) ? (archive->blocktable[blockindex].blk.sizefile & (archive->sectorsize - 1))
                                                          : archive->sectorsize;

      SCompDecompress(dest,
                      &decompbytes,
                      archive->sectorbuffer,
                      bytes);

      break;
    }

    default:
      memcpy(dest, archive->sectorbuffer, bytes);

  }



}

struct sPKWAREINFO {
  void       *dest;
  unsigned    destpos;
  unsigned    destsize;
  const void *source;
  unsigned    sourcepos;
  unsigned    sourcesize;
};
static_assert(sizeof(void *) != 8 || sizeof(sPKWAREINFO) == 32, "sPKWAREINFO");



unsigned PkwareBufferRead (void *param, unsigned char **buffer)
{
  sPKWAREINFO *infoptr = (sPKWAREINFO *)param;
  *buffer = (unsigned char *)infoptr->source;
  return infoptr->sourcesize;
}




int PkwareBufferWrite (void *param, unsigned char *buffer, unsigned size)
{
  sPKWAREINFO *infoptr = (sPKWAREINFO *)param;
  memcpy((char *)infoptr->dest + infoptr->destpos, buffer, size);
  infoptr->destpos += size;
  BC_ASSERT(infoptr->destpos <= infoptr->destsize);
  return 0;
}


void MpqImpl::DecompressLzw (unsigned char *dest, unsigned char *source, unsigned sourcebytes)
{
  sPKWAREINFO info;


  info.dest       = dest;
  info.destpos    = 0;
  info.destsize   = 0xFFFFFFFF;
  info.source     = source;
  info.sourcepos  = 0;
  info.sourcesize = sourcebytes;


  int err = blast(PkwareBufferRead,
                  &info,
                  PkwareBufferWrite,
                  &info,
                  0,
                  0);

  if (err) {
    BC_ASSERT_MESSAGE("Bad Pkware data");
  }
}
