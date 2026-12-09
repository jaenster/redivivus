#pragma once

// Error codes passed to SetLastError.
#define MPQAPI_ERROR_INVALID_ARCHIVE      0x85200064u
#define MPQAPI_ERROR_BAD_ARCHIVE_HEADER   0x85200065u
#define MPQAPI_ERROR_FILE_NOT_FOUND       0x85200066u
#define MPQAPI_ERROR_NO_LISTFILE          0x85200067u
#define MPQAPI_ERROR_FILE_IO              0x85200068u
#define MPQAPI_ERROR_HASH_TABLE_FULL      0x85200069u
#define MPQAPI_ERROR_HASH_COLLISION       0x8520006Au
#define MPQAPI_ERROR_BLOCK_TABLE_FULL     0x8520006Bu
#define MPQAPI_ERROR_INVALID_FLAGS        0x8520006Cu
#define MPQAPI_ERROR_SIGNATURE            0x8520006Du

// MPQCreateArchive dwFlags.
#define MPQAPI_ARCHIVE_OPEN_EXISTING      0x00000004u
#define MPQAPI_ARCHIVE_CREATE_ALWAYS      0x00000008u
#define MPQAPI_ARCHIVE_READ_ONLY          0x00000010u
#define MPQAPI_ARCHIVE_OPEN_ALWAYS        0x00000020u
#define MPQAPI_ARCHIVE_FLAG_40            0x00000040u
#define MPQAPI_ARCHIVE_FLAG_80            0x00000080u

// MPQCreateArchive dwAttribFlags: per-file data kept in the attributes file.
#define MPQAPI_ATTRIB_CRC                 0x00000001u
#define MPQAPI_ATTRIB_FILETIME            0x00000002u
#define MPQAPI_ATTRIB_MD5                 0x00000004u

// File flags (MPQAddFile, MPQAddWavFile, MPQCreateFileFromMemory, block table).
#define MPQAPI_FILE_FLAG_1                0x00000001u
#define MPQAPI_FILE_FLAG_2                0x00000002u
#define MPQAPI_FILE_FLAG_4                0x00000004u
#define MPQ_COMPRESSED_PKWARE             0x00000100
#define MPQ_COMPRESSED_SCOMP              0x00000200
#define MPQ_COMPRESSEDMASK                0x0000FF00
#define MPQ_ENCRYPTED                     0x00010000
#define MPQ_ENCRYPTED_FIXLOC              0x00020000
#define MPQ_ALLOCATED                     0x80000000

// MPQAddWavFile compressiontype.
#define MPQAPI_WAV_COMPRESSION_NONE       0u
#define MPQAPI_WAV_COMPRESSION_SIZE       1u
#define MPQAPI_WAV_COMPRESSION_NORMAL     2u
#define MPQAPI_WAV_COMPRESSION_QUALITY    3u

// Hash types.
#define HASH_INDEX                        0
#define HASH_CHECK0                       1
#define HASH_CHECK1                       2
#define HASH_ENCRYPTKEY                   3
#define HASH_ENCRYPTDATA                  4
#define HASH_ENTRY_UNUSED                 0xFFFFFFFF

// Hash entry block values.
#define HASH_BLOCK_FREED                  0xFFFFFFFE
#define HASH_BLOCK_UNUSED                 0xFFFFFFFF

#define SIGNATURE                         0x1A51504D
#define SIGNATURELENGTH                   72
#define VERSION                           0
#define SECTORSIZEID                      3
#define SECTORSIZE                        (512 << SECTORSIZEID)
// MPQSetCompressionType value with no SComp type name.
#define MPQAPI_COMPRESSION_ZLIB           2u
typedef struct _HARCHIVE { int unused; } *HARCHIVE;
typedef struct _MPQMD5 {
    unsigned val[4];
} MPQMD5;

extern "C" {

HARCHIVE MPQCreateArchive(const char *archiveName, unsigned dwFlags, unsigned minFiles, unsigned dwAttribFlags, unsigned padding);
bool MPQAddFile(HARCHIVE hMPQ, const char *szFullPath, const char *szRelativePath, unsigned dwFlags);
bool MPQAddWavFile(HARCHIVE handle, const char *szFullPath, const char *szRelativePath, unsigned dwFlags, unsigned compressiontype);
bool MPQCreateFileFromMemory(HARCHIVE hArchive, const char *szRelativePath, unsigned dwFlags, unsigned char *pbInput, unsigned dwInputSize);
bool MPQReadFileToMemory(HARCHIVE handle, const char *relativepath, unsigned char *buffer, unsigned buffersize, unsigned *byteswritten, unsigned *dwFlags);
bool MPQFileExists(HARCHIVE handle, const char *relPath);
unsigned MPQGetFileSize(HARCHIVE handle, const char *relPath);
bool MPQGetFileTime(HARCHIVE handle, const char *relPath, unsigned __int64 *filetime);
unsigned MPQGetFileCrc(HARCHIVE handle, const char *relPath);
unsigned MPQSetFileCrc(HARCHIVE handle, const char *relPath, const unsigned crc);
unsigned MPQCalcFileCrc(const char *relPath);
bool MPQGetFileMD5(HARCHIVE handle, const char *relPath, MPQMD5 *md5);
bool MPQSetFileMD5(HARCHIVE handle, const char *relPath, const MPQMD5 *md5);
}

bool MPQCalcFileMD5(const char *relPath, MPQMD5 *result);

extern "C" {

unsigned MPQGetMaxFiles(HARCHIVE handle);
bool MPQHardlinkFiles(HARCHIVE handle, const char *linksFromTo);
bool MPQIncreaseMaxFiles(HARCHIVE handle, unsigned maxfiles);
bool MPQDeleteFile(HARCHIVE handle, const char *pathName);
bool MPQSetLocale(unsigned long lcid);
bool MPQSetCompressionType(unsigned compression_type);
bool MPQSetOptimizationType(unsigned optimization_type);
bool MPQCompactArchive(HARCHIVE handle);
bool MPQCloseArchive(HARCHIVE handle, const char *keyfile);

}
