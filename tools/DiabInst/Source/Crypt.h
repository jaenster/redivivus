// DiabInst Crypt.h (name ours): the data cipher the installer uses for files it adds to an MPQ
// archive encrypted (CFileUndo, FILEUNDO_DATA and FILEUNDO_ENCRYPT): IDEA in three key slots,
// keyed and whitened with a SHA variant (signed words, so the rotates shift arithmetically, and no
// rotate in the message schedule).
#pragma once
#include "DiabInst.h"

#define CRYPT_SLOTS 3

struct SHACONTEXT {                                 // 0x5c bytes
    int state[5];
    int count[2];                                   // bits processed, low and high
    BYTE buffer[0x40];
};

extern WORD g_IdeaKeys[CRYPT_SLOTS][52];             // 0x1456d80
extern SHACONTEXT g_ShaContexts[CRYPT_SLOTS];        // 0x1456eb8

void CryptClear();
void CryptInit(BOOL encrypt, LPCSTR password);
DWORD EncodedSize(DWORD size);
void EncodeData(LPBYTE data, DWORD size, DWORD buffersize, LPCSTR password);
void RandomString(LPSTR buffer, DWORD buffersize);
DWORD IdeaMul(DWORD a, DWORD b);
DWORD IdeaInverse(DWORD x);
void IdeaExpandKey(const WORD *userkey, WORD *key);
void IdeaInvertKey(const WORD *key, WORD *inverse);
void IdeaCipher(const WORD *in, WORD *out, const WORD *key);
void IdeaClearKeys();
void IdeaCrypt(int slot, const WORD *in, WORD *out);
void IdeaSetKey(int slot, BOOL encrypt, const BYTE *userkey);
void ShaClearContexts();
void ShaGetDigest(int slot, DWORD *digest);
void ShaUpdate(int slot, const BYTE *block, DWORD *digest);
void ShaProcess(SHACONTEXT *context, const BYTE *data, int bytes);
void ShaTransform(SHACONTEXT *context);
void ShaInit(int slot);
void ShaInitContext(SHACONTEXT *context);
