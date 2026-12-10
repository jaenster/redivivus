#include "pch.h"
#include <StormStartup.h>
#include "MpqImpl.h"

using namespace Storm::Mopaq;
using namespace Storm::Mopaq::Archive;

namespace MoDump {

bool s_recursive = true;
char s_section[4] = { 1, 1, 1, 1 };
static char s_Banner[] = "MODUMP 4.03, " __DATE__ ", Show internal mopaq format.\nCopyright (C) 1996-2003, Blizzard Entertainment.  All rights reserved.\n\n";
static char s_Usage[] = "Shows a mopaq's internal format.\n  modump {options} mpq\n    -dN            disassembly mode, N = 0..4\n    -[h|?]         show help\n    -l <listfile>  specify external listfile\n    -r[+|-]        recursive (dumps mopaqs inside mopaqs [default = off]\n    -s             summary mode (and errors)\n    -x[+|-]{ahbf}  show/don't show\n                          (a)rchiveinfo (h)ashtable\n                          (b)locktable  (f)iledata\n    -v             verbose output\n\nInternal listfiles are always used\n";
int  s_disasm;
bool s_verbose;
bool s_summary;

void        ShowBanner ();
void        ShowUsage ();
bool        ParseByte (char ch, int count, const char *allowed, int &val);
bool        ParseFlagBool (char ch, bool &flag);
void        mpqdump (char *s_mpqName, char *s_listName);
bool        ProcessExternalListFile (const char *filename);
void        ProcessInternalListFile (ARCHIVE *archive);
void        ParseList (const char *data);
void        AddHashFilename (const char *filename, bool inHashTable);
void        ClearFilenameHash ();
void        ClearBlockHash ();
void        ClearBlockoffsetHash ();
void        DumpArchiveHeader (ARCHIVE *archive);
void        DumpArchiveHeader_v0 (ARCHIVE *archive);
void        DumpArchiveHeader_v1 (ARCHIVE *archive);
void        DumpFileInformation (ARCHIVE *archive);
void        DumpHashTable (ARCHIVE *archive);
void        DumpHashTable_v0 (ARCHIVE *archive);
void        DumpHashTable_v1 (ARCHIVE *archive);
const char *LANGID2str (unsigned short langid, unsigned char platformId, char *langidbuf);
const char *LANGID2id (unsigned short langid, unsigned char platformId, char *langidbuf);
void        DumpBlockTable (ARCHIVE *archive);
void        DumpBlockTable_v0 (ARCHIVE *archive);
void        DumpBlockTable_v1 (ARCHIVE *archive);
void        CheckOverlaps (ARCHIVE *archive);
void        CheckOverlaps (ARCHIVE *archive, unsigned index);
void        CheckOverlap (unsigned start1, unsigned length1, unsigned start2, unsigned length2);
bool        ListFlags (char *buffer, unsigned flags);
bool        ListFlagsDense (char *buffer, unsigned flags);
void        DumpFileData (ARCHIVE *archive);
void        DumpFileData_v0 (ARCHIVE *archive);
void        DumpFileData_v1 (ARCHIVE *archive);
bool        IdSpan (ARCHIVE *archive, unsigned offset, unsigned &block, unsigned &length, unsigned &crc, const char *&name, _SYSTEMTIME &systime);
bool        GetBlockInfo (ARCHIVE *archive, unsigned block, const char *name, unsigned &flags, unsigned char compMethods[8][4], unsigned &compSize, unsigned &uncompSize);
void        AddError (const char *format, ...);
void        DumpErrors ();
void        CheckListfile ();




enum {
  SHOW_ARCHIVEINFO,
  SHOW_HASHTABLE,
  SHOW_BLOCKTABLE,
  SHOW_FILEDATA,
};

}  // namespace MoDump

using namespace MoDump;

int bcMain (int argc, char *argv[])
{

  int ncurr;

  bool badSwitch = false;
  bool excessArgs = false;

  int nlist = 0;
  int nmpq = 0;

  for (ncurr = 1; ncurr < argc; ++ncurr) {
    if (badSwitch)
      break;

    if (argv[ncurr][0] == '-') {
      switch (tolower(argv[ncurr][1])) {

        case 'd':

          if (!ParseByte(argv[ncurr][2], 5, "01234", s_disasm) || argv[ncurr][3])
            badSwitch = true;
          break;

        case 'l':
          nlist = ++ncurr;
          break;

        case 'r':

          if (!ParseFlagBool(argv[ncurr][2], s_recursive) || argv[ncurr][3])
            badSwitch = true;
          break;

        case 's':

          s_summary = true;
          if (argv[ncurr][2])
            badSwitch = true;
          break;

        case 'v':
          s_verbose = true;
          if (argv[ncurr][2])
            badSwitch = true;
          break;

        case 'x': {
          int mode, type;
          if (!ParseByte(argv[ncurr][2], 2, "-+", mode)) {
            badSwitch = true;
            break;
          }
          memset(s_section, mode ^ 1, sizeof(s_section));


          for (char *p = &argv[ncurr][3]; *p; ++p) {
            if (!ParseByte(*p, 4, "ahbf", type))
              badSwitch = true;
            else
              s_section[type] = mode;
          }
          break;
        }

        case '?':
        case 'h':
          ShowUsage();
          return 1;

        default:
          badSwitch = true;


      }
    }
    else {
      if (!nmpq)
        nmpq = ncurr;


      else {
        excessArgs = true;
        break;
      }
    }
  }

  if (excessArgs) {
    printf("ERR: Unknown argument(s) ('modump -h' for help)\n");
    return 0;
  }


  else if (badSwitch) {
    printf("ERR: Invalid switch ('modump -h' for help)\n");
    return 0;
  }


  else if (!nmpq) {
    printf("ERR: No mopaq specified ('modump -h' for help)\n");
    return 0;
  }

  char *s_mpqName = argv[nmpq];
  char *s_listName = nlist ? argv[nlist] : 0;


  if (s_verbose) {
    ShowBanner();
    printf("Dumping contents of archive %s\n\n", s_mpqName);
    if (s_listName)
      printf("Use external listfile %s\n", s_listName);
    else
      printf("Use internal listfiles\n");
    printf("Mopaq dump mode: %d\n", s_disasm);
    if (s_recursive)
      printf("Recursive (dump mopaqs inside mopaqs)\n");
    else
      printf("Don't recursively dump mopaqs\n");
    printf("\n");
  }


  unsigned timeStart = GetTickCount();

  mpqdump(s_mpqName, s_listName);

  if (s_verbose) {
    unsigned timeEnd = GetTickCount();
    unsigned time = timeEnd - timeStart;

    int min = time / 1000 / 60 % 60;
    int sec = time / 1000 % 60;
    int milli = time % 1000;


    printf("\nWork complete.\n");
    printf("Elapsed time %02d:%02d.%03d.\n", min, sec, milli);
  }

  return 0;
}
namespace MoDump {
void ShowBanner ()
{

  static bool s_didBanner;
  if (s_didBanner)
    return;
  printf("%s", s_Banner);
  s_didBanner = true;
}

void ShowUsage ()
{


  ShowBanner();

  printf("%s", s_Usage);
}

bool ParseByte (char ch, int count, const char *allowed, int &val)
{
  for (val = 0; val < count; val++)
    if (ch == *allowed++)
      return true;
  return false;
}

bool ParseFlagBool (char ch, bool &flag)
{
  int pbyte;
  if (!ParseByte(ch, 3, "\0+-", pbyte))
    return false;

  flag = (pbyte == 2) ? false : true;
  return true;
}








































struct ERRORREC : TSLinkedNode<ERRORREC> {
  char string[256];
};

TSList<ERRORREC, TSGetLink<ERRORREC> > s_errorlist;









void mpqdump (char *s_mpqName, char *s_listName)
{


  Storm::Mopaq::Hashes::InitializeHashSource();


  if (s_listName && !ProcessExternalListFile(s_listName)) {
    printf("Unable to read list file \"%s\"\n", s_listName);
    Storm::Mopaq::Hashes::DestroyHashSource();
    return;
  }

  Storm::Mopaq::Archive::ARCHIVE *archive = 0;

  if (!Storm::Mopaq::Archive::OpenArchive(s_mpqName, true, archive)) {
    unsigned err = SErrGetLastError();
    switch (err) {
      case ERROR_FILE_NOT_FOUND:
        AddError("Unable to open \"%s\"", s_mpqName);
        break;
      case ERROR_NOT_ENOUGH_MEMORY:
        AddError("Unable to create file mapping");
        break;
      case ERROR_FILE_INVALID:
        AddError("\"%s\" is not a valid archive file", s_mpqName);
        break;
    }
    goto $finallylabel;
  }

  AddHashFilename(Storm::Mopaq::File::LISTFILE, true);
  AddHashFilename(Storm::Mopaq::File::SIGNATUREFILE, true);
  AddHashFilename(Storm::Mopaq::File::ATTRIBFILE, true);
  ProcessInternalListFile(archive);

  DumpArchiveHeader(archive);
  DumpHashTable(archive);
  DumpBlockTable(archive);
  DumpFileData(archive);


$finallylabel:
  DumpErrors();

  ClearFilenameHash();
  ClearBlockHash();
  ClearBlockoffsetHash();
  delete archive;
  Storm::Mopaq::MopaqCleanup();

}

bool ProcessExternalListFile (const char *filename)
{


  HOSFILE file = OsCreateFile(filename,
                              GENERIC_READ,
                              0,
                              OPEN_EXISTING,
                              FILE_FLAG_SEQUENTIAL_SCAN);
  if (file == (HOSFILE)INVALID_HANDLE_VALUE)
    return false;


  unsigned long bytes = (unsigned long)OsGetFileSize(file, 0);
  char *data = (char *)SMemAlloc(bytes + 1, __FILE__, __LINE__, 0);
  unsigned long bytesread = 0;
  OsReadFile(file,
             data,
             bytes,
             &bytesread);
  data[bytesread] = 0;


  OsCloseFile(file);


  ParseList(data);


  SMemFree(data, __FILE__, __LINE__, 0);

  return true;
}

void ProcessInternalListFile (ARCHIVE *archive)
{
  char *contents;
  unsigned bytes;

  if (!MpqImpl::ReadInternalFile(archive, Storm::Mopaq::File::LISTFILE, &contents, &bytes))
    return;


  ParseList(contents);


  SMemFree(contents, __FILE__, __LINE__, 0);
}

void ParseList (const char *data)
{
  char filename[260];
  for (;;) {
    SStrTokenize(&data, filename, sizeof(filename), "\r\n\x1a", 0);



    if (!filename[0])
      break;
    AddHashFilename(filename, false);
  }
}









struct FILENAME : TSLinkedNode<FILENAME> {
  unsigned hashcheck0;
  unsigned hashcheck1;
  bool     inHashTable;
  char     filename[260];
};

TSList<FILENAME, TSGetLink<FILENAME> > s_filenamelist[1024];



struct BLOCKFILENAME : TSLinkedNode<BLOCKFILENAME> {
  unsigned block;
  char     filename[260];
};

TSList<BLOCKFILENAME, TSGetLink<BLOCKFILENAME> > s_blocknamelist[1024];



struct BLOCKOFFSET : TSLinkedNode<BLOCKOFFSET> {
  unsigned blockoffset;
  unsigned block;
};

TSList<BLOCKOFFSET, TSGetLink<BLOCKOFFSET> > s_blockoffsetlist[1024];



void AddHashFilename (const char *filename, bool inHashTable)
{
  unsigned hashcheck0 = Hashes::Hash(filename, Hashes::HASH_CHECK0);
  unsigned hashcheck1 = Hashes::Hash(filename, Hashes::HASH_CHECK1);
  unsigned slot = hashcheck0 & 0x3FF;
  FILENAME *newptr = s_filenamelist[slot].NewNode(2);
  newptr->hashcheck0 = hashcheck0;
  newptr->hashcheck1 = hashcheck1;
  SStrCopySafe(newptr->filename, filename);
  newptr->inHashTable = inHashTable;
}


const char *HashToName (unsigned hash0, unsigned hash1)
{
  const char *name = 0;

  unsigned slot = hash0 & 0x3FF;
  for (FILENAME *curr = s_filenamelist[slot].Head(), *currnext_node = NULL; LIST_IS_TERM(curr) ? 0 : (currnext_node = s_filenamelist[slot].RawNext(curr), 1); curr = currnext_node) {
    if (curr->hashcheck0 == hash0 && curr->hashcheck1 == hash1) {
      name = curr->filename;
      curr->inHashTable = true;
    } }

  return name;
}

void ClearFilenameHash ()
{
  for (unsigned slot = 0; slot < 0x400; ++slot)
    s_filenamelist[slot].Clear();
}


void AddBlockFilename (const char *filename, unsigned block)
{
  unsigned hashcheck0 = Hashes::Hash((const char *)&block, Hashes::HASH_CHECK0);
  unsigned slot = hashcheck0 & 0x3FF;
  BLOCKFILENAME *newptr = s_blocknamelist[slot].NewNode(2);
  newptr->block = block;
  SStrCopySafe(newptr->filename, filename);
}


const char *BlockToName (unsigned block)
{
  const char *name = 0;

  unsigned hashcheck0 = Hashes::Hash((const char *)&block, Hashes::HASH_CHECK0);
  unsigned slot = hashcheck0 & 0x3FF;
  for (BLOCKFILENAME *curr = s_blocknamelist[slot].Head(), *currnext_node = NULL; LIST_IS_TERM(curr) ? 0 : (currnext_node = s_blocknamelist[slot].RawNext(curr), 1); curr = currnext_node) {
    if (curr->block == block)
      name = curr->filename;
  }
  return name;
}

void ClearBlockHash ()
{
  for (unsigned slot = 0; slot < 0x400; ++slot)
    s_blocknamelist[slot].Clear();
}


void AddBlockoffsetBlock (unsigned block, unsigned blockoffset)
{
  unsigned hashcheck0 = Hashes::Hash((const char *)&blockoffset, Hashes::HASH_CHECK0);
  unsigned slot = hashcheck0 & 0x3FF;
  BLOCKOFFSET *newptr = s_blockoffsetlist[slot].NewNode(2);
  newptr->blockoffset = blockoffset;
  newptr->block = block;
}


unsigned BlockoffsetToBlock (unsigned blockoffset)
{
  unsigned block = 0xFFFFFFFF;

  unsigned hashcheck0 = Hashes::Hash((const char *)&block, Hashes::HASH_CHECK0);
  unsigned slot = hashcheck0 & 0x3FF;
  for (BLOCKOFFSET *curr = s_blockoffsetlist[slot].Head(), *currnext_node = NULL; LIST_IS_TERM(curr) ? 0 : (currnext_node = s_blockoffsetlist[slot].RawNext(curr), 1); curr = currnext_node) {
    if (curr->blockoffset == blockoffset)
      block = curr->block;
  }
  return block;
}

void ClearBlockoffsetHash ()
{
  for (unsigned slot = 0; slot < 0x400; ++slot)
    s_blockoffsetlist[slot].Clear();
}











void DumpArchiveHeader (ARCHIVE *archive)
{

  switch (s_disasm) {
    case 0:  DumpArchiveHeader_v0(archive); break;
    case 1:  DumpArchiveHeader_v1(archive); break;
    default: printf("No mode %d handler for DumpArchiveHeader\n", s_disasm);
  }
}

void DumpArchiveHeader_v0 (ARCHIVE *archive)
{
  DumpFileInformation(archive);

  printf("\nHEADER\n\n"
         "  Starting location:  %u\n"
         "  Archive size:       %uk\n"
         "  Version:            %u\n"
         "  Sector size:        %u bytes\n"
         "  Hash table size:    %u entries\n"
         "  Block table size:   %u entries\n\n\n",
         archive->startinglocation,
         archive->header->archivesize / 1024,
         archive->header->version,
         archive->sectorsize,
         archive->header->hashcount,
         archive->header->blockcount);
  if (archive->header->headersize != sizeof(ARCHIVEHEADER))
    AddError("Invalid header size");
  if (archive->header->version)
    AddError("Invalid archive version");
  if (archive->sectorsize > 0x1000)
    AddError("Invalid sector size");
  if (archive->header->hashcount & (archive->header->hashcount - 1))
    AddError("Hash table size is not a power of two");
}

void DumpArchiveHeader_v1 (ARCHIVE *archive)
{

  if (!s_section[SHOW_ARCHIVEINFO])
    return;

  printf("--------------------------------------\n"
         "    ARCHIVE HEADER\n"
         "--------------------------------------\n\n");



  DumpFileInformation(archive);



  printf("\nARCHIVEHEADER located at %08X\n", archive->startinglocation);
  printf("  %2d  signature    = %08X\n", offsetof(ARCHIVEHEADER, signature), archive->header->signature);
  printf("  %2d  headersize   = %d\n", offsetof(ARCHIVEHEADER, headersize), archive->header->headersize);
  printf("  %2d  archivesize  = %d\n", offsetof(ARCHIVEHEADER, archivesize), archive->header->archivesize);
  printf("  %2d  version      = %d\n", offsetof(ARCHIVEHEADER, version), archive->header->version);
  printf("  %2d  sectorsizeid = %d (sector size is %d)\n", offsetof(ARCHIVEHEADER, sectorsizeid), archive->header->sectorsizeid, archive->sectorsize);
  printf("  %2d  hashoffset   = %d\n", offsetof(ARCHIVEHEADER, hashoffset), archive->header->hashoffset);
  printf("  %2d  blockoffset  = %d\n", offsetof(ARCHIVEHEADER, blockoffset), archive->header->blockoffset);
  printf("  %2d  hashcount    = %d\n", offsetof(ARCHIVEHEADER, hashcount), archive->header->hashcount);
  printf("  %2d  blockcount   = %d\n", offsetof(ARCHIVEHEADER, blockcount), archive->header->blockcount);
  printf("\n");

  unsigned hashStart = archive->startinglocation + archive->header->hashoffset;
  unsigned hashEnd = hashStart + archive->header->hashcount * sizeof(HASHENTRY);
  unsigned blockStart = archive->startinglocation + archive->header->blockoffset;
  unsigned blockEnd = blockStart + archive->header->blockcount * sizeof(BLOCKENTRYMPQ);

  printf("Archive occupies  %08X...%08X%s\n",
         archive->startinglocation,
         archive->endinglocation - 1,
         (!archive->startinglocation && archive->endinglocation == archive->archivefilesize) ? " (entire file)" : "");

  printf("Hash table is at  %08X...%08X\n", hashStart, hashEnd - 1);
  printf("Block table is at %08X...%08X\n", blockStart, blockEnd - 1);
  printf("File size is %08X\n", archive->archivefilesize);
  printf("\n");

  if (archive->header->headersize != sizeof(ARCHIVEHEADER))
    AddError("Invalid header size");
  if (archive->header->version)
    AddError("Invalid archive version");
  if (archive->sectorsize > 0x1000)
    AddError("Invalid sector size");
  if (archive->header->hashcount & (archive->header->hashcount - 1))
    AddError("Hash table size is not a power of two");
}

void DumpFileInformation (ARCHIVE *archive)
{
  _FILETIME creationtime, lastaccesstime, lastwritetime;
  _SYSTEMTIME systime;

  GetFileTime((HANDLE)archive->file,
              &creationtime,
              &lastaccesstime,
              &lastwritetime);

  FileTimeToSystemTime(&lastwritetime, &systime);

  wchar_t datestr[64] = L"";
  wchar_t timestr[64] = L"";
  GetDateFormatW(LOCALE_USER_DEFAULT,
                 0,
                 &systime,
                 NULL,
                 datestr,
                 sizeof(datestr) / sizeof(datestr[0]));
  GetTimeFormatW(LOCALE_USER_DEFAULT,
                 0,
                 &systime,
                 NULL,
                 timestr,
                 sizeof(timestr) / sizeof(timestr[0]));
  wprintf(L"%hs\n%ls %ls (UTC)\n",
          archive->archivename,
          datestr,
          timestr);

}












void DumpHashTable (ARCHIVE *archive)
{

  switch (s_disasm) {
    case 0:  DumpHashTable_v0(archive); break;
    case 1:  DumpHashTable_v1(archive); break;
    default: printf("No mode %d handler for DumpHashTable\n", s_disasm);
  }
}

void DumpHashTable_v0 (ARCHIVE *archive)
{
  char lcidbuf[32];
  if (s_summary)
    return;

  printf("HASH TABLE\n\n");


  for (unsigned index = 0;
       index < archive->header->hashcount;
       ++index) {
    printf("%6u  hash=%08x%08x  lang=%-10s  ",
           index,
           archive->hashtable[index].hashcheck[1],
           archive->hashtable[index].hashcheck[0],
           LANGID2str(archive->hashtable[index].languageId,
                      archive->hashtable[index].platformId,
                      lcidbuf));


    if (archive->hashtable[index].block == NOBLOCK)
      printf("free\n");

    else if (archive->hashtable[index].block == DEALLOCATED) {
      printf("deallocated\n");
      if (archive->hashtable[(index + 1) & (archive->header->hashcount - 1)].block == NOBLOCK)
        AddError("Hash slot marked deallocated which should be marked free");
    }

    else {
      const char *name = HashToName(archive->hashtable[index].hashcheck[0],
                                    archive->hashtable[index].hashcheck[1]);

      if (name)
        printf("block=%-7u %s\n", archive->hashtable[index].block, name);
      else
        printf("block=%u\n", archive->hashtable[index].block);

      if (archive->hashtable[index].block >= archive->header->blockcount)
        AddError("Hash slot points to invalid block");
    }
  }
  printf("\n\n");
}

void DumpHashTable_v1 (ARCHIVE *archive)
{

  int unusualCount = 0;
  unsigned timeStart = GetTickCount();
  unsigned usedEntries;
  char lcidbuf[32];
  if (s_section[SHOW_HASHTABLE])
    printf("--------------------------------------\n"
           "    HASH TABLE\n"
           "--------------------------------------\n");


  if (!s_summary && s_section[SHOW_HASHTABLE])
    printf("\nindex  hash              lcid  block  | name\n"
           "-----  ----------------  ----  -----  | -------------\n");



  usedEntries = 0;

  for (unsigned index = 0; index < archive->header->hashcount; ++index) {




    if (archive->hashtable[index].hashcheck[0] == 0xFFFFFFFF && archive->hashtable[index].hashcheck[1] == 0xFFFFFFFF &&
        archive->hashtable[index].languageId == 0xFFFF && archive->hashtable[index].platformId == 0xFF && archive->hashtable[index].block == NOBLOCK)
      continue;


    ++usedEntries;


    if (archive->hashtable[index].block == NOBLOCK)
      ++unusualCount;

    else if (archive->hashtable[index].block == DEALLOCATED) {
      unsigned nextIndex = (index + 1) & (archive->header->hashcount - 1);
      if (archive->hashtable[nextIndex].block == NOBLOCK) {
        AddError("Hash slot marked deallocated which should be marked free");
        ++unusualCount;
      }
    }

    else if (archive->hashtable[index].block >= archive->header->blockcount) {
      AddError("Hash slot points to invalid block");
      ++unusualCount;
    }

    if (s_summary)
      continue;


    if (s_section[SHOW_HASHTABLE])
      printf("%5u  %08x%08x  %4s",
             index,
             archive->hashtable[index].hashcheck[1],
             archive->hashtable[index].hashcheck[0],
             LANGID2id(archive->hashtable[index].languageId,
                       archive->hashtable[index].platformId,
                       lcidbuf));



    if (s_section[SHOW_HASHTABLE]) {
      if (archive->hashtable[index].block == NOBLOCK) {
        printf("\n");
        continue;
      }

      else if (archive->hashtable[index].block == DEALLOCATED) {
        printf("  deallocated\n");
        continue;
      }
      else {

        printf("  %5u", archive->hashtable[index].block);
      }
    }

    const char *name = HashToName(archive->hashtable[index].hashcheck[0],
                                  archive->hashtable[index].hashcheck[1]);


    if (s_section[SHOW_HASHTABLE]) {
      if (!name)
        printf("\n");
      else
        printf("    %s\n", name);
    }


    if (name)
      AddBlockFilename(name, archive->hashtable[index].block);
  }

  if (s_section[SHOW_HASHTABLE]) {
    printf("\n");
    printf("%d entries used out of %d total\n", usedEntries, archive->header->hashcount);
  }

  if (unusualCount)
    printf("%d unusual entries (probably errors)\n", unusualCount);

  if (s_verbose && s_section[SHOW_HASHTABLE]) {
    unsigned timeEnd = GetTickCount();
    unsigned time = timeEnd - timeStart;
    int min = time / 1000 / 60 % 60;
    int sec = time / 1000 % 60;
    int milli = time % 1000;

    printf("Elapsed time %02d:%02d.%03d.\n", min, sec, milli);
  }

  if (s_section[SHOW_HASHTABLE])
    printf("\n");
}

const char *LANGID2str (unsigned short langid, unsigned char platformId, char *langidbuf)
{



  enum {
    L_ZHCN = 2052,
    L_ZHTW = 1028,
  };

  switch (langid) {
    case LANG_NEUTRAL:    return "default";
    case LANG_ENGLISH:    return "English";
    case LANG_FRENCH:     return "French";
    case LANG_GERMAN:     return "German";
    case LANG_SPANISH:    return "Spanish";
    case LANG_PORTUGUESE: return "Portuguese";
    case L_ZHCN:          return "Chinese (Simplified)";
    case L_ZHTW:          return "Chinese (Traditional)";
    case LANG_CHINESE:    return "Chinese";
    case LANG_ITALIAN:    return "Italian";
    case LANG_JAPANESE:   return "Japanese";
    case LANG_KOREAN:     return "Korean";
    case LANG_POLISH:     return "Polish";
    case LANG_VIETNAMESE: return "Vietnamese";

    default:
      sprintf(langidbuf, "%04x", langid);
      break;
  }


  return langidbuf;
}

const char *LANGID2id (unsigned short langid, unsigned char platformId, char *langidbuf)
{



  enum {
    Lang_neutral = 0,
    Lang_deDE    = 1031,
    Lang_enUS    = 1033,
    Lang_esES    = 1034,
    Lang_frFR    = 1036,
    Lang_itIT    = 1040,
    Lang_jaJA    = 1041,
    Lang_koKR    = 1042,
    Lang_plPL    = 1045,
    Lang_ruRU    = 1049,
    Lang_zhCN    = 2052,
    Lang_zhTW    = 1028,
  };


  switch (langid) {
    case Lang_neutral: return "";
    case Lang_enUS:    return "enUS";
    case Lang_frFR:    return "frFR";
    case Lang_deDE:    return "deDE";
    case Lang_esES:    return "esES";
    case Lang_itIT:    return "itIT";
    case Lang_jaJA:    return "jaJP";
    case Lang_koKR:    return "koKR";
    case Lang_plPL:    return "plPL";
    case Lang_ruRU:    return "ruRU";
    case Lang_zhCN:    return "zhCN";
    case Lang_zhTW:    return "zhTW";

    default:
      sprintf(langidbuf, "%04x", langid);
      break;
  }

  return langidbuf;
}















void DumpBlockTable (ARCHIVE *archive)
{

  switch (s_disasm) {
    case 0:  DumpBlockTable_v0(archive); break;
    case 1:  DumpBlockTable_v1(archive); break;
    default: printf("No mode %d handler for DumpBlockTable\n", s_disasm);
  }
}

void DumpBlockTable_v0 (ARCHIVE *archive)
{

  if (s_summary)
    return;

  printf("BLOCK TABLE                                         Date/Time is in UTC\n\n");

  for (unsigned index = 0;
       index < archive->header->blockcount;
       ++index) {
    _SYSTEMTIME systime;
    memset(&systime, 0, sizeof(systime));
    char outstr[256];
    if (archive->blocktable[index].time.dwLowDateTime || archive->blocktable[index].time.dwHighDateTime)
      FileTimeToSystemTime(&archive->blocktable[index].time, &systime);
    printf("%6u  off=%9u  size=%8u  crc=%08x  %02d/%02d/%04d %02d:%02d  ",
           index,
           archive->blocktable[index].blk.offset,
           archive->blocktable[index].blk.sizealloc,
           archive->blocktable[index].crc,
           systime.wMonth,
           systime.wDay,
           systime.wYear,
           systime.wHour,
           systime.wMinute);

    bool valid = ListFlags(outstr, archive->blocktable[index].blk.flags);

    printf("%s\n", outstr);

    if (!valid)
      AddError("Invalid block flags %08x", archive->blocktable[index].blk.flags);
    if (!archive->blocktable[index].blk.sizealloc)
      AddError("Wasted block entry\n");
    CheckOverlaps(archive, index);
  }
  printf("\n\n");
}


namespace Spans {

  struct SPAN {
    unsigned offset;
    unsigned len;
  };
  SPAN             spans[65536];
  unsigned __int64 numSpans;
  inline int SpanCmp (const void *elem1, const void *elem2) {
    unsigned offset1 = *(unsigned *)elem1;
    unsigned offset2 = *(unsigned *)elem2;
    return (offset1 == offset2) ? 0 : ((offset1 < offset2) ? -1 : 1);

  }
}

void DumpBlockTable_v1 (ARCHIVE *archive)
{


  Spans::numSpans = 0;
  int unusualCount = 0;
  unsigned timeStart = GetTickCount();
  int freeBlocks = 0;
  int freeBytes = 0;

  if (s_section[SHOW_BLOCKTABLE])
    printf("--------------------------------------\n"
           "    BLOCK TABLE\n"
           "--------------------------------------\n\n");



  if (!s_summary && s_section[SHOW_BLOCKTABLE])
    printf("block    offset    size  CRC       filetime (UTC)    flags  name\n"
           "-----  --------  ------  --------  ----------------  -----  -------------\n");

  for (unsigned block = 0; block < archive->header->blockcount; ++block) {

    BLOCKENTRY *entry = &archive->blocktable[block];


    if (!s_summary && s_section[SHOW_BLOCKTABLE])
      printf("%5u %9u %7u  ", block, entry->blk.offset, entry->blk.sizealloc);


    if (!s_summary && s_section[SHOW_BLOCKTABLE]) {
      if (entry->crc)
        printf("%08x  ", entry->crc);
      else
        printf("  - - -   ");
    }


    if (!s_summary && s_section[SHOW_BLOCKTABLE]) {
      if (entry->time.dwLowDateTime || entry->time.dwHighDateTime) {

        _SYSTEMTIME systime; memset(&systime, 0, sizeof(systime));
        FileTimeToSystemTime(&entry->time, &systime);
        printf("%04d-%02d-%02d %02d:%02d  ",
               systime.wYear,
               systime.wMonth,
               systime.wDay,
               systime.wHour,
               systime.wMinute);
      }
      else

        printf("    - - - - -     ");
    }



    if (entry->blk.flags & 0x80000000) {

      char outstr[256];

      bool valid = ListFlagsDense(outstr, entry->blk.flags);
      if (!s_summary && s_section[SHOW_BLOCKTABLE])
        printf("%-5s", outstr);

      if (!valid) {
        AddError("Invalid block flags %08x", entry->blk.flags);
        ++unusualCount;
      }


      if (!s_summary && s_section[SHOW_BLOCKTABLE]) {
        const char *name = BlockToName(block);
        if (name)
          printf("  %s", name);
      }
    }

    else {

      if (!s_summary && s_section[SHOW_BLOCKTABLE])
        printf("F");

      ++freeBlocks;
      freeBytes += entry->blk.sizealloc;
    }

    if (!s_summary && s_section[SHOW_BLOCKTABLE])
      printf("\n");

    if (!entry->blk.sizealloc) {
      AddError("Wasted block entry\n");
      ++unusualCount;
    }



    Spans::spans[Spans::numSpans].offset = entry->blk.offset;
    Spans::spans[Spans::numSpans].len = entry->blk.sizealloc;
    ++Spans::numSpans;



    AddBlockoffsetBlock(block, entry->blk.offset);
  }


  CheckOverlaps(archive);

  if (s_section[SHOW_BLOCKTABLE]) {
    printf("\n");
    if (freeBlocks)
      printf("%d free blocks containing %d bytes\n", freeBlocks, freeBytes);
    if (s_summary)
      printf("%d total blocks\n", archive->header->blockcount);
  }

  if (unusualCount)
    printf("%d unusual entries (probably errors)\n", unusualCount);

  if (s_verbose && s_section[SHOW_BLOCKTABLE]) {
    unsigned timeEnd = GetTickCount();
    unsigned time = timeEnd - timeStart;
    int min = time / 1000 / 60 % 60;
    int sec = time / 1000 % 60;
    int milli = time % 1000;

    printf("Elapsed time %02d:%02d.%03d.\n", min, sec, milli);
  }

  if (s_section[SHOW_BLOCKTABLE])
    printf("\n");
}

void CheckOverlaps (ARCHIVE *archive)
{


  if (!Spans::numSpans)
    return;

  qsort(Spans::spans, Spans::numSpans, sizeof(Spans::SPAN), Spans::SpanCmp);


  Spans::spans[Spans::numSpans].offset = Spans::spans[Spans::numSpans - 1].offset + Spans::spans[Spans::numSpans - 1].len;

  for (unsigned loop = 0; loop < Spans::numSpans; ++loop) {

    unsigned start = Spans::spans[loop].offset;
    unsigned len = Spans::spans[loop].len;


    CheckOverlap(start, len, Spans::spans[loop + 1].offset, Spans::spans[loop + 1].len);







    CheckOverlap(start, len, 0, archive->startinglocation + sizeof(ARCHIVEHEADER));




    CheckOverlap(start, len, archive->startinglocation + archive->header->hashoffset, archive->header->hashcount * sizeof(HASHENTRY));




    CheckOverlap(start, len, archive->startinglocation + archive->header->blockoffset, archive->header->blockcount * sizeof(BLOCKENTRYMPQ));




    CheckOverlap(start, len, archive->startinglocation + archive->header->archivesize, 0x7FFFFFFF);



  }
}

void CheckOverlaps (ARCHIVE *archive, unsigned index)
{
  unsigned start = archive->blocktable[index].blk.offset;
  unsigned length = archive->blocktable[index].blk.sizealloc;




  CheckOverlap(start, length, 0, archive->startinglocation + sizeof(ARCHIVEHEADER));



  CheckOverlap(start, length, archive->startinglocation + archive->header->hashoffset, archive->header->hashcount * sizeof(HASHENTRY));



  CheckOverlap(start, length, archive->startinglocation + archive->header->blockoffset, archive->header->blockcount * sizeof(BLOCKENTRYMPQ));



  CheckOverlap(start, length, archive->startinglocation + archive->header->archivesize, 0x7FFFFFFF);




  for (unsigned loop = 0; loop < archive->header->blockcount; ++loop)
    if (loop != index)
      CheckOverlap(start, length, archive->blocktable[loop].blk.offset, archive->blocktable[loop].blk.sizealloc);


}

void CheckOverlap (unsigned start1, unsigned length1, unsigned start2, unsigned length2)
{

  if (start1 < start2 + length2 && start2 < start1 + length1)

    AddError("Block at offset %u length %u overlaps offset %u length %u", start1, length1, start2, length2);




}

bool ListFlags (char *buffer, unsigned flags)
{
  *buffer = 0;
  if (flags & 0x80000000)
    strcat(buffer, "ALLOC ");
  if (flags & 0x100)
    strcat(buffer, "PKWARE ");
  if (flags & 0x200)
    strcat(buffer, "SCOMP ");
  if (flags & 0x10000)
    strcat(buffer, "ENC ");
  if (flags & 0x20000)
    strcat(buffer, "FIXLOC ");
  if (flags & ~File::FLAGSMASK) {
    strcat(buffer, "???");
    return false;
  }
  return true;
}

bool ListFlagsDense (char *buffer, unsigned flags)
{

  if (flags & 0x80000000)
    *buffer++ = 'A';
  if (flags & 0x100)
    *buffer++ = 'P';
  if (flags & 0x200)
    *buffer++ = 'S';
  if (flags & 0x10000)
    *buffer++ = 'E';
  if (flags & 0x20000)
    *buffer++ = 'L';
  *buffer = 0;

  if (flags & ~File::FLAGSMASK) {
    strcpy(buffer, "???");
    return false;
  }

  return true;
}

















void DumpFileData (ARCHIVE *archive)
{

  switch (s_disasm) {
    case 0:  DumpFileData_v0(archive); break;
    case 1:  DumpFileData_v1(archive); break;
    default: printf("No mode %d handler for DumpFileData\n", s_disasm);
  }
}

void DumpFileData_v0 (ARCHIVE *archive)
{

  if (s_summary)
    return;
  if (!s_section[SHOW_FILEDATA])
    return;

  int unusualCount = 0;
  unsigned timeStart = GetTickCount();

  printf("FILE DATA                                     Date/Time is in UTC\n\n");


  _SYSTEMTIME systime = {};
  unsigned offset = archive->startinglocation;
  unsigned length = 0;
  unsigned crc = 0;
  const char *name = 0;
  unsigned block = 0;

  while ((offset += length) < archive->endinglocation) {

    if (!IdSpan(archive, offset, block, length, crc, name, systime))
      ++unusualCount;


    printf("  off=%9u  size=%8u  crc=%08x  %02d/%02d/%04d %02d:%02d  %s",
           offset,
           length,
           crc,
           systime.wMonth,
           systime.wDay,
           systime.wYear,
           systime.wHour,
           systime.wMinute,
           name);


    if (name[0]) {
      printf("\n");
      continue;
    }


    unsigned hashindex = 0xFFFFFFFF;
    for (unsigned loop = 0;
         loop < archive->header->hashcount;
         ++loop)
      if (archive->hashtable[loop].block == block)
        if (hashindex == NOBLOCK)
          hashindex = loop;
        else
          AddError("Multiple hash table entries point to block %u", block);
    if (hashindex == NOBLOCK) {
      printf("ERROR\n");
      AddError("No hash table entry points to block %u", block);
      continue;
    }


    name = HashToName(archive->hashtable[hashindex].hashcheck[0],
                      archive->hashtable[hashindex].hashcheck[1]);



    if (name[0])
      printf("\"%s\"\n", name);
    else

      printf("Unknown File\n");

    unsigned flags;
    unsigned char compMethods[8][4];
    unsigned compSize;
    unsigned uncompSize;

    if (!GetBlockInfo(archive, block, name, flags, compMethods, compSize, uncompSize))
      ++unusualCount;



    if ((flags & 0x10000) && !name[0]) {
      printf("    Encryption:  %s\n", (flags & 0x20000) ? "FixLoc" : "Basic");
      continue;
    }


    if (flags & 0x10000)
      printf("    Encryption:  %s\n", (flags & 0x20000) ? "FixLoc" : "Basic");
    else
      printf("    Encryption:  none\n");


    if (flags & 0x100)
      printf("    Compression: Basic PKWare\n");

    else if (flags & 0x200) {
      printf("    Compression: ");
      bool found = false;

      for (int i = 0; i < sizeof(compMethods) / sizeof(compMethods[0]); ++i) {
        if (compMethods[i][0] == 0xFF)
          break;

        found = true;
        switch (compMethods[i][0]) {
          case 0x01: printf("Huffman"); break;
          case 0x02: printf("Zlib"); break;
          case 0x08: printf("LZW"); break;
          case 0x40: printf("IMA ADPCM mono"); break;
          case 0x80: printf("IMA ADPCM stereo"); break;

          default:
            printf("???\n");
            AddError("Invalid SComp compression type 0x%x", compMethods[i][0]);
            ++unusualCount;
            break;
        }



        unsigned char subtype1 = compMethods[i][1];
        unsigned char subtype2 = compMethods[i][2];

        switch (compMethods[i][0]) {
          case 0x01:
            switch (subtype1) {
              case 1: printf(" (opt for binary)"); break;
              case 2: printf(" (opt for text)"); break;
              case 3: printf(" (opt for executable)"); break;
              case 4: printf(" (opt for KA ADPCM 4)"); break;
              case 5: printf(" (opt for KA ADPCM 6)"); break;
              case 6: printf(" (opt for IMA ADPCM 4)"); break;
              case 7: printf(" (opt for IMA ADPCM 5)"); break;
              case 8: printf(" (opt for IMA ADPCM 6)"); break;
            }
            break;

          case 0x40:
          case 0x80:
            switch (subtype2) {
              case 3: printf(" 4-bit"); break;
              case 4: printf(" 5-bit"); break;
              case 5: printf(" 6-bit"); break;
              case 6: printf(" variable"); break;
            }
            break;
        }


        if (compMethods[i + 1][0] != 0xFF)
          printf(", ");
      }

      if (!found)
        printf("none");

      printf("\n");
    }
    else


      printf("    Compression: none\n");


    if (flags & 0xFF00) {
      if (compSize < uncompSize)
        printf("    Ratio:       %u%%\n", (uncompSize - compSize) * 100 / uncompSize);
      else
        printf("    Ratio:       0%%\n");

    }
  }
  printf("\n");
  if (unusualCount)
    printf("%d unusual entries (probably errors)\n", unusualCount);

  if (s_verbose && s_section[SHOW_FILEDATA]) {
    unsigned timeEnd = GetTickCount();
    unsigned time = timeEnd - timeStart;
    int min = time / 1000 / 60 % 60;
    int sec = time / 1000 % 60;
    int milli = time % 1000;

    printf("Elapsed time %02d:%02d.%03d.\n", min, sec, milli);
  }

  if (s_section[SHOW_FILEDATA])
    printf("\n");
}

void DumpFileData_v1 (ARCHIVE *archive)
{

  if (s_summary)
    return;
  if (!s_section[SHOW_FILEDATA])
    return;

  int unusualCount = 0;
  unsigned timeStart = GetTickCount();

  printf("--------------------------------------\n"
         "    FILE DATA\n"
         "--------------------------------------\n\n");



  _SYSTEMTIME systime = {};
  unsigned offset = archive->startinglocation;
  unsigned length = 0;
  unsigned crc = 0;
  const char *name = 0;
  unsigned block = 0;

  printf("   offset    psize    lsize  CRC       filetime (UTC)    compression  name\n"
         "---------  -------  -------  --------  ----------------  -----------  -------------\n");

  while ((offset += length) < archive->endinglocation) {

    if (!IdSpan(archive, offset, block, length, crc, name, systime))
      ++unusualCount;

    unsigned sizefile = length;
    if (block != NOBLOCK)
      sizefile = archive->blocktable[block].blk.sizefile;


    printf("%9u %8u %8u  %08x  %04d-%02d-%02d %02d:%02d  ",
           offset,
           length,
           sizefile,
           crc,
           systime.wYear,
           systime.wMonth,
           systime.wDay,
           systime.wHour,
           systime.wMinute);


    if (name[0]) {
      printf("             %s\n", name);
      continue;
    }


    unsigned hashindex = 0xFFFFFFFF;
    for (unsigned loop = 0;
         loop < archive->header->hashcount;
         ++loop)
      if (archive->hashtable[loop].block == block)
        if (hashindex == NOBLOCK)
          hashindex = loop;
        else
          AddError("Multiple hash table entries point to block %u", block);
    if (hashindex == NOBLOCK) {
      printf("ERROR\n");
      AddError("No hash table entry points to block %u", block);
      continue;
    }


    name = HashToName(archive->hashtable[hashindex].hashcheck[0],
                      archive->hashtable[hashindex].hashcheck[1]);








    unsigned flags;
    unsigned char compMethods[8][4];
    unsigned compSize;
    unsigned uncompSize;

    if (!GetBlockInfo(archive, block, name, flags, compMethods, compSize, uncompSize))
      ++unusualCount;



    if ((flags & 0x10000) && !name[0]) {
      printf("%s          **UNKNOWN FILE **\n", (flags & 0x20000) ? "F" : "B");


      continue;
    }


    if (flags & 0x10000)
      printf("%s ", (flags & 0x20000) ? "F" : "B");
    else
      printf("  ");


    if (flags & 0x100)
      printf("P          ");

    else if (flags & 0x200) {
      char compStr[32];

      sprintf(compStr, "S=");
      bool found = false;

      for (int i = 0; i < sizeof(compMethods) / sizeof(compMethods[0]); ++i) {
        if (compMethods[i][0] == 0xFF)
          break;

        found = true;
        switch (compMethods[i][0]) {
          case 0x01: strcat(compStr, "H"); break;
          case 0x02: strcat(compStr, "Z"); break;
          case 0x08: strcat(compStr, "L"); break;
          case 0x40: strcat(compStr, "M"); break;
          case 0x80: strcat(compStr, "S"); break;

          default:
            strcat(compStr, "???\n");
            AddError("Invalid SComp compression type 0x%x", compMethods[i][0]);
            ++unusualCount;
            break;
        }



        unsigned char subtype1 = compMethods[i][1];
        unsigned char subtype2 = compMethods[i][2];

        switch (compMethods[i][0]) {
          case 0x01:
            switch (subtype1) {
              case 1: strcat(compStr, ".B "); break;
              case 2: strcat(compStr, ".T "); break;
              case 3: strcat(compStr, ".E "); break;
              case 4: strcat(compStr, ".K4"); break;
              case 5: strcat(compStr, ".K6"); break;
              case 6: strcat(compStr, ".I4"); break;
              case 7: strcat(compStr, ".I5"); break;
              case 8: strcat(compStr, ".I6"); break;
            }
            break;

          case 0x40:
          case 0x80:
            switch (subtype2) {
              case 3: strcat(compStr, "4"); break;
              case 4: strcat(compStr, "5"); break;
              case 5: strcat(compStr, "6"); break;
              case 6: strcat(compStr, "V"); break;
            }
            break;
        }


        if (compMethods[i + 1][0] != 0xFF)
          strcat(compStr, ",");
      }

      if (!found)
        strcat(compStr, "none!");

      printf("%-9s", compStr);
    }
    else


      printf("         ");









    if (name)
      printf("  %s", name);
    printf("\n");
  }

  printf("\n");
  if (unusualCount)
    printf("%d unusual entries (probably errors)\n", unusualCount);

  if (s_verbose && s_section[SHOW_FILEDATA]) {
    unsigned timeEnd = GetTickCount();
    unsigned time = timeEnd - timeStart;
    int min = time / 1000 / 60 % 60;
    int sec = time / 1000 % 60;
    int milli = time % 1000;

    printf("Elapsed time %02d:%02d.%03d.\n", min, sec, milli);
  }

  if (s_section[SHOW_FILEDATA])
    printf("\n");
}






bool IdSpan (ARCHIVE *archive, unsigned offset, unsigned &block, unsigned &length, unsigned &crc, const char *&name, _SYSTEMTIME &systime)
{
  bool success = true;

  block = 0xFFFFFFFF;
  length = 0;
  crc = 0;
  name = 0;
  memset(&systime, 0, sizeof(systime));


  if (offset == archive->startinglocation) {
    name = "++ Archive Header ++";
    length = sizeof(ARCHIVEHEADER);
    return true;
  }


  else if (offset == archive->startinglocation + archive->header->hashoffset) {
    name = "++ Hash Table ++";
    length = archive->header->hashcount * sizeof(HASHENTRY);
    return true;
  }


  else if (offset == archive->startinglocation + archive->header->blockoffset) {
    name = "++ Block Table ++";
    length = archive->header->blockcount * sizeof(BLOCKENTRYMPQ);
    return true;
  }



  block = BlockoffsetToBlock(offset);
  if (block != NOBLOCK) {
    BLOCKENTRY *entry = &archive->blocktable[block];
    length = entry->blk.sizealloc;
    crc = entry->crc;

    memset(&systime, 0, sizeof(systime));
    if (entry->time.dwLowDateTime || entry->time.dwHighDateTime)
      FileTimeToSystemTime(&entry->time, &systime);
  }
  else {

    for (unsigned loop = 0; loop < archive->header->blockcount; ++loop) {
      BLOCKENTRY *entry = &archive->blocktable[loop];
      if (entry->blk.offset == offset && entry->blk.sizealloc > length) {
        block = loop;
        length = entry->blk.sizealloc;
        crc = entry->crc;
        memset(&systime, 0, sizeof(systime));
        if (entry->time.dwLowDateTime || entry->time.dwHighDateTime)
          FileTimeToSystemTime(&entry->time, &systime);
      }
    }
  }

  if (block != NOBLOCK) {
    if (archive->blocktable[block].blk.flags & 0x80000000)
      name = "";
    else
      name = "++ Free Space ++";
  }
  else {

    name = "NO DESCRIPTION";
    unsigned next = archive->header->archivesize;
    for (unsigned loop = 0; loop < archive->header->blockcount; ++loop)
      if (archive->blocktable[loop].blk.offset > offset &&
          archive->blocktable[loop].blk.offset < next)
        next = archive->blocktable[loop].blk.offset;
    length = next - offset;
    crc = 0;
    memset(&systime, 0, sizeof(systime));
    AddError("No block table entry describing offset %u length %u", offset, length);
    success = false;
  }

  return success;
}







bool GetBlockInfo (ARCHIVE *archive, unsigned block, const char *name, unsigned &flags, unsigned char compMethods[8][4], unsigned &compSize, unsigned &uncompSize)
{
  bool success = true;
  BLOCKENTRY *blockptr = &archive->blocktable[block];
  flags = blockptr->blk.flags;


  if ((blockptr->blk.flags & 0x10000) && !name[0])
    return true;

  unsigned  key;
  unsigned  startoffset;
  unsigned  sectors;
  unsigned *sectoroffsettable;


  Storm::Mopaq::File::SetupDecryption(archive,
                                      name,
                                      block,
                                      key,
                                      startoffset,
                                      sectors,
                                      sectoroffsettable);

  if (SErrGetLastError() == 0x85100083) {
    AddError("File \"%s\" has an invalid sector offset table", name);
    success = false;
  }


  unsigned sector = (sectors >= 2) ? 1 : 0;

  unsigned bytes;

  MpqImpl::DecryptSector(archive,
                         block,
                         key,
                         startoffset,
                         sectoroffsettable,
                         sector,
                         &bytes);



  if (blockptr->blk.flags & 0x200) {
    int nComp = -1;
    unsigned decompbytes = (sector + 1 == sectors) ? (blockptr->blk.sizefile & (archive->sectorsize - 1))
                                                   : archive->sectorsize;

    for (unsigned char bit = 1; bit && bytes < decompbytes; bit <<= 1) {

      unsigned char comptypes = *archive->sectorbuffer;
      if (!(comptypes & bit))
        continue;
      ++nComp;


      compMethods[nComp][0] = bit;



      unsigned char subtype1 = *(archive->sectorbuffer + 1);
      unsigned char subtype2 = *(archive->sectorbuffer + 2);

      compMethods[nComp][1] = subtype1;
      compMethods[nComp][2] = subtype2;




      if (comptypes & ~bit) {
        *archive->sectorbuffer = bit;
        unsigned long destbytes = decompbytes;
        SCompDecompress(archive->sectorbuffer + 1,
                        &destbytes,
                        archive->sectorbuffer,
                        bytes);

        bytes = destbytes + 1;
        *archive->sectorbuffer = comptypes & ~bit;
      }
      else
        break;
    }

    compMethods[nComp + 1][0] = 0xFF;
  }


  if (blockptr->blk.flags & 0xFF00) {
    compSize = blockptr->blk.sizealloc;
    uncompSize = blockptr->blk.sizefile;
  }


  SMemFree(sectoroffsettable, __FILE__, __LINE__, 0);

  return success;
}


void AddError (const char *format, ...)
{
  char *arglist;
  va_start(arglist, format);
  ERRORREC *newnode = s_errorlist.NewNode(2);
  vsprintf(newnode->string, format, arglist);
  va_end(arglist);
  printf("  ERROR: %s\n", newnode->string);
}

void DumpErrors ()
{
  if (!s_errorlist.Head())
    return;
  printf("ERROR SUMMARY\n\n");
  for (ERRORREC *curr = s_errorlist.Head(), *currnext_node = NULL; LIST_IS_TERM(curr) ? 0 : (currnext_node = s_errorlist.RawNext(curr), 1); curr = currnext_node) {
    printf("  ERROR: %s\n", curr->string);
    s_errorlist.DeleteNode(curr);
  }
  CheckListfile();
  printf("\n\n");
}


void CheckListfile ()
{
  for (unsigned slot = 0;
       slot < 0x400;
       ++slot)
    for (FILENAME *curr = s_filenamelist[slot].Head(), *currnext_node = NULL; LIST_IS_TERM(curr) ? 0 : (currnext_node = s_filenamelist[slot].RawNext(curr), 1); curr = currnext_node) {
      if (!curr->inHashTable)
        printf("  ERROR: File not in hash table: %s\n", curr->filename);
    }
}

}  // namespace MoDump
