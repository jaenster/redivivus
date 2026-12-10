// The Mopaq-API as the Mac Diablo II 1.00 installer links it: MPQAPI.cpp (0x100120c4-0x10014b23,
// attested by __FILE__ "MPQAPI.cpp", lines 204..1377), ENCRYPT.CPP (0x10011c24-0x100120c3,
// __FILE__ "ENCRYPT.CPP", lines 163..193) and a stubbed Sign.cpp (0x10014b24). It is the same
// Blizzard archive writer the Windows 1.00 INSTALL.EXE links (tools/DiabInst/Mopaq2000), ported:
// - one PowerPC calling convention, so no __stdcall/__fastcall;
// - every on-disk structure stays little-endian and is swapped on read and write (the header
//   fields, the hash and block tables, the sector offset tables), and Encrypt/Decrypt swap the
//   buffer around the cipher, through SwapDwordsLE (Source/Crypt.cpp);
// - MPQCreateArchive returns MPQAPI_INVALID_HARCHIVE ((HARCHIVE)-1), not NULL, for a null name or
//   an open failure, and does not clamp maxFiles to 16;
// - Storm's Win32 layer (CreateFile, ReadFile, ...) stands in for the Win32 calls, and CreateFile
//   failure is tested as 0 there;
// - SignFile is a stub that always fails (0x10014b24), so MPQCloseArchive with a key file cannot
//   sign.
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "../compat/MacToolbox.h"
#include "../compat/MacStorm.h"
#include "../compat/Libraries.h"
#include "../compat/Endian.h"

// Error codes passed to SetLastError (identical to the Windows build).
#define MPQAPI_ERROR_INVALID_ARCHIVE      0x85200064u
#define MPQAPI_ERROR_BAD_ARCHIVE_HEADER   0x85200065u
#define MPQAPI_ERROR_FILE_NOT_FOUND       0x85200066u
#define MPQAPI_ERROR_FILE_IO              0x85200068u
#define MPQAPI_ERROR_HASH_TABLE_FULL      0x85200069u
#define MPQAPI_ERROR_HASH_COLLISION       0x8520006Au
#define MPQAPI_ERROR_BLOCK_TABLE_FULL     0x8520006Bu
#define MPQAPI_ERROR_INVALID_FLAGS        0x8520006Cu
#define MPQAPI_ERROR_SIGNATURE            0x8520006Du

// MPQCreateArchive dwFlags. The installer opens target archives with
// MPQAPI_ARCHIVE_OPEN_EXISTING and 16 files (InstallThreadProc 0x10005c88: r4 = 4, r5 = 16).
#define MPQAPI_ARCHIVE_FLAG_1             0x00000001u   // keep the file list on a new archive
#define MPQAPI_ARCHIVE_OPEN_EXISTING      0x00000004u
#define MPQAPI_ARCHIVE_CREATE_ALWAYS      0x00000008u
#define MPQAPI_ARCHIVE_READ_ONLY          0x00000010u
#define MPQAPI_ARCHIVE_OPEN_ALWAYS        0x00000020u
#define MPQAPI_ARCHIVE_FLAG_40            0x00000040u   // open existing, but look for a new header

// File flags (MPQCreateFileFromMemory, block table). ValidateFlags masks with 0xC0030300.
// The installer adds members with 0x30201 (replace, SComp, encrypted at a fixed key) or 1 (raw).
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

// The header signature as a little-endian value ('MPQ\x1a'). WriteArchiveHeader stores it
// pre-swapped (0x4D50511A) on the Mac.
#define SIGNATURE                         0x1A51504D
#define SIGNATURELENGTH                   72
#define VERSION                           0
#define SECTORSIZEID                      3
#define SECTORSIZE                        (512 << SECTORSIZEID)

typedef struct _HARCHIVE { int unused; } *HARCHIVE;

// MPQCreateArchive's failure value on the Mac (the Windows build returns NULL).
#define MPQAPI_INVALID_HARCHIVE           ((HARCHIVE)(intptr_t)-1)

// ---------------------------------------------------------------------------------------------
// MPQAPI.cpp: the API the installer calls (StarInstallerFiles.cpp).
// ---------------------------------------------------------------------------------------------
HARCHIVE MPQCreateArchive(LPCSTR archiveName, DWORD dwFlags, DWORD maxFiles);
BOOL MPQCreateFileFromMemory(HARCHIVE hArchive, LPCSTR szRelativePath, DWORD dwFlags, LPBYTE pbInput,
                             DWORD dwInputSize);
BOOL MPQDeleteFile(HARCHIVE handle, LPCSTR pathName);
// keyfile: the private key that would sign the archive, or NULL for none (the installer passes
// NULL: 0x10005e58 r4 = 0).
BOOL MPQCloseArchive(HARCHIVE handle, LPCSTR keyfile);

// ---------------------------------------------------------------------------------------------
// ENCRYPT.CPP: the MPQ name hash and cipher, and the PKWARE sector compressor. Its PKWARE
// read/write callbacks (EncryptPkwareBufferRead 0x10011ec4, EncryptPkwareBufferWrite 0x10011f3c)
// are file-local and have the PKWAREREADPROC/PKWAREWRITEPROC shapes from Libraries.h.
// ---------------------------------------------------------------------------------------------
void Decrypt(unsigned *data, unsigned bytes, unsigned key);
void Encrypt(unsigned *data, unsigned bytes, unsigned key);
unsigned Hash(const char *filename, int hashtype);
void InitializeHashSource();
unsigned Compress(unsigned char *dstdata, unsigned char *srcdata, unsigned bytes);

// ---------------------------------------------------------------------------------------------
// Sign.cpp: the stub the Mac build links in place of the RSA signer. It spills its six
// arguments and returns 0.
// ---------------------------------------------------------------------------------------------
BOOL SignFile(HANDLE file, unsigned startinglocation, unsigned signaturelocation, unsigned *signaturelength,
              unsigned companyid, const char *privatekeyfilename);

// ---------------------------------------------------------------------------------------------
// Defined outside the Mopaq-API, in Source/Crypt.cpp (0x100007e0): swaps `count` DWORDs in place
// between little-endian and host order (lwbrx/stw, unrolled by 8); the count is compared signed.
// MPQAPI.cpp (setup_archive, WriteBlockTable, WriteHashTable, read_file) and ENCRYPT.CPP (Encrypt,
// Decrypt) call it.
// ---------------------------------------------------------------------------------------------
void SwapDwordsLE(DWORD *data, int count);
