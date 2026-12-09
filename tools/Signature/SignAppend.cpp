#include "pch.h"











int SignAppend(int argc, char* argv[])
{
    const unsigned magic = 'SIGN';

    if (argc < 3)
    {
        blz::cerr << "Signature SignAppend <encryptedhash> <filename>" << blz::endl;
        return 1;
    }


    size_t hashLength = SStrLen(argv[1]) / 2;

    auto hashData = blz::make_unique<unsigned char[]>(hashLength);

    for (unsigned i = 0; i < hashLength; ++i)
    {
        sscanf(argv[1] + i * 2, "%02hhX", hashData.get() + i);
    }

    FILE* file = OsFOpen(argv[2], "ab");
    if (!file)
    {
        blz::cerr << "Could not open file for writing " << argv[2] << blz::endl;
        return 1;
    }

    unsigned char magicData[4];
    *(unsigned*)magicData = magic;


    size_t written = fwrite(magicData, 1, sizeof(magicData), file);
    if (written != sizeof(magicData))
    {
        int err = errno;
        fclose(file);
        blz::cerr << "Could not write signed file " << argv[2] << "(" << err << ")" << blz::endl;
        return 1;
    }

    fseek(file, 0, SEEK_END);
    written = fwrite(hashData.get(), 1, hashLength, file);
    if (written != hashLength)
    {
        int err = errno;
        fclose(file);
        blz::cerr << "Could not write signed file " << argv[2] << "(" << err << ")" << blz::endl;
        return 1;
    }

    fclose(file);

    blz::cout << "File " << argv[2] << " is now signed." << blz::endl;
    return 0;
}
