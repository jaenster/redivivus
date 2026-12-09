#include "pch.h"
#include <CryptRSA.h>
#include "Key.h"

int EncryptRSA(int argc, char* argv[])
{
    if (argc != 3)
    {
        blz::cerr << "Signature EncryptRSA <data> <keyname>" << blz::endl;
        return 1;
    }

    Key key;
    if (!key.Load(argv[2]))
    {
        return 1;
    }


    unsigned length = (unsigned)SStrLen(argv[1]) / 2;

    if (length != key.m_modulus.m_size)
    {
        blz::cerr << "Data length=" << length << " modulusLength=" << key.m_modulus.m_size << blz::endl;
        return 1;
    }

    auto data = blz::make_unique<unsigned char[]>((size_t)length + 3);
    for (unsigned i = 0; i < length; ++i)
    {
        sscanf(argv[1] + i * 2, "%02hhX", data.get() + i);
    }

    Crypt::RSA encoder;
    encoder.Prepare(key.m_modulus.m_data,
                    key.m_modulus.m_size,
                    key.m_privExponent.m_data,
                    key.m_privExponent.m_size);

    encoder.Process(data.get(), length);

    for (unsigned i = 0; i < length; ++i)
    {
        printf("%02X", data[i]);
    }

    return 0;
}
