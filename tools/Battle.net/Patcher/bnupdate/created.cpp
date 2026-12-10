// BNUpdate created.cpp (ours): the files and directories the patch created, kept so that the end of
// a successful run can append them to the uninstall file patch.cmd's SetUninstall names (undo.cpp
// writes the records). 2003 BNUpdate 0x401a40-0x401e40.
//
// Not attested: no __FILE__ use. The unit is fixed by the RTTI raw name ".?AUUNINSTALLNODE@@" (the
// node type's SMem tag), its two static lists (static-init entries 0x401a40 and 0x401a80, after its
// +inf entry 0x401d40) and its .rdata +inf (0x426374) between crc.cpp's and disk.cpp's. The name is
// ours.
//
// Compiler-generated code of this unit, from the source below:
//   the two list definitions give `dynamic initializer for g_createdDirs' 0x401a40 (construct 0x401a50,
//   atexit registration 0x401a60, atexit destructor 0x401a70) and the same for g_createdFiles
//   0x401a80-0x401ab0; the destructor is TSList<T>::~TSList (0x422f40, folded with the Mopaq-API's);
//   `dynamic initializer for inf' 0x401d40 (body 0x401d50) comes from common/common.h's s_inf;
//   TSList<UNINSTALLNODE>::NewNode 0x401d60 is common/stpl.h's template, instantiated by
//   AddCreatedFile and AddCreatedDirectories.
#include "bnupdate/bnupdate.h"

// 2003 BNUpdate: 0x42ef50 (directories), 0x42ef5c (files). The node type name is attested (RTTI).
TSList<UNINSTALLNODE> g_createdDirs;
TSList<UNINSTALLNODE> g_createdFiles;

static void WriteUninstallNodes(TSList<UNINSTALLNODE> *list, const char *what, UNDOWRITEPROC write, HANDLE file);
static void AddCreatedDirectories(const char *filename);

// Appends the created directories, then the created files, to the uninstall file, if patch.cmd named
// one. 2003 BNUpdate: 0x401ac0
void WriteUninstallList() {
    if (!HasUninstallFile())
        return;
    HANDLE file = OpenUninstallFile();
    if (file == INVALID_HANDLE_VALUE) {
        LogPrintf("WARNING: can't open uninstall list file\n%s\n\n", LastErrorString());
        return;
    }
    WriteUninstallNodes(&g_createdDirs, "directory", WriteUndoDirectory, file);
    WriteUninstallNodes(&g_createdFiles, "file", WriteUndoFile, file);
    CloseUninstallFile(file);
}

// 2003 BNUpdate: 0x401b20
static void WriteUninstallNodes(TSList<UNINSTALLNODE> *list, const char *what, UNDOWRITEPROC write, HANDLE file) {
    for (UNINSTALLNODE *node = list->Head(); node; node = list->Next(node))
        if (!write(file, node->name))
            LogPrintf("WARNING: can't add %s '%s' to uninstall list\n%s\n\n", what, node->name, LastErrorString());
}

// 2003 BNUpdate: 0x401b80
void FreeUninstallLists() {
    g_createdDirs.DeleteAll();
    g_createdFiles.DeleteAll();
}

// Records a file the patch wrote, once, and every directory between it and the install path.
// 2003 BNUpdate: 0x401bd0
void AddCreatedFile(const char *filename) {
    if (!filename) {
        SErrSetLastError(ERROR_INVALID_PARAMETER);
        return;
    }
    for (UNINSTALLNODE *node = g_createdFiles.Head(); node; node = g_createdFiles.Next(node))
        if (!SStrCmpI(filename, node->name, 0x7fffffff))
            return;
    UNINSTALLNODE *node = g_createdFiles.NewNode(STPL_LINK_TAIL, 0, 0);
    SStrCopy(node->name, filename, MAX_PATH);
    AddCreatedDirectories(filename);
}

// Records each parent directory of a file below the install path, from the innermost outwards, and
// stops at the first one already recorded. A file outside the install path records nothing.
// 2003 BNUpdate: 0x401c50
static void AddCreatedDirectories(const char *filename) {
    char directory[MAX_PATH];

    const char *installpath = GetInstallPath();
    if (SStrCmpI(installpath, filename, SStrLen(installpath)))
        return;
    SStrCopy(directory, filename, MAX_PATH);
    StripFileName(directory);
    while (SStrCmpI(installpath, directory, 0x7fffffff)) {
        for (UNINSTALLNODE *node = g_createdDirs.Head(); node; node = g_createdDirs.Next(node))
            if (!SStrCmpI(directory, node->name, 0x7fffffff))
                return;
        UNINSTALLNODE *node = g_createdDirs.NewNode(STPL_LINK_TAIL, 0, 0);
        SStrCopy(node->name, directory, MAX_PATH);
        StripFileName(directory);
    }
}

// Open questions
// - The "file" kind text is the pooled literal whose bytes follow the end of crc.cpp's table, which is
//   why string dumps show "-file" at 0x42a85f; nothing to do here.
// - FreeUninstallLists frees with the node type's raw name and line -2 through common/stpl.h's
//   DeleteNode, as the binary's inlined loop does.
