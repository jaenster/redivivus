// pkware.cpp (test only): the tree's PKWARE Data Compression Library, Source/Storm/3rdparty/PKWARE
// implode.cpp and explode.cpp, built natively for the Storm shims. Both files are included
// unchanged; pkshim/Source/globals/globals.h stands in for the tree's Game.exe globals header, of
// which implode needs one symbol (see there). On a 64-bit host pkshim/layout32.h gives implode's work
// structure its 32-bit layout, which the generated code depends on (see there).
#include "layout32.h"
#include "Source/Storm/3rdparty/PKWARE/implode.cpp"
#include "Source/Storm/3rdparty/PKWARE/explode.cpp"

size_t ShimSizeofTCmpStruct() {
    return sizeof(TCmpStruct);
}
size_t ShimSizeofTDcmpStruct() {
    return sizeof(TDcmpStruct);
}
