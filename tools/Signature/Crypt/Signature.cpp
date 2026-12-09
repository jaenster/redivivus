#include "EnginePch.h"
#include <SBig.h>
#include <CryptRSA.h>
#include <Sha1.h>
#include "Signature.h"
























namespace Signature
{

const unsigned magic = 'SIGN';

bool HasMagic(const unsigned char* data, unsigned size, unsigned modulusSize, unsigned& dataSize)
{
    dataSize = size - modulusSize - sizeof(magic);

    if (size >= modulusSize + sizeof(magic))
    {
        unsigned value = *(const unsigned*)(data + dataSize);
        if (value == magic)
        {
            return true;
        }
        else
        {
            return false;
        }
    }
    else
    {
        return false;
    }
}







void Hash(const char* name, const unsigned char* data, unsigned size, unsigned char* const digest, unsigned splitOffset)
{
    Sha1 sha;
    sha.Initialize();


    if (splitOffset)
    {


        sha.Append(data + splitOffset, size - splitOffset);
        sha.Append(data, splitOffset);
    }
    else
        sha.Append(data, size);



    char shaname[1024];
    SStrCopySafe(shaname, name);
    SStrUpper(shaname);
    sha.Append(shaname);


    sha.Finalize(digest);
}










bool Verify(const char* name, const unsigned char* data, unsigned size, const unsigned char* modulus, unsigned modulusSize, const unsigned char* pubExponent, unsigned pubExponentSize, unsigned splitOffset)
{
    BC_ASSERT(splitOffset <= size);

    unsigned dataSize;
    if (!HasMagic(data, size, modulusSize, dataSize))
    {
        return false;
    }

    unsigned char* generated = (unsigned char*)_alloca(modulusSize);


    memset(generated, 0xBB, modulusSize);
    generated[modulusSize - 1] = 0x0B;


    Hash(name, data, dataSize, generated, splitOffset);


    unsigned char* stored = (unsigned char*)_alloca(modulusSize);
    memcpy(stored, data + dataSize + sizeof(magic), modulusSize);

    Crypt::RSA decoder;
    decoder.Prepare(modulus, modulusSize, pubExponent, pubExponentSize);
    decoder.Process(stored, modulusSize);


    return (bool)(memcmp(stored, generated, modulusSize) == 0);
}












bool Generate(const char* name, unsigned char* data, unsigned& size, const unsigned char* modulus, unsigned modulusSize, const unsigned char* privExponent, unsigned privExponentSize, const unsigned char* pubExponent, unsigned pubExponentSize)
{
    unsigned dataSize;
    if (!HasMagic(data, size, modulusSize, dataSize))
    {
        dataSize = size;
    }

    unsigned char* original = (unsigned char*)_alloca(modulusSize);


    memset(original, 0xBB, modulusSize);
    original[modulusSize - 1] = 0x0B;


    Hash(name, data, dataSize, original, 0);

    unsigned char* generated = (unsigned char*)_alloca(modulusSize);
    memcpy(generated, original, modulusSize);


    Crypt::RSA encoder;
    encoder.Prepare(modulus, modulusSize, privExponent, privExponentSize);
    encoder.Process(generated, modulusSize);


    unsigned char* check = (unsigned char*)_alloca(modulusSize);
    memcpy(check, generated, modulusSize);

    Crypt::RSA decoder;
    decoder.Prepare(modulus, modulusSize, pubExponent, pubExponentSize);
    decoder.Process(check, modulusSize);

    if (memcmp(check, original, modulusSize))
    {

        return false;
    }


    *(unsigned*)(data + dataSize) = magic;
    memcpy(data + dataSize + sizeof(magic), generated, modulusSize);


    size = dataSize + sizeof(magic) + modulusSize;


    return true;
}







bool GetHash(const char* name, unsigned char* data, unsigned& size, unsigned modulusSize, unsigned char* hashResult)
{
    unsigned dataSize;
    if (!HasMagic(data, size, modulusSize, dataSize))
    {
        dataSize = size;
    }

    unsigned char* original = (unsigned char*)_alloca(modulusSize);


    memset(original, 0xBB, modulusSize);
    original[modulusSize - 1] = 0x0B;


    Hash(name, data, dataSize, original, 0);


    memcpy(hashResult, original, modulusSize);
    return true;
}

}
