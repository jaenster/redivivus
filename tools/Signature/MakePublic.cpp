#include "pch.h"
#include "Key.h"













int MakePublic(int argc, char* argv[])
{
    if (argc != 3)
    {
        blz::cerr << "Signature MakePublic <keyname> <publickeyname>" << blz::endl;
        return 1;
    }

    Key key;
    if (!key.Load(argv[1]))
    {
        return 1;
    }


    key.Dump();
    key.SavePublic(argv[2]);
    blz::cout << "Exported public key." << argv[2] << blz::endl;

    return 0;
}
