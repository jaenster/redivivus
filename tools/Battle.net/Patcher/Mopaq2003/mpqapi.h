// The Mopaq-API as BNUpdate 2.72 (2003-10-16) links it statically (C:\Src\Tools\MoPaq\src\MPQAPI.cpp
// and SIGN.CPP, 0x420a00-0x42436c): the archive writer that builds Patch_D2.mpq. It sits between the
// 1.00 installer's copy (tools/DiabInst/Mopaq2000) and the 2024 descendant (tools/MoPaq2024): 2024's
// archive logic (attributes, 44-byte block entries in memory, exact-size reuse of free space, list
// file kept only with flag 0x80) behind 2000's call shape (__stdcall API, ANSI paths). The internals
// are __cdecl, not /Gr as in 2000.
//
// The calls differ from both trees: MPQCreateArchive takes five arguments, the fourth only says
// whether to read "(attributes)" on open; MPQCloseArchive takes three, the second says whether to
// write "(attributes)". Which attributes are kept is a global (CRC only), not an argument.
#pragma once
#include <windows.h>

// Error codes passed to SetLastError.
#define MPQAPI_ERROR_INVALID_ARCHIVE      0x85200064u
#define MPQAPI_ERROR_BAD_ARCHIVE_HEADER   0x85200065u
#define MPQAPI_ERROR_FILE_NOT_FOUND       0x85200066u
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
#define MPQAPI_ARCHIVE_FLAG_40            0x00000040u   // open existing, but look for a new header
#define MPQAPI_ARCHIVE_FLAG_80            0x00000080u   // keep "(listfile)" up to date

// File flags (MPQCreateFileFromMemory, block table).
#define MPQAPI_FILE_FLAG_1                0x00000001u   // replace an existing file
#define MPQ_COMPRESSED_PKWARE             0x00000100u
#define MPQ_COMPRESSED_SCOMP              0x00000200u
#define MPQ_COMPRESSEDMASK                0x0000FF00u
#define MPQ_ENCRYPTED                     0x00010000u
#define MPQ_ENCRYPTED_FIXLOC              0x00020000u
#define MPQ_ALLOCATED                     0x80000000u

// The attributes "(attributes)" can hold.
#define MPQAPI_ATTRIB_CRC                 0x00000001u
#define MPQAPI_ATTRIB_FILETIME            0x00000002u
#define MPQAPI_ATTRIB_MD5                 0x00000004u

// Hash types.
#define HASH_INDEX                        0
#define HASH_CHECK0                       1
#define HASH_CHECK1                       2
#define HASH_ENCRYPTKEY                   3
#define HASH_ENCRYPTDATA                  4
#define HASH_ENTRY_UNUSED                 0xFFFFFFFFu

// Hash entry block values.
#define HASH_BLOCK_FREED                  0xFFFFFFFEu
#define HASH_BLOCK_UNUSED                 0xFFFFFFFFu

#define SIGNATURE                         0x1A51504D
#define SIGNATURELENGTH                   72
#define VERSION                           0
#define SECTORSIZEID                      3
#define SECTORSIZE                        (512 << SECTORSIZEID)

#define MPQAPI __stdcall

typedef struct _HARCHIVE { int unused; } *HARCHIVE;

// readAttributes: read "(attributes)" into the block table when opening (BNUpdate passes 1).
// padding: bytes of zeros before the header of a new archive (BNUpdate passes 0).
HARCHIVE MPQAPI MPQCreateArchive(LPCSTR archiveName, DWORD dwFlags, DWORD maxFiles, BOOL readAttributes, DWORD padding);
BOOL MPQAPI MPQCreateFileFromMemory(HARCHIVE hArchive, LPCSTR szRelativePath, DWORD dwFlags, LPBYTE pbInput, DWORD dwInputSize);
BOOL MPQAPI MPQDeleteFile(HARCHIVE handle, LPCSTR pathName);
BOOL MPQAPI MPQSetLocale(LCID lcid);
// writeAttributes: write "(attributes)" (BNUpdate passes 0). keyfile: the private key that signs the
// archive, or NULL for none (BNUpdate passes NULL).
BOOL MPQAPI MPQCloseArchive(HARCHIVE handle, BOOL writeAttributes, LPCSTR keyfile);

// Encrypt.cpp
void Decrypt(unsigned *data, unsigned bytes, unsigned key);
void Encrypt(unsigned *data, unsigned bytes, unsigned key);
unsigned Hash(const char *filename, int hashtype);
void InitializeHashSource();
unsigned Compress(unsigned char *dstdata, unsigned char *srcdata, unsigned bytes);

// CRC.cpp
void CrcBuffer(const unsigned char *buffer, unsigned bytes, unsigned *crc, unsigned stage);

// SIGN.CPP
BOOL SignFile(HANDLE file, unsigned startinglocation, unsigned signaturelocation, unsigned *signaturelength,
              unsigned companyid, const char *privatekeyfilename);
