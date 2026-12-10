// Ours, not original: the 1.14d Storm calls the patcher needs that tools/MoPaq2024/compat/storm114 does
// not expose, under neutral names and neutral types.
//
// Like tools/MoPaq2024/compat/storm114, Patcher114.cpp is the only patcher unit that includes Source/Storm
// headers, and it is built with the game's flags. Everything else in compat sees this header and
// tools/MoPaq2024/compat/storm114/Storm114.h only.
#pragma once
#include <stdint.h>

namespace storm114patcher {

// SMem, SErr
int MemDestroy();
int ErrDisplayError(uint32_t code, const char *file, int line, const char *text, int recoverable, uint32_t exitcode);

// SStr
char *StrChr(const char *text, char ch);
int StrCmp(const char *text1, const char *text2, uint32_t maxchars);
uint32_t StrHashHT(const char *text);
void StrInitialize();

// SReg. flags: 1 user hive only, 2 the Battle.net base key, 4 machine hive only (on save: the machine
// hive), 8 flush on save, 0x10 the key name is absolute, 0x80 SRegSaveData's alternative value type.
int RegGetBaseKey(uint32_t flags, char *buffer, uint32_t buffersize);
int RegLoadData(const char *keyname, const char *valuename, uint32_t flags, void *buffer, uint32_t buffersize,
                uint32_t *bytes);
int RegLoadString(const char *keyname, const char *valuename, uint32_t flags, char *buffer, uint32_t bufferchars);
int RegLoadValue(const char *keyname, const char *valuename, uint32_t flags, uint32_t *value);
int RegSaveData(const char *keyname, const char *valuename, uint32_t flags, const void *data, uint32_t bytes);
int RegSaveString(const char *keyname, const char *valuename, uint32_t flags, const char *string);
int RegSaveValue(const char *keyname, const char *valuename, uint32_t flags, uint32_t value);

} // namespace storm114patcher
