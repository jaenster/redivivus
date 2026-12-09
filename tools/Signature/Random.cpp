#include "pch.h"










int Random(int argc, char* argv[])
{
    if (argc != 2)
    {
        fprintf(stderr, "Signature Random <length>\n");
        return 1;
    }

    unsigned length;
    sscanf(argv[1], "%u", &length);
    length /= 8;

    HCRYPTPROV provider;
    if (!CryptAcquireContext(&provider, NULL, MS_ENHANCED_PROV, PROV_RSA_FULL, 0))
    {
        printf("Could not acquire context [%u]\n", GetLastError());
        return 1;
    }

    unsigned char* secret = (unsigned char*)_alloca(length);
    CryptGenRandom(provider, length, secret);

    for (unsigned l = 0; l < length; ++l)
    {
        printf("%02X", secret[l]);
    }

    CryptReleaseContext(provider, 0);

    return 0;
}
