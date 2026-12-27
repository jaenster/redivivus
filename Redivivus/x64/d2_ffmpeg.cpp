// Run-time loading of FFmpeg's shared libraries. See d2_ffmpeg.h.
#include "d2_ffmpeg.h"

#if !defined(_WIN32)
#include <dlfcn.h>
#include <limits.h>
#if defined(__APPLE__)
#include <mach-o/dyld.h>
#else
#include <unistd.h>
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#else
#include <windows.h>
#include <stdio.h>
#endif

#define D2_STR2(x) #x
#define D2_STR(x) D2_STR2(x)

#if !defined(_WIN32)
// The modern macOS build (cmake/mac-modern.cmake): the same table from FFmpeg's dylibs, opened
// with dlopen by full path. Each name carries the library's major version, which the headers
// know, so a dylib with another ABI is never picked up. The directories, first hit wins:
// D2_FFMPEG_DIR alone when it is set (an empty or wrong one hides FFmpeg); otherwise the
// bundle's Contents/Frameworks (the executable's ../Frameworks), then Homebrew's
// /opt/homebrew/lib and /usr/local/lib. A dylib's own FFmpeg dependencies resolve through
// its install names.
// Linux: the same names as ELF sonames (libavcodec.so.<major>). The directories: D2_FFMPEG_DIR
// alone when it is set; otherwise the executable's own directory (a portable folder), then the
// system's dynamic loader search path (a null directory: the bare soname for dlopen).
#if defined(__APPLE__)
#define D2_FFMPEG_LIB(name, major) "lib" name "." D2_STR(major) ".dylib"
#else
#define D2_FFMPEG_LIB(name, major) "lib" name ".so." D2_STR(major)
#endif
static const char* const g_aszDlls[] = {
    D2_FFMPEG_LIB("avutil", LIBAVUTIL_VERSION_MAJOR),
    D2_FFMPEG_LIB("swresample", LIBSWRESAMPLE_VERSION_MAJOR),
    D2_FFMPEG_LIB("swscale", LIBSWSCALE_VERSION_MAJOR),
    D2_FFMPEG_LIB("avcodec", LIBAVCODEC_VERSION_MAJOR),
    D2_FFMPEG_LIB("avformat", LIBAVFORMAT_VERSION_MAJOR),
};
enum { DLL_avutil, DLL_swresample, DLL_swscale, DLL_avcodec, DLL_avformat, DLL_COUNT };

static void Note(const char* pszFmt, const char* pszArg) {
    fprintf(stderr, pszFmt, pszArg);
}

// The bundle's Frameworks directory, from the executable's own path.
#if defined(__APPLE__)
static bool FrameworksDir(char* pszOut, size_t nOut) {
    char szExe[PATH_MAX];
    uint32_t nSize = sizeof szExe;
    if (_NSGetExecutablePath(szExe, &nSize) != 0) return false;
    char szReal[PATH_MAX];
    if (!realpath(szExe, szReal)) return false;
    char* pSlash = strrchr(szReal, '/');
    if (!pSlash) return false;
    *pSlash = '\0';
    return snprintf(pszOut, nOut, "%s/../Frameworks", szReal) < (int)nOut;
}
#else
// The executable's own directory (/proc/self/exe).
static bool ExeDir(char* pszOut, size_t nOut) {
    ssize_t n = readlink("/proc/self/exe", pszOut, nOut - 1);
    if (n <= 0) return false;
    pszOut[n] = '\0';
    char* pSlash = strrchr(pszOut, '/');
    if (!pSlash) return false;
    *pSlash = '\0';
    return true;
}
#endif

// Opens every dylib from one directory, or none of them. A null directory hands dlopen the bare
// names, for the system's own search (Linux).
static bool LoadFrom(const char* pszDir, void** ahMod) {
    for (int i = 0; i < DLL_COUNT; ++i) {
        char szPath[PATH_MAX];
        if (pszDir) snprintf(szPath, sizeof szPath, "%s/%s", pszDir, g_aszDlls[i]);
        else snprintf(szPath, sizeof szPath, "%s", g_aszDlls[i]);
        ahMod[i] = dlopen(szPath, RTLD_NOW | RTLD_LOCAL);
        if (!ahMod[i]) {
            for (int j = 0; j < i; ++j) dlclose(ahMod[j]);
            return false;
        }
    }
    return true;
}

static const D2FFmpeg* Load() {
    static D2FFmpeg s_table;
    void* ahMod[DLL_COUNT];
    char szFrameworks[PATH_MAX];
    const char* apszDirs[3];
    int nDirs = 0;
    const char* pszOverride = getenv("D2_FFMPEG_DIR");
    if (pszOverride) {
        apszDirs[nDirs++] = pszOverride;
    } else {
#if defined(__APPLE__)
        if (FrameworksDir(szFrameworks, sizeof szFrameworks)) apszDirs[nDirs++] = szFrameworks;
        apszDirs[nDirs++] = "/opt/homebrew/lib";
        apszDirs[nDirs++] = "/usr/local/lib";
#else
        if (ExeDir(szFrameworks, sizeof szFrameworks)) apszDirs[nDirs++] = szFrameworks;
        apszDirs[nDirs++] = nullptr;
#endif
    }
    const char* pszFound = nullptr;
    for (int i = 0; i < nDirs && !pszFound; ++i) {
        if (LoadFrom(apszDirs[i], ahMod)) pszFound = apszDirs[i] ? apszDirs[i] : "the system libraries";
    }
    if (!pszFound) {
        Note("Bink: FFmpeg (%s and the rest) not found (D2_FFMPEG_DIR, else the app's own folder "
             "and the system's libraries); Bink and Smacker videos are skipped\n", g_aszDlls[DLL_avformat]);
        return nullptr;
    }
    bool bOk = true;
#define D2_FFMPEG_RESOLVE(dll, name)                                                      \
    s_table.name = reinterpret_cast<decltype(s_table.name)>(dlsym(ahMod[DLL_##dll], #name)); \
    if (!s_table.name) {                                                                \
        Note("Bink: FFmpeg entry point %s missing; the dylibs do not match the build\n", #name); \
        bOk = false;                                                                    \
    }
    D2_FFMPEG_FUNCS(D2_FFMPEG_RESOLVE)
#undef D2_FFMPEG_RESOLVE
    if (!bOk) return nullptr;
    s_table.av_log_set_level(AV_LOG_ERROR);
    Note("Bink: FFmpeg loaded from %s\n", pszFound);
    return &s_table;
}
#else
// The DLL file names carry the major version of each library, which the headers
// know. Load order follows the dependency order so each finds its imports already
// present (the loader resolves them from the application directory anyway).
static const char* const g_aszDlls[] = {
    "avutil-" D2_STR(LIBAVUTIL_VERSION_MAJOR) ".dll",
    "swresample-" D2_STR(LIBSWRESAMPLE_VERSION_MAJOR) ".dll",
    "swscale-" D2_STR(LIBSWSCALE_VERSION_MAJOR) ".dll",
    "avcodec-" D2_STR(LIBAVCODEC_VERSION_MAJOR) ".dll",
    "avformat-" D2_STR(LIBAVFORMAT_VERSION_MAJOR) ".dll",
};
enum { DLL_avutil, DLL_swresample, DLL_swscale, DLL_avcodec, DLL_avformat, DLL_COUNT };

static void Note(const char* pszFmt, const char* pszArg) {
    char szLine[512];
    snprintf(szLine, sizeof szLine, pszFmt, pszArg);
    OutputDebugStringA(szLine);
    fputs(szLine, stderr);
}

static const D2FFmpeg* Load() {
    static D2FFmpeg s_table;
    HMODULE ahMod[DLL_COUNT];
    for (int i = 0; i < DLL_COUNT; ++i) {
        ahMod[i] = LoadLibraryA(g_aszDlls[i]);
        if (!ahMod[i]) {
            Note("x64deps: %s not found beside the executable; Bink and Smacker videos are skipped\n",
                 g_aszDlls[i]);
            for (int j = 0; j < i; ++j) FreeLibrary(ahMod[j]);
            return nullptr;
        }
    }
    bool bOk = true;
#define D2_FFMPEG_RESOLVE(dll, name)                                                      \
    s_table.name = reinterpret_cast<decltype(s_table.name)>(                            \
        reinterpret_cast<void*>(GetProcAddress(ahMod[DLL_##dll], #name)));              \
    if (!s_table.name) {                                                                \
        Note("x64deps: FFmpeg entry point %s missing; the DLLs do not match the build\n", #name); \
        bOk = false;                                                                    \
    }
    D2_FFMPEG_FUNCS(D2_FFMPEG_RESOLVE)
#undef D2_FFMPEG_RESOLVE
    if (!bOk) return nullptr;
    s_table.av_log_set_level(AV_LOG_ERROR);
    return &s_table;
}

#endif  // !defined(_WIN32)

const D2FFmpeg* D2FFmpeg_Get() {
    static bool s_bTried = false;
    static const D2FFmpeg* s_pTable = nullptr;
    if (!s_bTried) {
        s_bTried = true;
        s_pTable = Load();
    }
    return s_pTable;
}

const char* const* D2FFmpeg_DllNames(int* pnCount) {
    if (pnCount) *pnCount = DLL_COUNT;
    return g_aszDlls;
}
