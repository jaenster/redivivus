#include "pch.h"
#include "Key.h"










int MakeKey(int argc, char* argv[])
{
    if (argc != 3)
    {
        blz::cerr << "Signature MakeKey <length> <keyfile>" << blz::endl;
        return 1;
    }

    unsigned keyLength = SStrToUnsigned(argv[1]);

    HCRYPTPROV hCryptProv;
    if (!CryptAcquireContext(&hCryptProv, NULL, MS_ENHANCED_PROV, PROV_RSA_FULL, 0))
    {
        blz::cerr << "Could not acquire crypto provider context" << blz::endl;
        return 1;
    }

    HCRYPTKEY hKey;
    if (!CryptGenKey(hCryptProv, CALG_RSA_KEYX, (keyLength << 16) | CRYPT_EXPORTABLE, &hKey))
    {
        blz::cerr << "Could not generate key" << blz::endl;
        CryptReleaseContext(hCryptProv, 0);
        return 1;
    }













    DWORD size = 20 + keyLength / 8 * 2 + keyLength / 16 * 5;
    unsigned char* key = new unsigned char[size];

    if (!CryptExportKey(hKey, 0, PRIVATEKEYBLOB, 0, key, &size))
    {
        blz::cerr << "Could not export key" << blz::endl;
        CryptDestroyKey(hKey);
        CryptReleaseContext(hCryptProv, 0);
        return 1;
    }

    CryptDestroyKey(hKey);
    CryptReleaseContext(hCryptProv, 0);

    Key save(keyLength / 8,
             key + 20,
             keyLength / 8,
             key + 20 + keyLength / 8 + keyLength / 16 * 5,
             4, key + 16);
    save.Dump();
    save.Save(argv[2]);

    blz::cout << "Generated key " << argv[2] << blz::endl;
    return 0;
}
