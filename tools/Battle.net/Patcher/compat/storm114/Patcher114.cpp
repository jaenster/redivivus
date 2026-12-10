// Ours, not original: the 1.14d Storm calls the patcher needs beyond tools/MoPaq2024/compat/storm114,
// forwarded with casts only. The 2003 semantics are built on top of these in compat/Storm.cpp.
// Storm's static initialisers run from tools/MoPaq2024/compat/storm114/Storm114.cpp, which the patcher
// links as well.
#include "Source/Storm/Storm.h"
#include "Source/Storm/Source/SErr.h"
#include "Source/Storm/Source/SMem.h"
#include "Source/Storm/Source/SReg.h"
#include "Source/Storm/Source/SSTR.h"
#include "Patcher114.h"

namespace SMem = Storm::Source::SMem;
namespace SErr = Storm::Source::SErr;
namespace SSTR = Storm::Source::SSTR;
namespace SReg = Storm::Source::SReg;

namespace storm114patcher {

int MemDestroy() {
    return SMem::SMemDestroy();
}

int ErrDisplayError(uint32_t code, const char *file, int line, const char *text, int recoverable, uint32_t exitcode) {
    return SErr::SErrDisplayError(code, const_cast<char *>(file), line, const_cast<char *>(text), recoverable,
                                  exitcode);
}

char *StrChr(const char *text, char ch) {
    return SSTR::SStrChr(const_cast<char *>(text), ch);
}

int StrCmp(const char *text1, const char *text2, uint32_t maxchars) {
    return SSTR::SStrCmp(const_cast<char *>(text1), const_cast<char *>(text2), maxchars);
}

uint32_t StrHashHT(const char *text) {
    return (uint32_t)SSTR::SStrHashHT((uint8_t *)const_cast<char *>(text));
}

void StrInitialize() {
    SSTR::SStrInitialize();
}

int RegGetBaseKey(uint32_t flags, char *buffer, uint32_t buffersize) {
    return SReg::SRegGetBaseKey((uint8_t)flags, buffer, (int32_t)buffersize);
}

int RegLoadData(const char *keyname, const char *valuename, uint32_t flags, void *buffer, uint32_t buffersize,
                uint32_t *bytes) {
    return SReg::SRegLoadData(const_cast<char *>(keyname), const_cast<char *>(valuename), (int32_t)flags,
                              (LPBYTE)buffer, buffersize, (LPDWORD)bytes);
}

int RegLoadString(const char *keyname, const char *valuename, uint32_t flags, char *buffer, uint32_t bufferchars) {
    return SReg::SRegLoadString(const_cast<char *>(keyname), const_cast<char *>(valuename), (int32_t)flags, buffer,
                                bufferchars);
}

int RegLoadValue(const char *keyname, const char *valuename, uint32_t flags, uint32_t *value) {
    return SReg::SRegLoadValue(const_cast<char *>(keyname), const_cast<char *>(valuename), (uint8_t)flags,
                               (int32_t *)value);
}

int RegSaveData(const char *keyname, const char *valuename, uint32_t flags, const void *data, uint32_t bytes) {
    return SReg::SRegSaveData(const_cast<char *>(keyname), valuename, flags, (BYTE *)const_cast<void *>(data), bytes);
}

int RegSaveString(const char *keyname, const char *valuename, uint32_t flags, const char *string) {
    return SReg::SRegSaveString(const_cast<char *>(keyname), valuename, (int32_t)flags, const_cast<char *>(string));
}

int RegSaveValue(const char *keyname, const char *valuename, uint32_t flags, uint32_t value) {
    return SReg::SRegSaveValue(const_cast<char *>(keyname), valuename, (int32_t)flags, (int32_t)value);
}

} // namespace storm114patcher
