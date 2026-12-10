// registry.cpp (ours): Storm's SReg calls with the patcher's error logging. 2003 BNUpdate
// 0x424a90-0x424d10; 2003 Prepatch 0x402fe0-0x4031f0. A unit of its own by its own inf constant and
// static-init slot (BNUpdate .rdata 0x428380, xc 0x424cf0); the Prepatch links the same functions as
// a separate unit after util.cpp too. The name is ours; the functions' texts ("Registry error %s key")
// are the binaries'.
//
// The linker kept a different subset in each program: LogRegistryError, RegLoadString and
// RegSaveData are in both, RegLoadData and RegLoadValue only in BNUpdate, RegSaveString and
// RegSaveValue only in the Prepatch. The source order is inferred: loads, then saves.
//
// The load wrappers try the machine hive first (flags + SREG_FLAG_MACHINEWIDE: the 2003 code adds
// the flag rather than or-ing it in, which is the same for every caller since none passes it), then
// Storm's default search with the flags as given. A failure is logged unless the value simply does not
// exist; `logmissing` logs that too.
#include "common/common.h"

// s_inf (common.h): 2003 BNUpdate: 0x424cf0 (initialiser), 0x43c9d8; 2003 Prepatch: 0x4031d0, 0x423670

// Logs a failed load or save of `key`\`value` with the text of the last error, if there is one.
// 2003 BNUpdate: 0x424a90; 2003 Prepatch: 0x402fe0
void LogRegistryError(const char *key, const char *value, BOOL saving) {
    char text[0x100];

    VALIDATEBEGIN;
    VALIDATE(key);
    VALIDATE(value);
    VALIDATEENDVOID;

    text[0] = 0;
    DWORD error = GetLastError();
    if (error) {
        if (!SErrGetErrorStr(error, text, sizeof(text)) || !text[0])
            SStrPrintf(text, sizeof(text), "error 0x%08x", error);
    }
    LogPrintf("Registry error %s key '%s\\%s'\n%s\n\n", saving ? "saving" : "loading", key, value, text);
}

// 2003 BNUpdate: 0x424b40
BOOL RegLoadData(const char *key, const char *value, DWORD flags, void *buffer, DWORD buffersize, DWORD *bytes,
                 BOOL logmissing) {
    if (!SRegLoadData(key, value, flags + SREG_FLAG_MACHINEWIDE, buffer, buffersize, bytes) && !SRegLoadData(key, value, flags, buffer, buffersize, bytes)) {
        if (buffersize && buffer)
            *(char *)buffer = 0;
        if (logmissing || GetLastError() != ERROR_FILE_NOT_FOUND)
            LogRegistryError(key, value, FALSE);
        return FALSE;
    }
    return TRUE;
}

// 2003 BNUpdate: 0x424bc0; 2003 Prepatch: 0x403090
BOOL RegLoadString(const char *key, const char *value, DWORD flags, char *buffer, unsigned buffersize,
                   BOOL logmissing) {
    if (!SRegLoadString(key, value, flags + SREG_FLAG_MACHINEWIDE, buffer, buffersize) && !SRegLoadString(key, value, flags, buffer, buffersize)) {
        if (buffersize && buffer)
            *buffer = 0;
        if (logmissing || GetLastError() != ERROR_FILE_NOT_FOUND)
            LogRegistryError(key, value, FALSE);
        return FALSE;
    }
    return TRUE;
}

// 2003 BNUpdate: 0x424c40
BOOL RegLoadValue(const char *key, const char *value, DWORD flags, DWORD *result, BOOL logmissing) {
    if (!SRegLoadValue(key, value, flags + SREG_FLAG_MACHINEWIDE, result) && !SRegLoadValue(key, value, flags, result)) {
        if (result)
            *result = 0;
        if (logmissing || GetLastError() != ERROR_FILE_NOT_FOUND)
            LogRegistryError(key, value, FALSE);
        return FALSE;
    }
    return TRUE;
}

// 2003 BNUpdate: 0x424cb0; 2003 Prepatch: 0x403110
BOOL RegSaveData(const char *key, const char *value, DWORD flags, const void *data, DWORD bytes) {
    if (!SRegSaveData(key, value, flags, data, bytes)) {
        LogRegistryError(key, value, TRUE);
        return FALSE;
    }
    return TRUE;
}

// 2003 Prepatch: 0x403150
BOOL RegSaveString(const char *key, const char *value, DWORD flags, const char *string) {
    if (!SRegSaveString(key, value, flags, string)) {
        LogRegistryError(key, value, TRUE);
        return FALSE;
    }
    return TRUE;
}

// 2003 Prepatch: 0x403190
BOOL RegSaveValue(const char *key, const char *value, DWORD flags, DWORD data) {
    if (!SRegSaveValue(key, value, flags, data)) {
        LogRegistryError(key, value, TRUE);
        return FALSE;
    }
    return TRUE;
}

// Open questions
// - none
