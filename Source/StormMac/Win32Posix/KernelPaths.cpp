// Win32Posix: the path mapping, the install and MPQ directories, the module file name, the
// temporary files and _fullpath (Win32Mac's Win32_Paths.cpp, the temp-path functions of
// Win32_Process.cpp and the path cache of Win32_utils.cpp).
//
// Win32Mac hands the game Mac path tokens ("\{MacPathNN}\") and resolves them through the File
// Manager. Here the game sees the POSIX path itself, Windows-spelled: /Users/x/f is
// "C:\Users\x\f" (see Win32PosixKernelPriv.h). The process's module is Game.exe in the
// install directory, so the game finds its data beside "itself" as on Windows.
#if !defined(_WIN32) && D2_BACKEND_POSIX

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <pwd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>
#if defined(__APPLE__)
#include <mach-o/dyld.h>
#endif

#include <algorithm>

#include "Source/StormMac/Win32Posix/Win32PosixKernelPriv.h"

namespace Win32Posix {

std::string HomeDir() {
    const char* szHome = getenv("HOME");
    if (szHome && *szHome) {
        return szHome;
    }
    struct passwd* pEntry = getpwuid(getuid());
    return pEntry && pEntry->pw_dir ? pEntry->pw_dir : "/tmp";
}

std::string AppSupportDir() {
#if defined(__APPLE__)
    return HomeDir() + "/Library/Application Support";
#else
    const char* szData = getenv("XDG_DATA_HOME");
    return szData && *szData ? std::string(szData) : HomeDir() + "/.local/share";
#endif
}

namespace {

void MakeDirs(const std::string& sPath) {
    for (size_t i = 1; i <= sPath.size(); ++i) {
        if (i == sPath.size() || sPath[i] == '/') {
            mkdir(sPath.substr(0, i).c_str(), 0755);
        }
    }
}

std::string StripTrailingSlash(std::string s) {
    while (s.size() > 1 && s.back() == '/') {
        s.pop_back();
    }
    return s;
}

bool Exists(const std::string& sPath) {
    struct stat tStat;
    return lstat(sPath.c_str(), &tStat) == 0;
}

// The entry of the directory whose name matches without case; empty when none does. Of several
// (a case-sensitive volume can hold D2XMUSIC.MPQ and d2xmusic.mpq side by side), the first in
// byte order, so the answer does not hang on the order readdir lists them in.
std::string FindNoCase(const std::string& sDir, const std::string& sName) {
    DIR* pDir = opendir(sDir.empty() ? "/" : sDir.c_str());
    if (!pDir) {
        return std::string();
    }
    std::string sFound;
    bool bFound = false;
    while (struct dirent* pEntry = readdir(pDir)) {
        if (strcasecmp(pEntry->d_name, sName.c_str()) == 0 && (!bFound || strcmp(pEntry->d_name, sFound.c_str()) < 0)) {
            sFound = pEntry->d_name;
            bFound = true;
        }
    }
    closedir(pDir);
    return sFound;
}

// The components of an absolute POSIX path, with "." and ".." applied.
std::vector<std::string> Components(const std::string& sPath) {
    std::vector<std::string> aParts;
    size_t nStart = 0;
    while (nStart <= sPath.size()) {
        size_t nEnd = sPath.find('/', nStart);
        if (nEnd == std::string::npos) {
            nEnd = sPath.size();
        }
        std::string sPart = sPath.substr(nStart, nEnd - nStart);
        if (sPart == "..") {
            if (!aParts.empty()) {
                aParts.pop_back();
            }
        } else if (!sPart.empty() && sPart != ".") {
            aParts.push_back(sPart);
        }
        nStart = nEnd + 1;
    }
    return aParts;
}

}  // namespace

std::string Path_ToPosix(const char* szWinPath) {
    std::string s = szWinPath ? szWinPath : "";
    for (char& c : s) {
        if (c == '\\') {
            c = '/';
        }
    }
    if (s.size() >= 2 && s[1] == ':' && ((s[0] | 0x20) >= 'a' && (s[0] | 0x20) <= 'z')) {
        s = s.substr(2);
        if (s.empty() || s[0] != '/') {
            s = "/" + s;
        }
    } else if (s.empty() || s[0] != '/') {
        s = InstallDir() + "/" + s;
    }
    bool bTrailingSlash = !s.empty() && s.back() == '/';
    std::vector<std::string> aParts = Components(s);
    std::string sOut;
    bool bResolving = true;
    for (size_t i = 0; i < aParts.size(); ++i) {
        std::string sNext = sOut + "/" + aParts[i];
        if (bResolving && !Exists(sNext)) {
            std::string sMatch = FindNoCase(sOut, aParts[i]);
            if (!sMatch.empty()) {
                sNext = sOut + "/" + sMatch;
            } else {
                bResolving = false;  // the rest does not exist under any spelling
            }
        }
        sOut = sNext;
    }
    if (sOut.empty()) {
        sOut = "/";
    } else if (bTrailingSlash) {
        sOut += "/";
    }
    return sOut;
}

std::string Path_ToPosixForRead(const char* szWinPath) {
    std::string sPath = Path_ToPosix(szWinPath);
    if (Exists(sPath) || MpqDir() == InstallDir()) {
        return sPath;
    }
    size_t nSlash = sPath.rfind('/');
    std::string sDir = sPath.substr(0, nSlash);
    std::string sLeaf = sPath.substr(nSlash + 1);
    if (sDir != InstallDir() || sLeaf.size() < 4 || strcasecmp(sLeaf.c_str() + sLeaf.size() - 4, ".mpq") != 0) {
        return sPath;
    }
    std::string sMatch = FindNoCase(MpqDir(), sLeaf);
    return MpqDir() + "/" + (sMatch.empty() ? sLeaf : sMatch);
}

std::string Path_ToWindows(const std::string& sPosixPath) {
    std::string s = "C:" + sPosixPath;
    for (char& c : s) {
        if (c == '/') {
            c = '\\';
        }
    }
    return s;
}

const std::string& InstallDir() {
    static const std::string sDir = [] {
        const char* szEnv = getenv("D2_INSTALL_DIR");
        std::string s = szEnv && *szEnv ? StripTrailingSlash(szEnv)
#if D2_OS_IOS
                                        // The one folder the Files app and the Finder show:
                                        // the player's MPQs go in and the saves come out there.
                                        : HomeDir() + "/Documents";
#else
                                        : AppSupportDir() + "/Diablo II";
#endif
        MakeDirs(s);
        char szReal[PATH_MAX];
        return std::string(realpath(s.c_str(), szReal) ? szReal : s.c_str());
    }();
    return sDir;
}

namespace {

std::string RealDir(const std::string& sDir) {
    std::string s = StripTrailingSlash(sDir);
    char szReal[PATH_MAX];
    return std::string(realpath(s.c_str(), szReal) ? szReal : s.c_str());
}

// The directory the game data is looked for in beside the program: the one holding the .app
// when the executable runs from a bundle (X.app/Contents/MacOS/X), the one holding the .AppImage
// when it runs from one, else the executable's own. Empty when the executable's path is not known.
std::string ExecutableNeighbourDir() {
    char szPath[PATH_MAX];
#if defined(__APPLE__)
    uint32_t nSize = sizeof(szPath);
    if (_NSGetExecutablePath(szPath, &nSize) != 0) {
        return std::string();
    }
#else
    ssize_t nLen = readlink("/proc/self/exe", szPath, sizeof(szPath) - 1);
    if (nLen <= 0) {
        return std::string();
    }
    szPath[nLen] = '\0';
#endif
    char szReal[PATH_MAX];
    std::string s = realpath(szPath, szReal) ? szReal : szPath;
    s = s.substr(0, s.rfind('/'));
    const std::string sBundleTail = "/Contents/MacOS";
    if (s.size() > sBundleTail.size() && s.compare(s.size() - sBundleTail.size(), sBundleTail.size(), sBundleTail) == 0) {
        std::string sBundle = s.substr(0, s.size() - sBundleTail.size());
        if (sBundle.size() > 4 && strcasecmp(sBundle.c_str() + sBundle.size() - 4, ".app") == 0) {
            return sBundle.substr(0, sBundle.rfind('/'));
        }
    }
#if !defined(__APPLE__)
    // An AppImage runs from a read-only mount, APPDIR; APPIMAGE is the file the player started.
    // A program started from inside another AppImage inherits both, and is not under that APPDIR.
    const char* szAppImage = getenv("APPIMAGE");
    const char* szAppDir = getenv("APPDIR");
    if (szAppImage && *szAppImage == '/' && szAppDir && *szAppDir) {
        const std::string sAppDir = RealDir(szAppDir) + "/";
        if ((s + "/").compare(0, sAppDir.size(), sAppDir) == 0) {
            const std::string sAppImage = szAppImage;
            return sAppImage.substr(0, std::max<size_t>(sAppImage.rfind('/'), 1));
        }
    }
#endif
    return s;
}

std::string& MpqDirSlot() {
    static std::string sDir = [] {
        const char* szEnv = getenv("D2_MPQ_DIR");
        if (szEnv && *szEnv) {
            return RealDir(szEnv);
        }
        std::string sBeside = ExecutableNeighbourDir();
        if (!sBeside.empty() && HasGameData(sBeside)) {
            return RealDir(sBeside);
        }
        if (HasGameData(InstallDir())) {
            return InstallDir();
        }
        char szValue[MAX_PATH];
        if (GetPrivateProfileStringA("Paths", "MpqDir", "", szValue, sizeof(szValue), POSIX_SettingsFile()) && *szValue) {
            return RealDir(szValue[0] == '/' ? std::string(szValue) : Path_ToPosix(szValue));
        }
        return InstallDir();
    }();
    return sDir;
}

}  // namespace

bool HasGameData(const std::string& sDir) {
    return !FindNoCase(StripTrailingSlash(sDir), "d2data.mpq").empty();
}

const std::string& MpqDir() {
    return MpqDirSlot();
}

bool MpqDir_Store(const std::string& sDir) {
    MpqDirSlot() = RealDir(sDir);
    return WritePrivateProfileStringA("Paths", "MpqDir", MpqDirSlot().c_str(), POSIX_SettingsFile()) != 0;
}

bool InstallPath_Record() {
    const std::string sValue = Path_ToWindows(MpqDir()) + "\\";
    HKEY hKey = nullptr;
    if (RegCreateKeyExA(HKEY_CURRENT_USER, "Software\\Blizzard Entertainment\\Diablo II", 0, nullptr, 0, 0x20006,
                        nullptr, &hKey, nullptr) != 0) {
        return false;
    }
    char szOld[MAX_PATH] = "";
    DWORD dwType = 0;
    DWORD cbOld = sizeof(szOld) - 1;
    bool bOk = true;
    if (RegQueryValueExA(hKey, "InstallPath", nullptr, &dwType, (LPBYTE)szOld, &cbOld) != 0 || dwType != 1 /* REG_SZ */ ||
        strcmp(szOld, sValue.c_str()) != 0) {
        bOk = RegSetValueExA(hKey, "InstallPath", 0, 1, (const BYTE*)sValue.c_str(), (DWORD)sValue.size() + 1) == 0;
    }
    RegCloseKey(hKey);
    return bOk;
}

// ---- the picture's scaling (Win32PosixUser.h) ----

namespace {

const char* const kScaleNames[] = {"sharp", "integer", "smooth"};

int ScaleModeByName(const char* szName) {
    for (int i = 0; i < (int)(sizeof(kScaleNames) / sizeof(kScaleNames[0])); i++) {
        if (strcasecmp(szName, kScaleNames[i]) == 0) {
            return i;
        }
    }
    return -1;
}

std::string ScaleIniPath() {
    return Path_ToWindows(InstallDir() + "/Win32Posix.ini");
}

// The word after "-scale" on the command line, or empty.
std::string ScaleArgument() {
    const char* p = GetCommandLineA();
    bool bScaleNext = false;
    while (*p) {
        while (*p == ' ' || *p == '\t') {
            p++;
        }
        size_t nLen = strcspn(p, " \t");
        if (!nLen) {
            break;
        }
        if (bScaleNext) {
            return std::string(p, nLen);
        }
        bScaleNext = nLen == 6 && strncasecmp(p, "-scale", 6) == 0;
        p += nLen;
    }
    return std::string();
}

int& ScaleModeSlot() {
    static int nMode = [] {
        std::string sArgument = ScaleArgument();
        if (!sArgument.empty() && ScaleModeByName(sArgument.c_str()) >= 0) {
            fprintf(stderr, "Win32Posix: scale %s (the command line)\n", sArgument.c_str());
            return ScaleModeByName(sArgument.c_str());
        }
        const char* szEnv = getenv("D2_SCALE");
        if (szEnv && ScaleModeByName(szEnv) >= 0) {
            fprintf(stderr, "Win32Posix: scale %s (D2_SCALE)\n", szEnv);
            return ScaleModeByName(szEnv);
        }
        char szValue[32];
        if (GetPrivateProfileStringA("Video", "Scale", "", szValue, sizeof(szValue), ScaleIniPath().c_str()) &&
            ScaleModeByName(szValue) >= 0) {
            fprintf(stderr, "Win32Posix: scale %s (Win32Posix.ini)\n", szValue);
            return ScaleModeByName(szValue);
        }
        return (int)kWin32PosixScaleSharp;
    }();
    return nMode;
}

}  // namespace

}  // namespace Win32Posix

using namespace Win32Posix;

int Win32Posix_GetScaleMode(void) {
    return ScaleModeSlot();
}

BOOL Win32Posix_SetScaleMode(int nMode) {
    if (nMode < 0 || nMode >= (int)(sizeof(kScaleNames) / sizeof(kScaleNames[0]))) {
        return FALSE;
    }
    ScaleModeSlot() = nMode;
    return WritePrivateProfileStringA("Video", "Scale", kScaleNames[nMode], ScaleIniPath().c_str()) != 0;
}

namespace {

// Copies a string out the way the Win32 path calls do: the length without the terminator on
// success, the size the buffer needs (with it) when it is too small.
DWORD CopyPathOut(const std::string& s, LPSTR lpBuffer, DWORD nBufferLength) {
    if (lpBuffer == nullptr || nBufferLength <= s.size()) {
        return (DWORD)s.size() + 1;
    }
    memcpy(lpBuffer, s.c_str(), s.size() + 1);
    return (DWORD)s.size();
}

}  // namespace

const char* POSIX_SettingsFile(void) {
    static const std::string s_sIni = Path_ToWindows(InstallDir() + "/Win32Posix.ini");
    return s_sIni.c_str();
}

DWORD GetTempPathA(DWORD nBufferLength, LPSTR lpBuffer) {
    const char* szTempDir = getenv("TMPDIR");
    std::string sDir = StripTrailingSlash(szTempDir && *szTempDir ? szTempDir : "/tmp");
    char szReal[PATH_MAX];
    if (realpath(sDir.c_str(), szReal)) {
        sDir = szReal;
    }
    return CopyPathOut(Path_ToWindows(sDir) + "\\", lpBuffer, nBufferLength);
}

UINT GetTempFileNameA(LPCSTR lpPathName, LPCSTR lpPrefixString, UINT uUnique, LPSTR lpTempFileName) {
    std::string sDir = lpPathName ? lpPathName : "";
    if (!sDir.empty() && sDir.back() != '\\' && sDir.back() != '/') {
        sDir += "\\";
    }
    std::string sPrefix = lpPrefixString ? std::string(lpPrefixString).substr(0, 3) : std::string();
    UINT uValue = uUnique & 0xFFFF;
    bool bCreate = uValue == 0;
    if (bCreate) {
        uValue = (UINT)(GetTickCount() & 0xFFFF);
    }
    for (int nTry = 0; nTry < 0x10000; ++nTry) {
        if (uValue == 0) {
            uValue = 1;
        }
        char szName[16];
        snprintf(szName, sizeof(szName), "%X.TMP", uValue);
        std::string sWin = sDir + sPrefix + szName;
        if (sWin.size() >= MAX_PATH) {
            SetError(206);
            return 0;
        }
        if (!bCreate) {
            memcpy(lpTempFileName, sWin.c_str(), sWin.size() + 1);
            return uValue;
        }
        std::string sPosix = Path_ToPosix(sWin.c_str());
        int fd = open(sPosix.c_str(), O_CREAT | O_EXCL | O_WRONLY, 0644);
        if (fd >= 0) {
            close(fd);
            memcpy(lpTempFileName, sWin.c_str(), sWin.size() + 1);
            return uValue;
        }
        if (errno != EEXIST) {
            SetError(ErrorFromErrno(errno));
            return 0;
        }
        uValue = (uValue + 1) & 0xFFFF;
    }
    SetError(80);  // ERROR_FILE_EXISTS
    return 0;
}

char* _fullpath(char* szAbsPath, const char* szRelPath, size_t nMaxLength) {
    std::string sWin = Path_ToWindows(Path_ToPosix(szRelPath && *szRelPath ? szRelPath : "."));
    if (szAbsPath == nullptr) {
        return strdup(sWin.c_str());
    }
    if (sWin.size() >= nMaxLength) {
        errno = ERANGE;
        return nullptr;
    }
    memcpy(szAbsPath, sWin.c_str(), sWin.size() + 1);
    return szAbsPath;
}

#endif  // !defined(_WIN32) && D2_BACKEND_POSIX
