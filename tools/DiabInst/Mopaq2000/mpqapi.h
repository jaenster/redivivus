// The Mopaq-API as the 1.00 INSTALL.EXE links it (g:\drive3\users\pwyatt\files\dev\mopaq\src\MPQAPI.cpp
// and Sign.cpp, 0x41b130-0x41d030): the archive writer of a separate Blizzard project, linked
// statically. Its descendant is tools/MoPaq2024 (h/mpqapi.h, 2024); the 2000 calls differ: __stdcall,
// three arguments to MPQCreateArchive, no attribute flags, ANSI paths.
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
#define MPQAPI_ARCHIVE_FLAG_1             0x00000001u   // keep the file list on a new archive
#define MPQAPI_ARCHIVE_OPEN_EXISTING      0x00000004u
#define MPQAPI_ARCHIVE_CREATE_ALWAYS      0x00000008u
#define MPQAPI_ARCHIVE_READ_ONLY          0x00000010u
#define MPQAPI_ARCHIVE_OPEN_ALWAYS        0x00000020u
#define MPQAPI_ARCHIVE_FLAG_40            0x00000040u   // open existing, but look for a new header

// File flags (MPQCreateFileFromMemory, block table).
#define MPQAPI_FILE_FLAG_1                0x00000001u   // replace an existing file
#define MPQ_COMPRESSED_PKWARE             0x00000100u
#define MPQ_COMPRESSED_SCOMP              0x00000200u
#define MPQ_COMPRESSEDMASK                0x0000FF00u
#define MPQ_ENCRYPTED                     0x00010000u
#define MPQ_ENCRYPTED_FIXLOC              0x00020000u
#define MPQ_ALLOCATED                     0x80000000u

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

HARCHIVE MPQAPI MPQCreateArchive(LPCSTR archiveName, DWORD dwFlags, DWORD maxFiles);
BOOL MPQAPI MPQCreateFileFromMemory(HARCHIVE hArchive, LPCSTR szRelativePath, DWORD dwFlags, LPBYTE pbInput, DWORD dwInputSize);
BOOL MPQAPI MPQDeleteFile(HARCHIVE handle, LPCSTR pathName);
// keyfile: the private key that signs the archive, or NULL for none (the installer passes NULL).
BOOL MPQAPI MPQCloseArchive(HARCHIVE handle, LPCSTR keyfile);

// Encrypt.cpp
void __fastcall Decrypt(unsigned *data, unsigned bytes, unsigned key);
void __fastcall Encrypt(unsigned *data, unsigned bytes, unsigned key);
unsigned __fastcall Hash(const char *filename, int hashtype);
void InitializeHashSource();
unsigned __fastcall Compress(unsigned char *dstdata, unsigned char *srcdata, unsigned bytes);

// Sign.cpp
BOOL __fastcall SignFile(HANDLE file, unsigned startinglocation, unsigned signaturelocation, unsigned *signaturelength,
                         unsigned companyid, const char *privatekeyfilename);
