#include "pch.h"













struct _CRYPTOAPI {
    bool (*CryptAcquireContext)(HCRYPTPROV *, LPCWSTR, LPCWSTR, unsigned, unsigned);
    bool (*CryptCreateHash)(HCRYPTPROV, unsigned, HCRYPTKEY, unsigned, HCRYPTHASH *);
    bool (*CryptDestroyHash)(HCRYPTHASH);
    bool (*CryptDestroyKey)(HCRYPTKEY);
    bool (*CryptHashData)(HCRYPTHASH, unsigned char *, unsigned, unsigned);
    bool (*CryptImportKey)(HCRYPTPROV, unsigned char *, unsigned, HCRYPTKEY, unsigned, HCRYPTKEY *);
    bool (*CryptReleaseContext)(HCRYPTPROV, unsigned);
    bool (*CryptSignHash)(HCRYPTHASH, unsigned, LPCWSTR, unsigned, unsigned char *, unsigned *);
};

struct _SIGNATUREHEADER {
    unsigned companyid;
    unsigned reserved;
};

static unsigned GetSectorSize(const char *filename)
{
    wchar_t rootpath[MAX_PATH];
    DWORD sectorspercluster, bytespersector, numberoffreeclusters, totalnumberofclusters;

    MultiByteToWideChar(CP_UTF8, 0, filename, -1, rootpath, MAX_PATH);

    if (!rootpath[0] || rootpath[1] != L':')
        GetCurrentDirectoryW(MAX_PATH, rootpath);
    rootpath[3] = 0;



    bytespersector = 512;


    GetDiskFreeSpaceW(rootpath,
                      &sectorspercluster,
                      &bytespersector,
                      &numberoffreeclusters,
                      &totalnumberofclusters);

    return bytespersector;
}












bool SignFile(void *file, unsigned startinglocation, unsigned signaturelocation, unsigned *signaturelength, unsigned companyid, const char *privatekeyfilename)
{
    if (file == INVALID_HANDLE_VALUE || !signaturelength || !*signaturelength ||
        !privatekeyfilename ||
        !*privatekeyfilename)
        return false;

    _CRYPTOAPI *cryptoapi = NULL;
    HCRYPTHASH hash = 0;
    HCRYPTKEY key = 0;
    void *keydata = NULL;
    HANDLE keyfile = INVALID_HANDLE_VALUE;
    unsigned keyreadsize = 0;
    unsigned keysize = 0;
    HMODULE lib = NULL;
    HANDLE map = NULL;
    HCRYPTPROV provider = 0;
    bool success = false;
    void *view = NULL;


    __try {

        lib = LoadLibraryW(L"advapi32.dll");
        if (!lib)
            __leave;
        cryptoapi = (_CRYPTOAPI *)SMemAlloc(sizeof(_CRYPTOAPI), __FILE__, __LINE__, 0);
        if (!cryptoapi)
            __leave;


        cryptoapi->CryptAcquireContext = (bool (*)(HCRYPTPROV *, LPCWSTR, LPCWSTR, unsigned, unsigned))GetProcAddress(lib, "CryptAcquireContextW"); if (!cryptoapi->CryptAcquireContext) __leave;
        cryptoapi->CryptCreateHash = (bool (*)(HCRYPTPROV, unsigned, HCRYPTKEY, unsigned, HCRYPTHASH *))GetProcAddress(lib, "CryptCreateHash"); if (!cryptoapi->CryptCreateHash) __leave;
        cryptoapi->CryptDestroyHash = (bool (*)(HCRYPTHASH))GetProcAddress(lib, "CryptDestroyHash"); if (!cryptoapi->CryptDestroyHash) __leave;
        cryptoapi->CryptDestroyKey = (bool (*)(HCRYPTKEY))GetProcAddress(lib, "CryptDestroyKey"); if (!cryptoapi->CryptDestroyKey) __leave;
        cryptoapi->CryptHashData = (bool (*)(HCRYPTHASH, unsigned char *, unsigned, unsigned))GetProcAddress(lib, "CryptHashData"); if (!cryptoapi->CryptHashData) __leave;
        cryptoapi->CryptImportKey = (bool (*)(HCRYPTPROV, unsigned char *, unsigned, HCRYPTKEY, unsigned, HCRYPTKEY *))GetProcAddress(lib, "CryptImportKey"); if (!cryptoapi->CryptImportKey) __leave;
        cryptoapi->CryptReleaseContext = (bool (*)(HCRYPTPROV, unsigned))GetProcAddress(lib, "CryptReleaseContext"); if (!cryptoapi->CryptReleaseContext) __leave;
        cryptoapi->CryptSignHash = (bool (*)(HCRYPTHASH, unsigned, LPCWSTR, unsigned, unsigned char *, unsigned *))GetProcAddress(lib, "CryptSignHashW"); if (!cryptoapi->CryptSignHash) __leave;



        if (!cryptoapi->CryptAcquireContext(&provider, L"Blizzard_Storm", MS_DEF_PROV_W, PROV_RSA_FULL, 0))
            if (!cryptoapi->CryptAcquireContext(&provider, L"Blizzard_Storm", MS_DEF_PROV_W, PROV_RSA_FULL, CRYPT_NEWKEYSET))
                __leave;




        wchar_t privatekeyfileWideString[MAX_PATH];
        MultiByteToWideChar(CP_UTF8, 0, privatekeyfilename, -1, privatekeyfileWideString, MAX_PATH);

        keyfile = CreateFileW(privatekeyfileWideString,
                              GENERIC_READ,
                              0,
                              NULL,
                              OPEN_EXISTING,
                              FILE_FLAG_NO_BUFFERING,
                              NULL);
        if (keyfile == INVALID_HANDLE_VALUE)
            __leave;
        unsigned sectorsize = GetSectorSize(privatekeyfilename);
        keysize = GetFileSize(keyfile, NULL);
        keyreadsize = (keysize + sectorsize - 1) / sectorsize * sectorsize;
        keydata = VirtualAlloc(NULL, keyreadsize, MEM_COMMIT, PAGE_READWRITE | PAGE_NOCACHE);
        if (!keydata)
            __leave;
        VirtualLock(keydata, keyreadsize);
        {
            DWORD bytesread;
            ReadFile(keyfile, keydata, keyreadsize, &bytesread, NULL);
            if (bytesread != keysize)
                __leave;
        }
        CloseHandle(keyfile);
        keyfile = INVALID_HANDLE_VALUE;


        if (!cryptoapi->CryptImportKey(provider, (unsigned char *)keydata, keysize, 0, 0, &key))
            __leave;


        map = CreateFileMappingW(file, NULL, PAGE_READWRITE | SEC_COMMIT, 0, 0, NULL);
        if (!map)
            __leave;
        view = MapViewOfFile(map, FILE_MAP_ALL_ACCESS, 0, 0, 0);
        if (!view)
            __leave;


        if (!cryptoapi->CryptCreateHash(provider, CALG_MD5, 0, 0, &hash))
            __leave;
        {
            unsigned filesize = GetFileSize(file, NULL);
            if (startinglocation + signaturelocation + *signaturelength > filesize)
                __leave;
            memset((unsigned char *)view + signaturelocation, 0, *signaturelength);
            if (!cryptoapi->CryptHashData(hash,
                                          (unsigned char *)view + startinglocation,
                                          filesize - startinglocation,
                                          0))
                __leave;
        }


        unsigned actualsignaturelength = *signaturelength - sizeof(_SIGNATUREHEADER);
        ((_SIGNATUREHEADER *)((unsigned char *)view + startinglocation + signaturelocation))->companyid = companyid;
        ((_SIGNATUREHEADER *)((unsigned char *)view + startinglocation + signaturelocation))->reserved = 0;
        bool result = cryptoapi->CryptSignHash(hash,
                                               AT_SIGNATURE,
                                               NULL,
                                               0,
                                               (unsigned char *)view + startinglocation + signaturelocation + sizeof(_SIGNATUREHEADER),
                                               &actualsignaturelength);
        *signaturelength = actualsignaturelength + sizeof(_SIGNATUREHEADER);
        if (!result)
            __leave;

        success = true;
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
            cryptoapi->CryptAcquireContext(&provider, L"Blizzard_Storm", MS_DEF_PROV_W, PROV_RSA_FULL, CRYPT_DELETEKEYSET);
        }
        if (cryptoapi)
            SMemFree(cryptoapi, __FILE__, __LINE__, 0);
        if (lib)
            FreeLibrary(lib);
    }

    return success;
}
