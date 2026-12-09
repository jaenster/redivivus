#pragma once

namespace Storm {
namespace Mopaq {

void MopaqCleanup ();

namespace File {
  class FILE;
}

namespace Hashes {

























  enum {
    HASH_INDEX,
    HASH_CHECK0,
    HASH_CHECK1,
    HASH_ENCRYPTKEY,
    HASH_ENCRYPTDATA,
    HASH_NUM_TYPES
  };


  enum {
    HASHSEED        = 0x00100001,
    HASHSOURCE_SIZE = 5120
  };

  void     InitializeHashSource ();
  void     DestroyHashSource ();
  unsigned Hash (const char *filename, int hashtype);
  void     Decrypt (unsigned *data, unsigned bytes, unsigned key);

}  // namespace Hashes

namespace Archive {







  enum {
    SIGNATURE1 = 0x1A51504D,
    SIGNATURE2 = 0x1A324E42
  };






  struct ARCHIVEHEADER {
    unsigned       signature;
    unsigned       headersize;
    unsigned       archivesize;
    unsigned short version;
    unsigned short sectorsizeid;
    unsigned       hashoffset;
    unsigned       blockoffset;
    unsigned       hashcount;
    unsigned       blockcount;
  };



  struct HASHENTRY {
    unsigned       hashcheck[2];
    unsigned short languageId;
    unsigned char  platformId;
    unsigned char  reserved;
    unsigned       block;
  };


  enum {
    DEALLOCATED = -2,
    NOBLOCK     = -1
  };





  struct BLOCKENTRYMPQ {
    unsigned offset;
    unsigned sizealloc;
    unsigned sizefile;
    unsigned flags;
  };








  struct BLOCKENTRY {
    BLOCKENTRYMPQ blk;
    _FILETIME     time;
    unsigned      crc;
  };






  class ARCHIVE {
    public:
      ARCHIVEHEADER  *header;
      BLOCKENTRY     *blocktable;
      HASHENTRY      *hashtable;
      char            archivename[260];
      HOSFILE__      *file;
      void           *map;
      unsigned char  *view;
      unsigned        archivefilesize;
      int             refcount;
      unsigned        startinglocation;
      unsigned        endinglocation;
      unsigned        lastlocation;
      bool            cdrom;
      bool            dontCheckDisk;
      int             priority;
      void           *sectorfile;
      unsigned        sectorlocation;
      unsigned        sectorsize;
      unsigned char  *sectorbuffer;
      unsigned        sectorbytesread;
      File::FILE     *ownerarchivefile;
      ARCHIVE        *parentArchive;
      char            pathPrefix[260];
      int             disableCount;

      ARCHIVE ();
      ~ARCHIVE ();
      bool IsReopenedArchive ();
      bool IsSubArchive ();
  };

  unsigned SearchHashTable (ARCHIVE *archive, const char *filename);
  unsigned SearchHashTable (ARCHIVE *archive, const char *filename, unsigned short languageId, unsigned char platformId);
  bool     OpenArchive (const char *archiveName, bool createMapView, ARCHIVE *&archive);

  static_assert(sizeof(ARCHIVEHEADER) == 32, "ARCHIVEHEADER");
  static_assert(sizeof(HASHENTRY) == 16, "HASHENTRY");
  static_assert(sizeof(BLOCKENTRYMPQ) == 16, "BLOCKENTRYMPQ");
  static_assert(sizeof(BLOCKENTRY) == 28, "BLOCKENTRY");
  static_assert(sizeof(void *) != 8 || sizeof(ARCHIVE) == 656, "ARCHIVE");

}  // namespace Archive

namespace File {









  enum {
    FLAGSMASK = 0x80030300
  };

  extern const char LISTFILE[];
  extern const char SIGNATUREFILE[];
  extern const char ATTRIBFILE[];

  void DestroyExplodeBuffer ();
  void SetupDecryption (Archive::ARCHIVE  *archive,
                        const char        *filename,
                        unsigned           blockindex,
                        unsigned          &key,
                        unsigned          &startoffset,
                        unsigned          &sectors,
                        unsigned         *&sectoroffsettable);















  class FILE {
    char               name[260];
    char              *actualName;
    void              *handle;
    Archive::ARCHIVE  *archive;
    Archive::BLOCKENTRY *block;
    unsigned           key;
    unsigned           location;
    unsigned           lastlocation;
    unsigned           sectors;
    unsigned          *sectoroffsettable;
    bool               sectoroffsettablevalid;
    bool               dda;
    void              *readaheadbuffer;
    unsigned           readaheadoffset;
    unsigned           readaheadbytes;
    int                refcount;
    unsigned           crc;
    bool               crcavail;
    unsigned           crcstate;
    unsigned           crcexpected;

    FILE ();
    ~FILE ();
  };

  static_assert(sizeof(void *) != 8 || sizeof(FILE) == 368, "FILE");

}  // namespace File

}  // namespace Mopaq
}  // namespace Storm

namespace MpqImpl {

  bool FindArchiveHeader (Storm::Mopaq::Archive::ARCHIVE *archive);
  bool OpenArchivePhysical (Storm::Mopaq::Archive::ARCHIVE *archive, bool createMapView);
  void BlockEntryFileToMem (Storm::Mopaq::Archive::ARCHIVE *archive);
  bool ReadAdditionalAttributes (Storm::Mopaq::Archive::ARCHIVE *archive);
  bool ReadInternalFile (Storm::Mopaq::Archive::ARCHIVE *archive, const char *filename, char **contents, unsigned *len);
  void DecryptSector (Storm::Mopaq::Archive::ARCHIVE *archive, unsigned blockindex, unsigned key, unsigned startoffset, unsigned *sectoroffsettable, unsigned sector, unsigned *bytes);
  void DecompressSector (Storm::Mopaq::Archive::ARCHIVE *archive, void *dest, unsigned blockindex, unsigned sector, unsigned sectors, unsigned bytes);
  void DecompressLzw (unsigned char *dest, unsigned char *source, unsigned sourcebytes);

}  // namespace MpqImpl
