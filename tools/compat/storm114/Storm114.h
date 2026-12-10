// Ours, not original: the tree's 1.14d Storm (Source/Storm) under neutral names, shared by the
// tools: the 2024 MoPaq compat (tools/MoPaq2024/compat), the installer (tools/DiabInst/compat) and the
// patcher (tools/Battle.net/Patcher/compat).
//
// The 1.14d Storm calls those compat layers use, under neutral names and neutral types. Only
// Storm114.cpp includes Source/Storm headers; everything else sees this header alone, so a tool's own
// Storm declarations (its storm.h, 2000, 2003 or 2024) and the 1.14d ones never meet in one
// translation unit.
#pragma once
#include <stdint.h>

#if defined(__i386__) || defined(_M_IX86)
#define STORM114_CALLBACK __stdcall
#else
#define STORM114_CALLBACK
#endif

namespace storm114 {

// SMem
void *MemAlloc(uint32_t size, const char *file, int line, uint32_t flags);
int MemFree(void *ptr, const char *file, int line, uint32_t flags);
void *MemReAlloc(void *ptr, uint32_t size, const char *file, int line, uint32_t flags);

// SErr
void ErrSetLastError(uint32_t code);
uint32_t ErrGetLastError();
int ErrGetErrorStr(uint32_t code, char *buffer, uint32_t size);
void ErrDisplayAppFatal(const char *file, int line, const char *text);

// SStr
uint32_t StrCopy(char *dst, const char *src, int32_t size);
uint32_t StrPack(char *dst, const char *src, uint32_t size);
uint32_t StrVPrintf(char *dst, uint32_t size, const char *format, char *args);
void StrTokenize(char **cursor, char *token, uint32_t tokensize, const char *delimiters, uint32_t *quoted);

// SCmd. The 1.14d callbacks are __stdcall on x86: CMDPARAMS* and the token, the CMDERROR record, the
// unknown token.
struct CmdParams {          // 1.14d CMDPARAMS (Source/D2Client/ClientModeInGame.h:29)
    uint32_t flags;
    uint32_t id;
    const char *name;
    void *variable;
    uint32_t setvalue;
    uint32_t setmask;
    uint32_t value;
};
struct CmdError {           // 1.14d CMDERROR (Source/Storm/Source/SCMD.h)
    uint32_t errorcode;
    char *itemstr;
    char *errorstr;
};
typedef int (STORM114_CALLBACK *CmdCallback)(CmdParams *params, char *data);
typedef int (STORM114_CALLBACK *CmdUnknownCallback)(char *data);
typedef int (STORM114_CALLBACK *CmdErrorCallback)(CmdError *error);
int CmdRegisterArgument(uint32_t flags, uint32_t id, const char *name, void *variable, uint32_t bytes,
                        uint32_t setvalue, uint32_t setmask, CmdCallback callback);
int CmdProcess(char *cmdline, int skipfirst, CmdUnknownCallback unknown, CmdErrorCallback error);

// SComp
int CompCompress(void *dst, uint32_t *dstsize, const void *src, uint32_t srcsize, uint32_t types, uint32_t hint,
                 uint32_t optimization);
int CompDecompress(void *dst, uint32_t *dstsize, const void *src, uint32_t srcsize);

// SFile. Archives and files are opaque pointers here.
int FileOpenArchive(const char *name, uint32_t priority, uint32_t flags, void **archive);
int FileCloseArchive(void *archive);
int FileOpenFile(const char *name, void **file);
int FileOpenFileEx(void *archive, const char *name, uint32_t scope, void **file);
int FileOpenFileAsArchive(void *archive, const char *name, uint32_t priority, uint32_t flags, void **result);
int FileCloseFile(void *file);
int FileReadFile(void *file, void *buffer, uint32_t bytes, uint32_t *read, void *overlapped);
uint32_t FileGetFileSize(void *file, uint32_t *high);
uint32_t FileSetFilePointer(void *file, int32_t distance, int32_t *high, uint32_t method);
uint32_t FileLoadFileEx(void *archive, const char *name, void **buffer, uint32_t *bytes, uint32_t extra,
                        uint32_t scope, void *overlapped);
int FileEnableDirectAccess(uint32_t flags);
int FileSetBasePath(const char *path);
void FileSetLocale(uint16_t lcid);
int FileAuthenticateArchive(void *archive, uint32_t *result);
int FileGetFileTime(void *file, uint64_t *filetime);
uint32_t FileGetFileCrc(void *file);
// Where an open file's bytes lie on disk: the loose file itself (offset 0), or the archive file and
// the offset of the entry's data. 0 when the entry is compressed, imploded or encrypted.
int FileNativeLocation(void *file, char *path, size_t pathsize, uint64_t *offset);

// Sha1 (1.14d Sha1_Initialize/Append/Finalize). A context is kSha1ContextSize bytes, 8-aligned.
enum { kSha1ContextSize = 0x60 };
void Sha1Initialize(void *context);
void Sha1Append(void *context, const void *data, uint32_t bytes);
void Sha1Finalize(void *context, unsigned char *digest);

// Crypt::RSA over SBig (1.14d CryptRSA_Prepare/Process): key[0] modulus, key[1] exponent, both SBigNew'd.
void RsaNew(void *key[2]);
void RsaDelete(void *key[2]);
void RsaPrepare(void *key[2], const void *modulus, uint32_t modulussize, const void *exponent, uint32_t exponentsize);
void RsaProcess(void *key[2], unsigned char *data, uint32_t bytes);
// <0, 0 or >0 as the little-endian number in data compares with the modulus.
int RsaCompareModulus(void *key[2], const unsigned char *data, uint32_t bytes);

// Calls the DiabInst installer makes (tools/DiabInst/compat/Storm.cpp).
void MemInitialize();
void MemCopy(void *dst, const void *src, uint32_t bytes);
int FileDestroy();
int FileGetArchiveInfo(void *archive, int *priority, uint32_t *flags);
int FileGetArchiveName(void *archive, char *buffer, uint32_t size);
// The callback is __stdcall (file name, error code, retry count); 0 for none.
typedef int (STORM114_CALLBACK *FileErrorCallback)(const char *filename, uint32_t error, uint32_t retries);
int FileSetIoErrorMode(uint32_t mode, FileErrorCallback callback);
char *StrChrR(const char *text, char ch);
int StrCmpI(const char *text1, const char *text2, uint32_t maxchars);
uint32_t StrLen(const char *text);
int BmpDecodeImage(uint32_t format, const void *data, uint32_t bytes, void *palette, unsigned char *pixels,
                   uint32_t pixelbytes, int *width, int *height, int *bitdepth);
// SMsg handlers are __stdcall and get the dispatch record (window, message, wparam, lparam, ...).
typedef void (STORM114_CALLBACK *MsgHandler)(void *info);
int MsgDispatchMessage(void *window, uint32_t message, uintptr_t wparam, intptr_t lparam, int *useresult,
                       intptr_t *result);
int MsgPushRegisterState(void *window);
void MsgRegisterMessage(void *window, uint32_t message, MsgHandler handler);
void MsgUnregisterMessage(void *window, uint32_t message, MsgHandler handler);
int EvtDestroy();

} // namespace storm114
