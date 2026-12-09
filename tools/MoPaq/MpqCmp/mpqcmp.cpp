#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <stdarg.h>
#include <assert.h>
#include <storm.h>
#include <StormStartup.h>


























































enum STATUS_MSG {
  OK,
  DIFF,
  ENCRYPT,
  FILEFAIL1,
  FILEFAIL2,
  ARCHFAIL1,
  ARCHFAIL2,
  READFAIL1,
  READFAIL2,
  PTRFAIL,
  MEMFAIL,
};

const char *s_statusMsg[] = {
  "ok",
  "DIFFERENT",
  "ENCRYPTED",
  "ERR: FILE1",
  "ERR: FILE2",
  "ERR: ARCHIVE1",
  "ERR: ARCHIVE2",
  "ERR: READ1",
  "ERR: READ2",
  "ERR: POINTER",
  "ERR: MEMORY",
  "ERR: UNKNOWN",
};

static char s_Banner[] = "MpqCmp 4.09, " __DATE__ ", Compares two MPQ files.\n"
                         "Copyright (C) 1996-2003, Blizzard Entertainment.  All rights reserved.\n\n";
static char s_Usage[] =
  "Compare two MPQ files.\n"
  "  mpqcmp {options} mpq1 mpq2\n"
  "    -c[+|-]        enable/disable CRC based comparisons [default = on]\n"
  "    -d[+|-]        diff output [default = on]\n"
  "    -[h|?]         show help\n"
  "    -o             obese output\n"
  "    -r[+|-]        recursive (compare mopaqs inside mopaqs [default = on]\n"
  "    -v             verbose output\n"
  "    -l <listfile>  manually specify listfile (deprecated)\n"
  "\n"
  "For best results, mpq1=old mpq2=new (where this makes sense)\n"
  "If no listfile is specified, internal listfiles from mpq1 and mpq2 are used\n";

static char      buf1[4096];
static char      buf2[4096];
static bool      s_usecrc    = true;
static bool      s_diffout   = true;
static bool      s_verbose;
static bool      s_recursive = true;
static unsigned *s_hashsource;

struct _ARCHIVEHEADER {
  unsigned       signature;
  unsigned       headersize;
  unsigned       filesize;
  unsigned short version;
  unsigned short sectorsizeid;
  unsigned       hashoffset;
  unsigned       blockoffset;
  unsigned       hashcount;
  unsigned       blockcount;
};

struct _HASHENTRY {
  unsigned      hashcheck[2];
  unsigned long lcid;
  unsigned      block;
};

struct _BLOCKENTRY {
  unsigned offset;
  unsigned sizealloc;
  unsigned sizefile;
  unsigned flags;
};






struct _HASHTABLE {
  unsigned    dwHashTblEntries;
  unsigned    dwHashTblSize;
  unsigned    dwHashOffset;
  _HASHENTRY *pHashTbl;
  _HASHENTRY *pHashTblEnd;
};

struct _BLOCKTABLE {
  unsigned     dwBlockTblEntries;
  unsigned     dwBlockTblSize;
  unsigned     dwBlockOffset;
  _BLOCKENTRY *pBlockTbl;
  _BLOCKENTRY *pBlockTblEnd;
};



struct NAMEHASH {
  const char *fn;
  _HASHENTRY  he;
};










static void InitializeHashSource (unsigned seed) {
  if (!s_hashsource)
    s_hashsource = (unsigned *)malloc(0x1400);
  for (int loop1 = 0; loop1 < 0x100; loop1++)
    for (int loop2 = 0; loop2 < 5; loop2++) {
      seed = (seed * 125 + 3) % 0x2AAAAB;
      unsigned rand1 = seed & 0xFFFF;
      seed = (seed * 125 + 3) % 0x2AAAAB;
      unsigned rand2 = seed & 0xFFFF;
      *(s_hashsource + (loop2 << 8) + loop1) = (rand1 << 16) | rand2;
    }
}

static unsigned Hash (const char *filename, int hashtype) {
  unsigned result = 0x7FED7FED;
  unsigned adjust = 0xEEEEEEEE;

  int stringLen = 0;

  while (filename && *filename) {
    char origchar = (char)toupper(*filename++);
    result = (result + adjust) ^ *(s_hashsource + (hashtype << 8) + origchar);
    adjust += origchar + result + (adjust << 5) + 3;

    stringLen++;
    assert(stringLen < 256);

  }
  return result;
}

static void Decrypt (unsigned *data, unsigned bytes, unsigned key) {
  unsigned adjust = 0xEEEEEEEE;
  unsigned iter   = bytes >> 2;
  while (iter--) {
    adjust += *(s_hashsource + 0x400 + (key & 0xFF));
    *data ^= adjust + key; adjust += *data++ + (adjust << 5) + 3;
    key = (key >> 11) | (((key << 21) ^ 0xFFE00000) + 0x11111111);
  }
}






bool gettables (FILE *fp, unsigned fileOffset, unsigned fileSize, unsigned &offset, _HASHTABLE *hash, _BLOCKTABLE *block) {
  _ARCHIVEHEADER arch;
  int            len;
  bool           ret = false;

  if (fp) {

    len = fileSize;


    offset = fileOffset;
    while (len >= 0x20) {
      fseek(fp, offset, SEEK_SET);

      if (fread(&arch, 1, sizeof(arch), fp) != sizeof(arch))
        break;
      if (arch.signature == 0x1A51504D) {
        if (arch.version > 0)
          break;

        hash->dwHashTblEntries = arch.hashcount;
        hash->dwHashTblSize    = arch.hashcount * sizeof(_HASHENTRY);
        hash->dwHashOffset     = arch.hashoffset;
        hash->pHashTbl         = (_HASHENTRY *)malloc(hash->dwHashTblSize);
        hash->pHashTblEnd      = hash->pHashTbl + hash->dwHashTblEntries;

        block->dwBlockTblEntries = arch.blockcount;
        block->dwBlockTblSize    = arch.blockcount * sizeof(_BLOCKENTRY);
        block->dwBlockOffset     = arch.blockoffset;
        block->pBlockTbl         = (_BLOCKENTRY *)malloc(block->dwBlockTblSize);
        block->pBlockTblEnd      = block->pBlockTbl + block->dwBlockTblEntries;

        if (hash->pHashTbl) {
          fseek(fp, offset + hash->dwHashOffset, SEEK_SET);

          if (fread(hash->pHashTbl, 1, hash->dwHashTblSize, fp) != hash->dwHashTblSize) {
            free(hash->pHashTbl);
            hash->pHashTbl = NULL;
            break;
          }
          Decrypt((unsigned *)hash->pHashTbl, hash->dwHashTblSize, Hash("(hash table)", 3));
        }


        if (block->pBlockTbl) {
          fseek(fp, offset + block->dwBlockOffset, SEEK_SET);

          if (fread(block->pBlockTbl, 1, block->dwBlockTblSize, fp) != block->dwBlockTblSize) {
            free(block->pBlockTbl);
            block->pBlockTbl = NULL;
            break;
          }
          Decrypt((unsigned *)block->pBlockTbl, block->dwBlockTblSize, Hash("(block table)", 3));
        }


        if (hash->pHashTbl && block->pBlockTbl)
          ret = true;
        else {
          if (block->pBlockTbl) {
            free(block->pBlockTbl);
            block->pBlockTbl = NULL;
          }
          if (hash->pHashTbl) {
            free(hash->pHashTbl);
            hash->pHashTbl = NULL;
          }
        }
        break;
      }
      offset += 0x200;
      len    -= 0x200;
    }
  }
  if (!ret) {
    memset(hash, 0, sizeof(*hash));
    memset(block, 0, sizeof(*block));
  }
  return ret;
}






int compare (HSARCHIVE arch1, HSARCHIVE arch2, char *fnFile, bool usecrc) {
  HSFILE   file1, file2;
  unsigned len, desired;
  DWORD    actual;
  int      ret = OK;

  if (SFileOpenFileEx(arch1, fnFile, 0, &file1)) {
    if (SFileOpenFileEx(arch2, fnFile, 0, &file2)) {

      len     = SFileGetFileSize(file1, NULL);
      desired = SFileGetFileSize(file2, NULL);
      if (len == desired) {
        if (usecrc) {


          unsigned srccrc  = SFileGetFileCrc(file1);
          unsigned destcrc = SFileGetFileCrc(file2);

          if (srccrc && destcrc) {
            if (srccrc != destcrc)

              ret = DIFF;
          }
          else

            usecrc = false;
        }
        if (!usecrc)

          while (len > 0) {

            desired = min(0x1000, len);
            if (!SFileReadFile(file1, buf1, desired, &actual, NULL)) {

              ret = READFAIL1;
              break;
            }
            if (desired != actual) {

              ret = READFAIL1;
              break;
            }
            if (!SFileReadFile(file2, buf2, desired, &actual, NULL)) {

              ret = READFAIL2;
              break;
            }
            if (desired != actual) {

              ret = READFAIL2;
              break;
            }
            if (!memcmp(buf1, buf2, desired))
              len -= desired;
            else {

              ret = DIFF;
              break;
            }
          }
      }
      else

        ret = DIFF;
      SFileCloseFile(file2);
    }
    else
      ret = FILEFAIL2;
    SFileCloseFile(file1);
  }
  else
    ret = FILEFAIL1;
  return ret;
}











int compare (FILE *fp1, FILE *fp2, unsigned off1, unsigned off2, _BLOCKENTRY *be1, _BLOCKENTRY *be2, char *fn) {
  unsigned key1, key2;
  int      len, desired;
  int      ret = OK;


  if (be1 && be2) {
    if (fn) {
      key1 = Hash(fn, 3);
      key2 = Hash(fn, 3);
      if (be1->flags & 0x20000)
        key1 = (key1 + be1->offset) ^ be1->sizefile;
      if (be2->flags & 0x20000)
        key2 = (key2 + be2->offset) ^ be2->sizefile;
    }

    len     = be1->sizealloc;
    desired = be2->sizealloc;

    if (len == desired) {
      fseek(fp1, off1 + be1->offset, SEEK_SET);
      fseek(fp2, off2 + be2->offset, SEEK_SET);

      while (len > 0) {

        desired = min(0x1000, len);
        if ((int)fread(buf1, 1, desired, fp1) != desired) {

          ret = READFAIL1;
          break;
        }
        if ((int)fread(buf2, 1, desired, fp2) != desired) {

          ret = READFAIL2;
          break;
        }
        if (!memcmp(buf1, buf2, desired))
          len -= desired;
        else {

          ret = DIFF;
          break;
        }
      }

    }
    else

      ret = DIFF;
  }
  else
    ret = PTRFAIL;
  return ret;
}


static bool s_NextLine (char *fileBase, unsigned fileSize, char **curFilePtr, char *buf, unsigned bufSize) {


  if (*curFilePtr >= fileBase + fileSize)
    return false;

  char *nline = strpbrk(*curFilePtr, "\r\n");
  if (!nline)
    nline = fileBase + fileSize;
  else
    nline += strspn(nline, "\r\n");

  size_t lineSize = min((int)bufSize - 1, nline - *curFilePtr);
  strncpy(buf, *curFilePtr, lineSize);
  buf[lineSize] = 0;

  *curFilePtr = nline;
  return true;
}


enum {
  BAD_ENTRY,
  COMMENT_ENTRY,
  PATH_ENTRY,
  FILE_ENTRY,
};

static int s_ParseLine (const char *buf, char *path, unsigned pathBufSize, char *file, unsigned fileBufSize) {
  char *p;


  if (buf[0] == '*' || buf[0] == '+')
    return COMMENT_ENTRY;



  else if (buf[0] == '=') {
    const char *b = buf;
    while (isspace(*++b))
      ;
    SStrCopySafe(path, b, pathBufSize);
    p = path + strlen(path);
    while (p > path && isspace(*--p))
      ;
    p[1] = 0;
    printf("Setting path to %s\n", path);
    return PATH_ENTRY;
  }


  else if (buf[0] && !isspace(buf[0])) {


    if (path[0])
      buf += strlen(path) + 1;

    SStrCopySafe(file, buf, fileBufSize);


    p = file + strlen(file);
    while (isspace(*--p))
      --p;
    p[1] = 0;
    return FILE_ENTRY;
  }

  return BAD_ENTRY;
}



class MpqCmp {
public:
  char *s_mpq1Name;
  char *s_mpq2Name;
  char *s_subMpqName;
  char *s_listName;

  HSARCHIVE arch1;
  HSARCHIVE arch2;

  _HASHTABLE  s_hash[2];
  _BLOCKTABLE s_block[2];

  int totalCount;
  int diffCount;
  int addCount;
  int delCount;
  int unknownCount;



  struct Buf {
    char *buf;
    int   bufMax;
    int   bufPos;

    Buf();
    ~Buf();
    void Resize(const int newSize);
    void Write(const char *fmt, ...);
  };
  Buf subMpqList;
  Buf changeList;

  MpqCmp();
  ~MpqCmp();
  void s_ScanListFile(char *listFile, unsigned listFileSize, int source);
  void mpqcmp(char *_mpq1, char *_mpq2, char *_sub1, char *_list);
};




MpqCmp::Buf::Buf () {
  buf    = NULL;
  bufMax = 0;
  bufPos = 0;
}

MpqCmp::Buf::~Buf () {
  if (buf)
    SMemFree(buf, __FILE__, __LINE__, 0);
}

void MpqCmp::Buf::Resize (const int newSize) {
  bufMax = newSize;
  buf    = (char *)SMemReAlloc(buf, bufMax, __FILE__, __LINE__, 8);
}

void MpqCmp::Buf::Write (const char *fmt, ...) {


  if (!buf)
    Resize(1024);
  else if (bufPos + 1024 > bufMax)
    Resize(bufMax * 8);


  va_list args;
  va_start(args, fmt);
  bufPos += _vsnprintf(buf + bufPos, bufMax - bufPos, fmt, args);
  va_end(args);
}



MpqCmp::MpqCmp () {
  s_mpq1Name   = NULL;
  s_mpq2Name   = NULL;
  s_subMpqName = NULL;
  s_listName   = NULL;

  arch1 = NULL;
  arch2 = NULL;

  totalCount   = 0;
  diffCount    = 0;
  addCount     = 0;
  delCount     = 0;
  unknownCount = 0;
}

MpqCmp::~MpqCmp () {
}




void MpqCmp::s_ScanListFile (char *listFile, unsigned listFileSize, int source) {
  const char   *text;
  char          path[256] = "";
  const char   *p;
  int           index;
  _HASHENTRY    entry;
  int           j, first, ncurr;
  _HASHTABLE   *h1;
  _BLOCKTABLE  *b1;
  _HASHENTRY   *he1;
  _BLOCKENTRY  *be1;

  char report1Name[256];
  char report2Name[256];


  SStrPrintf(report1Name, sizeof(report1Name), "%s%s%s", s_mpq1Name, s_subMpqName ? ":" : "", s_subMpqName);
  SStrPrintf(report2Name, sizeof(report2Name), "%s%s%s", s_mpq2Name, s_subMpqName ? ":" : "", s_subMpqName);

  if (!listFile)
    return;

  char *pList     = listFile;
  bool  didHeader = s_subMpqName ? false : true;


  while (1) {


    char buf[256];
    if (!s_NextLine(listFile, listFileSize, &pList, buf, sizeof(buf)))
      break;


    char file[256];
    int  entryType = s_ParseLine(buf, path, sizeof(path), file, sizeof(file));


    if (entryType == FILE_ENTRY) {

      index              = Hash(file, 0);
      entry.hashcheck[0] = Hash(file, 1);
      entry.hashcheck[1] = Hash(file, 2);
      entry.lcid         = 0;
      entry.block        = 0;



      char *suffix  = NULL;
      int   nSuffix = strlen(file);
      if (nSuffix > 4) {
        nSuffix -= 4;
        if (file[nSuffix] == '.')
          suffix = &file[nSuffix + 1];
      }


      bool inHash[2] = {true, true};
      for (ncurr = 0; ncurr < 2; ncurr++) {


        h1 = &s_hash[ncurr];
        b1 = &s_block[ncurr];
        if (h1->pHashTbl) {


          j     = index & (h1->dwHashTblEntries - 1);
          first = j;
          do {
            he1 = &h1->pHashTbl[j];



            if (he1->block != 0xFFFFFFFE && he1->hashcheck[0] == entry.hashcheck[0] && he1->hashcheck[1] == entry.hashcheck[1] && he1->lcid == entry.lcid) {



              be1 = &b1->pBlockTbl[he1->block];
              if ((be1->flags & 0xFF00) && suffix) {









                if (!_stricmp(suffix, "MPQ") || !_stricmp(suffix, "SMK") || !_stricmp(suffix, "BIK") || !_stricmp(suffix, "AVI") || !_stricmp(suffix, "GIF") || !_stricmp(suffix, "JPG") || !_stricmp(suffix, "MP3") || !_stricmp(suffix, "DCC") || !_stricmp(suffix, "W3M") || !_stricmp(suffix, "W3X")) {

                  if (!s_diffout) {
                    if (!didHeader) {
                      printf("\nDifferences in %s\n", s_subMpqName);
                      didHeader = true;
                    }
                    printf("WARN: %s in %s is compressed\n", file, ncurr == 0 ? s_mpq1Name : s_mpq2Name);
                  }
                }
              }


              if (he1->block == 0xFFFFFFFF)
                inHash[ncurr] = false;



              he1->block = 0xFFFFFFFF;
              first = -1;
              break;
            }

            j = ++j & (h1->dwHashTblEntries - 1);

          } while (j != first);

          if (j == first) {
            inHash[ncurr] = false;

            if (!s_diffout && (!source || ncurr + 1 != source)) {
              if (!didHeader) {
                printf("\nDifferences in %s\n", s_subMpqName);
                didHeader = true;
              }
              text = "ERR: Could not find %s in %s hash table\n";
              printf(text, file, ncurr == 0 ? s_mpq1Name : s_mpq2Name);
              fprintf(stderr, text, file, ncurr == 0 ? s_mpq1Name : s_mpq2Name);
            }
          }
        }
      }



      if (inHash[0] || inHash[1] || !source) {
        int cmpType = compare(arch1, arch2, file, s_usecrc);
        cmpType = min((size_t)cmpType, sizeof(s_statusMsg) / sizeof(s_statusMsg[0]) - 1);

        if (!s_diffout) {
          text = "Comparing %-55s %s %s\n";
          p    = s_statusMsg[cmpType];
          if (!didHeader) {
            printf("\nDifferences in %s\n", s_subMpqName);
            didHeader = true;
          }
          printf(text, file, p, "");
          if (p != s_statusMsg[0])
            fprintf(stderr, text, file, p, "");
        }
        else {

          totalCount++;
          if (cmpType == OK)
            ;
          else {
            diffCount++;
            if (!didHeader) {
              changeList.Write("\n== %s: Differences ==\n", s_subMpqName);
              didHeader = true;
            }
            if (cmpType == DIFF) {



              if (!s_subMpqName && suffix && s_recursive && (!_stricmp(suffix, "MPQ") || !_stricmp(suffix, "W3M") || !_stricmp(suffix, "W3X"))) {



                subMpqList.Write("%s\r\n", file);
                if (s_verbose)
                  printf("Will recurse into %s\n", file);
              }
              else
                changeList.Write("D %s\n", file);

            }
            else if (cmpType == FILEFAIL1) {
              addCount++;
              changeList.Write("+ %s\n", file);
            }
            else if (cmpType == FILEFAIL2) {
              delCount++;
              changeList.Write("- %s\n", file);
            }
            else
              changeList.Write("* %s %s\n", file, s_statusMsg[cmpType]);
          }
        }
      }
    }
  }
}




void MpqCmp::mpqcmp (char *_mpq1, char *_mpq2, char *_sub1, char *_list) {
  s_mpq1Name   = _mpq1;
  s_mpq2Name   = _mpq2;
  s_subMpqName = _sub1;
  s_listName   = _list;

  const char *text;

  if (s_subMpqName && s_verbose)
    printf("\nComparing nested archive %s\n", s_subMpqName);

  if (s_verbose)
    printf("Getting listfile(s)\n");


  char *listFiles[3]     = {NULL, NULL, NULL};
  DWORD listFileSizes[3] = {0, 0, 0};


  if (s_listName) {
    HOSFILE file = OsCreateFile(s_listName, GENERIC_READ, 0, OPEN_EXISTING, 0);
    if (file == (HOSFILE)INVALID_HANDLE_VALUE) {
      printf("ERR: Can't open listfile %s ('mpqcmp -h' for help)\n", s_listName);
      diffCount = 1;
      return;
    }
    unsigned __int64 size = OsGetFileSize(file, 0);
    if (!size || size > 0x200000) {
      OsCloseFile(file);
      printf("ERR: %s is too big to be a listfile ('mpqcmp -h' for help)\n", s_listName);
      diffCount = 1;
      return;
    }
    listFileSizes[0] = (DWORD)size;
    listFiles[0]     = (char *)SMemAlloc(listFileSizes[0], __FILE__, __LINE__, 0);
    DWORD bytesread;
    OsReadFile(file, listFiles[0], listFileSizes[0], &bytesread);
    OsCloseFile(file);
  }
  else {



    HSARCHIVE arch;
    HSARCHIVE parArch = NULL;

    if (!SFileOpenArchive(s_mpq2Name, 0, 0, &arch)) {
      printf("ERR: Can't open archive %s\n", s_mpq2Name);
      diffCount = 1;
      return;
    }
    if (s_subMpqName) {
      parArch = arch;
      arch    = NULL;
      if (!SFileOpenFileAsArchive(parArch, s_subMpqName, 0, 0, &arch)) {
        printf("ERR: Can't open archive %s in %s\n", s_subMpqName, s_mpq2Name);
        SFileCloseArchive(parArch);
        diffCount = 1;
        return;
      }
    }
    if (!SFileLoadFileEx(arch, "(listfile)", (void **)&listFiles[0], &listFileSizes[0], 0, 0, NULL)) {
      if (s_subMpqName)
        printf("No list file inside %s in %s\n", s_subMpqName, s_mpq2Name);
      else
        printf("No list file inside %s\n", s_mpq2Name);
    }
    SFileCloseArchive(arch);
    if (parArch)
      SFileCloseArchive(parArch);
    arch    = NULL;
    parArch = NULL;

    if (!SFileOpenArchive(s_mpq1Name, 0, 0, &arch)) {
      printf("ERR: Can't open archive %s\n", s_mpq1Name);
      diffCount = 1;
      return;
    }
    if (s_subMpqName) {
      parArch = arch;
      arch    = NULL;
      if (!SFileOpenFileAsArchive(parArch, s_subMpqName, 0, 0, &arch)) {
        printf("ERR: Can't open archive %s in %s\n", s_subMpqName, s_mpq1Name);
        SFileCloseArchive(parArch);
        diffCount = 1;
        return;
      }
    }
    if (!SFileLoadFileEx(arch, "(listfile)", (void **)&listFiles[1], &listFileSizes[1], 0, 0, NULL)) {
      if (s_subMpqName)
        printf("No list file inside %s in %s\n", s_subMpqName, s_mpq1Name);
      else
        printf("No list file inside %s\n", s_mpq1Name);
    }
    SFileCloseArchive(arch);
    if (parArch)
      SFileCloseArchive(parArch);
  }

  FILE        *fp1, *fp2;
  HSARCHIVE    parArch1, parArch2;
  _HASHTABLE  *h1, *h2;
  _BLOCKTABLE *b1, *b2;
  _HASHENTRY  *he1, *he2;
  _BLOCKENTRY *be1, *be2;
  unsigned     off1, off2;
  int          i, j, k;
  const char  *p;


  NAMEHASH internal[] = {
    {"(listfile)",    {{0, 0}, 0, 0xFFFFFFFF}},
    {"(signature)",   {{0, 0}, 0, 0xFFFFFFFF}},
    {"(attributes)",  {{0, 0}, 0, 0xFFFFFFFF}},
    {"(hash table)",  {{0, 0}, 0, 0xFFFFFFFF}},
    {"(block table)", {{0, 0}, 0, 0xFFFFFFFF}},
  };

  if (s_verbose)
    printf("Opening archives\n");


  fp1 = fopen(s_mpq1Name, "rb");
  fp2 = fopen(s_mpq2Name, "rb");
  unsigned file1offset = 0;
  unsigned file2offset = 0;
  unsigned file1size   = 0;
  unsigned file2size   = 0;
  parArch1 = NULL;
  parArch2 = NULL;


  if (!SFileOpenArchive(s_mpq1Name, 0, 0, &arch1))
    arch1 = NULL;
  if (!SFileOpenArchive(s_mpq2Name, 0, 0, &arch2))
    arch2 = NULL;



  if (s_subMpqName && arch1 && arch2) {
    parArch1 = arch1;
    parArch2 = arch2;
    HSFILE hsfile;

    if (SFileOpenFileEx(parArch1, s_subMpqName, 0, &hsfile)) {
      file1size = SFileGetFileSize(hsfile, NULL);

      HOSFILE hosfile;
      if ((hosfile = SFileReopenFileNative(hsfile)) != (HOSFILE)INVALID_HANDLE_VALUE) {
        file1offset = (unsigned)OsSetFilePointer(hosfile, 0, FILE_CURRENT);
        OsCloseFile(hosfile);
      }

      SFileCloseFile(hsfile);
    }

    if (SFileOpenFileEx(parArch2, s_subMpqName, 0, &hsfile)) {
      file2size = SFileGetFileSize(hsfile, NULL);

      HOSFILE hosfile;
      if ((hosfile = SFileReopenFileNative(hsfile)) != (HOSFILE)INVALID_HANDLE_VALUE) {
        file2offset = (unsigned)OsSetFilePointer(hosfile, 0, FILE_CURRENT);
        OsCloseFile(hosfile);
      }

      SFileCloseFile(hsfile);
    }

    if (!SFileOpenFileAsArchive(parArch1, s_subMpqName, 0, 0, &arch1))
      arch1 = NULL;
    if (!SFileOpenFileAsArchive(parArch2, s_subMpqName, 0, 0, &arch2))
      arch2 = NULL;
  }


  else if (fp1 && fp2) {
    fseek(fp1, 0, SEEK_END);
    file1size = ftell(fp1);
    fseek(fp2, 0, SEEK_END);
    file2size = ftell(fp2);
  }

  if (fp1 && fp2 && arch1 && arch2) {


    setvbuf(fp1, NULL, _IOFBF, 0x1000);
    setvbuf(fp2, NULL, _IOFBF, 0x1000);

    fseek(fp1, file1offset, SEEK_SET);
    fseek(fp2, file2offset, SEEK_SET);


    if (!s_hashsource)
      InitializeHashSource(0x100001);

    gettables(fp1, file1offset, file1size, off1, &s_hash[0], &s_block[0]);
    gettables(fp2, file2offset, file2size, off2, &s_hash[1], &s_block[1]);



    if (!s_subMpqName) {
      if (off1 != off2) {
        text = "WARN: Bytes preceding MOPAQ data do not match\n";
        printf(text);
        fprintf(stderr, text);
      }
      else {

        fseek(fp1, 0, SEEK_SET);
        fseek(fp2, 0, SEEK_SET);
        for (i = off1, j = 0x1000; i > 0; i -= j) {
          if (i < j)
            j = i;
          if ((int)fread(buf1, 1, j, fp1) != j)
            break;
          if ((int)fread(buf2, 1, j, fp2) != j)
            break;
          if (memcmp(buf1, buf2, j))
            break;
        }
        if (i > 0) {
          text = "WARN: Bytes preceding MOPAQ data do not match\n";
          printf(text);
          fprintf(stderr, text);
        }
      }
    }


    if (s_verbose)
      printf("Comparing named files\n");

    if (s_listName)
      s_ScanListFile(listFiles[0], listFileSizes[0], 0);
    else {
      s_ScanListFile(listFiles[0], listFileSizes[0], 0);
      s_ScanListFile(listFiles[1], listFileSizes[1], 1);
    }


    for (i = 0; i < sizeof(internal) / sizeof(internal[0]); i++) {
      internal[i].he.hashcheck[0] = Hash(internal[i].fn, 1);
      internal[i].he.hashcheck[1] = Hash(internal[i].fn, 2);
    }


    if (s_verbose)
      printf("Comparing unnamed and internal files\n");

    h1 = &s_hash[0];
    b1 = &s_block[0];
    h2 = &s_hash[1];
    b2 = &s_block[1];
    if (h1->pHashTbl && b1->pBlockTbl && h2->pHashTbl && b2->pBlockTbl) {
      text = "Comparing %08x %08x %08x %9d %-18s %s\n";
      for (he1 = h1->pHashTbl;
           he1 < h1->pHashTblEnd;
           he1++) {


        if (he1->block == 0xFFFFFFFE || he1->block == 0xFFFFFFFF)
          continue;






        for (he2 = h2->pHashTbl;
             he2 < h2->pHashTblEnd;
             he2++) {

          if (he2->block == 0xFFFFFFFE || he2->block == 0xFFFFFFFF)
            continue;



          if (he1->hashcheck[0] == he2->hashcheck[0] && he1->hashcheck[1] == he2->hashcheck[1] && he1->lcid == he2->lcid) {

            be1 = &b1->pBlockTbl[he1->block];
            be2 = &b2->pBlockTbl[he2->block];


            p = "<UNNAMED>";
            for (k = 0; k < sizeof(internal) / sizeof(internal[0]); k++) {

              if (internal[k].he.hashcheck[0] == he1->hashcheck[0] && internal[k].he.hashcheck[1] == he1->hashcheck[1]) {
                p = internal[k].fn;
                break;
              }
            }



            if (!(be1->flags & 0xF0000) && !(be2->flags & 0xF0000)) {

              k = compare(fp1, fp2, off1, off2, be1, be2, NULL);
            }



            else if ((be1->flags & 0xF0000) == (be2->flags & 0xF0000)) {



              if (!(be1->flags & 0x20000)) {
                k = compare(fp1, fp2, off1, off2, be1, be2, NULL);
              }



              else if (be1->sizefile == be2->sizefile && be1->offset == be2->offset) {
                k = compare(fp1, fp2, off1, off2, be1, be2, NULL);
              }

              else if (be1->sizefile != be2->sizefile)
                k = DIFF;
              else

                k = ENCRYPT;
            }
            else


              k = ENCRYPT;

            if (!s_diffout) {
              printf(text, he1->hashcheck[0], he1->hashcheck[1], he1->lcid,
                     be1->sizefile, p, s_statusMsg[k]);

              if (k)
                fprintf(stderr, text, he1->hashcheck[0], he1->hashcheck[1], he1->lcid,
                        be1->sizefile, p, s_statusMsg[k]);

            }
            else {
              if (p && !_stricmp(p, "(listfile)"))
                ;
              else if (p && !_stricmp(p, "(attributes)"))
                ;
              else {
                changeList.Write("* %s %s\n", p, s_statusMsg[k]);
                unknownCount++;
              }
            }

            he1->block = 0xFFFFFFFF;
            he2->block = 0xFFFFFFFF;



            break;
          }
        }
      }
    }







    if (s_verbose)
      printf("Reporting uncompared hash entries\n");

    for (i = 0; i < 2; i++) {
      h1 = &s_hash[i];
      b1 = &s_block[i];
      if (h1->pHashTbl && b1->pBlockTbl) {
        bool printedHeader;
        printedHeader = false;
        for (j = 0, he1 = h1->pHashTbl;
             j < (int)h1->dwHashTblEntries;
             j++, he1++) {

          if (he1->block != 0xFFFFFFFE && he1->block != 0xFFFFFFFF) {

            if (!printedHeader) {
              text = "\n%s, uncompared hash entries:\n"
                     "    hashcheck0 hashcheck1 lcid     block    sizefile  flags\n"
                     "    ---------- ---------- -------- -------- --------- --------\n";
              printf(text, i == 0 ? s_mpq1Name : s_mpq2Name);
              printedHeader = true;
            }

            be1  = &b1->pBlockTbl[he1->block];
            text = "    %08x   %08x   %08x %08x %9d %08x %s\n";
            p    = "";
            for (k = 0; k < sizeof(internal) / sizeof(internal[0]); k++) {

              if (internal[k].he.hashcheck[0] == he1->hashcheck[0] && internal[k].he.hashcheck[1] == he1->hashcheck[1]) {
                p = internal[k].fn;
                break;
              }
            }
            printf(text, he1->hashcheck[0], he1->hashcheck[1], he1->lcid,
                   he1->block, be1->sizefile, be1->flags, p);


            unknownCount++;
          }
        }
        free(h1->pHashTbl);
      }
      else {
        text = "ERR: Could not read %s hash table\n";
        printf(text, i == 0 ? s_mpq1Name : s_mpq2Name);
        fprintf(stderr, text, i == 0 ? s_mpq1Name : s_mpq2Name);
      }
    }
  }

  if (listFiles[0])
    SMemFree(listFiles[0], __FILE__, __LINE__, 0);
  if (listFiles[1])
    SMemFree(listFiles[1], __FILE__, __LINE__, 0);

  if (fp1)
    fclose(fp1);
  if (arch1)
    SFileCloseArchive(arch1);
  if (parArch1)
    SFileCloseArchive(parArch1);

  if (!fp1 || !arch1) {
    text = "ERR: Could not open MPQ archive: %s\n";
    printf(text, s_mpq1Name);
    fprintf(stderr, text, s_mpq1Name);
  }

  if (fp2)
    fclose(fp2);
  if (arch2)
    SFileCloseArchive(arch2);
  if (parArch2)
    SFileCloseArchive(parArch2);

  if (!fp2 || !arch2) {
    text = "ERR: Could not open MPQ archive: %s\n";
    printf(text, s_mpq2Name);
    fprintf(stderr, text, s_mpq2Name);
  }









  bool hadSubDiff = false;
  if (!s_subMpqName) {

    MpqCmp subwork[64];
    int    numsub = 0;

    if (s_recursive && subMpqList.buf) {


      char    *listFile     = subMpqList.buf;
      unsigned listFileSize = subMpqList.bufPos;

      char *pList = listFile;
      for (numsub = 0; numsub < 64; numsub++) {


        char buf[256];
        if (!s_NextLine(listFile, listFileSize, &pList, buf, sizeof(buf)))
          break;

        char file[256];
        char path[256];

        int entryType = s_ParseLine(buf, path, sizeof(path), file, sizeof(file));

        BC_ASSERT(entryType == FILE_ENTRY);



        subwork[numsub].mpqcmp(s_mpq1Name, s_mpq2Name, file, NULL);
        if (subwork[numsub].diffCount == 0) {
          diffCount--;
          numsub--;
        }
        else {
          hadSubDiff = true;
          changeList.Write("D %s\n", file);
        }
      }
    }


    if (changeList.buf)
      printf("%s", changeList.buf);

    if (diffCount == 0)
      printf("No differences found (%d files checked)\n", totalCount);
    else
      printf("%d differences found (%d deleted, %d added, %d changed), %d unchanged\n", diffCount, delCount, addCount, diffCount - (addCount + delCount), totalCount - diffCount);



    for (int i = 0; i < numsub; i++) {
      if (subwork[i].changeList.buf)
        printf("%s", subwork[i].changeList.buf);
    }
  }
  else {

    if (diffCount == 0) {
      if (s_verbose)
        changeList.Write("No differences found (%d files checked)\n", totalCount);
    }

    else if (unknownCount == 0)
      changeList.Write("%d differences found (%d deleted, %d added, %d changed), %d unchanged\n", diffCount, delCount, addCount, diffCount - (addCount + delCount), totalCount - diffCount);
    else

      changeList.Write("%d differences found (%d deleted, %d added, %d changed), %d unchanged, %d unknown\n", diffCount, delCount, addCount, diffCount - (addCount + delCount), totalCount - diffCount, unknownCount);

  }


}



static void ShowBanner () {
  static bool s_didBanner;

  if (s_didBanner)
    return;
  printf("%s", s_Banner);
  s_didBanner = true;
}

static void ShowUsage () {


  ShowBanner();

  printf("%s", s_Usage);
}



int bcMain (int argc, char **argv) {
  int  ncurr;


  bool badSwitch  = false;
  bool excessArgs = false;

  int nlist = 0;
  int nmpq1 = 0;
  int nmpq2 = 0;

  for (ncurr = 1; ncurr < argc; ncurr++) {
    if (badSwitch)
      break;

    if (argv[ncurr][0] == '-') {
      switch (tolower(argv[ncurr][1])) {
        case 'c':
          if (argv[ncurr][2] == '-')
            s_usecrc = false;
          else
            s_usecrc = true;
          break;
        case 'd':
          if (argv[ncurr][2] == '-')
            s_diffout = false;
          else
            s_diffout = true;
          break;
        case 'o':
          if (argv[ncurr][2] == '-')
            s_diffout = true;
          else
            s_diffout = false;
          break;
        case 'l':
          nlist = ++ncurr;
          break;
        case 'v':
          s_verbose = true;
          break;
        case 'r':
          if (argv[ncurr][2] == '-')
            s_recursive = false;
          else
            s_recursive = true;
          break;

        case 'h':
        case '?':
          ShowUsage();
          return 1;

        default:
          badSwitch = true;
      }

    }
    else {

      if (!nmpq1)
        nmpq1 = ncurr;
      else if (!nmpq2)
        nmpq2 = ncurr;
      else {


        excessArgs = true;
        break;
      }
    }
  }

  if (excessArgs || badSwitch || !nmpq1 || !nmpq2) {
    printf("ERR: Invalid argument(s) ('mpqcmp -h' for help)\n");
    return 1;
  }

  char *s_mpq1Name = argv[nmpq1];
  char *s_mpq2Name = argv[nmpq2];
  char *s_listName = nlist ? argv[nlist] : NULL;


  if (s_verbose) {
    ShowBanner();
    printf("Comparing archives %s and %s\n\n", s_mpq1Name, s_mpq2Name);
    if (s_listName)
      printf("Use external listfile %s\n", s_listName);
    else
      printf("Use internal listfiles\n");
    if (s_usecrc)
      printf("Use CRCs for faster comparison\n");
    else
      printf("Do file-by-file content comparison\n");
    if (s_diffout)
      printf("Write diff output\n");
    else
      printf("Write obsese output\n");
    if (s_recursive)
      printf("Recursive (compare mopaqs inside mopaqs)\n");
    else
      printf("Don't recurse into contained mopaqs\n");
    printf("\n");
  }
  unsigned timeStart = OsGetAsyncTimeMsPrecise();


  MpqCmp work;
  work.mpqcmp(s_mpq1Name, s_mpq2Name, NULL, s_listName);

  if (s_verbose) {
    unsigned timeEnd = OsGetAsyncTimeMsPrecise();
    unsigned time    = (timeEnd - timeStart) / 1000;
    int      hour    = time / 60 / 60;
    int      min     = time / 60 % 60;
    int      sec     = time % 60;

    printf("\nWork complete.\nElapsed time %dh %dm %ds.\n", hour, min, sec);
  }

  return 0;
}
