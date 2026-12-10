// BNUpdate game.cpp (ours): the source archives of each Blizzard product, for a patch whose SrcData
// does not list them. 2003 BNUpdate 0x405070-0x4055e0.
//
// Not attested: no __FILE__ use. The unit is fixed by its .rdata +inf (0x4263ac) followed by the
// product archive table (0x4263b0), and by its strings (0x42ae58-0x42afb4), which sit between
// filelist.cpp's and history.cpp's. Compiler-generated: `dynamic initializer for inf' 0x4055c0 (body
// 0x4055d0), from common/common.h's s_inf.
#include <ctype.h>
#include "bnupdate/bnupdate.h"

static BOOL BuildDiablo2List(char *dest, unsigned destsize);
static BOOL BuildListFromRegistry(const char *key, const PRODUCTFILE *files, int count, char *dest, unsigned destsize);
static BOOL BuildWarcraft3List(char *dest, unsigned destsize);
static BOOL BuildDiabloList(char *dest, unsigned destsize);
static BOOL BuildDiabloSpawnList(char *dest, unsigned destsize);
static BOOL BuildBroodWarList(char *dest, unsigned destsize);
static BOOL BuildStarcraftList(char *dest, unsigned destsize);
static BOOL PathListContains(const char *list, const char *name);
static char *StrStrI(const char *string, const char *search);

// Each product's archives: the registry value under the product's key that holds the directory, and
// the file in it (.rdata 0x4263b0-0x426418).
static const PRODUCTFILE s_diablo2Files[] = {                   // 0x4263b0
    {"InstallPath", "d2data.mpq"},
    {"InstallPath", "d2sfx.mpq"},
};
static const PRODUCTFILE s_diablo2ExpansionFiles[] = {          // 0x4263c0
    {"InstallPath", "d2exp.mpq"},
    {"InstallPath", "d2char.mpq"},
};
static const PRODUCTFILE s_warcraft3Files[] = {                 // 0x4263d0
    {"InstallPath", "war3.mpq"},
};
static const PRODUCTFILE s_warcraft3ExpansionFiles[] = {        // 0x4263d8
    {"InstallPath", "war3x.mpq"},
    {"InstallPath", "war3xlocal.mpq"},
};
static const PRODUCTFILE s_diabloFiles[] = {                    // 0x4263e8
    {"DiabloCD", "diabdat.mpq"},
    {"DiabloCD", "autorun.exe"},
};
static const PRODUCTFILE s_diabloSpawnFiles[] = {               // 0x4263f8
    {"DiabloSpawn", "spawn.mpq"},
};
static const PRODUCTFILE s_broodWarFiles[] = {                  // 0x426400
    {"InstallPath", "Broodat.mpq"},
    {"InstallPath", "Stardat.mpq"},
};
static const PRODUCTFILE s_starcraftFiles[] = {                 // 0x426410
    {"InstallPath", "Stardat.mpq"},
};

// Replaces the source list (SrcData, possibly empty) with the product's archives when the list
// names the product's main archive and the destination list (DstData) its patch archive. Anything
// else keeps the list as it is; an empty list counts as StarCraft. 2003 BNUpdate: 0x405070
BOOL BuildSourceList(char *dest, unsigned destsize, const char *dstdata) {
    VALIDATEBEGIN;
    VALIDATE(dest);
    VALIDATE(destsize);
    VALIDATE(dstdata);
    VALIDATEEND;

    if (PathListContains(dest, "War3.mpq") && PathListContains(dstdata, "War3Patch.mpq"))
        return BuildWarcraft3List(dest, destsize);
    if (PathListContains(dest, "d2exp.mpq") && PathListContains(dstdata, "patch_d2.mpq"))
        return BuildDiablo2List(dest, destsize);
    if (PathListContains(dest, "diabdat.mpq") && PathListContains(dstdata, "patch_rt.mpq"))
        return BuildDiabloList(dest, destsize);
    if (PathListContains(dest, "spawn.mpq") && PathListContains(dstdata, "patch_sh.mpq"))
        return BuildDiabloSpawnList(dest, destsize);
    if (PathListContains(dest, "broodat.mpq") && PathListContains(dstdata, "patch_rt.mpq"))
        return BuildBroodWarList(dest, destsize);
    if ((PathListContains(dest, "install.exe") || PathListContains(dest, "stardat.mpq") || PathListContains(dest, "")) &&
        PathListContains(dstdata, "patch_rt.mpq"))
        return BuildStarcraftList(dest, destsize);
    return TRUE;
}

// Lord of Destruction's archives when d2exp.mpq is in the install directory, else the classic game's.
// 2003 BNUpdate: 0x405200
static BOOL BuildDiablo2List(char *dest, unsigned destsize) {
    char path[MAX_PATH];
    SStrCopy(path, GetInstallPath(), MAX_PATH);
    if (!path[0])
        SStrCopy(path, ".", MAX_PATH);
    AppendPath(path, "d2exp.mpq", MAX_PATH);
    const PRODUCTFILE *files = (GetFileAttributesA(path) != 0xffffffff) ? s_diablo2ExpansionFiles : s_diablo2Files;
    return BuildListFromRegistry("Diablo II", files, 2, dest, destsize);
}

// dest = the files' paths, ';'-separated: each file in the directory its registry value names (user
// or machine key, quietly). FALSE as soon as a value is missing. 2003 BNUpdate: 0x405290
static BOOL BuildListFromRegistry(const char *key, const PRODUCTFILE *files, int count, char *dest, unsigned destsize) {
    BOOL first = TRUE;
    *dest = 0;
    while (count) {
        char path[MAX_PATH];
        --count;
        if (!RegLoadString(key, files->regvalue, 0, path, MAX_PATH, TRUE))
            return FALSE;
        if (first)
            first = FALSE;
        else
            SStrPack(dest, ";", destsize);
        AppendPath(path, files->file, MAX_PATH);
        SStrPack(dest, path, destsize);
        ++files;
    }
    return TRUE;
}

// The Frozen Throne's archives when war3x.mpq is in the install directory, else Reign of Chaos's.
// icons-WAR3.bni is put on the uninstall list first. 2003 BNUpdate: 0x405350
static BOOL BuildWarcraft3List(char *dest, unsigned destsize) {
    char path[MAX_PATH];
    SStrCopy(path, GetInstallPath(), MAX_PATH);
    if (!path[0])
        SStrCopy(path, ".", MAX_PATH);
    AppendPath(path, "icons-WAR3.bni", MAX_PATH);
    AddCreatedFile(path);
    SStrCopy(path, GetInstallPath(), MAX_PATH);
    if (!path[0])
        SStrCopy(path, "war3x.mpq", MAX_PATH);
    else
        AppendPath(path, "war3x.mpq", MAX_PATH);
    BOOL expansion = GetFileAttributesA(path) != 0xffffffff;
    return BuildListFromRegistry("Warcraft III", expansion ? s_warcraft3ExpansionFiles : s_warcraft3Files,
                                 expansion ? 2 : 1, dest, destsize);
}

// 2003 BNUpdate: 0x405440
static BOOL BuildDiabloList(char *dest, unsigned destsize) {
    return BuildListFromRegistry("Archives", s_diabloFiles, 2, dest, destsize);
}

// 2003 BNUpdate: 0x405460
static BOOL BuildDiabloSpawnList(char *dest, unsigned destsize) {
    return BuildListFromRegistry("Archives", s_diabloSpawnFiles, 1, dest, destsize);
}

// 2003 BNUpdate: 0x405480
static BOOL BuildBroodWarList(char *dest, unsigned destsize) {
    return BuildListFromRegistry("Starcraft", s_broodWarFiles, 2, dest, destsize);
}

// 2003 BNUpdate: 0x4054a0
static BOOL BuildStarcraftList(char *dest, unsigned destsize) {
    return BuildListFromRegistry("Starcraft", s_starcraftFiles, 1, dest, destsize);
}

// Whether name occurs (any case) in an entry of the ';'-separated list with no '\' after it in that
// entry, that is, in an entry's last path component. Only an empty list contains "".
// 2003 BNUpdate: 0x4054c0
static BOOL PathListContains(const char *list, const char *name) {
    if (!*name)
        return !*list;
    for (const char *found = StrStrI(list, name); found; found = StrStrI(found, name))
        for (; *found != '\\'; ++found)
            if (!*found || *found == ';')
                return TRUE;
    return FALSE;
}

// The first occurrence of search in string, compared through tolower; string itself when search is
// empty. Not Storm's SStrStrI. 2003 BNUpdate: 0x405530
static char *StrStrI(const char *string, const char *search) {
    if (!*search)
        return (char *)string;
    for (; *string; ++string) {
        const char *s = search;
        const char *c = string;
        while (*s && tolower(*c) == tolower(*s)) {
            ++s;
            if (!*++c)
                break;
        }
        if (!*s)
            return (char *)string;
    }
    return NULL;
}

// Open questions
// - The Lord of Destruction list is d2exp.mpq and d2char.mpq only, without the classic d2data.mpq and
//   d2sfx.mpq, and the Frozen Throne list war3x.mpq and war3xlocal.mpq without war3.mpq: the table
//   pointers and counts say so. Whether Blizzard meant the classic files to be searched too is not
//   known; a patch built for an expansion carries what it needs in the patch archive.
// - The Diablo values ("DiabloCD", "DiabloSpawn") are read under the key "Archives".
