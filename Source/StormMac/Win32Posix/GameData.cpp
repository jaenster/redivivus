// Win32Posix: finding the game data on the first run (Win32PosixShell.h, POSIX_LocateGameData).
// The game ships without its MPQs: they come from the player's own Diablo II install. The
// kernel looks in D2_MPQ_DIR, beside the .app or the .AppImage, in the install directory and in the folder picked
// on an earlier run (Win32PosixKernelPriv.h, MpqDir); when none holds d2data.mpq, the player is
// asked for the folder once, and the choice is kept in Win32Posix.ini for the next launch. The
// folder found is the game's InstallPath (InstallPath_Record), as the install folder is on Windows.
#if !defined(_WIN32) && D2_BACKEND_POSIX

#include <SDL3/SDL.h>
#include <stdio.h>

#include <string>

#include "Source/StormMac/Win32Posix/Win32PosixKernelPriv.h"

#if D2_OS_IOS
#include <dirent.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

#include "Source/StormMac/Win32Posix/Win32PosixIos.h"
#endif

using namespace Win32Posix;

namespace {

constexpr const char* kTitle = "Diablo II";

#if D2_OS_IOS

// iOS has no folder to pick: the player copies the archives into the application's own folder
// (InstallDir), and a copy of two gigabytes takes a while. These are the ones a single-player
// game does not start without; the rest (music, videos) are opened when they are there.
const char* const kNeeded[] = {"d2data.mpq", "d2char.mpq", "d2sfx.mpq", "d2exp.mpq", "patch_d2.mpq"};

// An archive is whole when the file is at least as long as its header says: 'MPQ\x1A', the
// header's size, the archive's size, each a little-endian dword.
bool IsWholeArchive(const std::string& sPath) {
    FILE* pFile = fopen(sPath.c_str(), "rb");
    if (!pFile) {
        return false;
    }
    uint32_t anHeader[3] = {};
    const bool bRead = fread(anHeader, sizeof(anHeader), 1, pFile) == 1;
    fclose(pFile);
    struct stat tStat;
    return bRead && anHeader[0] == 0x1A51504D && stat(sPath.c_str(), &tStat) == 0 &&
           (uint64_t)tStat.st_size >= anHeader[2];
}

// The needed archives that are not in the folder, or not all there yet, one a line. Every
// archive found is kept out of the backups.
std::string MissingArchives(const std::string& sDir) {
    bool abFound[sizeof(kNeeded) / sizeof(kNeeded[0])] = {};
    if (DIR* pDir = opendir(sDir.c_str())) {
        while (struct dirent* pEntry = readdir(pDir)) {
            const size_t nLen = strlen(pEntry->d_name);
            if (nLen < 4 || strcasecmp(pEntry->d_name + nLen - 4, ".mpq") != 0) {
                continue;
            }
            const std::string sPath = sDir + "/" + pEntry->d_name;
            Win32Posix_IosKeepOutOfBackup(sPath.c_str());
            for (size_t i = 0; i < sizeof(kNeeded) / sizeof(kNeeded[0]); i++) {
                if (strcasecmp(pEntry->d_name, kNeeded[i]) == 0) {
                    abFound[i] = IsWholeArchive(sPath);
                }
            }
        }
        closedir(pDir);
    }
    std::string sMissing;
    for (size_t i = 0; i < sizeof(kNeeded) / sizeof(kNeeded[0]); i++) {
        if (!abFound[i]) {
            sMissing += std::string(kNeeded[i]) + "\n";
        }
    }
    return sMissing;
}

// The Files app shows an application's folder once there is something in it.
void PutGuide(const std::string& sDir) {
    const std::string sPath = sDir + "/Put the mpq files here.txt";
    FILE* pFile = fopen(sPath.c_str(), "w");
    if (pFile) {
        fputs("Copy the .mpq files of your own Diablo II: Lord of Destruction 1.14 into this folder,\n"
              "next to this file, then open Redivivus. Your characters are kept in Save.\n", pFile);
        fclose(pFile);
    }
}

// Asks until the archives are there.
void WaitForGameData() {
    for (;;) {
        const std::string sMissing = MissingArchives(MpqDir());
        if (sMissing.empty()) {
            return;
        }
        PutGuide(MpqDir());
        fprintf(stderr, "Win32Posix: not in %s:\n%s", MpqDir().c_str(), sMissing.c_str());
        const std::string sText =
            "Copy the .mpq files of your own Diablo II: Lord of Destruction 1.14 into this app's folder: "
            "\"Redivivus\" under On My iPhone (or iPad) in the Files app, or in the Finder's Files tab with "
            "the device connected to a Mac.\n\nStill missing or not fully copied:\n" + sMissing;
        const SDL_MessageBoxButtonData tButton = {
            SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT | SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, 0, "Check Again"};
        const SDL_MessageBoxData tBox = {
            SDL_MESSAGEBOX_INFORMATION, nullptr, "Redivivus", sText.c_str(), 1, &tButton, nullptr};
        int nButton = 0;
        if (!SDL_ShowMessageBox(&tBox, &nButton)) {
            fprintf(stderr, "Win32Posix: no message box (%s)\n", SDL_GetError());
            SDL_Delay(1000);
        }
    }
}

#else

struct FolderChoice {
    bool bDone = false;
    bool bFailed = false;
    std::string sFolder;  // empty when the player cancelled
};

void SDLCALL OnFolderChosen(void* pUser, const char* const* pszFiles, int nFilter) {
    (void)nFilter;
    FolderChoice* pChoice = (FolderChoice*)pUser;
    if (pszFiles == nullptr) {
        pChoice->bFailed = true;
    } else if (pszFiles[0] != nullptr) {
        pChoice->sFolder = pszFiles[0];
    }
    pChoice->bDone = true;
}

// The native folder picker, run to its answer on this (the main) thread.
FolderChoice AskForFolder() {
    FolderChoice tChoice;
    SDL_PropertiesID hProps = SDL_CreateProperties();
    SDL_SetStringProperty(hProps, SDL_PROP_FILE_DIALOG_TITLE_STRING,
                          "Choose your Diablo II folder (the one with d2data.mpq)");
    SDL_SetStringProperty(hProps, SDL_PROP_FILE_DIALOG_ACCEPT_STRING, "Use This Folder");
    std::string sStart = HomeDir();
    SDL_SetStringProperty(hProps, SDL_PROP_FILE_DIALOG_LOCATION_STRING, sStart.c_str());
    SDL_ShowFileDialogWithProperties(SDL_FILEDIALOG_OPENFOLDER, OnFolderChosen, &tChoice, hProps);
    while (!tChoice.bDone) {
        SDL_Event tEvent;
        if (SDL_WaitEventTimeout(&tEvent, 100) && tEvent.type == SDL_EVENT_QUIT) {
            break;
        }
    }
    SDL_DestroyProperties(hProps);
    return tChoice;
}

#endif  // D2_OS_IOS

}  // namespace

int POSIX_LocateGameData(void) {
#if D2_OS_IOS
    WaitForGameData();
    if (!InstallPath_Record()) {
        fprintf(stderr, "Win32Posix: could not keep InstallPath in the registry\n");
    }
    return 1;
#else
    if (HasGameData(MpqDir())) {
        if (!InstallPath_Record()) {
            fprintf(stderr, "Win32Posix: could not keep InstallPath in the registry\n");
        }
        return 1;
    }
    fprintf(stderr, "Win32Posix: no d2data.mpq in %s; asking for the game folder\n", MpqDir().c_str());
    if (!SDL_InitSubSystem(SDL_INIT_VIDEO | SDL_INIT_EVENTS)) {
        fprintf(stderr, "Win32Posix: no folder picker (%s)\n", SDL_GetError());
        return 0;
    }
    const char* szNotFound = nullptr;
    for (;;) {
        if (szNotFound) {
            SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_WARNING, kTitle, szNotFound, nullptr);
        }
        FolderChoice tChoice = AskForFolder();
        if (tChoice.bFailed) {
            fprintf(stderr, "Win32Posix: the folder picker failed (%s)\n", SDL_GetError());
        }
        if (tChoice.sFolder.empty()) {
            SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_INFORMATION, kTitle,
                                     "Diablo II needs the game files from your own Diablo II install "
                                     "(the folder with d2data.mpq, d2exp.mpq and the other .mpq files).\n\n"
#if defined(__APPLE__)
                                     "Place that folder next to Diablo II.app, put the .mpq files in "
                                     "~/Library/Application Support/Diablo II, or choose the folder the "
                                     "next time the game starts.",
#else
                                     "Put the .mpq files next to the program (the .AppImage, or diablo2) or in "
                                     "~/.local/share/Diablo II, or choose the folder the "
                                     "next time the game starts.",
#endif
                                     nullptr);
            return 0;
        }
        if (!HasGameData(tChoice.sFolder)) {
            szNotFound = "That folder has no d2data.mpq. Choose the folder your Diablo II is installed in.";
            continue;
        }
        if (!MpqDir_Store(tChoice.sFolder)) {
            fprintf(stderr, "Win32Posix: could not keep the game folder in Win32Posix.ini\n");
        }
        fprintf(stderr, "Win32Posix: game data in %s\n", MpqDir().c_str());
        if (!InstallPath_Record()) {
            fprintf(stderr, "Win32Posix: could not keep InstallPath in the registry\n");
        }
        return 1;
    }
#endif
}

#endif  // !defined(_WIN32) && D2_BACKEND_POSIX
