// win_api.h (test only): what the test drivers call of the Windows units in win_units.cpp, with
// plain fixed-width types so a driver can include it next to the Mac headers. The signatures are
// those of DiabInst Source/Crypt.h, Source/UserDlg.h and Mopaq2000/mpqapi.h (with their Win32
// typedefs spelled out: DWORD/UINT uint32_t, WORD uint16_t, BYTE uint8_t, BOOL int).
#pragma once
#include <stdint.h>

struct HWND__;

namespace win {
// Crypt.cpp
uint32_t EncodedSize(uint32_t size);
void EncodeData(uint8_t *data, uint32_t size, uint32_t buffersize, const char *password);
void RandomString(char *buffer, uint32_t buffersize);
uint32_t IdeaMul(uint32_t a, uint32_t b);
uint32_t IdeaInverse(uint32_t x);
void IdeaExpandKey(const uint16_t *userkey, uint16_t *key);
void IdeaInvertKey(const uint16_t *key, uint16_t *inverse);
void IdeaCipher(const uint16_t *in, uint16_t *out, const uint16_t *key);

// UserDlg.cpp
int CheckName(const char *name, HWND__ *parent);
int CheckCDKey(const char *key, HWND__ *parent);
int HexValue(char c);
int DecodeCDKey(const char *key, uint32_t unused, uint32_t *product, uint32_t *value);
int t_KeyCharValue(int c);
int t_IsKeyAlphabet(const char *key);
void t_DecodeKey(char *key, uint32_t *check);
char t_HexChar(int value);
extern uint32_t g_lastTitleId;
extern uint32_t g_lastTextId;
extern int g_msgBoxCount;
extern uint32_t g_lastError;

// Crypt.cpp's SHA pieces through a flat state (its SHACONTEXT is int state[5], int count[2],
// BYTE buffer[64]).
void t_ShaTransform(uint32_t state[5], const uint8_t block[64]);
void t_ShaProcess(uint32_t state[5], int32_t count[2], const uint8_t *data, int bytes);

// Encrypt.cpp
void Decrypt(unsigned *data, unsigned bytes, unsigned key);
void Encrypt(unsigned *data, unsigned bytes, unsigned key);
unsigned Hash(const char *filename, int hashtype);
void InitializeHashSource();
unsigned Compress(unsigned char *dstdata, unsigned char *srcdata, unsigned bytes);
}
