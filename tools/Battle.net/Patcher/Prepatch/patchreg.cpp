// Prepatch patchreg.cpp (ours): the Patch registry key the stub hands BNUpdate, and the game's
// install path. 2003 Prepatch 0x402200-0x4026a0.
//
// Not attested: the unit has no __FILE__ use. It is an object of its own by its static-init table
// entries (0x402680 its inf, 0x402200 the table below) and its own .rdata +inf constant (0x41c27c,
// followed by GetProductName's "Diablo II"). Its strings run from 0x41f708 to 0x420144, after
// prepatch.cpp's. The name is ours.
//
// What BNUpdate reads (model.md, "Registry"): Software\Battle.net\Patch with Patches (the patch
// archives, a multi-string: here the stub itself), KeepFiles = 1, and SrcData, DstData and Launcher,
// each a ';' list of full paths built from the game's InstallPath and the file names in
// g_patchFiles. BNUpdate deletes the whole key when it is done.
//
// The stub of the Lord of Destruction patches (LODPatch_110..114d) is the same code with two
// strings changed: GetProductName returns "Diablo II Expansion", and the SrcData files of
// g_patchFiles[0] are "d2exp.mpq;d2char.mpq". The install path is read from the "Diablo II" key in
// both. PREPATCH_LOD selects the LoD strings; without it this is the classic stub (D2Patch_110..114d).
// A definition, not a second unit: both strings are this unit's own data (the product name follows
// its +inf constant in .rdata, the file list is g_patchFiles in its .data), the LoD stub's code is the
// classic one's apart from addresses into .rdata, its resources are the same, and the two Rich
// headers list the same objects. The LoD stub was
// linked 2 min 9 s before the classic one (PE time stamps 2003-09-10 00:28:10 and 00:30:19); its
// .rdata is 8 bytes longer, the longer product name, and everything after it moves by 8. The macro's
// name is ours.
//
// The unit's `dynamic initializer for inf' (2003 Prepatch: 0x402680, body 0x402690) is the
// compiler's, from common/common.h's s_inf.
#include "Prepatch/prepatch.h"

#ifdef PREPATCH_LOD
#define PREPATCH_PRODUCT "Diablo II Expansion"
#define PREPATCH_SRCDATA "d2exp.mpq;d2char.mpq"
#else
#define PREPATCH_PRODUCT "Diablo II"
#define PREPATCH_SRCDATA "d2data.mpq;d2sfx.mpq"
#endif

// The value names are pointer variables (.data 0x41f708-0x41f72c), which is what makes
// g_patchFiles need a dynamic initialiser. The set-2 and set-3 names are not used by the stub,
// which writes set 1 only.
static const char *s_patchKey = "Patch";                    // 2003 Prepatch: 0x41f708
static const char *s_patchesValue = "Patches";              // 2003 Prepatch: 0x41f70c
static const char *s_srcDataValue = "SrcData";              // 2003 Prepatch: 0x41f710
static const char *s_dstDataValue = "DstData";              // 2003 Prepatch: 0x41f714
[[maybe_unused]] static const char *s_srcData2Value = "SrcData2"; // 2003 Prepatch: 0x41f718
[[maybe_unused]] static const char *s_dstData2Value = "DstData2"; // 2003 Prepatch: 0x41f71c
[[maybe_unused]] static const char *s_srcData3Value = "SrcData3"; // 2003 Prepatch: 0x41f720
[[maybe_unused]] static const char *s_dstData3Value = "DstData3"; // 2003 Prepatch: 0x41f724
static const char *s_launcherValue = "Launcher";            // 2003 Prepatch: 0x41f728
static const char *s_keepFilesValue = "KeepFiles";          // 2003 Prepatch: 0x41f72c

// The game's registry key and the value that holds its install directory (Software\Blizzard
// Entertainment\Diablo II\InstallPath). The LoD stub uses the same key.
static char s_gameKey[32] = "Diablo II";                    // 2003 Prepatch: 0x41f730
static char s_installPathValue[32] = "InstallPath";         // 2003 Prepatch: 0x41f750

// Patch\<valuename> = the files, each prefixed with the directory in the game key's <regvalue>.
// Entry 0's two arrays are static data; everything from its value name on is written by the
// dynamic initialiser (2003 Prepatch: 0x402200, body 0x402210 InitPatchFiles), because the value
// names are variables: the compiler initialises an aggregate statically only up to its first
// member that is not constant. Entries 3-7 are empty; the first 0 value name ends the table.
PATCHFILES g_patchFiles[8] = {                              // 2003 Prepatch: 0x41f790
    { "InstallPath", PREPATCH_SRCDATA, s_srcDataValue },
    { "InstallPath", "Patch_D2.mpq", s_dstDataValue },
    { "InstallPath", "Diablo II.exe", s_launcherValue },
};

static BOOL NextListItem(const char **cursor, char *buffer, unsigned buffersize);

// What the log header says is being patched. A constant array (.rdata 0x41c280), not a literal.
// 2003 Prepatch: 0x4023d0
const char *GetProductName() {
    static const char s_productName[] = PREPATCH_PRODUCT;
    return s_productName;
}

// The game's InstallPath, machine hive first. The last argument 1 makes RegLoadString log a missing
// value too ("Registry error loading key 'Diablo II\InstallPath'"); with 0 only other failures are
// logged. 2003 Prepatch: 0x4023e0
BOOL GetGameInstallPath(char *buffer, unsigned buffersize) {
    if (buffer)
        *buffer = 0;
    if (!buffer || !buffersize) {
        SErrSetLastError(ERROR_INVALID_PARAMETER);
        return FALSE;
    }
    return RegLoadString(s_gameKey, s_installPathValue, 0, buffer, buffersize, TRUE);
}

// Replaces Software\Battle.net\Patch: Patches = `patches` (a multi-string of exactly one name: the
// byte after the first terminator must be the second), KeepFiles = 1 (its result is not checked),
// then one ';' list per g_patchFiles entry. Both checks are evaluated before either is tested, so
// a NULL `patches` would be read. 2003 Prepatch: 0x402430
BOOL WritePatchRegistry(const char *patches) {
    const char *cursor;
    char name[MAX_PATH];
    char path[MAX_PATH];
    char directory[MAX_PATH];
    char value[0x514];

    BOOL valid = (patches != NULL) & (patches[SStrLen(patches) + 1] == 0);
    if (!valid) {
        SErrSetLastError(ERROR_INVALID_PARAMETER);
        return FALSE;
    }
    SRegDeleteKey(s_patchKey, SREG_FLAG_BATTLENET);
    if (!RegSaveData(s_patchKey, s_patchesValue, SREG_FLAG_BATTLENET | 0x80, patches, SStrLen(patches) + 2))
        return FALSE;
    RegSaveValue(s_patchKey, s_keepFilesValue, SREG_FLAG_BATTLENET, 1);
    for (PATCHFILES *entry = g_patchFiles; entry->valuename; ++entry) {
        if (!RegLoadString(s_gameKey, entry->regvalue, 0, directory, MAX_PATH, TRUE))
            return FALSE;
        value[0] = 0;
        BOOL first = TRUE;
        cursor = entry->files;
        while (NextListItem(&cursor, name, MAX_PATH)) {
            SStrCopy(path, directory, MAX_PATH);
            AppendPath(path, name, MAX_PATH);
            if (first)
                first = FALSE;
            else
                SStrPack(value, ";", sizeof(value));
            SStrPack(value, path, sizeof(value));
        }
        if (!RegSaveString(s_patchKey, entry->valuename, SREG_FLAG_BATTLENET, value))
            return FALSE;
    }
    return TRUE;
}

// The next item of a ';' list, empty items skipped. FALSE at the end.
// Bug kept: an item that ends in ';' is copied with the item's own length as the size, not
// `buffersize`, so a long item overruns the buffer; the table's names are short.
// 2003 Prepatch: 0x402610
static BOOL NextListItem(const char **cursor, char *buffer, unsigned buffersize) {
    if (!**cursor)
        return FALSE;
    while (**cursor == ';')
        ++*cursor;
    const char *separator = SStrChr(*cursor, ';');
    if (separator) {
        SStrCopy(buffer, *cursor, (DWORD)(separator - *cursor + 1));
        *cursor = separator + 1;
        return TRUE;
    }
    *cursor += SStrCopy(buffer, *cursor, buffersize);
    return *buffer != 0;
}

// Open questions
// - The 32 zero bytes between s_installPathValue and g_patchFiles (.data 0x41f770-0x41f790) are
//   initialised data that nothing reads; the same gap follows "InstallPath" in every Prepatch since
//   2000. A third char[32] or a larger second array; not reproduced.
