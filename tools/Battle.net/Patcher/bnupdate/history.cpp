// history.cpp (attested, line 15): patch.txt of a patch archive. 2003 BNUpdate 0x4055e0-0x4056a0;
// the +inf initialiser 0x405680/0x405690 comes from common.h. Names ours.
#include "bnupdate/bnupdate.h"

// 2003 BNUpdate: 0x4055e0
void FreeHistory(char *text) {
    if (!text) {
        SErrSetLastError(ERROR_INVALID_PARAMETER);
        return;
    }




    SMemFree(text, __FILE__, __LINE__, 0);
}

// patch.txt of the last archive of the multi-string `archives`, loaded with one extra zero byte; the
// caller frees it with FreeHistory. NULL when the archive does not open.
// 2003 BNUpdate: 0x405600
char *LoadHistory(const char *archives) {
    VALIDATEBEGIN;
    VALIDATE(archives);
    VALIDATEEND;

    const char *last;
    do {
        last = archives;
        archives += SStrLen(archives) + 1;
    } while (*archives);

    HSARCHIVE archive;
    if (!OpenPatchArchive(last, &archive, NULL))
        return NULL;
    char *text;
    DWORD bytes;
    // The load's result is not checked: `text` is what SFileLoadFileEx left in it.
    SFileLoadFileEx(archive, "patch.txt", (LPVOID *)&text, &bytes, 1, 0, NULL);
    SFileCloseArchive(archive);
    return text;
}

// Open questions: none.
