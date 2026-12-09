// Ours, not original: the 2024 Storm/OsClient/bc API the MoPaq tools were written against, mapped
// onto Redivivus's 1.14d Storm.
//
// The trampolines behind MoPaqGetCdeclProcAddress (cdecl_procs.h). Each has exactly the signature of
// the pointer sign.cpp stores it in, calls the advapi32 entry point it was looked up for, and returns
// that entry point's BOOL as the pointer's bool (nonzero is true, as a bool read of the 2024 x64 call
// sees it).
#include <windows.h>
#include <wincrypt.h>
#include <string.h>
#include "cdecl_procs.h"

#if defined(__i386__)
namespace {

typedef BOOL(WINAPI *AcquireContextW)(HCRYPTPROV *, LPCWSTR, LPCWSTR, DWORD, DWORD);
typedef BOOL(WINAPI *CreateHash)(HCRYPTPROV, ALG_ID, HCRYPTKEY, DWORD, HCRYPTHASH *);
typedef BOOL(WINAPI *DestroyHash)(HCRYPTHASH);
typedef BOOL(WINAPI *DestroyKey)(HCRYPTKEY);
typedef BOOL(WINAPI *HashData)(HCRYPTHASH, const BYTE *, DWORD, DWORD);
typedef BOOL(WINAPI *ImportKey)(HCRYPTPROV, const BYTE *, DWORD, HCRYPTKEY, DWORD, HCRYPTKEY *);
typedef BOOL(WINAPI *ReleaseContext)(HCRYPTPROV, DWORD);
typedef BOOL(WINAPI *SignHashW)(HCRYPTHASH, DWORD, LPCWSTR, DWORD, BYTE *, DWORD *);

AcquireContextW gAcquireContextW;
CreateHash gCreateHash;
DestroyHash gDestroyHash;
DestroyKey gDestroyKey;
HashData gHashData;
ImportKey gImportKey;
ReleaseContext gReleaseContext;
SignHashW gSignHashW;

bool __cdecl TAcquireContextW(HCRYPTPROV *prov, LPCWSTR container, LPCWSTR provider, unsigned type, unsigned flags) {
    return gAcquireContextW(prov, container, provider, type, flags) != 0;
}
bool __cdecl TCreateHash(HCRYPTPROV prov, unsigned algid, HCRYPTKEY key, unsigned flags, HCRYPTHASH *hash) {
    return gCreateHash(prov, algid, key, flags, hash) != 0;
}
bool __cdecl TDestroyHash(HCRYPTHASH hash) {
    return gDestroyHash(hash) != 0;
}
bool __cdecl TDestroyKey(HCRYPTKEY key) {
    return gDestroyKey(key) != 0;
}
bool __cdecl THashData(HCRYPTHASH hash, unsigned char *data, unsigned len, unsigned flags) {
    return gHashData(hash, data, len, flags) != 0;
}
bool __cdecl TImportKey(HCRYPTPROV prov, unsigned char *data, unsigned len, HCRYPTKEY pubkey, unsigned flags,
                        HCRYPTKEY *key) {
    return gImportKey(prov, data, len, pubkey, flags, key) != 0;
}
bool __cdecl TReleaseContext(HCRYPTPROV prov, unsigned flags) {
    return gReleaseContext(prov, flags) != 0;
}
bool __cdecl TSignHashW(HCRYPTHASH hash, unsigned keyspec, LPCWSTR description, unsigned flags, unsigned char *sig,
                        unsigned *siglen) {
    return gSignHashW(hash, keyspec, description, flags, sig, (DWORD *)siglen) != 0;
}

template <typename T> FARPROC Bind(FARPROC real, T &slot, FARPROC trampoline) {
    if (!real)
        return NULL;
    slot = (T)(void *)real;
    return trampoline;
}

} // namespace
#endif

FARPROC __cdecl MoPaqGetCdeclProcAddress(HMODULE module, LPCSTR name) {
    FARPROC real = GetProcAddress(module, name);
#if defined(__i386__)
    if (!name || !((ULONG_PTR)name >> 16))
        return real;
    if (!strcmp(name, "CryptAcquireContextW"))
        return Bind(real, gAcquireContextW, (FARPROC)(void *)TAcquireContextW);
    if (!strcmp(name, "CryptCreateHash"))
        return Bind(real, gCreateHash, (FARPROC)(void *)TCreateHash);
    if (!strcmp(name, "CryptDestroyHash"))
        return Bind(real, gDestroyHash, (FARPROC)(void *)TDestroyHash);
    if (!strcmp(name, "CryptDestroyKey"))
        return Bind(real, gDestroyKey, (FARPROC)(void *)TDestroyKey);
    if (!strcmp(name, "CryptHashData"))
        return Bind(real, gHashData, (FARPROC)(void *)THashData);
    if (!strcmp(name, "CryptImportKey"))
        return Bind(real, gImportKey, (FARPROC)(void *)TImportKey);
    if (!strcmp(name, "CryptReleaseContext"))
        return Bind(real, gReleaseContext, (FARPROC)(void *)TReleaseContext);
    if (!strcmp(name, "CryptSignHashW"))
        return Bind(real, gSignHashW, (FARPROC)(void *)TSignHashW);
#endif
    return real;
}
