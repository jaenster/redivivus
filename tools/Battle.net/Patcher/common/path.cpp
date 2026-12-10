// path.cpp (ours): file-name parts of a path and joining a name onto a directory. 2003 BNUpdate
// 0x424d10-0x424e30 (after registry.cpp); 2003 Prepatch 0x402cf0-0x402dd0, linked there BEFORE
// util.cpp, which is why it is a unit of its own: each has its own inf constant and static-init slot
// (BNUpdate .rdata 0x428384, xc 0x424e10). The name is ours. StripPath is only in BNUpdate.
//
// The last three are __stdcall in both binaries (ret 4, ret 4, ret 0xc).
#include "common/common.h"

// s_inf (common.h): 2003 BNUpdate: 0x424e10 (initialiser), 0x43c9dc; 2003 Prepatch: 0x402db0, 0x423564

// The file name in `path`: what follows the last backslash, after a drive colon; the whole path
// when it has neither.
// 2003 BNUpdate: 0x424d10; 2003 Prepatch: 0x402cf0
char *FindFileName(const char *path) {
    const char *colon = SStrChrR(path, ':');
    if (colon)
        path = colon + 1;
    const char *slash = SStrChrR(path, '\\');
    if (slash)
        return (char *)slash + 1;
    return (char *)path;
}

// Keeps only the file name of `path`, moved to its start.
// 2003 BNUpdate: 0x424d40
void __stdcall StripPath(char *path) {
    if (!path) {
        SErrSetLastError(ERROR_INVALID_PARAMETER);
        return;
    }
    char *name = FindFileName(path);
    if (name != path)
        memmove(path, name, SStrLen(name) + 1);
}

// Cuts the file name and the separator before it. A path without a separator becomes empty; after a
// drive colon only ("C:file") the colon goes as well.
// 2003 BNUpdate: 0x424d80; 2003 Prepatch: 0x402d20
void __stdcall StripFileName(char *path) {
    if (!path) {
        SErrSetLastError(ERROR_INVALID_PARAMETER);
        return;
    }
    char *name = FindFileName(path);
    if (name) {
        if (name != path)
            --name;
        *name = 0;
    }
}

// Appends `name` to the directory `path` with one backslash between them: trailing backslashes of
// `path` and leading ones of `name` are dropped. An empty `path` gets no backslash. Bounded by
// `pathsize` (SStrPack).
// 2003 BNUpdate: 0x424db0; 2003 Prepatch: 0x402d50
void __stdcall AppendPath(char *path, const char *name, unsigned pathsize) {
    int length = (int)SStrLen(path);
    if (length > 0) {
        for (int pos = length - 1; pos >= 0 && path[pos] == '\\'; --pos)
            path[pos] = 0;
        SStrPack(path, "\\", pathsize);
    }
    while (*name == '\\')
        ++name;
    SStrPack(path, name, pathsize);
}

// Open questions
// - none
