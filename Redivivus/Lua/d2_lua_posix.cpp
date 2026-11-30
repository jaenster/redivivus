// See d2_lua_posix.h.
#if D2_FEATURE_MODS && !defined(_WIN32)
#include "Redivivus/Lua/d2_lua_posix.h"

#include <signal.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include <vector>

#if defined(__APPLE__)
#include <crt_externs.h>
#include <mach-o/dyld.h>
#endif

extern char** environ;

namespace {

bool IsDir(const std::string& s) {
    struct stat st;
    return stat(s.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}

std::string Executable() {
#if defined(__APPLE__)
    uint32_t n = 0;
    _NSGetExecutablePath(nullptr, &n);
    std::vector<char> a(n + 1, 0);
    if (_NSGetExecutablePath(a.data(), &n) != 0) {
        return std::string();
    }
    char szReal[PATH_MAX];
    return realpath(a.data(), szReal) ? std::string(szReal) : std::string(a.data());
#else
    char sz[4096];
    ssize_t n = readlink("/proc/self/exe", sz, sizeof(sz) - 1);
    return n > 0 ? std::string(sz, (size_t)n) : std::string();
#endif
}

std::string Parent(const std::string& s) {
    size_t i = s.find_last_of('/');
    return i == std::string::npos ? std::string(".") : i == 0 ? std::string("/") : s.substr(0, i);
}

}  // namespace

bool D2LuaPosix_ModsDir(std::string* psDir, std::string* psTried) {
    std::vector<std::string> aTry;
    if (const char* p = getenv("D2_MODS_DIR")) {
        if (*p) {
            aTry.push_back(p);
        }
    }
    std::string sExe = Executable();
    if (!sExe.empty()) {
        std::string sDir = Parent(sExe);
        // Diablo II.app/Contents/MacOS/<exe>: the folder holding the bundle
        size_t i = sDir.rfind(".app/Contents/MacOS");
        if (i != std::string::npos && i + strlen(".app/Contents/MacOS") == sDir.size()) {
            aTry.push_back(Parent(sDir.substr(0, i + 4)) + "/mods");
        } else {
            aTry.push_back(sDir + "/mods");
        }
    }
#if defined(__APPLE__)
    if (const char* pHome = getenv("HOME")) {
        aTry.push_back(std::string(pHome) + "/Library/Application Support/Diablo II/mods");
    }
#else
    // The player's data folder (XDG): $XDG_DATA_HOME/Diablo II, default ~/.local/share/Diablo II.
    if (const char* pData = getenv("XDG_DATA_HOME"); pData && *pData == '/') {
        aTry.push_back(std::string(pData) + "/Diablo II/mods");
    } else if (const char* pHome = getenv("HOME")) {
        aTry.push_back(std::string(pHome) + "/.local/share/Diablo II/mods");
    }
#endif
    psTried->clear();
    for (const std::string& s : aTry) {
        if (IsDir(s)) {
            *psDir = s;
            return true;
        }
        *psTried += (psTried->empty() ? "" : ", ") + s;
    }
    return false;
}

bool D2LuaPosix_Relaunch(void) {
    std::string sExe = Executable();
    if (sExe.empty()) {
        return false;
    }
    std::vector<char*> aArgv;
#if defined(__APPLE__)
    int nArgc = *_NSGetArgc();
    char** apArgv = *_NSGetArgv();
    for (int i = 0; i < nArgc; i++) {
        aArgv.push_back(apArgv[i]);
    }
#else
    // The command line as the kernel keeps it: NUL-separated in /proc/self/cmdline.
    std::string sCmdline;
    if (FILE* f = fopen("/proc/self/cmdline", "rb")) {
        char aBuf[4096];
        size_t n;
        while ((n = fread(aBuf, 1, sizeof(aBuf), f)) > 0) {
            sCmdline.append(aBuf, n);
        }
        fclose(f);
    }
    for (size_t i = 0; i < sCmdline.size(); i += strlen(&sCmdline[i]) + 1) {
        aArgv.push_back(&sCmdline[i]);
    }
#endif
    if (aArgv.empty()) {
        aArgv.push_back((char*)sExe.c_str());
    }
    aArgv.push_back(nullptr);
    char szPid[32];
    snprintf(szPid, sizeof(szPid), "%ld", (long)getpid());
    setenv("REDIVIVUS_RESTART_AFTER", szPid, 1);
    pid_t nChild = 0;
    int nErr = posix_spawn(&nChild, sExe.c_str(), nullptr, nullptr, aArgv.data(), environ);
    unsetenv("REDIVIVUS_RESTART_AFTER");
    return nErr == 0;
}

void D2LuaPosix_WaitForPrevious(void) {
    const char* p = getenv("REDIVIVUS_RESTART_AFTER");
    if (!p || !*p) {
        return;
    }
    long nPid = strtol(p, nullptr, 10);
    unsetenv("REDIVIVUS_RESTART_AFTER");
    for (int i = 0; nPid > 0 && i < 400 && kill((pid_t)nPid, 0) == 0; i++) {
        usleep(50000);
    }
}
#endif
