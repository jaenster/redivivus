#include "pch.h"
#include <Sha1.h>
#include <CryptRSA.h>
#include <Crypt/Signature.h>
#include "Key.h"

static bool VerifyFile(const char* filename, const char* hashname, Key& key);






int Verify(int argc, char* argv[])
{
    const char* name = "";

    if (argc < 3)
    {
        blz::cerr << "Signature Verify <filename> <keyname> [--noname] [--name=<NAME>]" << blz::endl;
        return 1;
    }
    if (argc > 2)
        name = argv[1];
    if (argc == 4)
    {
        if (!SStrCmpI(argv[3], "--noname"))
        {
            name = "";
        }
        else if (!SStrNCmpI(argv[3], "--name=", 7) && SStrLen(argv[3]) > 7)
        {
            name = argv[3] + 7;
        }
        else
        {
            blz::cerr << "Signature Verify <filename> <keyname> [--noname] [--name=<NAME>]" << blz::endl;
            return 1;
        }
    }


    Key key;
    if (!key.Load(argv[2]))
    {
        return 1;
    }



    if (VerifyFile(argv[1], name, key))
    {
        blz::cout << "File " << argv[1] << " is signed." << blz::endl;
        return 0;
    }
    else
    {
        blz::cerr << "File " << argv[1] << " is NOT signed." << blz::endl;
        return 1;
    }
}
































static bool VerifyFile(const char* filename, const char* hashname, Key& key)
{
    unsigned hashSize = key.m_modulus.m_size;
    unsigned char* hashData = (unsigned char*)_alloca(hashSize);

    const unsigned char* modulus = key.m_modulus.m_data;
    unsigned modulusSize = key.m_modulus.m_size;
    const unsigned char* pubExponent = key.m_pubExponent.m_data;
    unsigned pubExponentSize = key.m_pubExponent.m_size;


    unsigned char* stored = (unsigned char*)_alloca(modulusSize);

    HOSFILE h = OsCreateFile(filename, GENERIC_READ, FILE_SHARE_READ, OPEN_EXISTING, 0);
    if (h == (HOSFILE)INVALID_HANDLE_VALUE)
    {
        blz::cerr << "Can't open " << filename << ")" << blz::endl;
        return false;
    }
    uint64_t size = OsGetFileSize(h, (uint64_t)-1);
    if (size == (uint64_t)-1)
    {
        blz::cerr << "Can't get file size for " << filename << ")" << blz::endl;
        OsCloseFile(h);
        return false;
    }

    memset(hashData, 0xBB, hashSize);
    hashData[hashSize - 1] = 0x0B;

    Sha1 sha;
    sha.Initialize();
    const size_t bufsize = 0x1000000;
    auto buffer = blz::make_unique<unsigned char[]>(bufsize);
    uint64_t processedBytes = 0;
    while (processedBytes < size)
    {
        DWORD bytesToRead = bufsize;
        DWORD bytesRead = 0;
        if (!OsReadFile(h, buffer.get(), bytesToRead, &bytesRead))
        {
            blz::cerr << "Can't read from " << filename << ")" << blz::endl;
            OsCloseFile(h);
            return false;
        }
        bool finalSegment = processedBytes + bytesRead == size;


        if (finalSegment)
        {
            unsigned dataSize;
            if (Signature::HasMagic(buffer.get(), bytesRead, hashSize, dataSize))
            {
                const unsigned magic = 'SIGN';
                memcpy(stored, buffer.get() + dataSize + sizeof(magic), modulusSize);
                processedBytes += bytesRead;
                bytesRead = dataSize;
                processedBytes -= dataSize;
            }
        }


        sha.Append(buffer.get(), bytesRead);

        processedBytes += bytesRead;
        if (bytesRead == 0)
            break;
    }
    OsCloseFile(h);



    char shaname[1024];
    SStrCopySafe(shaname, hashname);
    SStrUpper(shaname);
    sha.Append(shaname);


    sha.Finalize(hashData);


    Crypt::RSA decoder;
    decoder.Prepare(modulus, modulusSize, pubExponent, pubExponentSize);
    decoder.Process(stored, modulusSize);


    return (bool)(memcmp(stored, hashData, modulusSize) == 0);
}
