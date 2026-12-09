#include "pch.h"
#include "Key.h"

static void Dump(Key::Num& num, FILE* file);










int Export(int argc, char* argv[])
{
    if (argc != 3)
    {
        blz::cerr << "Signature Export <keyname> <sourcecode>" << blz::endl;
        return 1;
    }

    Key key;
    if (!key.Load(argv[1]))
    {
        return 1;
    }

    FILE* file = OsFOpen(argv[2], "wt");
    if (!file)
    {
        blz::cerr << "Unable to open file for writing: " << argv[2];
        return 1;
    }

    fprintf(file, "namespace War3MapKey_ThirdPartyXXX {");
    fprintf(file, "\n");
    fprintf(file, "const uint8 s_modulus[] = {");
    Dump(key.m_modulus, file);
    fprintf(file, "};\n");
    fprintf(file, "const uint8 s_exponent[] = {");
    Dump(key.m_pubExponent, file);
    fprintf(file, "};\n");
    fprintf(file, "\n");
    fprintf(file, "}\n");

    blz::cout << "Exported public key." << blz::endl;

    return 0;
}

static void Dump(Key::Num& num, FILE* file)
{
    for (unsigned i = 0; i < num.m_size; ++i)
    {
        if (i % 8 == 0)
        {
            fprintf(file, "\n  ");
        }
        fprintf(file, "0x%02X, ", num.m_data[i]);
    }
    fprintf(file, "\n");
}
