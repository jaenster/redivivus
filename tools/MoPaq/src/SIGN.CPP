// SIGN.CPP: the archive signer of the Mopaq-API, as linked into BNUpdate 2.72 (2003; 0x423f30-0x42436c,
// C:\Src\Tools\MoPaq\src\SIGN.CPP). The 1.00 installer's copy (tools/DiabInst/Mopaq2000/Sign.cpp) to
// the line, built __cdecl instead of /Gr. It signs an MD5 of the archive through the CryptoAPI, loaded
// at run time. BNUpdate never signs (it closes with no key file), but MPQCloseArchive links it.
#include <windows.h>
#include <wincrypt.h>
#include <string.h>
#include "mpqimports.h"
#include "mpqapi.h"

// MSVC structured exception handling, for compilers that do not parse it: the cleanup runs on the
// normal path and on every __leave, but not while an exception unwinds through the __try block.
#if !defined(_MSC_VER)
#define __try
#define __leave goto seh_finally_
#define __finally seh_finally_:
#endif

struct _CRYPTOAPI {
    BOOL(WINAPI *CryptAcquireContext)(HCRYPTPROV *, LPCSTR, LPCSTR, DWORD, DWORD);
    BOOL(WINAPI *CryptCreateHash)(HCRYPTPROV, ALG_ID, HCRYPTKEY, DWORD, HCRYPTHASH *);
    BOOL(WINAPI *CryptDestroyHash)(HCRYPTHASH);
    BOOL(WINAPI *CryptDestroyKey)(HCRYPTKEY);
    BOOL(WINAPI *CryptHashData)(HCRYPTHASH, const BYTE *, DWORD, DWORD);
    BOOL(WINAPI *CryptImportKey)(HCRYPTPROV, const BYTE *, DWORD, HCRYPTKEY, DWORD, HCRYPTKEY *);
    BOOL(WINAPI *CryptReleaseContext)(HCRYPTPROV, DWORD);
    BOOL(WINAPI *CryptSignHash)(HCRYPTHASH, DWORD, LPCSTR, DWORD, BYTE *, DWORD *);
};

struct _SIGNATUREHEADER {
    unsigned companyid;
    unsigned reserved;
};

// The sector size of the drive the file is on (of the current directory when the name has no drive
// letter), 512 when it cannot be read. Attested via the descendant (2024 GetSectorSize).
// 2003 BNUpdate: 0x424370
static unsigned GetSectorSize(const char *filename) {
    char rootpath[MAX_PATH];
    DWORD sectorspercluster, bytespersector, numberoffreeclusters, totalnumberofclusters;

    strncpy(rootpath, filename, MAX_PATH);
    if (!rootpath[0] || rootpath[1] != ':')
        GetCurrentDirectoryA(MAX_PATH, rootpath);
    rootpath[3] = 0;

    bytespersector = 512;
    GetDiskFreeSpaceA(rootpath, &sectorspercluster, &bytespersector, &numberoffreeclusters, &totalnumberofclusters);
    return bytespersector;
}

// Signs `file` in place: zeroes the signature area, hashes the file from startinglocation on with
// MD5, and writes the company id, a reserved word and the signature there. The key is read unbuffered
// into locked memory and wiped afterwards; the key set "Blizzard_Storm" is deleted again. Attested
// via the descendant (2024 SignFile, which is Unicode).
// Bug kept: the area zeroed before hashing is at signaturelocation, not startinglocation +
// signaturelocation where the signature is then written.
// 2003 BNUpdate: 0x423f30 (its __finally block: 0x42429f)
BOOL SignFile(HANDLE file, unsigned startinglocation, unsigned signaturelocation, unsigned *signaturelength,
                         unsigned companyid, const char *privatekeyfilename) {
    if (file == INVALID_HANDLE_VALUE || !signaturelength || !*signaturelength || !privatekeyfilename ||
        !*privatekeyfilename)
        return FALSE;

    _CRYPTOAPI *cryptoapi = NULL;
    HCRYPTHASH hash = 0;
    HCRYPTKEY key = 0;
    void *keydata = NULL;
    HANDLE keyfile = INVALID_HANDLE_VALUE;
    unsigned keyreadsize = 0;
    HMODULE lib = NULL;
    HANDLE map = NULL;
    HCRYPTPROV provider = 0;
    BOOL success = FALSE;
    void *view = NULL;
    unsigned sectorsize, keysize, filesize, actualsignaturelength;
    DWORD bytesread;
    BOOL result;

    __try {
        lib = LoadLibraryA("advapi32.dll");
        if (!lib)
            __leave;








        cryptoapi = (_CRYPTOAPI *)SMemAlloc(sizeof(_CRYPTOAPI), __FILE__, __LINE__, 0);
        if (!cryptoapi)
            __leave;

        cryptoapi->CryptAcquireContext = (BOOL(WINAPI *)(HCRYPTPROV *, LPCSTR, LPCSTR, DWORD, DWORD))(void *)GetProcAddress(lib, "CryptAcquireContextA");
        if (!cryptoapi->CryptAcquireContext) __leave;
        cryptoapi->CryptCreateHash = (BOOL(WINAPI *)(HCRYPTPROV, ALG_ID, HCRYPTKEY, DWORD, HCRYPTHASH *))(void *)GetProcAddress(lib, "CryptCreateHash");
        if (!cryptoapi->CryptCreateHash) __leave;
        cryptoapi->CryptDestroyHash = (BOOL(WINAPI *)(HCRYPTHASH))(void *)GetProcAddress(lib, "CryptDestroyHash");
        if (!cryptoapi->CryptDestroyHash) __leave;
        cryptoapi->CryptDestroyKey = (BOOL(WINAPI *)(HCRYPTKEY))(void *)GetProcAddress(lib, "CryptDestroyKey");
        if (!cryptoapi->CryptDestroyKey) __leave;
        cryptoapi->CryptHashData = (BOOL(WINAPI *)(HCRYPTHASH, const BYTE *, DWORD, DWORD))(void *)GetProcAddress(lib, "CryptHashData");
        if (!cryptoapi->CryptHashData) __leave;
        cryptoapi->CryptImportKey = (BOOL(WINAPI *)(HCRYPTPROV, const BYTE *, DWORD, HCRYPTKEY, DWORD, HCRYPTKEY *))(void *)GetProcAddress(lib, "CryptImportKey");
        if (!cryptoapi->CryptImportKey) __leave;
        cryptoapi->CryptReleaseContext = (BOOL(WINAPI *)(HCRYPTPROV, DWORD))(void *)GetProcAddress(lib, "CryptReleaseContext");
        if (!cryptoapi->CryptReleaseContext) __leave;
        cryptoapi->CryptSignHash = (BOOL(WINAPI *)(HCRYPTHASH, DWORD, LPCSTR, DWORD, BYTE *, DWORD *))(void *)GetProcAddress(lib, "CryptSignHashA");
        if (!cryptoapi->CryptSignHash) __leave;

        if (!cryptoapi->CryptAcquireContext(&provider, "Blizzard_Storm", MS_DEF_PROV_A, PROV_RSA_FULL, 0))
            if (!cryptoapi->CryptAcquireContext(&provider, "Blizzard_Storm", MS_DEF_PROV_A, PROV_RSA_FULL, CRYPT_NEWKEYSET))
                __leave;

        keyfile = CreateFileA(privatekeyfilename, GENERIC_READ, 0, NULL, OPEN_EXISTING, FILE_FLAG_NO_BUFFERING, NULL);
        if (keyfile == INVALID_HANDLE_VALUE)
            __leave;
        sectorsize = GetSectorSize(privatekeyfilename);
        keysize = GetFileSize(keyfile, NULL);
        keyreadsize = (keysize + sectorsize - 1) / sectorsize * sectorsize;
        keydata = VirtualAlloc(NULL, keyreadsize, MEM_COMMIT, PAGE_READWRITE | PAGE_NOCACHE);
        if (!keydata)
            __leave;
        VirtualLock(keydata, keyreadsize);
        ReadFile(keyfile, keydata, keyreadsize, &bytesread, NULL);
        if (bytesread != keysize)
            __leave;
        CloseHandle(keyfile);
        keyfile = INVALID_HANDLE_VALUE;

        if (!cryptoapi->CryptImportKey(provider, (const BYTE *)keydata, keysize, 0, 0, &key))
            __leave;

        map = CreateFileMappingA(file, NULL, PAGE_READWRITE | SEC_COMMIT, 0, 0, NULL);
        if (!map)
            __leave;
        view = MapViewOfFile(map, FILE_MAP_ALL_ACCESS, 0, 0, 0);
        if (!view)
            __leave;

        if (!cryptoapi->CryptCreateHash(provider, CALG_MD5, 0, 0, &hash))
            __leave;
        filesize = GetFileSize(file, NULL);
        if (startinglocation + signaturelocation + *signaturelength > filesize)
            __leave;
        memset((unsigned char *)view + signaturelocation, 0, *signaturelength);
        if (!cryptoapi->CryptHashData(hash, (unsigned char *)view + startinglocation, filesize - startinglocation, 0))
            __leave;

        actualsignaturelength = *signaturelength - sizeof(_SIGNATUREHEADER);
        ((_SIGNATUREHEADER *)((unsigned char *)view + startinglocation + signaturelocation))->companyid = companyid;
        ((_SIGNATUREHEADER *)((unsigned char *)view + startinglocation + signaturelocation))->reserved = 0;
        result = cryptoapi->CryptSignHash(hash, AT_SIGNATURE, NULL, 0,
                                          (unsigned char *)view + startinglocation + signaturelocation + sizeof(_SIGNATUREHEADER),
                                          (DWORD *)&actualsignaturelength);
        *signaturelength = actualsignaturelength + sizeof(_SIGNATUREHEADER);
        if (!result)
            __leave;

        success = TRUE;
    } __finally {
        if (hash)
            cryptoapi->CryptDestroyHash(hash);
        if (view)
            UnmapViewOfFile(view);
        if (map)
            CloseHandle(map);
        if (key)
            cryptoapi->CryptDestroyKey(key);
        if (keydata) {
            memset(keydata, 0, keyreadsize);
            VirtualUnlock(keydata, keyreadsize);
            VirtualFree(keydata, 0, MEM_RELEASE);
        }
        if (keyfile != INVALID_HANDLE_VALUE)
            CloseHandle(keyfile);
        if (provider) {
            cryptoapi->CryptReleaseContext(provider, 0);
            cryptoapi->CryptAcquireContext(&provider, "Blizzard_Storm", MS_DEF_PROV_A, PROV_RSA_FULL, CRYPT_DELETEKEYSET);
        }




















        if (cryptoapi)
            SMemFree(cryptoapi, __FILE__, __LINE__, 0);
        if (lib)
            FreeLibrary(lib);
    }

    return success;
}

// Open questions
// - Only the calling convention differs from the 2000 copy; whether the source changed at all between
//   the two is not decidable, as the lines passed to SMemAlloc and SMemFree (92, 204) are the same.
