// Redivivus' own code, not recovered from any Blizzard binary.
//
// Fog's Win32 file thunks (Src/ErrorManager.cpp) on a file of the case's own in the system temporary
// folder (GetTempPathA: TMPDIR on POSIX), deleted at the end, and SafeCreateDirectoryTree on the
// paths it refuses before creating anything. Pure: no tables.
#include "Source/Fog/Source/SFile.h"
#include "Source/StormMac/Win32Posix/Win32PosixKernel.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <stdint.h>
#include <string.h>

#include <string>

namespace {

namespace SFile = Fog::Source::SFile;

// The Win32 values (WinBase.h / WinNT.h).
const DWORD kGenericRead = 0x80000000u;
const DWORD kGenericWrite = 0x40000000u;
const DWORD kCreateAlways = 2;
const DWORD kOpenExisting = 3;
const DWORD kFileBegin = 0;
const DWORD kAttributeNormal = 0x80;
const DWORD kNoAttributes = 0xffffffffu;

const char kText[] = "hello fog";

bool Valid(HANDLE h) {
    return h != nullptr && h != (HANDLE)(intptr_t)-1;
}

}  // namespace

TEST_CASE("fog: the Win32 file thunks write, seek, read and delete a file") {
    char szDir[1024];
    const DWORD nDir = GetTempPathA(sizeof(szDir), szDir);
    if (nDir == 0 || nDir >= sizeof(szDir)) {
        MESSAGE("no temporary folder");
        return;
    }
    char szName[1024 + 32];
    if (!GetTempFileNameA(szDir, "fog", 0, szName)) {
        MESSAGE("no temporary file name");
        return;
    }

    HANDLE hFile = SFile::CreateFileAThunk(szName, kGenericRead | kGenericWrite, 0, nullptr, kCreateAlways, kAttributeNormal, nullptr);
    REQUIRE(Valid(hFile));
    DWORD nWritten = 0;
    CHECK(SFile::WriteFileThunk(hFile, kText, sizeof(kText) - 1, &nWritten, nullptr) == TRUE);
    CHECK(nWritten == sizeof(kText) - 1);
    // Back to "fog" at offset 6, read it.
    CHECK(SFile::Win32SetFilePointer(hFile, 6, nullptr, kFileBegin) == 6u);
    char aRead[8];
    memset(aRead, 0, sizeof(aRead));
    DWORD nRead = 0;
    CHECK(SFile::ReadFileThunk(hFile, aRead, 3, &nRead, nullptr) == TRUE);
    CHECK(nRead == 3u);
    CHECK(strcmp(aRead, "fog") == 0);
    // At the end there is nothing more to read.
    nRead = 99;
    CHECK(SFile::ReadFileThunk(hFile, aRead, 3, &nRead, nullptr) == TRUE);
    CHECK(nRead == 0u);
    CHECK(SFile::Win32CloseHandle(hFile) == TRUE);

    CHECK(GetFileAttributesA(szName) != kNoAttributes);
    SFile::DeleteFileAThunk(szName);
    CHECK(GetFileAttributesA(szName) == kNoAttributes);
    HANDLE hGone = SFile::CreateFileAThunk(szName, kGenericRead, 0, nullptr, kOpenExisting, kAttributeNormal, nullptr);
    CHECK_FALSE(Valid(hGone));
    if (Valid(hGone)) {
        SFile::Win32CloseHandle(hGone);
    }
}

TEST_CASE("fog: SafeCreateDirectoryTree refuses an empty path and a segment of 260 bytes") {
    CHECK(SFile::SafeCreateDirectoryTree(nullptr) == 0);
    char szEmpty[] = "";
    CHECK(SFile::SafeCreateDirectoryTree(szEmpty) == 0);
    // The first separator past 259 bytes stops it, before that directory is made (0x104).
    char szDir[1024];
    const DWORD nDir = GetTempPathA(sizeof(szDir), szDir);
    if (nDir == 0 || nDir >= 512) {
        MESSAGE("no temporary folder");
        return;
    }
    std::string sLong(szDir);
    sLong += std::string(300, 'q');
    sLong += '\\';
    std::string sCopy(sLong);
    CHECK(SFile::SafeCreateDirectoryTree(&sCopy[0]) == 0);
    sLong.resize(sLong.size() - 1);
    CHECK(GetFileAttributesA(sLong.c_str()) == kNoAttributes);
}
