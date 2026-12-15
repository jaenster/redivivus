// Character save files for the front end: creating, writing, deleting and converting the .d2s
// of a local character. Its own 1.14d object (0043c530..0043cbdf): it starts with its own
// out-of-line copy of time() (0043c530), which InitNewCharacterSaveFile's create time needs,
// and its data (.data 0070ccc8, .bss from 0077ac10) follows the data of the Battle.net
// connection code in Launcher.cpp. The Mac build keeps these functions in a file of their own as
// well (002cb3dd..002cbafd), away from that code (002ba4fc..002bb2dd). The name is from the
// content; no __FILE__ names it.

#include "Source/D2Launch/Launcher.h"
#include "Source/D2Launch/Src/CharSel.h"
#include "Source/D2Headers/d2_platform.h"

static uint8_t gaNewCharDefaultAppearance[16] = {
    0x1,
    0x1,
    0x1,
    0x1,
    0x1,
    0xff,
    0xff,
    0xff,
    0x1,
    0x1,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff
}; D2_STATIC_GUARD(gaNewCharDefaultAppearance, "gaNewCharDefaultAppearance");
static D2SaveFileHeaderStrc SAVEFILE = {0}; D2_STATIC_GUARD(SAVEFILE, "SAVEFILE");

namespace D2Launch { namespace Launcher {

// 1.14d mac: 002cb3dd
void __fastcall InitNewCharacterSaveFile(char * szCharacterName, BYTE nCharacterClass, uint8_t * pAppearanceBuffer, uint16_t wStatusFlags) {
    memset(&SAVEFILE, 0, sizeof(SAVEFILE));
    SAVEFILE.dwHeader = 0xaa55aa55;
    SAVEFILE.dwFileVersion = 0x60;
    Storm::Source::SSTR::SStrCopy(SAVEFILE.szCharacterName, szCharacterName, 0x7fffffff);
    SAVEFILE.nPlayerClassId = nCharacterClass;
    SAVEFILE.bCharacterLevel = 1;
    SAVEFILE.dwCharacterStatus = wStatusFlags | 1;
    SAVEFILE.nCreateTime = (__time32_t)time(nullptr);
    SAVEFILE.nTime32 = SAVEFILE.nCreateTime;
    SAVEFILE.nFileSize = 0x14f;
    SAVEFILE.nConst16 = 0x10;
    SAVEFILE.nMaxSkillsCount = 0x1e;
    if (nCharacterClass == '\x06' || nCharacterClass == '\x05') {
      SAVEFILE.dwCharacterStatus |= 0x20;
    }

    Fog::Save::WriteEncodedInt14Bit(pAppearanceBuffer, 0xe);
    uint8_t* pbWritePtr = pAppearanceBuffer + 2;
    memcpy(SAVEFILE.pAppearance1, gaNewCharDefaultAppearance, sizeof(SAVEFILE.pAppearance1));
    for (int i = 0; i < 0xb; i++) {
      *pbWritePtr++ = gaNewCharDefaultAppearance[i];
    }
    *pbWritePtr++ = nCharacterClass + 1;
    memset(SAVEFILE.pAppearance2, 0xff, sizeof(SAVEFILE.pAppearance2));
    memset(pbWritePtr, 0xff, 0xb);
    pbWritePtr += 0xb;
    uint32_t nSavedStatus = (uint16_t)SAVEFILE.dwCharacterStatus;
    *pbWritePtr++ = 1;
    Fog::Save::WriteEncodedInt14Bit(pbWritePtr, nSavedStatus);
    pbWritePtr += 2;
    Fog::Save::WriteEncodedInt14Bit(pbWritePtr, 0);
    pbWritePtr += 2;
    *pbWritePtr++ = 0xff;
    *pbWritePtr++ = 0xff;
    *pbWritePtr++ = 0xff;
    *pbWritePtr = 0;
}

// 1.14d mac: 002cb562
void __fastcall MarkCharacterHardcore(int32_t bHardcore) {
    if (!bHardcore) {
      return;
    }

    SAVEFILE.dwCharacterStatus |= 2;
}

// Writes character save data to a .d2s file in the save directory. Retrieves the save path, constructs the full file path with character name, calculates checksum for the save file header, and writes the entire save structure (0x14f bytes) to disk. Returns 1 on success, 0 if file creation fails.
// 1.14d mac: 002cb57a
uint32_t __fastcall WriteSaveFileToD2s(char * szCharacterName) {
    char szSavePathBuffer[1024];
    char szFullFilePath[500];
    uint32_t dwBytesWritten;
    Fog::Source::SFile::GetAndCreateSavePath(szSavePathBuffer, 0x400);
    sprintf(szFullFilePath, "%s%s.d2s", szSavePathBuffer, szCharacterName);
    HANDLE hFile = Fog::Source::SFile::CreateFileAThunk(szFullFilePath, 0x40000000, 0, (LPSECURITY_ATTRIBUTES)0x0, 2, 0x8000000, (HANDLE)0x0);
    if (!hFile) {
      return 0;
    }

    SAVEFILE.dwChecksum = Fog::Save::CalcChecksum((uint8_t*)&SAVEFILE, 0x14f);
    Fog::Source::SFile::WriteFileThunk(hFile, (LPCVOID)&SAVEFILE, 0x14f, (LPDWORD)&dwBytesWritten, (LPOVERLAPPED)0x0);
    Fog::Source::SFile::Win32CloseHandle(hFile);
    return 1;
}

// Deletes all files associated with a character in the save directory. Constructs a search pattern "savepath\character.*" and iterates through all matching files, skipping directories, deleting each file found. If a subdirectory is specified, creates and operates within that subdirectory. Halts with unrecoverable error if character name is empty.
// 1.14d mac: 002cb6f2
void __fastcall DeleteCharacterFiles(D2CharSelStrc * pCharSel, char * szSubdirectory) {
    char szSearchPattern[500];
    char szFullFilePath[500];
    char szSubdirPath[260];
    _WIN32_FIND_DATAA findData;
    char szSavePath[260];
    if (pCharSel->szCharname[0] == '\0') {
      Fog::Src::ErrorManager::UnrecoverableInternalErrorHalt("", Fog::Src::ErrorManager::GetInstructionPointer(), 0xaf);
      exit(-1);
    }

    Fog::Source::SFile::GetAndCreateSavePath(szSavePath, 0x104);
    if (szSubdirectory && *szSubdirectory != '\0') {
      Storm::Source::SSTR::SStrPrintf(szSubdirPath, sizeof(szSubdirPath), "%s%s\\", szSavePath, szSubdirectory);
      Fog::Source::SFile::SafeCreateDirectoryTree(szSubdirPath);
      Storm::Source::SSTR::SStrCopy(szSavePath, szSubdirPath, sizeof(szSavePath));
    }

    sprintf(szSearchPattern, "%s%s.*", szSavePath, pCharSel->szCharname);
    HANDLE hFindFile = FindFirstFileA(szSearchPattern, &findData);
    if (hFindFile == (HANDLE)-1) {
      return;
    }

    do {
      sprintf(szFullFilePath, "%s%s", szSavePath, findData.cFileName);
      if (GetFileAttributesA(szFullFilePath) & 0x10) {
        if (!FindNextFileA(hFindFile, &findData)) {
          return;
        }
      } else {
        if (!DeleteFileA(szFullFilePath)) {
          return;
        }

        hFindFile = FindFirstFileA(szSearchPattern, &findData);
      }
    } while (hFindFile != (HANDLE)-1);
}

// The character-select preview keeps the first 11 bytes of each appearance block.
enum { SAVE_PREVIEW_APPEARANCE_LEN = 11 };

// The .d2s header of versions 0x47..0x5b, before the 0x5c layout moved its fields. Only the
// fields the character-select preview reads are named.
struct D2SaveFileHeaderV47Strc {
    /* 0x00 */ uint32_t dwHeader;
    /* 0x04 */ uint32_t dwFileVersion;
    /* 0x08 */ uint8_t nUnknown08[16];
    /* 0x18 */ uint16_t wCharacterStatus;
    /* 0x1A */ uint8_t nUnknown1A[8];
    /* 0x22 */ uint8_t nPlayerClassId;
    /* 0x23 */ uint8_t nUnknown23;
    /* 0x24 */ uint8_t nCharacterLevel;
    /* 0x25 */ uint8_t nUnknown25;
    /* 0x26 */ uint8_t abAppearance1[16];
    /* 0x36 */ uint8_t abAppearance2[16];
};
static_assert(offsetof(D2SaveFileHeaderV47Strc, abAppearance2) == 0x36, "the 0x47 .d2s header layout");

// Loads character appearance data from a .d2s save file for display in character selection. Reads up to 8KB from the save file, validates the magic number (0xaa55aa55), extracts equipment and visual data based on save file version (pre-0x5c vs 0x5c-0x60), and writes encoded appearance info to output buffer including class, level, and equipped items. Returns 1 on success, 0 on failure.
uint32_t __fastcall LoadCharacterAppearanceFromD2s(char * szCharacterName, uint8_t * pOutputBuffer) {
    uint32_t nResult = 0;
    if (!*szCharacterName) {
      Fog::Src::ErrorManager::UnrecoverableInternalErrorHalt("", (void*)Fog::Src::ErrorManager::GetInstructionPointer(), 0xe9);
      exit(-1);
    }

    char szSavePathBuffer[1024];
    Fog::Source::SFile::GetAndCreateSavePath(szSavePathBuffer, 0x400);
    char szFilePath[500];
    sprintf(szFilePath, "%s%s.d2s", szSavePathBuffer, szCharacterName);
    FILE* pSaveFile = fopen(szFilePath, "rb");
    if (!pSaveFile) {
      return 0;
    }

    D2SaveFileBufferStrc sSaveFile;
    size_t nBytesRead = fread(&sSaveFile, 1, sizeof(sSaveFile), pSaveFile);
    if (nBytesRead >= 8 && sSaveFile.sHeader.dwHeader == 0xaa55aa55) {
      const uint32_t nVersion = sSaveFile.sHeader.dwFileVersion;
      uint8_t* pEquipment;
      uint8_t nLevel;
      uint32_t nStatus;
      uint8_t nPlayerClass;
      uint8_t* pVisual;
      // codegen-chosen: an unreadable header leaves through a goto to the close, not through a null pEquipment
      if (nVersion <= 0x5b) {
        if (nBytesRead < 0x82 || nVersion < 0x47) {
          goto close_file;
        }
        D2SaveFileHeaderV47Strc* pOldHeader = (D2SaveFileHeaderV47Strc*)&sSaveFile.sHeader;
        pEquipment = pOldHeader->abAppearance1;
        pVisual = pOldHeader->abAppearance2;
        nPlayerClass = pOldHeader->nPlayerClassId;
        nLevel = pOldHeader->nCharacterLevel;
        nStatus = pOldHeader->wCharacterStatus;
      } else {
        if (nBytesRead < sizeof(sSaveFile.sHeader) || nVersion > 0x60) {
          goto close_file;
        }
        pEquipment = (uint8_t*)sSaveFile.sHeader.pAppearance1;
        pVisual = (uint8_t*)sSaveFile.sHeader.pAppearance2;
        nPlayerClass = sSaveFile.sHeader.nPlayerClassId;
        nLevel = sSaveFile.sHeader.bCharacterLevel;
        nStatus = (uint16_t)sSaveFile.sHeader.dwCharacterStatus;
      }

      Fog::Save::WriteEncodedInt14Bit(pOutputBuffer, 0xe);
      pOutputBuffer += 2;
      if (!*pEquipment) {
        for (int i = 0; i < SAVE_PREVIEW_APPEARANCE_LEN; ++i) {
          *pOutputBuffer++ = gaNewCharDefaultAppearance[i];
        }
      } else {
        memcpy(pOutputBuffer, pEquipment, SAVE_PREVIEW_APPEARANCE_LEN);
        pOutputBuffer += SAVE_PREVIEW_APPEARANCE_LEN;
      }
      *pOutputBuffer++ = nPlayerClass + 1;
      memcpy(pOutputBuffer, pVisual, SAVE_PREVIEW_APPEARANCE_LEN);
      pOutputBuffer += SAVE_PREVIEW_APPEARANCE_LEN;
      *pOutputBuffer++ = nLevel;
      Fog::Save::WriteEncodedInt14Bit(pOutputBuffer, nStatus);
      pOutputBuffer += 2;
      Fog::Save::WriteEncodedInt14Bit(pOutputBuffer, 0);
      pOutputBuffer += 2;
      *pOutputBuffer++ = 0xff;
      *pOutputBuffer++ = 0xff;
      *pOutputBuffer = 0xff;
      pOutputBuffer[1] = 0;
      nResult = 1;
    }

close_file:
    fclose(pSaveFile);
    return nResult;
}

// 1.14d mac: 002cbafd
BOOL __fastcall UpdateSaveFileToExpansion(char * szCharname) {
    // Frame slots -16..-4 are ONE object: &dwExpansionFlag is passed out and the callee reaches the rest by byte offset.
    // Separate locals let the compiler reorder them, so the run is one struct.
    struct __frame0_t {
      uint32_t dwExpansionFlag;
      DWORD dwBytesWritten;
      DWORD dwBytesRead;
    };
    static_assert(sizeof(void*) != 4 || sizeof(__frame0_t) == 12, "frame group __frame0_t must reproduce the Ghidra frame layout");
    __frame0_t __frame0;
    D2SaveFileBufferStrc sSaveFile;
    char szSavePathBuffer[1024];
    char szFilePath[500];
    Fog::Source::SFile::GetAndCreateSavePath(szSavePathBuffer, 0x400);
    sprintf(szFilePath, "%s%s.d2s", szSavePathBuffer, szCharname);
    HANDLE hFile = Fog::Source::SFile::CreateFileAThunk(szFilePath, 0xc0000000, 0, (LPSECURITY_ATTRIBUTES)0x0, 3, 0x8000000, (HANDLE)0x0);
    if (!hFile) {
      return 0;
    }

    Fog::Source::SFile::ReadFileThunk(hFile, &sSaveFile, 0x2000, &__frame0.dwBytesRead, (LPOVERLAPPED)0x0);
    if (__frame0.dwBytesRead < 8 || sSaveFile.sHeader.dwHeader != 0xaa55aa55) {
      return 0;
    }

    BOOL bWriteSuccess;
    if (sSaveFile.sHeader.dwFileVersion <= 0x5b) {
      if (__frame0.dwBytesRead < 0x82) {
        return 0;
      }

      __frame0.dwExpansionFlag = *(uint32_t*)((char*)&sSaveFile.sHeader.szCharacterName + 4) | 0x20;
      Fog::Source::SFile::Win32SetFilePointer(hFile, 0x18, (PLONG)0x0, 0);
      bWriteSuccess = Fog::Source::SFile::WriteFileThunk(hFile, &__frame0.dwExpansionFlag, 4, &__frame0.dwBytesWritten, nullptr);
    } else {
      if (__frame0.dwBytesRead < 0x14f) {
        return 0;
      }

      sSaveFile.sHeader.dwCharacterStatus |= 0x20;
      sSaveFile.sHeader.dwChecksum = 0;
      sSaveFile.sHeader.dwChecksum = Fog::Save::CalcChecksum((uint8_t*)&sSaveFile, __frame0.dwBytesRead);
      Fog::Source::SFile::Win32SetFilePointer(hFile, 0, (PLONG)0x0, 0);
      bWriteSuccess = Fog::Source::SFile::WriteFileThunk(hFile, &sSaveFile, __frame0.dwBytesRead, &__frame0.dwBytesWritten, nullptr);
    }

    Fog::Source::SFile::Win32CloseHandle(hFile);
    return bWriteSuccess;
}

}} // namespace D2Launch::Launcher

// The two name hashes are this file's: their .bss (0077ad60, 0077ad64) follows SAVEFILE
// and precedes D2Multi's first object (0077ad68), and the Mac build computes both in the
// static initializer that ends its save-file code (002cbd10). They keep the names and the
// namespace the tree gave them.
namespace D2Multi { namespace ChatDlg {

void StaticInitChatMultiplayerUIActive() {
    // Static local variables (originally global data)
    static unsigned int gbChatMultiplayerUIActive; D2_STATIC_GUARD_BSS(gbChatMultiplayerUIActive, "D2Multi::ChatDlg::StaticInitChatMultiplayerUIActive::gbChatMultiplayerUIActive");

    gbChatMultiplayerUIActive = Storm::Source::SSTR::SStrHash("Header", 0, 0);
}

void StaticInitGbChatLobbyInitialize() {
    // Static local variables (originally global data)
    static unsigned int gbChatLobbyInitialize; D2_STATIC_GUARD_BSS(gbChatLobbyInitialize, "D2Multi::ChatDlg::StaticInitGbChatLobbyInitialize::gbChatLobbyInitialize");

    gbChatLobbyInitialize = Storm::Source::SSTR::SStrHash("Game Time", 0, 0);
}

}} // namespace D2Multi::ChatDlg
