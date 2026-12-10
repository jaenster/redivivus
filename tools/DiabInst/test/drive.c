/* drive.c: drives INSTALL.EXE (the bitmap main window and its Win32 dialogs) from a step file.
 *
 *   drive.exe <steps-file> <transcript-file>
 *
 * Runs in the same wine prefix as the installer, which it does not start itself: it waits for the
 * installer's windows to appear. Steps, one per line ('#' starts a comment):
 *
 *   main <title-substring> [ms]   wait for the visible top-level window whose title contains the text,
 *                                 not a dialog; it receives the `key` steps
 *   key <c>                       a hotkey to the main window: WM_KEYDOWN, WM_CHAR, WM_KEYUP
 *                                 (c is a letter or one of esc, enter, backspace)
 *   dialog <title-substring> [ms] wait for a visible dialog (#32770) with that title, write its contents
 *                                 to the transcript; it becomes the current dialog
 *   text <id> <text...>           WM_SETTEXT on a control of the current dialog (the rest of the line)
 *   press <id>                    WM_COMMAND BN_CLICKED <id> to the current dialog (1 OK, 2 Cancel,
 *                                 6 Yes, 7 No)
 *   gone [ms]                     wait until the current dialog is destroyed
 *   sleep <ms>
 *   idle [ms]                     wait until no dialog is visible for 1.5 s
 *   end [ms]                      wait for every top-level window of the installer to disappear
 *   dump                          write every visible window and its controls to the transcript
 *
 * An "Insert Disc" dialog is answered automatically during every wait (see poll() at the end).
 *
 * Every dialog that appears, expected or not, is written to the transcript once (title, then each
 * control's id, class and text), so the transcript is the dialog-level behaviour of a run. On a
 * timeout the driver writes every visible window, and exits 3; a finished step file exits 0.
 */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

static FILE *g_log;
static HWND g_main, g_dlg;
static DWORD g_instPid;
static HWND g_seen[512];
static int g_nseen;

static void logf_(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vfprintf(g_log, fmt, ap);
    va_end(ap);
    fflush(g_log);
}

/* control text with CR/LF/TAB made visible, so a transcript line is one line */
static void putText(const char *s);
static void putText(const char *s)
{
    size_t len = strlen(s);
    if (len > 160) {
        unsigned h = 2166136261u;
        const char *p;
        char head[121];
        for (p = s; *p; p++) h = (h ^ (unsigned char)*p) * 16777619u;
        memcpy(head, s, 120); head[120] = 0;
        putText(head);
        fprintf(g_log, "...<%u chars, fnv1a %08x>", (unsigned)len, h);
        return;
    }
    for (; *s; s++) {
        if (*s == '\r') continue;
        if (*s == '\n') fputs("\\n", g_log);
        else if (*s == '\t') fputs("\\t", g_log);
        else fputc(*s, g_log);
    }
}

static BOOL CALLBACK dumpChild(HWND h, LPARAM lp)
{
    char cls[64], txt[4096];
    (void)lp;
    if (GetParent(h) != (HWND)lp) return TRUE;
    GetClassNameA(h, cls, sizeof cls);
    txt[0] = 0;
    SendMessageTimeoutA(h, WM_GETTEXT, sizeof txt, (LPARAM)txt, SMTO_ABORTIFHUNG, 2000, NULL);
    logf_("  ctl %d %s%s \"", GetDlgCtrlID(h), cls, IsWindowVisible(h) ? "" : " hidden");
    putText(txt);
    logf_("\"\n");
    return TRUE;
}

static void dumpWindow(const char *why, HWND h)
{
    char cls[64], txt[512];
    GetClassNameA(h, cls, sizeof cls);
    GetWindowTextA(h, txt, sizeof txt);
    logf_("%s \"", why);
    putText(txt);
    logf_("\" class %s\n", cls);
    EnumChildWindows(h, dumpChild, (LPARAM)h);
}

struct Find { const char *title; int dialog; HWND found; };

static BOOL CALLBACK findTop(HWND h, LPARAM lp)
{
    struct Find *f = (struct Find *)lp;
    char cls[64], txt[512];
    DWORD pid;
    if (!IsWindowVisible(h)) return TRUE;
    GetWindowThreadProcessId(h, &pid);
    if (pid == GetCurrentProcessId()) return TRUE;
    GetClassNameA(h, cls, sizeof cls);
    if (f->dialog != (strcmp(cls, "#32770") == 0)) return TRUE;
    GetWindowTextA(h, txt, sizeof txt);
    if (f->title && !strstr(txt, f->title)) return TRUE;
    f->found = h;
    return FALSE;
}

/* every visible dialog not seen before goes into the transcript */
static BOOL CALLBACK noteNew(HWND h, LPARAM lp)
{
    char cls[64];
    int i;
    (void)lp;
    if (!IsWindowVisible(h)) return TRUE;
    GetClassNameA(h, cls, sizeof cls);
    if (strcmp(cls, "#32770") != 0) return TRUE;
    for (i = 0; i < g_nseen; i++) if (g_seen[i] == h) return TRUE;
    if (g_nseen < 512) g_seen[g_nseen++] = h;
    dumpWindow("dialog", h);
    return TRUE;
}

static BOOL CALLBACK dumpAll(HWND h, LPARAM lp)
{
    (void)lp;
    if (IsWindowVisible(h)) dumpWindow("window", h);
    return TRUE;
}

static void fail(const char *what)
{
    logf_("TIMEOUT %s\n", what);
    EnumWindows(dumpAll, 0);
    fclose(g_log);
    exit(3);
}

static void poll(void);

static HWND waitFor(const char *title, int dialog, int ms)
{
    struct Find f;
    DWORD t0 = GetTickCount();
    for (;;) {
        poll();
        f.title = title; f.dialog = dialog; f.found = NULL;
        EnumWindows(findTop, (LPARAM)&f);
        if (f.found) { EnumWindows(noteNew, 0); return f.found; } /* a dialog that appeared during poll() is recorded too */
        if ((int)(GetTickCount() - t0) > ms) return NULL;
        Sleep(100);
    }
}

static int vkOf(const char *k, char *ch)
{
    if (!_stricmp(k, "esc")) { *ch = 27; return VK_ESCAPE; }
    if (!_stricmp(k, "enter")) { *ch = 13; return VK_RETURN; }
    if (!_stricmp(k, "backspace")) { *ch = 8; return VK_BACK; }
    *ch = k[0];
    return toupper((unsigned char)k[0]);
}

int main(int argc, char **argv)
{
    FILE *in;
    char line[1024];
    if (argc < 3) { fprintf(stderr, "usage: drive <steps> <transcript>\n"); return 2; }
    in = fopen(argv[1], "r");
    g_log = fopen(argv[2], "w");
    if (!in || !g_log) return 2;
    while (fgets(line, sizeof line, in)) {
        char cmd[32], arg[512], *rest;
        int n = 0, ms;
        line[strcspn(line, "\r\n")] = 0;
        if (!line[0] || line[0] == '#') continue;
        arg[0] = 0;
        if (sscanf(line, "%31s %n", cmd, &n) < 1) continue;
        rest = line + n;
        logf_("> %s\n", line);
        if (!strcmp(cmd, "main") || !strcmp(cmd, "dialog")) {
            /* the title may be quoted (spaces); an optional timeout follows */
            const char *p = rest;
            ms = 60000;
            if (*p == '"') {
                const char *q = strchr(p + 1, '"');
                if (!q) q = p + strlen(p);
                memcpy(arg, p + 1, q - p - 1); arg[q - p - 1] = 0;
                if (*q) ms = atoi(q + 1) ? atoi(q + 1) : ms;
            } else {
                sscanf(p, "%511s %d", arg, &ms);
            }
            if (!strcmp(cmd, "main")) {
                g_main = waitFor(arg, 0, ms);
                if (!g_main) fail(line);
                GetWindowThreadProcessId(g_main, &g_instPid);
                dumpWindow("main", g_main);
            } else {
                g_dlg = waitFor(arg, 1, ms);
                if (!g_dlg) fail(line);
                Sleep(300); /* let WM_INITDIALOG fill the controls */
            }
        } else if (!strcmp(cmd, "key")) {
            char ch;
            int vk = vkOf(rest, &ch);
            UINT sc = MapVirtualKeyA(vk, 0);
            if (!g_main) fail("key without main window");
            PostMessageA(g_main, WM_KEYDOWN, vk, 1 | (sc << 16));
            PostMessageA(g_main, WM_CHAR, (unsigned char)ch, 1 | (sc << 16));
            PostMessageA(g_main, WM_KEYUP, vk, 1 | (sc << 16) | 0xC0000000u);
        } else if (!strcmp(cmd, "text")) {
            int id = 0;
            sscanf(rest, "%d %n", &id, &n);
            if (!g_dlg || !GetDlgItem(g_dlg, id)) fail(line);
            SendMessageA(GetDlgItem(g_dlg, id), WM_SETTEXT, 0, (LPARAM)(rest + n));
        } else if (!strcmp(cmd, "press")) {
            int id = atoi(rest);
            HWND c;
            if (!g_dlg || !IsWindow(g_dlg)) fail(line);
            c = GetDlgItem(g_dlg, id);
            PostMessageA(g_dlg, WM_COMMAND, MAKEWPARAM(id, BN_CLICKED), (LPARAM)c);
        } else if (!strcmp(cmd, "gone")) {
            DWORD t0 = GetTickCount();
            ms = atoi(rest) ? atoi(rest) : 60000;
            while (g_dlg && IsWindow(g_dlg) && IsWindowVisible(g_dlg)) {
                poll();
                if ((int)(GetTickCount() - t0) > ms) fail(line);
                Sleep(100);
            }
        } else if (!strcmp(cmd, "sleep")) {
            DWORD t0 = GetTickCount();
            ms = atoi(rest);
            while ((int)(GetTickCount() - t0) < ms) { poll(); Sleep(100); }
        } else if (!strcmp(cmd, "idle")) {
            DWORD t0 = GetTickCount(), quiet = GetTickCount();
            ms = atoi(rest) ? atoi(rest) : 600000;
            for (;;) {
                struct Find f = { NULL, 1, NULL };
                poll();
                EnumWindows(findTop, (LPARAM)&f);
                if (f.found) quiet = GetTickCount();
                else if (GetTickCount() - quiet > 1500) break;
                if ((int)(GetTickCount() - t0) > ms) fail(line);
                Sleep(100);
            }
        } else if (!strcmp(cmd, "end")) {
            DWORD t0 = GetTickCount();
            ms = atoi(rest) ? atoi(rest) : 60000;
            for (;;) {
                struct Find f = { NULL, 0, NULL }, g = { NULL, 1, NULL };
                poll();
                EnumWindows(findTop, (LPARAM)&f);
                EnumWindows(findTop, (LPARAM)&g);
                if (!f.found && !g.found) break;
                if ((int)(GetTickCount() - t0) > ms) fail(line);
                Sleep(100);
            }
        } else if (!strcmp(cmd, "dump")) {
            EnumWindows(dumpAll, 0);
        } else {
            logf_("unknown step\n");
            return 2;
        }
    }
    logf_("done\n");
    fclose(g_log);
    return 0;
}

/* The Insert Disc dialog (1323) is answered whenever it appears: the disc named in its text is
 * requested from the harness through C:\h\swap.req (run.ts re-points the D: drive and deletes the
 * file), then OK makes the installer retry. */
static int g_swaps;

static BOOL CALLBACK findInsertDisc(HWND h, LPARAM lp)
{
    char cls[64], txt[256];
    if (!IsWindowVisible(h)) return TRUE;
    GetClassNameA(h, cls, sizeof cls);
    GetWindowTextA(h, txt, sizeof txt);
    if (strcmp(cls, "#32770") || strcmp(txt, "Insert Disc")) return TRUE;
    *(HWND *)lp = h;
    return FALSE;
}

static void poll(void)
{
    HWND h = NULL;
    char txt[512];
    const char *disc;
    FILE *f;
    DWORD t0;
    EnumWindows(noteNew, 0);
    EnumWindows(findInsertDisc, (LPARAM)&h);
    if (!h) return;
    Sleep(300);
    txt[0] = 0;
    GetDlgItemTextA(h, 2107, txt, sizeof txt);
    disc = strstr(txt, "Cinematics") ? "cinematics" : strstr(txt, "Play") ? "play" : strstr(txt, "Install") ? "install" : NULL;
    if (!disc || ++g_swaps > 12) fail("Insert Disc: no disc to give or too many requests");
    logf_("swap %s\n", disc);
    f = fopen("C:\\h\\swap.req", "w");
    if (!f) fail("cannot write C:\\h\\swap.req");
    fputs(disc, f);
    fclose(f);
    t0 = GetTickCount();
    while (GetFileAttributesA("C:\\h\\swap.req") != INVALID_FILE_ATTRIBUTES) {
        if (GetTickCount() - t0 > 30000) fail("swap.req not served");
        Sleep(100);
    }
    PostMessageA(h, WM_COMMAND, MAKEWPARAM(1, BN_CLICKED), (LPARAM)GetDlgItem(h, 1));
    t0 = GetTickCount();
    while (IsWindow(h) && IsWindowVisible(h) && GetTickCount() - t0 < 10000) Sleep(100);
}
