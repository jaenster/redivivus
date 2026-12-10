// shared.cpp (ours): the names BNUpdate and the Prepatch stub agree on, and the global operators
// new and delete. The first object of both links: identical code at identical addresses in both
// programs (0x401000-0x401060), and its data - the window class and event names, then the "delete"
// and "new" allocation tags - opens .data in both. The unit name is ours; nothing in the binaries
// names it.
//
// The Prepatch looks for a running BNUpdate by its window class and its instance event; BNUpdate
// uses the same two names for itself (mainwnd.cpp, main.cpp).
#include "common/common.h"

// s_inf (common.h): 2003 BNUpdate: 0x401020 (initialiser), 0x42ef40; 2003 Prepatch: 0x401020, 0x423518

// 2003 BNUpdate: 0x401000; 2003 Prepatch: 0x401000
const char *GetUpdateWndClassName() {
    return "BNUpdateWndClass";
}

// 2003 BNUpdate: 0x401010; 2003 Prepatch: 0x401010
const char *GetUpdateInstanceEventName() {
    return "BNUpdate Check For Other Instances";
}

// 2003 BNUpdate: 0x401040; 2003 Prepatch: 0x401040
void operator delete(void *ptr) noexcept {
    if (ptr)
        SMemFree(ptr, "delete", -1, 0);
}

// Ours: the C++14 sized form, which MSVC 6 does not have.
void operator delete(void *ptr, size_t) noexcept {
    operator delete(ptr);
}

// No copy is left in either binary: BNUpdate's one use (0x4044d0, filelist.cpp) has it inlined.
void *operator new(size_t bytes) {
    return SMemAlloc((unsigned)bytes, "new", -1, 0);
}

// Open questions
// - none
