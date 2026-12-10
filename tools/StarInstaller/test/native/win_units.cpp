// win_units.cpp (test only): DiabInst's Source/Crypt.cpp, Source/UserDlg.cpp and
// Mopaq2000/Encrypt.cpp - the Windows 1.00 INSTALL.EXE counterparts, verified byte-identical
// against it - compiled into the same test executable as the Mac units, each unchanged.
//
// How the two sides live in one program: the Mac and the Windows units define the same names
// (EncodeData, HexValue, Hash, g_IdeaKeys, ...). The Windows files are #included inside
// `namespace win`, so their definitions become win::EncodeData etc. Every header they include
// that must stay global (the C library, windows.h, predefs.h with its global operator new,
// storm.h, mpqimports.h) is included first, outside the namespace; their include guards make the
// units' own #includes of them no-ops. What the units declare themselves (DiabInst.h, Crypt.h,
// UserDlg.h, mpqapi.h) lands in win:: with them.
//
// What stands in for the Windows run time, here and in winshim/:
// - rand/srand: the units call the C runtime's. MSVC's is the LCG state = state * 214013 +
//   2531011, result (state >> 16) & 0x7fff (the documented MSVC generator; the wine driver
//   cross-checks EncodeData against a real msvcrt, test_mpq). The calls are renamed to
//   msvc_rand/msvc_srand below.
// - lstrlenA, lstrcpynA, lstrcpyA, lstrcatA: documented semantics.
// - MsgBoxIds (DiabInst's message box): records the title and text ids, so the key check's
//   verdict and message compare with the Mac's STR# indexes.
// - implode: the Windows Compress calls PKWARE implode by pointer; it is the tree's DCL
//   implode (Source/Storm/3rdparty/PKWARE), as DiabInst's compat/StormComp.cpp links it.
// - SErrSetLastError, SMemAlloc, SMemFree (storm.h): recorded/forwarded to malloc.
// Everything else the units reference (the dialog code) gets an abort() stub from build.sh.
#include <ctype.h>
#include <new>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <typeinfo>

#include "windows.h"
#include "predefs.h"
#include "mpqimports.h"

// ---- the Windows C runtime's rand, renamed for the units below ----
static uint32_t s_msvcState = 1;
static void msvc_srand(unsigned seed) {
    s_msvcState = seed;
}
static int msvc_rand() {
    s_msvcState = s_msvcState * 214013u + 2531011u;
    return (int)((s_msvcState >> 16) & 0x7fff);
}
#define srand msvc_srand
#define rand msvc_rand

namespace win {
#include "Crypt.cpp"
#include "UserDlg.cpp"
#include "Encrypt.cpp"
}

#undef srand
#undef rand

// After the units: each declaration here must agree with their definitions.
#include "win_api.h"

// ---- test access to the units' file-static helpers ----
namespace win {
void t_ShaTransform(uint32_t state[5], const uint8_t block[64]) {
    SHACONTEXT context;
    memset(&context, 0, sizeof(context));
    for (int i = 0; i < 5; i++)
        context.state[i] = (int)state[i];
    memcpy(context.buffer, block, sizeof(context.buffer));
    ShaTransform(&context);
    for (int i = 0; i < 5; i++)
        state[i] = (uint32_t)context.state[i];
}
void t_ShaProcess(uint32_t state[5], int32_t count[2], const uint8_t *data, int bytes) {
    SHACONTEXT context;
    memset(&context, 0, sizeof(context));
    for (int i = 0; i < 5; i++)
        context.state[i] = (int)state[i];
    context.count[0] = count[0];
    context.count[1] = count[1];
    ShaProcess(&context, data, bytes);
    for (int i = 0; i < 5; i++)
        state[i] = (uint32_t)context.state[i];
    count[0] = context.count[0];
    count[1] = context.count[1];
}

int t_KeyCharValue(int c) {
    return KeyCharValue(c);
}
BOOL t_IsKeyAlphabet(const char *key) {
    return IsKeyAlphabet(key);
}
void t_DecodeKey(char *key, uint32_t *check) {
    DWORD value;
    DecodeKey(key, &value);
    *check = value;
}
char t_HexChar(int value) {
    return HexChar(value);
}

UINT g_lastTitleId;
UINT g_lastTextId;
int g_msgBoxCount;
int MsgBoxIds(UINT titleid, UINT textid, HWND) {
    g_lastTitleId = titleid;
    g_lastTextId = textid;
    g_msgBoxCount++;
    return IDOK;
}

uint32_t g_lastError;
}

// ---- storm.h (Windows Storm, as the units call it) ----
void STORMAPI SErrSetLastError(DWORD errorcode) {
    win::g_lastError = errorcode;
}
void *STORMAPI SMemAlloc(unsigned bytes, const char *, int, unsigned flags) {
    void *p = malloc(bytes ? bytes : 1);
    if (p && (flags & SMEM_FLAG_ZEROMEMORY))
        memset(p, 0, bytes);
    return p;
}
BOOL STORMAPI SMemFree(void *ptr, const char *, int, unsigned) {
    free(ptr);
    return TRUE;
}

// ---- kernel32 string calls ----
int lstrlenA(LPCSTR string) {
    return string ? (int)strlen(string) : 0;
}
LPSTR lstrcpynA(LPSTR dest, LPCSTR source, int maxchars) {
    if (maxchars <= 0)
        return dest;
    int i = 0;
    for (; i < maxchars - 1 && source[i]; i++)
        dest[i] = source[i];
    dest[i] = 0;
    return dest;
}
LPSTR lstrcpyA(LPSTR dest, LPCSTR source) {
    return strcpy(dest, source);
}
LPSTR lstrcatA(LPSTR dest, LPCSTR source) {
    return strcat(dest, source);
}

// ---- PKWARE implode, by pointer (mpqimports.h), to the tree's DCL ----
struct TCmpStruct;
namespace Storm::_3rdparty::PKWARE::implode {
uint32_t implode(uint32_t (*read_buf)(void *, uint32_t *, void *), void (*write_buf)(void *, uint32_t *, void *),
                 TCmpStruct *work_buf, void *param, uint32_t *type, uint32_t *dsize);
}
unsigned int implode(unsigned int (*read_buf)(char *buf, unsigned int *size, void *param),
                     void (*write_buf)(char *buf, unsigned int *size, void *param), char *work_buf, void *param,
                     unsigned int *type, unsigned int *dsize) {
    return Storm::_3rdparty::PKWARE::implode::implode((uint32_t(*)(void *, uint32_t *, void *))(void *)read_buf,
                                                      (void (*)(void *, uint32_t *, void *))(void *)write_buf,
                                                      (TCmpStruct *)work_buf, param, type, dsize);
}
