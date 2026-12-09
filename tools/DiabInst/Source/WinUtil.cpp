// DiabInst WinUtil.cpp: the string table cache, message boxes, window centring and the DelOpt
// registry values. The file name is ours: nothing in the binary names this unit. The installer
// has the first four functions in one unit between SafeSF.cpp and IScript.cpp (INSTALL.EXE
// 0x4053b0-0x4056e0); its message box is a dialog of its own. The DelOpt readers are the
// uninstaller's alone, and their format strings follow this unit's in the 1.00 data.
#include <stdio.h>
#include <string.h>
#include "DiabInst.h"

#define STRCACHE_COUNT  0x1000
#define STRCACHE_SIZE   0x1000

static BOOLEAN s_bStrCacheLoaded;                                     // 1.00 DIIUnin: 01418184
static UINT s_aStrCacheIds[STRCACHE_COUNT];                         // 1.00 DIIUnin: 00414184
static char s_aStrCache[STRCACHE_COUNT][STRCACHE_SIZE];             // 1.00 DIIUnin: 00418184

// String `id` of the string table. The first call copies every string with an id under 0x1000 into
// the cache; a request for more than 4 KB, or an id not in the cache, goes to LoadString, and a
// string that is not there is fatal. The last error is kept. 1.00 DIIUnin: 00402180
LPSTR LoadStr(UINT id, LPSTR buffer, UINT buffersize) {
    if (!s_bStrCacheLoaded) {
        s_bStrCacheLoaded = TRUE;
        char text[STRCACHE_SIZE];
        UINT *cacheid = s_aStrCacheIds;
        char *cachetext = s_aStrCache[0];
        for (UINT i = 0; i < STRCACHE_COUNT; i++) {
            if (LoadStringA(GetModuleHandleA(NULL), i, text, sizeof(text))) {
                strncpy(cachetext, text, STRCACHE_SIZE);
                *cacheid = i;
                cachetext += STRCACHE_SIZE;
                cacheid++;
            }
        }
    }

    DWORD error = GetLastError();
    BOOLEAN found = FALSE;
    if (buffersize <= STRCACHE_SIZE) {
        for (int i = 0; !found && i < STRCACHE_COUNT; i++) {
            if (s_aStrCacheIds[i] == id) {
                strncpy(buffer, s_aStrCache[i], buffersize);
                found = TRUE;
            }
        }
    }
    if (!found && !LoadStringA(GetModuleHandleA(NULL), id, buffer, buffersize))
        FatalError("Unable to load resource");
    SetLastError(error);
    return buffer;
}

// A message box with title string `titleid`, over `parent` or else the setup window.
// 1.00 DIIUnin: 004022a0
int MsgBoxText(UINT titleid, LPCSTR text, HWND parent) {
    char title[MAX_PATH];
    LoadStr(titleid, title, sizeof(title));
    return MessageBoxA(parent ? parent : g_hWndSetup, text, title, MB_SYSTEMMODAL);
}

// 1.00 DIIUnin: 004022f0
int MsgBoxIds(UINT titleid, UINT textid, HWND parent) {
    char text[MAX_PATH];
    LoadStr(textid, text, sizeof(text));
    return MsgBoxText(titleid, text, parent);
}

// Centres `window` over `parent`, or over the screen, and keeps it on the screen.
// 1.00 DIIUnin: 00402330
void CenterWindow(HWND window, HWND parent) {
    RECT rect;
    RECT parentrect;
    int parentwidth;
    int parentheight;

    HDC dc = GetDC(window);
    int screenwidth = GetDeviceCaps(dc, HORZRES);
    int screenheight = GetDeviceCaps(dc, VERTRES);
    ReleaseDC(window, dc);

    GetWindowRect(window, &rect);
    int width = rect.right - rect.left;
    int height = rect.bottom - rect.top;
    if (parent) {
        GetWindowRect(parent, &parentrect);
        parentwidth = parentrect.right - parentrect.left;
        parentheight = parentrect.bottom - parentrect.top;
    } else {
        parentrect.left = 0;
        parentrect.top = 0;
        parentwidth = screenwidth;
        parentheight = screenheight;
    }

    int x = parentrect.left + (parentwidth - width) / 2;
    if (x < 0)
        x = 0;
    else if (x + width > screenwidth)
        x = screenwidth - width;
    int y = parentrect.top + (parentheight - height) / 2;
    if (y < 0)
        y = 0;
    else if (y + height > screenheight)
        y = screenheight - height;
    SetWindowPos(window, NULL, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER);
}

// Value Path<index> of HKLM\SOFTWARE\Blizzard Entertainment\Diablo II\DelOpt<option>: a directory
// the installer offers to clean. 1.00 DIIUnin: 00402420
LPSTR GetDelOptPath(int option, int index, LPSTR buffer, DWORD buffersize) {
    char format[MAX_PATH];
    char keyname[MAX_PATH];
    char valuename[MAX_PATH];

    LoadStr(IDS_DELOPT_KEY, format, sizeof(format));
    wsprintfA(keyname, format, option);
    HKEY key = RegOpen(HKEY_LOCAL_MACHINE, keyname, TRUE);
    if (!key)
        return NULL;
    wsprintfA(valuename, "Path%d", index);
    if (!RegReadString(key, valuename, buffer, buffersize)) {
        RegClose(key);
        return NULL;
    }
    RegClose(key);
    return buffer;
}

// Value File<index> of the same key: the extension of the files to delete in that directory. The
// key name goes through the C runtime's sprintf here, not wsprintf. 1.00 DIIUnin: 004024f0
LPSTR GetDelOptFile(int option, int index, LPSTR buffer, DWORD buffersize) {
    char format[MAX_PATH];
    char keyname[MAX_PATH];
    char valuename[MAX_PATH];

    LoadStr(IDS_DELOPT_KEY, format, sizeof(format));
    sprintf(keyname, format, option);
    HKEY key = RegOpen(HKEY_LOCAL_MACHINE, keyname, TRUE);
    if (!key)
        return NULL;
    wsprintfA(valuename, "File%d", index);
    if (!RegReadString(key, valuename, buffer, buffersize)) {
        RegClose(key);
        return NULL;
    }
    RegClose(key);
    return buffer;
}
