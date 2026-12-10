// Ours, not original: the tree's 1.14d Storm (Source/Storm) under neutral names, shared by the
// tools: the 2024 MoPaq compat (tools/MoPaq2024/compat), the installer (tools/DiabInst/compat) and the
// patcher (tools/Battle.net/Patcher/compat).
//
// The one unit that includes Source/Storm headers. Each function forwards to the 1.14d Storm with
// casts only; each tool's compat builds its own Storm revision's semantics on top of these.
#include "Source/Storm/Storm.h"
#include "Source/Storm/SCMD.h"
#include "Source/Storm/Source/SCMD.h"
#include "Source/Storm/Source/SComp.h"
#include "Source/Storm/Source/SErr.h"
#include "Source/Storm/Source/SErr.data.h"
#include "Source/Storm/Source/SFile.h"
#include "Source/Storm/Source/SMem.h"
#include "Source/Storm/Source/SSTR.h"
#include "Source/Storm/Source/SEVT.h"
#include "Source/Storm/Source/SBMP.h"
#include "Source/Storm/Source/SBig.h"
#include "Source/Storm/Source/SSignature.h"
#include "Source/Storm/Source/SSystem.h"
#include "Source/Storm/WindowHandle.h"
#include "Storm114.h"

namespace SMem = Storm::Source::SMem;
namespace SErr = Storm::Source::SErr;
namespace SSTR = Storm::Source::SSTR;
namespace SComp = Storm::Source::SComp;
namespace SFile = Storm::Source::SFile;

// CMDPARAMS is defined only on the D2Client side (ClientModeInGame.h:29): 28 bytes on x86, the
// field order of storm114::CmdParams. SCMD_PerformConversion fills it field by field.
#if defined(__i386__)
static_assert(sizeof(storm114::CmdParams) == 28, "CMDPARAMS");
#endif
static_assert(sizeof(storm114::CmdError) == sizeof(CMDERROR), "CMDERROR");

// Storm's C++ static initialisers. In the game Redivivus/d2_static_init.cpp runs the binary's whole
// table; the tools need the Storm entries only (its critical sections and list heads), in the
// table's order: [03]-[15], then [63] and [64].
extern "C" __attribute__((constructor(200))) void Storm114StaticInitializers() {
    Storm::Source::SFile::StaticInit_gMpqArchiveList();
    Storm::Source::SFile::StaticInit_gSFileAsyncReqQueue();
    Storm::Source::SFile::StaticInit_CriticalSection_00779068();
    Storm::Source::SFile::StaticInit_gSFileOpenFileList();
    Storm::Source::SFile::StaticInit_gSFileAudioStreamList();
    Storm::Source::SFile::StaticInit_gSFileStreamRecordList();
    Storm::Source::SFile::StaticInit_CriticalSection_00779080();
    Storm::Source::SSystem::StaticInit_6ca890();
    Storm::Source::SErr::StaticInit_gStormErrorCallbackList();
    Storm::Source::SComp::StaticInit_CriticalSection_00779214();
    Storm::WindowHandle::StaticInit_gWndTrackingList();
    Storm::Source::SEVT::StaticInit_gSevtBreakCmdList();
    Storm::Source::SEVT::StaticInit_CriticalSection_0077930c();
    Storm::Source::StaticInit_gStormCmdListBackslash();
    Storm::Source::StaticInit_gStormCmdListSlash();
}

namespace storm114 {

void *MemAlloc(uint32_t size, const char *file, int line, uint32_t flags) {
    return SMem::SMemAlloc(size, const_cast<char *>(file), (uint32_t)line, flags);
}

int MemFree(void *ptr, const char *file, int line, uint32_t flags) {
    return SMem::SMemFree(ptr, const_cast<char *>(file), line, flags);
}

void *MemReAlloc(void *ptr, uint32_t size, const char *file, int line, uint32_t flags) {
    return SMem::SMemReAlloc(ptr, size, const_cast<char *>(file), line, flags);
}

void ErrSetLastError(uint32_t code) {
    SErr::SErrSetLastError(code);
}

// 1.14d has the global but no reconstructed SErrGetLastError export (Storm.h, the SErr notes).
uint32_t ErrGetLastError() {
    return dwLastErrorCode;
}

int ErrGetErrorStr(uint32_t code, char *buffer, uint32_t size) {
    return SErr::SErrGetErrorStr(code, buffer, size);
}

// What the 1.14d SErrDisplayAppFatal does after formatting (SErr.cpp), with the caller's file and
// line as the error context: the Storm error box, then exit code 1.
void ErrDisplayAppFatal(const char *file, int line, const char *text) {
    SErr::SErrDisplayError(0x85100084, const_cast<char *>(file), line, const_cast<char *>(text), 0, 1);
    ExitProcess(1);
}

uint32_t StrCopy(char *dst, const char *src, int32_t size) {
    return SSTR::SStrCopy(dst, const_cast<char *>(src), size);
}

uint32_t StrPack(char *dst, const char *src, uint32_t size) {
    return SSTR::SStrPack(dst, const_cast<char *>(src), size);
}

uint32_t StrVPrintf(char *dst, uint32_t size, const char *format, char *args) {
    return SSTR::SStrVPrintf(dst, size, const_cast<char *>(format), (va_list)args);
}

void StrTokenize(char **cursor, char *token, uint32_t tokensize, const char *delimiters, uint32_t *quoted) {
    SSTR::SStrTokenize(cursor, token, tokensize, const_cast<char *>(delimiters), quoted);
}

int CmdRegisterArgument(uint32_t flags, uint32_t id, const char *name, void *variable, uint32_t bytes,
                        uint32_t setvalue, uint32_t setmask, CmdCallback callback) {
    return Storm::Source::SCmdRegisterArgument(flags, id, const_cast<char *>(name), variable, bytes, setvalue,
                                               setmask, (SCMDCALLBACK)callback);
}

int CmdProcess(char *cmdline, int skipfirst, CmdUnknownCallback unknown, CmdErrorCallback error) {
    return Storm::Source::SCmdProcess(cmdline, skipfirst, (pfnSCmdUnknownArgCallback)unknown,
                                      (pfnSCmdErrorCallback)error);
}

int CompCompress(void *dst, uint32_t *dstsize, const void *src, uint32_t srcsize, uint32_t types, uint32_t hint,
                 uint32_t optimization) {
    return SComp::SCompCompress((uint8_t *)dst, dstsize, (uint32_t *)const_cast<void *>(src), srcsize, types, hint,
                                optimization);
}

int CompDecompress(void *dst, uint32_t *dstsize, const void *src, uint32_t srcsize) {
    return SComp::SCompDecompress((uint32_t *)dst, dstsize, (uint32_t *)const_cast<void *>(src), srcsize, nullptr);
}

int FileOpenArchive(const char *name, uint32_t priority, uint32_t flags, void **archive) {
    return SFile::SFileOpenArchive(const_cast<char *>(name), priority, flags, (D2ArchiveStrc **)archive);
}

int FileCloseArchive(void *archive) {
    return SFile::SFileCloseArchive((D2ArchiveStrc *)archive);
}

int FileOpenFile(const char *name, void **file) {
    return SFile::SFileOpenFile(const_cast<char *>(name), (D2MPQFileStrc **)file);
}

int FileOpenFileEx(void *archive, const char *name, uint32_t scope, void **file) {
    return SFile::SFileOpenFileEx((D2ArchiveStrc *)archive, const_cast<char *>(name), scope, file);
}

int FileOpenFileAsArchive(void *archive, const char *name, uint32_t priority, uint32_t flags, void **result) {
    return SFile::SFileOpenFileAsArchive((D2ArchiveStrc *)archive, const_cast<char *>(name), priority, flags,
                                         (D2ArchiveStrc **)result);
}

int FileCloseFile(void *file) {
    return SFile::SFileCloseFile((D2MPQFileStrc *)file);
}

int FileReadFile(void *file, void *buffer, uint32_t bytes, uint32_t *read, void *overlapped) {
    return SFile::SFileReadFile((D2MPQFileStrc *)file, buffer, bytes, read, (LPOVERLAPPED)overlapped);
}

uint32_t FileGetFileSize(void *file, uint32_t *high) {
    return SFile::SFileGetFileSize((D2MPQFileStrc *)file, (LPDWORD)high);
}

uint32_t FileSetFilePointer(void *file, int32_t distance, int32_t *high, uint32_t method) {
    return SFile::SFileSetFilePointer((D2MPQFileStrc *)file, distance, (int *)high, method);
}

uint32_t FileLoadFileEx(void *archive, const char *name, void **buffer, uint32_t *bytes, uint32_t extra,
                        uint32_t scope, void *overlapped) {
    return SFile::SFileLoadFileEx((D2ArchiveStrc *)archive, const_cast<char *>(name), buffer, (DWORD *)bytes, extra,
                                  scope, (LPOVERLAPPED)overlapped);
}

int FileEnableDirectAccess(uint32_t flags) {
    return SFile::SFileEnableDirectAccess((BOOL)flags);
}

int FileSetBasePath(const char *path) {
    return SFile::SFileSetBasePath(const_cast<char *>(path));
}

void FileSetLocale(uint16_t lcid) {
    SFile::SFileSetLocale(lcid);
}

int FileAuthenticateArchive(void *archive, uint32_t *result) {
    return SFile::SFileAuthenticateArchive((D2ArchiveStrc *)archive, result);
}

// 1.14d's SFILE_GetFileTimestamp is the 2024 SFileGetFileTime: the disk file's last-write time, or the
// (attributes) FILETIME of the archive file's block entry, returning 1 even when that is 0.
int FileGetFileTime(void *file, uint64_t *filetime) {
    FILETIME ft;
    if (!filetime)
        return SFile::SFILE_GetFileTimestamp((D2MPQFileStrc *)file, nullptr);
    int result = SFile::SFILE_GetFileTimestamp((D2MPQFileStrc *)file, &ft);
    if (result)
        *filetime = ((uint64_t)ft.dwHighDateTime << 32) | ft.dwLowDateTime;
    return result;
}

// 1.14d has no SFileGetFileCrc. 2024: 0 for no handle or a disk file, else the block entry's
// (attributes) CRC32, which is 0 when the archive has no (attributes).
uint32_t FileGetFileCrc(void *file) {
    D2MPQFileStrc *pFile = (D2MPQFileStrc *)file;
    if (!pFile || pFile->hFile != INVALID_HANDLE_VALUE || !pFile->pBlockEntry)
        return 0;
    return pFile->pBlockEntry->dwCRC32;
}

// 2024 SFileReopenFileNative refuses an entry whose block flags have any of 0x1ff00 set (imploded,
// compressed, encrypted, key-adjusted, ...), opens a loose file by its own path and an archive entry
// by the archive's path, positioned at the entry's data. 1.14d keeps the loose file's path in
// szFilePath and the entry's position as the archive offset plus the block's dwFilePos.
int FileNativeLocation(void *file, char *path, size_t pathsize, uint64_t *offset) {
    D2MPQFileStrc *pFile = (D2MPQFileStrc *)file;
    if (!pFile || !pathsize)
        return 0;
    if (pFile->hFile != INVALID_HANDLE_VALUE) {
        if (!pFile->szFilePath)
            return 0;
        Storm::Source::SSTR::SStrCopy(path, pFile->szFilePath, (int)pathsize);
        *offset = 0;
        return 1;
    }
    if (!pFile->pBlockEntry || !pFile->pArchive || (pFile->pBlockEntry->dwFlags & 0x1ff00))
        return 0;
    Storm::Source::SSTR::SStrCopy(path, pFile->pArchive->szArchivePath, (int)pathsize);
    *offset = (uint64_t)pFile->pArchive->nArchiveOffset + pFile->pBlockEntry->dwFilePos;
    return 1;
}

static_assert(sizeof(D2Sha1ContextStrc) <= kSha1ContextSize, "Sha1 context");

void Sha1Initialize(void *context) {
    Storm::Source::SSignature::Sha1_Initialize((D2Sha1ContextStrc *)context);
}

void Sha1Append(void *context, const void *data, uint32_t bytes) {
    Storm::Source::SSignature::Sha1_Append((D2Sha1ContextStrc *)context, (uint8_t *)const_cast<void *>(data), bytes);
}

void Sha1Finalize(void *context, unsigned char *digest) {
    Storm::Source::SSignature::Sha1_Finalize((D2Sha1ContextStrc *)context, digest);
}

void RsaNew(void *key[2]) {
    Storm::Source::SBig::SBigNew((BigData **)&key[0]);
    Storm::Source::SBig::SBigNew((BigData **)&key[1]);
}

void RsaDelete(void *key[2]) {
    Storm::Source::SBig::SBigDel((BigData *)key[1]);
    Storm::Source::SBig::SBigDel((BigData *)key[0]);
}

void RsaPrepare(void *key[2], const void *modulus, uint32_t modulussize, const void *exponent, uint32_t exponentsize) {
    Storm::Source::SSignature::CryptRSA_Prepare((BigData **)key, const_cast<void *>(modulus), modulussize,
                                                const_cast<void *>(exponent), exponentsize);
}

void RsaProcess(void *key[2], unsigned char *data, uint32_t bytes) {
    Storm::Source::SSignature::CryptRSA_Process((BigData **)key, data, bytes);
}

// 1.14d has no SBigCompare export (SBig.h). The modulus comes back out little-endian and the two
// numbers compare by their significant bytes.
int RsaCompareModulus(void *key[2], const unsigned char *data, uint32_t bytes) {
    static unsigned char modulus[0x4000];
    uint32_t written = 0;
    Storm::Source::SBig::SBigToBinaryBuffer((BigData *)key[0], modulus, sizeof(modulus), &written);
    uint32_t a = bytes;
    while (a && !data[a - 1])
        --a;
    uint32_t b = written;
    while (b && !modulus[b - 1])
        --b;
    if (a != b)
        return a < b ? -1 : 1;
    while (a--) {
        if (data[a] != modulus[a])
            return data[a] < modulus[a] ? -1 : 1;
    }
    return 0;
}

void MemInitialize() {
    SMem::SMemInitialize();
}

void MemCopy(void *dst, const void *src, uint32_t bytes) {
    SMem::SMemCopy(dst, const_cast<void *>(src), bytes);
}

int FileDestroy() {
    return SFile::SFileDestroy();
}

int FileGetArchiveInfo(void *archive, int *priority, uint32_t *flags) {
    return SFile::SFileGetArchiveInfo((D2ArchiveStrc *)archive, priority, flags);
}

int FileGetArchiveName(void *archive, char *buffer, uint32_t size) {
    return SFile::SFileGetArchiveName((D2ArchiveStrc *)archive, buffer, (int32_t)size);
}

int FileSetIoErrorMode(uint32_t mode, FileErrorCallback callback) {
    return SFile::SFileSetIoErrorMode((int32_t)mode, (pfnSFileReadError)callback);
}

char *StrChrR(const char *text, char ch) {
    return SSTR::SStrChrR(const_cast<char *>(text), ch);
}

int StrCmpI(const char *text1, const char *text2, uint32_t maxchars) {
    return SSTR::SStrCmpI(const_cast<char *>(text1), const_cast<char *>(text2), maxchars);
}

uint32_t StrLen(const char *text) {
    return SSTR::SStrLen(const_cast<char *>(text));
}

int BmpDecodeImage(uint32_t format, const void *data, uint32_t bytes, void *palette, unsigned char *pixels,
                   uint32_t pixelbytes, int *width, int *height, int *bitdepth) {
    return Storm::Source::SBMP::SBmpDecodeImage((int)format, const_cast<void *>(data), bytes, palette, pixels, (int)pixelbytes,
                                                (uint32_t *)width, (uint32_t *)height, (uint32_t *)bitdepth);
}

int MsgDispatchMessage(void *window, uint32_t message, uintptr_t wparam, intptr_t lparam, int *useresult,
                       intptr_t *result) {
    return Storm::WindowHandle::SMsgDispatchMessage((HWND)window, message, wparam, lparam, (BOOL *)useresult,
                                                    (LRESULT *)result);
}

int MsgPushRegisterState(void *window) {
    return (int)Storm::WindowHandle::SMsgPushRegisterState((HWND)window);
}

void MsgRegisterMessage(void *window, uint32_t message, MsgHandler handler) {
    Storm::WindowHandle::SMsgRegisterMessage((HWND)window, message, (pfnSEvtHandler)handler);
}

void MsgUnregisterMessage(void *window, uint32_t message, MsgHandler handler) {
    Storm::WindowHandle::SMsgUnregisterMessage((HWND)window, message, (pfnSEvtHandler)handler);
}

int EvtDestroy() {
    return Storm::Source::SEVT::SEvtDestroy();
}

} // namespace storm114
