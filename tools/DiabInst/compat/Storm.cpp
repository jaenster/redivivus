// Ours, not original: the uninstaller's Storm calls, forwarded to the tree's 1.14d Storm through
// tools/MoPaq/compat/storm114 (the one place that includes Source/Storm headers).
#include "storm.h"
#include "tools/MoPaq/compat/storm114/Storm114.h"

void *STORMAPI SMemAlloc(unsigned bytes, const char *filename, int linenumber, unsigned flags) {
    return storm114::MemAlloc(bytes, filename, linenumber, flags);
}

BOOL STORMAPI SMemFree(void *ptr, const char *filename, int linenumber, unsigned flags) {
    return storm114::MemFree(ptr, filename, linenumber, flags);
}

void STORMAPI SErrSetLastError(DWORD errorcode) {
    storm114::ErrSetLastError(errorcode);
}

BOOL STORMAPI SErrGetErrorStr(DWORD errorcode, LPSTR buffer, DWORD bufferchars) {
    return storm114::ErrGetErrorStr(errorcode, buffer, bufferchars);
}
