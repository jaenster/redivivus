#include "pch.h"
#include <Crypt/Signature.h>
#include "Key.h"









int Sign(int argc, char* argv[])
{
    const char* name = "";

    if (argc < 3)
    {
        blz::cerr << "Signature Sign <filename> <keyname> [--noname] [--name=<NAME>]" << blz::endl;
        return 1;
    }
    if (argc > 2)
        name = argv[1];
    if (argc > 3)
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
            blz::cerr << "Signature Sign <filename> <keyname> [--noname] [--name=<NAME>]" << blz::endl;
            return 1;
        }
    }

    Key key;
    if (!key.Load(argv[2]))
    {
        return 1;
    }


    blz::cout << "Loading data to be signed " << argv[1] << blz::endl;

    FILE* file = OsFOpen(argv[1], "rb");

    fseek(file, 0, SEEK_END);
    int length = ftell(file);
    blz::cout << "Data is " << length << " bytes" << blz::endl;
    auto data = blz::make_unique<unsigned char[]>(length + key.m_modulus.m_size + sizeof(unsigned));
    fseek(file, 0, SEEK_SET);
    fread(data.get(), 1, length, file);
    fclose(file);

    unsigned size = length;

    if (Signature::Generate(
            name,
            data.get(),
            size,
            key.m_modulus.m_data,
            key.m_modulus.m_size,
            key.m_privExponent.m_data,
            key.m_privExponent.m_size,
            key.m_pubExponent.m_data,
            key.m_pubExponent.m_size))
    {
        file = fopen(argv[1], "wb");



        size_t left = size;
        unsigned char* p = data.get();
        while (left > 0) {
            size_t chunk = 0x100000;
            if (chunk > left)
                chunk = left;
            size_t written = fwrite(p, 1, chunk, file);
            if (written != chunk)
            {
                int err = errno;
                fclose(file);
                blz::cerr << "Could not write signed file " << argv[1] << "(" << err << ")" << blz::endl;
                return 1;
            }
            left -= chunk;
            p += chunk;
        }
        fclose(file);

        blz::cout << "File " << argv[1] << " is now signed." << blz::endl;
        return 0;
    }
    else
    {
        blz::cerr << "Signing failed" << blz::endl;
        return 1;
    }
}
