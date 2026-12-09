#include "pch.h"
#include <bc/main.h>
#include <StormStartup.h>
#include "Actions.h"




void PrintHelp()
{
    blz::cerr << "Signature <action>" << blz::endl;
    blz::cerr << "Where action is one of the following:" << blz::endl;
    blz::cerr << "\t" << "EncryptRSA <data> <keyname>" << blz::endl;
    blz::cerr << "\t" << "Export <keyname> <sourcecode>" << blz::endl;
    blz::cerr << "\t" << "GetHash <filename> <keyname> [--noname] [--name=<NAME>]" << blz::endl;
    blz::cerr << "\t" << "MakeKey <length> <keyfile>" << blz::endl;
    blz::cerr << "\t" << "MakePublic <keyname> <publickeyname>" << blz::endl;
    blz::cerr << "\t" << "Random <length>" << blz::endl;
    blz::cerr << "\t" << "Sign <filename> <keyname>[--noname][--name = <NAME>]" << blz::endl;
    blz::cerr << "\t" << "SignAppend <encryptedhash> <filename>" << blz::endl;
    blz::cerr << "\t" << "Verify <filename> <keyname> [--noname] [--name=<NAME>]" << blz::endl;
}












int bcMain(int argc, char* argv[])
{
    if (argc <= 2)
    {
        PrintHelp();
        return 1;
    }

    if (!bcStrCmpI(argv[1], "EncryptRSA"))
    {
        return EncryptRSA(argc - 1, argv + 1);
    }
    else if (!bcStrCmpI(argv[1], "Export"))
    {
        return Export(argc - 1, argv + 1);
    }
    else if (!bcStrCmpI(argv[1], "GetHash"))
    {
        return GetHash(argc - 1, argv + 1);
    }
    else if (!bcStrCmpI(argv[1], "MakeKey"))
    {
        return MakeKey(argc - 1, argv + 1);
    }
    else if (!bcStrCmpI(argv[1], "MakePublic"))
    {
        return MakePublic(argc - 1, argv + 1);
    }
    else if (!bcStrCmpI(argv[1], "Random"))
    {
        return Random(argc - 1, argv + 1);
    }
    else if (!bcStrCmpI(argv[1], "Sign"))
    {
        return Sign(argc - 1, argv + 1);
    }
    else if (!bcStrCmpI(argv[1], "SignAppend"))
    {
        return SignAppend(argc - 1, argv + 1);
    }
    else if (!bcStrCmpI(argv[1], "Verify"))
    {
        return Verify(argc - 1, argv + 1);
    }
    else {
        PrintHelp();
        return 1;
    }

    return 0;
}
