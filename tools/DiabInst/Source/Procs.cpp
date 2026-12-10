// DiabInst Procs.cpp: starting programs for the script, and the cache of files loaded from the
// setup archive (struct RCEntry, attested by the RTTI name ".?AURCEntry@@" that its STPL list
// tags allocations with). INSTALL.EXE 0x404460-0x404d1f, between MiscSupp.cpp and SafeSF.cpp;
// __FILE__ lines 105 and 139.
#include <string.h>
#include "DiabInst.h"
#include "ScreenStack.h"

#include "stpl.h"

// A file loaded from the setup archive, kept until RCFreeAll. 0x1c bytes.
struct RCEntry {
    TSLink<RCEntry> m_link;                         /*0x00*/
    LPSTR m_pszName;                                /*0x08*/
    DWORD m_dwHash;                                 /*0x0c*/
    void *m_pData;                                  /*0x10*/
    DWORD m_dwSize;                                 /*0x14*/
    void (*m_pfnFree)(void **data);                 /*0x18*/
};

static BOOL s_bExecWaiting;                         // 1.00 INSTALL: 0044b6b4
static HANDLE s_hExecProcess = INVALID_HANDLE_VALUE; // 1.00 INSTALL: 00444268
// Its constructor and the atexit registration of its destructor are compiler-generated
// (1.00 INSTALL: 004048f0, 00404900, 00404910, 00404920).
static TSList<RCEntry> s_rcList;                    // 1.00 INSTALL: 0044b6b8

// Starts `file` in `dir` with the strings of list `args` as its arguments, from `dir` as the
// current directory. When `file` in `dir` is a shortcut, its target is started instead. With
// `wait`, the program must reach its input loop within a minute; the installer then polls it
// with timer 1 (PollExec) and starts nothing else until it ends. A failure shows error 410.
// Bug kept: without `wait` the process handle is never closed.
// Bug kept: a shortcut target without a backslash leaves the directory and file buffers unset.
// 1.00 INSTALL: 00404460
BOOL Exec(LPCSTR dir, LPCSTR file, LPCSTR args, BOOL wait) {
    SECURITY_ATTRIBUTES security;
    PROCESS_INFORMATION process;
    STARTUPINFOA startup;
    char workdir[MAX_PATH];
    char olddir[MAX_PATH];
    char exedir[0x1000];
    char exefile[0x1000];
    char arguments[0x1000];
    char cmdline[0x1000];
    char target[0x1000];
    char application[0x1000];
    char path[0x1000];
    char text[0x1000];

    if (s_bExecWaiting)
        return FALSE;
    strncpy(path, dir, sizeof(path));
    strncat(path, "\\", sizeof(path));
    strncat(path, file, sizeof(path));
    if (!FindSourceFile(path, target)) {
        if (!WaitForDrive(file[1] == ':' ? file : dir))
            return FALSE;
        strcpy(exefile, file);
        strcpy(exedir, dir);
    } else {
        char *slash = strrchr(target, '\\');
        if (slash) {
            strncpy(exedir, target, slash - target);
            exedir[slash - target] = '\0';
            strcpy(exefile, slash + 1);
        }
    }

    memset(&startup, 0, sizeof(startup));
    startup.cb = sizeof(startup);
    strcpy(arguments, "");
    for (; *args; args = NextStr(args))
        lstrcatA(lstrcatA(arguments, " "), args);
    if (exefile[1] == ':') {
        wsprintfA(application, "%s", exefile);
        wsprintfA(cmdline, "\"%s\" %s", exefile, arguments);
    } else {
        wsprintfA(application, "%s\\%s", exedir, exefile);
        wsprintfA(cmdline, "\"%s\\%s\" %s", exedir, exefile, arguments);
    }
    lstrcpyA(workdir, exedir);
    if (workdir[lstrlenA(workdir) - 1] == ':')
        lstrcatA(workdir, "\\");

    if (!GetCurrentDirectoryA(MAX_PATH, olddir) || !SetCurrentDirectoryA(workdir)) {




















        FormatErrorMessage(__FILE__, __LINE__, GetLastError(), text, IDS_EXEC_FAILED, file);
        SetShowErrors(1);
        return ReportError(IDD_SETUP_ERROR, text);
    }
    security.nLength = sizeof(security);
    security.lpSecurityDescriptor = NULL;
    security.bInheritHandle = FALSE;
    if (!CreateProcessA(application, cmdline, &security, &security, FALSE,
                        CREATE_DEFAULT_ERROR_MODE | NORMAL_PRIORITY_CLASS | CREATE_NEW_CONSOLE, NULL,
                        exedir, &startup, &process)) {
        DWORD error = GetLastError();
        SetCurrentDirectoryA(olddir);






















        FormatErrorMessage(__FILE__, __LINE__, error, text, IDS_EXEC_FAILED, exefile);
        SetShowErrors(1);
        return ReportError(IDD_SETUP_ERROR, text);
    }
    CloseHandle(process.hThread);
    SetCurrentDirectoryA(olddir);
    if (wait) {
        if (WaitForInputIdle(process.hProcess, 60000) == WAIT_TIMEOUT) {
            CloseHandle(process.hProcess);
            return FALSE;
        }
        s_bExecWaiting = TRUE;
        s_hExecProcess = process.hProcess;
        SetTimer(g_hWndSetup, EXEC_TIMER, 50, NULL);
    }
    return TRUE;
}

// Timer 1: once the program Exec waits for has ended, closes it, lets the screen object at
// 014519a0 continue and stops the timer. TRUE while it still runs. 1.00 INSTALL: 00404880
BOOL PollExec() {
    if (s_bExecWaiting && WaitForSingleObject(s_hExecProcess, 0) == WAIT_OBJECT_0) {
        s_bExecWaiting = FALSE;
        CloseHandle(s_hExecProcess);
        s_hExecProcess = INVALID_HANDLE_VALUE;
        if (g_ScreenStack.build())
            g_ScreenStack.realize(0);
        KillTimer(g_hWndSetup, EXEC_TIMER);
    }
    return s_bExecWaiting;
}

// Called at shutdown; empty in the release build. 1.00 INSTALL: 00404930
void ProcsShutdown() {
}

// Frees every cached file and its entry. 1.00 INSTALL: 00404940
void RCFreeAll() {
    for (RCEntry *entry = s_rcList.Head(); entry; entry = entry->m_link.Next()) {
        SafeFree(entry->m_pszName);
        entry->m_pfnFree(&entry->m_pData);
    }
    while (RCEntry *entry = s_rcList.Head())
        s_rcList.DeleteNode(entry);
}

// The free function of a cached file. 1.00 INSTALL: 004049b0
void RCFreeData(void **data) {
    SafeFree(*data);
}

// The entry of `name`, compared without case. 1.00 INSTALL: 004049e0
RCEntry *RCFind(LPCSTR name) {
    DWORD hash = RCHash(name);
    for (RCEntry *entry = s_rcList.Head(); entry; entry = entry->m_link.Next())
        if (entry->m_dwHash == hash && !lstrcmpiA(name, entry->m_pszName))
            return entry;
    return NULL;
}

// The hash of the file name part of `name`.
// Bug kept: the length limit counts down from -1, so only the first character is hashed.
// 1.00 INSTALL: 00404a30
DWORD RCHash(LPCSTR name) {
    LPCSTR slash = strrchr(name, '\\');
    LPCSTR ch = slash ? slash + 1 : name;
    DWORD hash = 0;
    DWORD count = (DWORD)-1;
    while (*ch) {
        hash = _rotl(tolower(*ch++) ^ hash, 7);
        if (!(count-- < 30))
            break;
    }
    return hash;
}

// Whether `data` is a cached file. 1.00 INSTALL: 00404a80
BOOL RCIsCached(void *data) {
    return RCFindData(data) != NULL;
}

// 1.00 INSTALL: 00404aa0
RCEntry *RCFindData(void *data) {
    for (RCEntry *entry = s_rcList.Head(); entry; entry = entry->m_link.Next())
        if (data == entry->m_pData)
            return entry;
    return NULL;
}

// Called for each cache hit; empty in the release build. 1.00 INSTALL: 00404ac0
void RCRelease(RCEntry *) {
}

// A new entry at the head of the cache. 1.00 INSTALL: 00404ad0
RCEntry *RCAdd(LPCSTR name, void *data, DWORD size, void (*freefn)(void **data)) {
    RCEntry *entry = s_rcList.NewNode(1, 0, 0);
    entry->m_pszName = NULL;
    entry->m_dwHash = 0;
    entry->m_pData = NULL;
    entry->m_dwSize = 0;
    entry->m_pszName = StrDup(name);
    entry->m_dwHash = RCHash(name);
    entry->m_pData = data;
    entry->m_dwSize = size;
    entry->m_pfnFree = freefn;
    return entry;
}

// File `name` of the setup archive, loaded once and then served from the cache. The data stays
// owned by the cache. 1.00 INSTALL: 00404b30
void *RCLoad(LPCSTR name, DWORD *size) {
    RCEntry *entry = RCFind(name);
    if (entry) {
        if (size)
            *size = entry->m_dwSize;
        RCRelease(entry);
        return entry->m_pData;
    }
    DWORD filesize;
    LPSTR data = LoadMpqFile(name, &filesize);
    if (!data)
        return NULL;
    if (size)
        *size = filesize;
    return RCAdd(name, data, filesize, RCFreeData)->m_pData;
}

// 1.00 INSTALL: 00404ba0 TSList<RCEntry>::TSList, 00404bc0 TSList<RCEntry>::~TSList and 00404c40
// TSList<RCEntry>::NewNode are the STPL templates of stpl.h.
