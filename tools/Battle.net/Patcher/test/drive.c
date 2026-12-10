/* drive.c: watches a patch run (the Prepatch stub, BNUpdate and whatever they start) and records it.
 *
 *   drive.exe <rules-file> <transcript-file>
 *
 * Runs in the same wine prefix as the program under test, which it starts itself (`launch`). It
 * does not drive a fixed sequence: the patcher has no input but its own message boxes, so the
 * driver watches and answers. Every poll (20 ms) it
 *   - notes every new process (Toolhelp snapshot): its image name, its parent, its command line,
 *     its current directory and its environment (read from the process's PEB), and, when the
 *     process ends, its exit code;
 *   - notes every new visible top-level window of a noted process: class and title (and, for a
 *     dialog, each child control's id, class and text; long texts as head, length and FNV-1a);
 *   - answers every dialog (#32770, which is what MessageBoxA and DialogBoxParamA show) after
 *     recording it: the button named by the first matching `answer` rule, else OK (1), else Cancel
 *     (2), else No (7).
 * Rules, one per line ('#' starts a comment):
 *
 *   launch <dir> <command line>       start the program under test once the rules are read, the way
 *                                     the Prepatch stub starts BNUpdate (CreateProcessA, no
 *                                     inherited handles, NORMAL_PRIORITY_CLASS, that directory)
 *   regset <HKCU|HKLM>\<key> <name> <type> <hex>
 *                                     set a registry value before the launch, exact bytes
 *   regsnap <image-name> <HKCU|HKLM>\<key>
 *                                     when such a process is noted, write every value under the
 *                                     key (the updater's launch contract, README.md)
 *   answer <title-substring|*> <id>   the button a dialog with that title gets
 *   kill <image-name>                 terminate such a process once it is noted (the game the
 *                                     patcher starts at the end: it must not run)
 *   first <ms>                        give up when no process appeared within this time (exit 3)
 *   quiet <ms>                        finish when every noted process has ended and nothing new
 *                                     appeared for this long
 *   limit <ms>                        give up after this long in all (exit 3; the live processes are
 *                                     written to the transcript and left to run.ts)
 *
 * Processes that exist when the driver starts, wine's own services, and the driver are not noted.
 * Processes are numbered #1, #2... in the order they were noted; the transcript refers to them
 * only by number and image name, never by pid. A finished run exits 0.
 */
#include <windows.h>
#include <tlhelp32.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAXP 64
#define MAXW 512
#define MAXR 32

typedef LONG(WINAPI *NtQIP)(HANDLE, int, PVOID, ULONG, PULONG);

struct Proc { DWORD pid; HANDLE h; int done; char name[MAX_PATH]; };
struct Rule { char what[256]; int id; };

static FILE *g_log;
static struct Proc g_p[MAXP];
static int g_np;
static DWORD g_old[1024];
static int g_nold;
static HWND g_w[MAXW];
static int g_nw;
static struct Rule g_answer[MAXR], g_kill[MAXR];
static int g_na, g_nk;
static struct { char image[MAX_PATH]; char key[512]; } g_snap[MAXR];
static int g_ns;
static NtQIP g_ntqip;
/* NtSuspendProcess / NtResumeProcess: a new process is held still while its parameter block is read,
 * because wine's loader in the new process replaces that block while it starts, and a read that
 * races it sees a part of it freed */
typedef LONG (WINAPI *NtSR)(HANDLE);
static NtSR g_ntsuspend, g_ntresume;

static const char *const WINE_OWN[] = {
    "services.exe", "winedevice.exe", "plugplay.exe", "explorer.exe", "rpcss.exe", "svchost.exe",
    "conhost.exe", "start.exe", "wineboot.exe", "winemenubuilder.exe", "rundll32.exe", "tabtip.exe",
    "drive.exe", NULL,
};

static void logf_(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vfprintf(g_log, fmt, ap);
    va_end(ap);
    fflush(g_log);
}

/* text with CR/LF/TAB made visible, so a transcript line is one line */
static void putText(const char *s)
{
    for (; *s; s++) {
        if (*s == '\r') continue;
        if (*s == '\n') fputs("\\n", g_log);
        else if (*s == '\t') fputs("\\t", g_log);
        else fputc(*s, g_log);
    }
}

/* a long control text (the patch notes in the result dialog) as its head, its length and its FNV-1a */
static void putLong(const char *s)
{
    size_t len = strlen(s);
    unsigned h = 2166136261u;
    char head[121];
    const char *p;
    if (len <= 160) { putText(s); return; }
    for (p = s; *p; p++) h = (h ^ (unsigned char)*p) * 16777619u;
    memcpy(head, s, 120); head[120] = 0;
    putText(head);
    fprintf(g_log, "...<%u chars, fnv1a %08x>", (unsigned)len, h);
}

static void putWide(const WCHAR *w, int n)
{
    char buf[8192];
    int k = WideCharToMultiByte(CP_ACP, 0, w, n, buf, sizeof buf - 1, NULL, NULL);
    buf[k < 0 ? 0 : k] = 0;
    putText(buf);
}

static int procIndex(DWORD pid)
{
    int i;
    for (i = 0; i < g_np; i++) if (g_p[i].pid == pid && !g_p[i].done) return i;
    return -1;
}

/* ---------------------------------------------------------------- reading another process's PEB */
/* the 32-bit layouts: PEB.ProcessParameters at 0x10; RTL_USER_PROCESS_PARAMETERS:
 * CurrentDirectory.DosPath 0x24, ImagePathName 0x38, CommandLine 0x40, Environment 0x48 */
static int readStr(HANDLE h, ULONG_PTR pp, int off, WCHAR *out, int max)
{
    USHORT len;
    DWORD buf;
    SIZE_T n;
    if (!ReadProcessMemory(h, (LPCVOID)(pp + off), &len, 2, &n)) return -1;
    if (!ReadProcessMemory(h, (LPCVOID)(pp + off + 4), &buf, 4, &n)) return -1;
    len /= 2;
    if (len > max) len = (USHORT)max;
    if (!ReadProcessMemory(h, (LPCVOID)(ULONG_PTR)buf, out, len * 2, &n)) return -1;
    return len;
}

static int cmpStr(const void *a, const void *b) { return strcmp(*(char *const *)a, *(char *const *)b); }

static int paramsReady(HANDLE h)
{
    WCHAR w[4];
    struct { LONG exit; PVOID peb; ULONG_PTR mask; LONG prio; ULONG_PTR pid, ppid; } pbi;
    DWORD pp32 = 0, envp = 0;
    SIZE_T n;
    if (!g_ntqip || g_ntqip(h, 0, &pbi, sizeof pbi, NULL) != 0 || !pbi.peb) return 0;
    if (!ReadProcessMemory(h, (LPCVOID)((ULONG_PTR)pbi.peb + 0x10), &pp32, 4, &n) || !pp32) return 0;
    if (!ReadProcessMemory(h, (LPCVOID)((ULONG_PTR)pp32 + 0x48), &envp, 4, &n) || !envp) return 0;
    /* the command line, the directory and the image path are all filled in */
    return readStr(h, pp32, 0x40, w, 4) > 0 && readStr(h, pp32, 0x24, w, 4) > 0 && readStr(h, pp32, 0x38, w, 4) > 0;
}

/* the parameters of a process wine has finished starting; 0 (and nothing written) while its
 * parameter block is not there yet */
static int dumpProcessParams(HANDLE h)
{
    struct { LONG exit; PVOID peb; ULONG_PTR mask; LONG prio; ULONG_PTR pid, ppid; } pbi;
    DWORD pp32 = 0, envp = 0;
    SIZE_T n;
    MEMORY_BASIC_INFORMATION mbi;
    static WCHAR w[32768];
    static char env[65536];
    char *vars[1024];
    int len, nv = 0, i, max;
    if (!g_ntqip || g_ntqip(h, 0, &pbi, sizeof pbi, NULL) != 0 || !pbi.peb) return 0;
    if (!ReadProcessMemory(h, (LPCVOID)((ULONG_PTR)pbi.peb + 0x10), &pp32, 4, &n) || !pp32) return 0;
    if (!ReadProcessMemory(h, (LPCVOID)((ULONG_PTR)pp32 + 0x48), &envp, 4, &n) || !envp) return 0;
    if ((len = readStr(h, pp32, 0x40, w, 32767)) < 0) return 0;
    logf_("  cmdline \""); putWide(w, len); logf_("\"\n");
    if ((len = readStr(h, pp32, 0x24, w, 32767)) >= 0) { logf_("  cwd \""); putWide(w, len); logf_("\"\n"); }
    if ((len = readStr(h, pp32, 0x38, w, 32767)) >= 0) { logf_("  image \""); putWide(w, len); logf_("\"\n"); }
    /* the environment block: UTF-16 strings up to an empty one, read up to the end of its region */
    memset(w, 0, sizeof w);
    if (!VirtualQueryEx(h, (LPCVOID)(ULONG_PTR)envp, &mbi, sizeof mbi)) return 1;
    max = (int)(((ULONG_PTR)mbi.BaseAddress + mbi.RegionSize - envp) / 2);
    if (max > 32766) max = 32766;
    if (!ReadProcessMemory(h, (LPCVOID)(ULONG_PTR)envp, w, max * 2, &n)) { logf_("  environment unreadable\n"); return 1; }
    {
        int at = 0, k;
        WCHAR *p = w;
        while (*p && nv < 1024 && p < w + max) {
            int l = lstrlenW(p);
            k = WideCharToMultiByte(CP_ACP, 0, p, l, env + at, (int)sizeof env - at - 1, NULL, NULL);
            if (k <= 0) break;
            env[at + k] = 0;
            vars[nv++] = env + at;
            at += k + 1;
            p += l + 1;
        }
    }
    qsort(vars, nv, sizeof vars[0], cmpStr);
    for (i = 0; i < nv; i++) { logf_("  env \""); putText(vars[i]); logf_("\"\n"); }
    return 1;
}

/* ---------------------------------------------------------------- processes */
/* ---------------------------------------------------------------- registry snapshots */
/* every value under the key and its subkeys, as type and hex bytes (strings also as text) */
static void dumpKey(HKEY root, const char *path, int depth)
{
    HKEY k;
    char name[256], sub[1024];
    BYTE data[4096];
    DWORD i, nn, nd, type;
    if (RegOpenKeyExA(root, path, 0, KEY_READ, &k) != ERROR_SUCCESS) { if (!depth) logf_("  key absent\n"); return; }
    logf_("  key \"%s\"\n", path);
    for (i = 0;; i++) {
        DWORD j;
        nn = sizeof name; nd = sizeof data;
        if (RegEnumValueA(k, i, name, &nn, NULL, &type, data, &nd) != ERROR_SUCCESS) break;
        logf_("    value \"%s\" type %lu len %lu hex ", name, type, nd);
        for (j = 0; j < nd; j++) logf_("%02x", data[j]);
        if (type == REG_SZ || type == REG_EXPAND_SZ || type == REG_MULTI_SZ) {
            logf_(" text \"");
            for (j = 0; j < nd; j++) {
                if (data[j] == 0) { if (j + 1 < nd) logf_("\\0"); }
                else if (data[j] == '\\') logf_("\\");
                else logf_("%c", data[j]);
            }
            logf_("\"");
        }
        logf_("\n");
    }
    for (i = 0;; i++) {
        nn = sizeof name;
        if (RegEnumKeyExA(k, i, name, &nn, NULL, NULL, NULL, NULL) != ERROR_SUCCESS) break;
        snprintf(sub, sizeof sub, "%s\\%s", path, name);
        dumpKey(root, sub, depth + 1);
    }
    RegCloseKey(k);
}

static void regSnap(const char *image)
{
    int i;
    for (i = 0; i < g_ns; i++) {
        const char *k = g_snap[i].key;
        HKEY root = !_strnicmp(k, "HKLM\\", 5) ? HKEY_LOCAL_MACHINE : HKEY_CURRENT_USER;
        if (_stricmp(g_snap[i].image, image)) continue;
        logf_("registry %s\n", k);
        dumpKey(root, k + 5, 0);
    }
}

/* how long (ms) a process has been put off because wine had not finished starting it: a count of
 * polls is not enough, a loaded machine stretches the poll interval */
static DWORD waited(DWORD pid)
{
    static DWORD pids[256], first[256];
    static int used;
    int i;
    for (i = 0; i < used; i++) if (pids[i] == pid) return GetTickCount() - first[i];
    if (used < 256) { pids[used] = pid; first[used++] = GetTickCount(); }
    return 0;
}

static int isWineOwn(const char *n)
{
    int i;
    for (i = 0; WINE_OWN[i]; i++) if (!_stricmp(n, WINE_OWN[i])) return 1;
    return 0;
}

static int wasThere(DWORD pid)
{
    int i;
    for (i = 0; i < g_nold; i++) if (g_old[i] == pid) return 1;
    return 0;
}

/* resume (when scanProcesses suspended it) and close a process handle that is not kept */
static void release(HANDLE h)
{
    if (!h) return;
    if (g_ntsuspend && g_ntresume) g_ntresume(h);
    CloseHandle(h);
}

static void scanProcesses(int initial)
{
    PROCESSENTRY32 pe;
    HANDLE s = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (s == INVALID_HANDLE_VALUE) return;
    pe.dwSize = sizeof pe;
    for (BOOL ok = Process32First(s, &pe); ok; ok = Process32Next(s, &pe)) {
        int i, parent;
        char name[MAX_PATH], path[MAX_PATH];
        DWORD n = sizeof path;
        HANDLE h;
        if (initial) { if (g_nold < 1024) g_old[g_nold++] = pe.th32ProcessID; continue; }
        if (pe.th32ProcessID == GetCurrentProcessId() || wasThere(pe.th32ProcessID) || procIndex(pe.th32ProcessID) >= 0) continue;
        h = OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ | PROCESS_TERMINATE | PROCESS_SUSPEND_RESUME | SYNCHRONIZE,
                        FALSE, pe.th32ProcessID);
        if (h && g_ntsuspend && g_ntresume) g_ntsuspend(h);
        /* a process caught while wine is still starting it has no name and no parameters yet: it is
         * looked at again on the next poll */
        strcpy(name, pe.szExeFile);
        if (!name[0] && h && QueryFullProcessImageNameA(h, 0, path, &n)) {
            const char *b = strrchr(path, '\\');
            strcpy(name, b ? b + 1 : path);
        }
        if (!name[0] || (h && !paramsReady(h) && waited(pe.th32ProcessID) < 10000)) { release(h); continue; }
        if (isWineOwn(name)) { release(h); if (g_nold < 1024) g_old[g_nold++] = pe.th32ProcessID; continue; }
        if (g_np >= MAXP) { release(h); continue; }
        i = g_np++;
        g_p[i].pid = pe.th32ProcessID;
        g_p[i].done = 0;
        g_p[i].h = h;
        strcpy(g_p[i].name, name);
        parent = procIndex(pe.th32ParentProcessID);
        logf_("process #%d \"%s\" parent %s%d\n", i + 1, name, parent >= 0 ? "#" : "", parent >= 0 ? parent + 1 : 0);
        if (!h) logf_("  cannot open the process\n");
        else if (!dumpProcessParams(h)) logf_("  parameters unreadable\n");
        regSnap(name);
        for (int k = 0; k < g_nk; k++)
            if (!_stricmp(g_kill[k].what, name) && h) {
                logf_("kill #%d \"%s\"\n", i + 1, name);
                TerminateProcess(h, 0xdead);
            }
        if (h && g_ntsuspend && g_ntresume) g_ntresume(h);
    }
    CloseHandle(s);
}

static int checkExits(void)
{
    int i, live = 0;
    for (i = 0; i < g_np; i++) {
        DWORD code;
        if (g_p[i].done) continue;
        if (!g_p[i].h) { g_p[i].done = 1; continue; }
        if (WaitForSingleObject(g_p[i].h, 0) == WAIT_OBJECT_0) {
            GetExitCodeProcess(g_p[i].h, &code);
            logf_("exit #%d \"%s\" %lu\n", i + 1, g_p[i].name, code);
            CloseHandle(g_p[i].h);
            g_p[i].h = NULL;
            g_p[i].done = 1;
        } else live++;
    }
    return live;
}

/* ---------------------------------------------------------------- windows */
static BOOL CALLBACK dumpChild(HWND h, LPARAM lp)
{
    char cls[64], txt[4096];
    if (GetParent(h) != (HWND)lp) return TRUE;
    GetClassNameA(h, cls, sizeof cls);
    txt[0] = 0;
    SendMessageTimeoutA(h, WM_GETTEXT, sizeof txt, (LPARAM)txt, SMTO_ABORTIFHUNG, 2000, NULL);
    /* the error dialog shows the log, whose "Log created at <time> on <date>" line differs on every
     * run: it is replaced before the text is hashed (compare.ts checks its format in the log file) */
    {
        char *t = strstr(txt, "Log created at "), *e;
        if (t) {
            t += 15;
            e = t + strcspn(t, "\r\n");
            if (e - t >= 6) { memmove(t + 6, e, strlen(e) + 1); memcpy(t, "<time>", 6); }
        }
    }
    logf_("  ctl %d %s%s \"", GetDlgCtrlID(h), cls, IsWindowVisible(h) ? "" : " hidden");
    putLong(txt);
    logf_("\"\n");
    return TRUE;
}

static void dumpWindow(const char *why, HWND h, int owner)
{
    char cls[64], txt[512];
    GetClassNameA(h, cls, sizeof cls);
    GetWindowTextA(h, txt, sizeof txt);
    logf_("%s #%d class %s \"", why, owner + 1, cls);
    putText(txt);
    logf_("\"\n");
    /* the updater's main and progress windows: title and class only. Their controls are created
     * and shown while the copy runs, so what is there when the driver looks is a matter of timing */
    if (strcmp(why, "window")) EnumChildWindows(h, dumpChild, (LPARAM)h);
}

static int buttonFor(HWND h)
{
    char title[512];
    int i;
    GetWindowTextA(h, title, sizeof title);
    for (i = 0; i < g_na; i++)
        if (!strcmp(g_answer[i].what, "*") || strstr(title, g_answer[i].what)) return g_answer[i].id;
    if (GetDlgItem(h, IDOK)) return IDOK;
    if (GetDlgItem(h, IDCANCEL)) return IDCANCEL;
    return IDNO;
}

static BOOL CALLBACK noteWindow(HWND h, LPARAM lp)
{
    DWORD pid;
    char cls[64];
    int i, owner;
    (void)lp;
    if (!IsWindowVisible(h)) return TRUE;
    GetWindowThreadProcessId(h, &pid);
    if ((owner = procIndex(pid)) < 0) return TRUE;
    for (i = 0; i < g_nw; i++) if (g_w[i] == h) return TRUE;
    if (g_nw < MAXW) g_w[g_nw++] = h;
    Sleep(300); /* let WM_INITDIALOG / the first paint fill the controls */
    GetClassNameA(h, cls, sizeof cls);
    if (strcmp(cls, "#32770")) { dumpWindow("window", h, owner); return TRUE; }
    dumpWindow("dialog", h, owner);
    i = buttonFor(h);
    logf_("press %d\n", i);
    PostMessageA(h, WM_COMMAND, MAKEWPARAM(i, BN_CLICKED), (LPARAM)GetDlgItem(h, i));
    return TRUE;
}

static BOOL CALLBACK dumpAll(HWND h, LPARAM lp)
{
    DWORD pid;
    int owner;
    (void)lp;
    GetWindowThreadProcessId(h, &pid);
    if (IsWindowVisible(h) && (owner = procIndex(pid)) >= 0) dumpWindow("window", h, owner);
    return TRUE;
}

/* "Name" or Name: the quoted or first word of p into out; returns the rest */
static const char *word(const char *p, char *out, size_t max)
{
    size_t n;
    const char *q;
    while (*p == ' ') p++;
    if (*p == '"') { q = strchr(p + 1, '"'); if (!q) q = p + strlen(p); p++; }
    else { q = p + strcspn(p, " "); }
    n = (size_t)(q - p) < max - 1 ? (size_t)(q - p) : max - 1;
    memcpy(out, p, n); out[n] = 0;
    if (*q == '"') q++;
    while (*q == ' ') q++;
    return q;
}

/* regset <HKCU|HKLM>\<key> <name> <type> <hex>: one registry value, exact bytes */
static int regSet(const char *p)
{
    char key[512], name[256], hex[8192];
    BYTE data[4096];
    int type, n = 0;
    HKEY k;
    p = word(p, key, sizeof key);
    p = word(p, name, sizeof name);
    hex[0] = 0;
    if (sscanf(p, "%d %8191s", &type, hex) < 1) return 0;
    for (const char *h = hex; h[0] && h[1] && n < (int)sizeof data; h += 2) { unsigned v; sscanf(h, "%2x", &v); data[n++] = (BYTE)v; }
    if (RegCreateKeyExA(!_strnicmp(key, "HKLM\\", 5) ? HKEY_LOCAL_MACHINE : HKEY_CURRENT_USER, key + 5, 0, NULL, 0, KEY_WRITE, NULL, &k, NULL) != ERROR_SUCCESS) return 0;
    n = RegSetValueExA(k, name, 0, (DWORD)type, data, (DWORD)n) == ERROR_SUCCESS;
    RegCloseKey(k);
    return n;
}

int main(int argc, char **argv)
{
    FILE *in;
    char line[2048], launchDir[MAX_PATH] = "", launchCmd[1024] = "";
    int firstMs = 60000, quietMs = 3000, limitMs = 900000, live;
    DWORD t0, lastActive;
    if (argc < 3) { fprintf(stderr, "usage: drive <rules> <transcript>\n"); return 2; }
    in = fopen(argv[1], "r");
    g_log = fopen(argv[2], "w");
    if (!in || !g_log) return 2;
    while (fgets(line, sizeof line, in)) {
        char cmd[32], what[256];
        const char *rest;
        int v, n = 0;
        line[strcspn(line, "\r\n")] = 0;
        if (!line[0] || line[0] == '#') continue;
        logf_("> %s\n", line);
        if (sscanf(line, "%31s %n", cmd, &n) < 1) continue;
        rest = line + n;
        if (!strcmp(cmd, "answer") || !strcmp(cmd, "kill")) {
            v = atoi(word(rest, what, sizeof what));
            if (!strcmp(cmd, "answer") && g_na < MAXR) { strcpy(g_answer[g_na].what, what); g_answer[g_na++].id = v; }
            if (!strcmp(cmd, "kill") && g_nk < MAXR) { strcpy(g_kill[g_nk].what, what); g_kill[g_nk++].id = 0; }
        } else if (!strcmp(cmd, "regsnap")) {
            if (g_ns >= MAXR) { logf_("bad rule\n"); return 2; }
            strcpy(g_snap[g_ns].key, word(rest, g_snap[g_ns].image, sizeof g_snap[g_ns].image));
            g_ns++;
        } else if (!strcmp(cmd, "regset")) {
            if (!regSet(rest)) { logf_("regset failed\n"); return 2; }
        } else if (!strcmp(cmd, "launch")) {
            strcpy(launchCmd, word(rest, launchDir, sizeof launchDir));
        } else if (sscanf(line, "first %d", &v) == 1) firstMs = v;
        else if (sscanf(line, "quiet %d", &v) == 1) quietMs = v;
        else if (sscanf(line, "limit %d", &v) == 1) limitMs = v;
        else { logf_("unknown rule\n"); return 2; }
    }
    fclose(in);
    g_ntqip = (NtQIP)(void (*)(void))GetProcAddress(GetModuleHandleA("ntdll.dll"), "NtQueryInformationProcess");
    g_ntsuspend = (NtSR)(void (*)(void))GetProcAddress(GetModuleHandleA("ntdll.dll"), "NtSuspendProcess");
    g_ntresume = (NtSR)(void (*)(void))GetProcAddress(GetModuleHandleA("ntdll.dll"), "NtResumeProcess");
    scanProcesses(1);
    /* the program under test is started the way the Prepatch stub starts BNUpdate (0x4020b0):
     * CreateProcessA(NULL, <command line>, ..., FALSE, NORMAL_PRIORITY_CLASS, NULL, <directory>) */
    if (launchCmd[0]) {
        STARTUPINFOA si;
        PROCESS_INFORMATION pi;
        memset(&si, 0, sizeof si);
        si.cb = sizeof si;
        if (!CreateProcessA(NULL, launchCmd, NULL, NULL, FALSE, NORMAL_PRIORITY_CLASS, NULL, launchDir, &si, &pi)) {
            logf_("launch failed %lu\n", GetLastError());
            fclose(g_log);
            return 3;
        }
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    }
    t0 = lastActive = GetTickCount();
    for (;;) {
        int before = g_np;
        scanProcesses(0);
        EnumWindows(noteWindow, 0);
        live = checkExits();
        if (live || g_np != before) lastActive = GetTickCount();
        if (!g_np && (int)(GetTickCount() - t0) > firstMs) { logf_("TIMEOUT no process\n"); fclose(g_log); return 3; }
        if (g_np && !live && (int)(GetTickCount() - lastActive) > quietMs) break;
        if ((int)(GetTickCount() - t0) > limitMs) {
            logf_("TIMEOUT limit\n");
            EnumWindows(dumpAll, 0);
            fclose(g_log);
            return 3;
        }
        Sleep(20);
    }
    logf_("done\n");
    fclose(g_log);
    return 0;
}
