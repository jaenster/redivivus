// The SRP half of the Battle.net logon: the SID_AUTH_* (0x50..0x58) requests,
// the SRP context and credentials they share, and the CD key token transform the
// CD key sender calls. Its own object in Game.exe (00521b40..00522baf), with its own
// copy of time() and its own .bss (00882530..0088273f) after the incoming handlers'.
// The incoming handlers reach its state only through VerifyServerProof, GetSIDFlag2
// and ClearSrpPassword.

#include "Source/Bnclient/net_sid.h"
#include "Source/Bnclient/BnDownload.h"
#include "Source/Bnclient/BnMessQueue.h"
#include "Source/Bnclient/BnSend.h"
#include "Source/Bnclient/BnclientRoot.h"
#include "Source/Bnclient/Bnet.h"
#include "Source/Bnclient/Debug.h"
#include "Source/Bnclient/SRP/SRP.h"
#include "Source/D2Lang/D2Lang.h"
#include "Source/Fog/Fog.h"
#include "Source/globals/globals.h"
#include "Source/Bnclient/Bnclient.globals.h"
#include "Source/D2Headers/d2_platform.h"
#include "Source/Bnclient/net_sid.data.h"
static_assert(sizeof(void*) != 4 || sizeof(D2SidAuthCheckPacketStrc) == 0x25c, "D2SidAuthCheckPacketStrc is 0x25c bytes on x86");
static_assert(sizeof(void*) != 4 || sizeof(D2SrpCredentialsStrc) == 0xbc, "D2SrpCredentialsStrc is 0xbc bytes on x86");
static_assert(sizeof(void*) != 4 || sizeof(D2SrpSaltVerifierStrc) == 0x40, "D2SrpSaltVerifierStrc is 0x40 bytes on x86");
static_assert(sizeof(void*) != 4 || sizeof(SID_C2S_AuthInfo) == 0x128, "SID_C2S_AuthInfo is 0x128 bytes on x86");

#define DEFAULT_SECURITY_COOKIE 0xBB40E64E

static uint32_t g_bSIDFlag2 = 0; D2_STATIC_GUARD(g_bSIDFlag2, "g_bSIDFlag2");
static char g_szStoredUsername[256] = {0}; D2_STATIC_GUARD(g_szStoredUsername, "g_szStoredUsername");
static D2SrpSaltVerifierStrc g_srpSaltVerifier = {0}; D2_STATIC_GUARD(g_srpSaltVerifier, "g_srpSaltVerifier");
static D2SrpCredentialsStrc g_srpCredentials = {0}; D2_STATIC_GUARD(g_srpCredentials, "g_srpCredentials");
D2Srp * g_pSrpContext = 0; D2_GLOBAL_GUARD(g_pSrpContext, "g_pSrpContext");
#if defined(_WIN32)
// kernel32!GetSystemDefaultUILanguage, looked up at run time (absent before Windows 2000).
typedef LANGID (WINAPI *pfnGetSystemDefaultUILanguage)(void);
#endif

namespace Bnclient { namespace _net_sid {

// Initializes the SRP context by calling SetParameters with the Battle.net N (safe prime) and g (generator) values, then seeds the RNG with GetTickCount() for ephemeral key generation. Must be called before any SRP logon/create/change flow.
void __stdcall InitSRP() {
    // Static local variables (originally global data)
    static int gabSrpGeneratorG = 0x2f; D2_STATIC_GUARD(gabSrpGeneratorG, "Bnclient::_net_sid::InitSRP::gabSrpGeneratorG");
    static uint32_t gnSrpGeneratorGLen = 0x1; D2_STATIC_GUARD(gnSrpGeneratorGLen, "Bnclient::_net_sid::InitSRP::gnSrpGeneratorGLen");
    static uint8_t gabSrpModulusN[32] = {
    0x87,
    0xc7,
    0x23,
    0x85,
    0x65,
    0xf6,
    0x16,
    0x12,
    0xd9,
    0x12,
    0x32,
    0xc7,
    0x78,
    0x6c,
    0x97,
    0x7e,
    0x55,
    0xb5,
    0x92,
    0xa0,
    0x8c,
    0xb6,
    0x86,
    0x21,
    0x3,
    0x18,
    0x99,
    0x61,
    0x8b,
    0x1a,
    0xff,
    0xf8
}; D2_STATIC_GUARD(gabSrpModulusN, "Bnclient::_net_sid::InitSRP::gabSrpModulusN");
    static uint32_t gnSrpModulusNLen = 0x20; D2_STATIC_GUARD(gnSrpModulusNLen, "Bnclient::_net_sid::InitSRP::gnSrpModulusNLen");

    vc8_thiscall(SRP::SetParameters)(&g_pSrpContext, gnSrpGeneratorGLen, (uint8_t*)&gabSrpGeneratorG, gnSrpModulusNLen, gabSrpModulusN);
    DWORD dwTickCount = GetTickCount();
    vc8_thiscall(SRP::SeedRandom)(&g_pSrpContext, dwTickCount);
}

// Frees the SRP context allocated by InitSRP, releasing the safe prime/generator parameters and any ephemeral key material.
// 1.14d mac: 00057c85
void __stdcall FreeSRP() {
    SRP::FreeParameters(&g_pSrpContext);
}

#if defined(_WIN32)
inline int GetSystemUILanguage() {
    uint16_t wLangId;
    HMODULE hModule = LoadLibraryA("kernel32.dll");
    if (hModule) {
      pfnGetSystemDefaultUILanguage pfnGetUILanguage;
      pfnGetUILanguage = (pfnGetSystemDefaultUILanguage)GetProcAddress(hModule, "GetSystemDefaultUILanguage");
      if (pfnGetUILanguage) {
        wLangId = (*pfnGetUILanguage)();
        FreeLibrary(hModule);
        return wLangId;
      }

      FreeLibrary(hModule);
    }

    LANGID wDefaultLangId = GetSystemDefaultLangID();
    return (uint32_t)wDefaultLangId;
}
#endif

// SID_AUTH_INFO (0x50) packet sender - Client authentication initialization request
// Sends client platform and version information to Battle.net to initiate authentication:
// - Protocol ID (4 bytes): 0x00000000
// - Platform ID (4 bytes): 'IX86' (Intel x86)
// - Product ID (4 bytes): 'D2DV' (D2 classic) or 'D2XP' (expansion), version 0x0e
// - Version code (4 bytes): Game version number (0x0000000e for 1.14d)
// - Language ID (4 bytes): 3-letter language code from ini (e.g., 'ENU')
// - Client IP (4 bytes): Local IP address from socket
// - Timezone offset (4 bytes): Minutes from UTC (GetSystemTime - GetLocalTime)
// - Locale ID (4 bytes): System default user locale
// - Language ID (4 bytes): System UI language from GetSystemDefaultUILanguage
// - Country abbreviation (3 bytes): From GetLocaleInfo(LOCALE_SABBREVCTRYNAME)
// - Country name (null-terminated string): From GetLocaleInfo(LOCALE_SENGCOUNTRY)
// Server responds with SID_AUTH_INFO containing version check challenge.
// 1.14d mac: 00057ca4
int __stdcall SendAuthInfo() {
    _SYSTEMTIME stLocalTime;
    _SYSTEMTIME stUtcTime;
    _FILETIME ftUtc;
    _FILETIME ftLocal;
    SID_C2S_AuthInfo sAuthInfoPacket;
    sockaddr_in nsockaddr;
    char szCountryAbbrev[64];
    memset(&sAuthInfoPacket, 0, sizeof(SID_C2S_AuthInfo));
    sAuthInfoPacket.dwProtocolId = 0;
#if !defined(_WIN32) && D2_OS_MAC
    memcpy(sAuthInfoPacket.szPlatform, "CAMX", sizeof(sAuthInfoPacket.szPlatform));
#else
    memcpy(sAuthInfoPacket.szPlatform, "68XI", sizeof(sAuthInfoPacket.szPlatform));
#endif
    sAuthInfoPacket.dwProductId = BnSend::D2CheckExpansionGame() ? 0x44325850 : 0x44324456;
    sAuthInfoPacket.dwVersion = 0xe;
    D2Lang::StrTable::strtable::TablesGetLangAbbreviation(sAuthInfoPacket.szLangAbbrev, 3);
    int nSockAddrLen;
    nSockAddrLen = 0x10;
    uint32_t bGotLocalIp;
    bGotLocalIp = BnSend::GetSocketAddress((sockaddr*)&nsockaddr, &nSockAddrLen);
    sAuthInfoPacket.dwLocalIp = bGotLocalIp ? (uint32_t)nsockaddr.sin_addr : 0;
    GetSystemTime(&stUtcTime);
    GetLocalTime(&stLocalTime);
    SystemTimeToFileTime(&stUtcTime, &ftUtc);
    SystemTimeToFileTime(&stLocalTime, &ftLocal);
    sAuthInfoPacket.nTzBias = (int)((*(int64_t*)&ftUtc - *(int64_t*)&ftLocal) / 600000000);
    sAuthInfoPacket.dwLocaleId = GetUserDefaultLCID();
#if defined(_WIN32)
    sAuthInfoPacket.dwLanguageId = GetSystemUILanguage();
#else
    sAuthInfoPacket.dwLanguageId = GetSystemDefaultLangID();
#endif
    GetLocaleInfoA(0x400, 7, szCountryAbbrev, 0x40);
    szCountryAbbrev[3] = '\0';
    sAuthInfoPacket.dwCountryAbbrev = *(uint32_t*)szCountryAbbrev;
    GetLocaleInfoA(0x400, 0x1002, sAuthInfoPacket.szCountryName, 0x100);
    BnSend::Send(0x50, (char*)&sAuthInfoPacket, Storm::Source::SSTR::SStrLen(sAuthInfoPacket.szCountryName) + 0x29);
    return 1;
}

// SID_AUTH_CHECK (0x51) packet sender - Version and CD key verification request
// Sends CheckRevision hash and CD key hashes to Battle.net for authentication:
// - Client token (4 bytes): Random token generated by client for challenge-response
// - EXE version (4 bytes): Version stamp from CheckRevision verification
// - EXE hash (4 bytes): Hash result from CheckRevision formula computation
// - Number of keys (4 bytes): Key count (1 for classic, 2 for expansion)
// - Spawn key flag (4 bytes): Always 0 (not spawn key)
// - For each CD key:
//   - Key length (4 bytes): Number of characters in key
//   - Product value (4 bytes): Product identifier from key decode
//   - Public value (4 bytes): Public value from key decode
//   - Unknown (4 bytes): Always 0
//   - Hashed data (20 bytes): SHA-1(client_token, server_token, key_product, key_public, key_private)
// - EXE info string (null-terminated): Concatenated "A=B C=D E=F" from CheckRevision
// - Key owner name (null-terminated): CD key owner name from registry
// Waits for MPQ download completion before computing CheckRevision. Server responds with
// SID_AUTH_CHECK containing version/key validation results.
int32_t __stdcall SendAuthCheck() {
    // Static local variables (originally global data)
    static uint32_t g_dwCdKeyClientToken; D2_STATIC_GUARD_BSS(g_dwCdKeyClientToken, "Bnclient::_net_sid::SendAuthCheck::g_dwCdKeyClientToken");

    D2SidAuthCheckPacketStrc tPacket;
    memset(&tPacket, 0, sizeof(tPacket));
    const __time32_t nTime = (__time32_t)time(nullptr);
    g_dwCdKeyClientToken += GetTickCount() + nTime;
    tPacket.dwClientToken = g_dwCdKeyClientToken;
    if (!BnDownload::HasPatchFilename()) {
      do {
        if (GetReadyFlag()) {
          return 0;
        }

        Sleep(10);
      } while (!BnDownload::HasPatchFilename());
    }

    char szExeInfo[256];
    if (!BnDownload::PerformCheckRevision(&tPacket.dwExeVersion, &tPacket.dwExeHash, (uint8_t*)szExeInfo)) {
      SetStateIfZero(1);
      return 0;
    }

    tPacket.dwSpawnKeyFlag = 0;
    DecodeAndLoadKeys();
    char* szOwner;
    if (BnSend::D2CheckExpansionGame()) {
      szOwner = &tPacket.szTail[Storm::Source::SSTR::SStrCopy(tPacket.szTail, szExeInfo, sizeof(tPacket.szTail)) + 1];
      tPacket.dwKeyCount = 2;
      BnSend::HashCDKeyByType(&tPacket.sClassicKeyHash, g_dwCdKeyClientToken, 0);
      BnSend::HashCDKeyByType(&tPacket.sExpansionKeyHash, g_dwCdKeyClientToken, 1);
      Storm::Source::SSTR::SStrCopy(szOwner, GetCdKeyOwner(), &tPacket.szTail[sizeof(tPacket.szTail)] - szOwner);
    } else {
      char* pExeInfo = (char*)&tPacket.sExpansionKeyHash;
      szOwner = &pExeInfo[Storm::Source::SSTR::SStrCopy(pExeInfo, szExeInfo, sizeof(tPacket.szTail)) + 1];
      tPacket.dwKeyCount = 1;
      BnSend::HashCDKeyByType(&tPacket.sClassicKeyHash, g_dwCdKeyClientToken, 0);
      Storm::Source::SSTR::SStrCopy(szOwner, GetCdKeyOwner(), &pExeInfo[sizeof(tPacket.szTail)] - szOwner);
    }

    FreeKeys();
    BnSend::Send(0x51, (char*)&tPacket, (szOwner - (char*)&tPacket) + Storm::Source::SSTR::SStrLen(szOwner) + 1);
    return 1;
}

// SID_AUTH_ACCOUNTLOGON (0x53) sender — uppercases username and password, calls GenerateAccountCredentials to derive x = H(s, H(I:P)) and compute client public key A = g^a mod N (stored in g_srpPublicKey), then sends [A(32), username] to Battle.net. Stores username in g_szStoredUsername for later verification.
// 1.14d mac: 000580a7
int __fastcall SendAuthAccountLogon(char * pUsername, char * pPassword) {
    SID_C2S_AuthAccountLogon packet;
    char passwordUpper[256];
    char usernameUpper[256];
    g_bSIDFlag2 = 0;
    Storm::Source::SSTR::SStrCopy(g_szStoredUsername, pUsername, sizeof(g_szStoredUsername));
    Storm::Source::SMem::SMemZero(&g_srpCredentials, sizeof(D2SrpCredentialsStrc));
    Storm::Source::SSTR::SStrCopy(usernameUpper, pUsername, sizeof(usernameUpper));
    Storm::Source::SSTR::SStrUpper(usernameUpper);
    Storm::Source::SSTR::SStrCopy(passwordUpper, pPassword, sizeof(passwordUpper));
    Storm::Source::SSTR::SStrUpper(passwordUpper);
    vc8_thiscall(SRP::GenerateAccountCredentials)(&g_pSrpContext, &g_srpCredentials, usernameUpper, passwordUpper);
    Storm::Source::SMem::SMemCopy(&packet, g_srpCredentials.aClientPublicKey_A, sizeof(g_srpCredentials.aClientPublicKey_A));
    uint32_t nUsernameLen = Storm::Source::SSTR::SStrCopy(packet.szUsername, pUsername, sizeof(packet.szUsername));
    nUsernameLen += 0x21;
    BnSend::Send(0x53, (char*)&packet, nUsernameLen);
    return 1;
}

// 1.14d mac: 0005820c
int32_t __stdcall SendAuthAccountLogon2() {
    SID_C2S_AuthAccountLogon packet;
    Storm::Source::SMem::SMemCopy(&packet, g_srpCredentials.aClientPublicKey_A, sizeof(g_srpCredentials.aClientPublicKey_A));
    uint32_t nUsernameLen = Storm::Source::SSTR::SStrCopy(packet.szUsername, g_szStoredUsername, sizeof(packet.szUsername));
    nUsernameLen += 0x21;
    BnSend::Send(0x53, (char*)&packet, nUsernameLen);
    return 1;
}

// SID_AUTH_ACCOUNTLOGONPROOF (0x54) sender — given server's SRP challenge (salt 's' and server public key 'B'), runs ClientKeyExchange to compute client proof M1 = H(H(N)^H(g), H(I), s, A, B, K), then sends the 20-byte M1 proof to Battle.net.
int32_t __fastcall SendAuthAccountLogonProof(void * pSalt, void * pServerPublicKeyB) {
    char M1ClientProof[20];
    BOOL bKeyExchangeOk = vc8_thiscall(SRP::ClientKeyExchange)(&g_pSrpContext, &g_srpCredentials, pSalt, pServerPublicKeyB);
    Storm::Source::SMem::SMemZero(g_srpCredentials.szPassword, sizeof(g_srpCredentials.szPassword));
    if (bKeyExchangeOk) {
      Storm::Source::SMem::SMemCopy(M1ClientProof, g_srpCredentials.aClientProof_M1, sizeof(M1ClientProof));
      BnSend::Send(0x54, M1ClientProof, 0x14);
      return 1;
    }

    return 0;
}

// SID_AUTH_ACCOUNTCREATE (0x52) sender — generates a new SRP verifier: uppercases I and P, calls ClientGenerateVerifier to compute a random 32-byte salt and v = g^H(s, H(I:P)) mod N (the verifier), then sends [s(32), v(32), username] to register the account.
// 1.14d mac: 000583ab
int __fastcall SendAuthAccountCreate(char * pUsername, char * pPassword) {
    SID_C2S_AuthAccountCreate packet;
    char passwordUpper[256];
    char usernameUpper[256];
    Storm::Source::SSTR::SStrCopy(usernameUpper, pUsername, sizeof(usernameUpper));
    Storm::Source::SSTR::SStrUpper(usernameUpper);
    Storm::Source::SSTR::SStrCopy(passwordUpper, pPassword, sizeof(passwordUpper));
    Storm::Source::SSTR::SStrUpper(passwordUpper);
    vc8_thiscall(SRP::ClientGenerateVerifier)(&g_pSrpContext, usernameUpper, (uint32_t*)passwordUpper, (uint32_t*)&packet, packet.aVerifier);
    uint32_t nUsernameLen = Storm::Source::SSTR::SStrCopy(packet.szUsername, pUsername, 0x7fffffff);
    nUsernameLen += 0x41;
    BnSend::Send(0x52, (char*)&packet, nUsernameLen);
    return 1;
}

// SID_AUTH_ACCOUNTCHANGE (0x55) sender — password change flow. Generates new verifier (v, s) for newPassword stored in g_srpSalt/g_srpVerifier, then computes SRP credentials for oldPassword to prove ownership. Sends [A(32), username] like the logon flow; the verifier data is sent separately in the proof packet.
// 1.14d mac: 0005849e
int __fastcall SendAuthAccountChange(char * pUsername, char * pOldPassword, char * pNewPassword) {
    SID_C2S_AuthAccountLogon packet;
    char oldPasswordUpper[256];
    char newPasswordUpperBuf[256];
    char usernameUpper[256];
    g_bSIDFlag2 = 0;
    Storm::Source::SMem::SMemZero(&g_srpCredentials, sizeof(D2SrpCredentialsStrc));
    Storm::Source::SSTR::SStrCopy(usernameUpper, pUsername, sizeof(usernameUpper));
    Storm::Source::SSTR::SStrUpper(usernameUpper);
    Storm::Source::SSTR::SStrCopy(oldPasswordUpper, pOldPassword, sizeof(oldPasswordUpper));
    Storm::Source::SSTR::SStrUpper(oldPasswordUpper);
    Storm::Source::SSTR::SStrCopy(newPasswordUpperBuf, pNewPassword, sizeof(newPasswordUpperBuf));
    Storm::Source::SSTR::SStrUpper(newPasswordUpperBuf);
    vc8_thiscall(SRP::ClientGenerateVerifier)(&g_pSrpContext, usernameUpper, (uint32_t*)newPasswordUpperBuf, (uint32_t*)&g_srpSaltVerifier, g_srpSaltVerifier.aVerifier);
    vc8_thiscall(SRP::GenerateAccountCredentials)(&g_pSrpContext, &g_srpCredentials, usernameUpper, oldPasswordUpper);
    Storm::Source::SMem::SMemCopy(&packet, g_srpCredentials.aClientPublicKey_A, sizeof(g_srpCredentials.aClientPublicKey_A));
    uint32_t nUsernameLen = Storm::Source::SSTR::SStrCopy(packet.szUsername, pUsername, sizeof(packet.szUsername));
    nUsernameLen += 0x21;
    BnSend::Send(0x55, (char*)&packet, nUsernameLen);
    return 0;
}

int32_t __fastcall SendAuthAccountChangeProof(void * pSalt, void * pServerPublicKeyB) {
    BOOL bKeyExchangeOk = vc8_thiscall(SRP::ClientKeyExchange)(&g_pSrpContext, &g_srpCredentials, pSalt, pServerPublicKeyB);
    Storm::Source::SMem::SMemZero(g_srpCredentials.szPassword, sizeof(g_srpCredentials.szPassword));
    if (bKeyExchangeOk) {
      SID_C2S_AuthAccountChangeProof packet;
      Storm::Source::SMem::SMemCopy(&packet, g_srpCredentials.aClientProof_M1, sizeof(g_srpCredentials.aClientProof_M1));
      Storm::Source::SMem::SMemCopy(&packet.sNewSaltVerifier, &g_srpSaltVerifier, sizeof(D2SrpSaltVerifierStrc));
      Storm::Source::SMem::SMemZero(&g_srpSaltVerifier, sizeof(D2SrpSaltVerifierStrc));
      BnSend::Send(0x56, (char*)&packet, 0x54);
      return 1;
    }

    return 0;
}

// 1.14d mac: 00058832
BOOL __fastcall SendAuthAccountUpgrade(int32_t bIncrementFlag) {
    if (bIncrementFlag) {
      g_bSIDFlag2++;
      if (g_bSIDFlag2 > 1) {
        return 0;
      }
    }

    vc8_thiscall(SRP::ClientGenerateVerifier)(&g_pSrpContext, g_srpCredentials.szUsername, (uint32_t*)g_srpCredentials.szPassword, (uint32_t*)&g_srpSaltVerifier, g_srpSaltVerifier.aVerifier);
    BnSend::Send(0x57, nullptr, 0);
    return 1;
}

// 1.14d mac: 000588b4
int __fastcall SendAuthAccountUpgradeProof(uint32_t nServerToken) {
    SID_C2S_AuthAccountUpgradeProof sPacket;
    D2SidPasswordProofInputStrc sProofInput;
    char szPasswordLower[256];
    sProofInput.dwClientToken = GetTickCount();
    sProofInput.dwServerToken = nServerToken;
    uint32_t nLen = Storm::Source::SSTR::SStrCopy(szPasswordLower, g_srpCredentials.szPassword, sizeof(szPasswordLower));
    CharLowerBuffA(szPasswordLower, nLen);
    XSHA1((D2XSHA1Strc*)sProofInput.abPasswordHash, szPasswordLower, Storm::Source::SSTR::SStrLen(szPasswordLower));
    sPacket.dwClientToken = sProofInput.dwClientToken;
    XSHA1(&sPacket.shaPasswordProof, (char*)&sProofInput, 0x1c);
    Storm::Source::SMem::SMemCopy(&sPacket.sSaltVerifier, &g_srpSaltVerifier, sizeof(D2SrpSaltVerifierStrc));
    Storm::Source::SMem::SMemZero(&g_srpSaltVerifier, sizeof(D2SrpSaltVerifierStrc));
    BnSend::Send(0x58, (char*)&sPacket, 0x58);
    return 0;
}

// Verifies the server's 20-byte SRP proof M2 = H(A, M1, K) against the locally computed expected value stored in g_srpCredentials. Called after receiving status 0 in the 0x54 logon proof response.
// 1.14d mac: 00058ab2
int32_t __fastcall VerifyServerProof(void * pM2ServerProof) {
    BOOL bVerified = vc8_thiscall(SRP::ClientVerifyServerProof)(&g_pSrpContext, &g_srpCredentials, (uint8_t*)pM2ServerProof);
    return bVerified;
}

BOOL __stdcall GetSIDFlag2() {
    return g_bSIDFlag2;
}

// 1.14d mac: 00058af3
void __stdcall ClearSrpPassword() {
    Storm::Source::SMem::SMemZero(g_srpCredentials.szPassword, sizeof(g_srpCredentials.szPassword));
}

// Nibble nNibbleIndex of a 128-bit big-endian word array; expanded inline in
// SubstitutionBoxShuffle, the out-of-line copies below call the same twins.
static inline uint32_t NET_SID_CLIENT_GetCDKeyNibbleInline(uint32_t * pCdKeyData, uint32_t nNibbleIndex) {
    int nShift = (nNibbleIndex & 7) * 4;
    uint32_t nWordIndex = 3 - (nNibbleIndex >> 3);
    return (pCdKeyData[nWordIndex] & (0xf << nShift)) >> nShift;
}

D2_INLINE void __fastcall SetCDKeyNibble(uint32_t * pCdKeyData, uint32_t nNibbleIndex, uint8_t nNibbleValue) {
    int nShift = (nNibbleIndex & 7) * 4;
    uint32_t nWordIndex = 3 - (nNibbleIndex >> 3);
    pCdKeyData[nWordIndex] = (pCdKeyData[nWordIndex] & ~(0xf << nShift)) | ((nNibbleValue & 0xf) << nShift);
}

uint32_t __fastcall ExtractCDKeyNibble(uint32_t * pCdKeyData, uint32_t nNibbleIndex) {
    return NET_SID_CLIENT_GetCDKeyNibbleInline(pCdKeyData, nNibbleIndex);
}

// Bit nBitIndex of a 128-bit big-endian word array (word 3 holds bits 0..31). The original expands
// both accessors inline in PermuteBitsLFSR and keeps the out-of-line copies below.
static inline uint32_t NET_SID_CLIENT_GetCDKeyBitInline(uint32_t * pBits, uint32_t nBitIndex) {
    uint32_t nShift = nBitIndex & 0x1f;
    return (pBits[3 - (nBitIndex >> 5)] & (1 << nShift)) >> nShift;
}

D2_INLINE void __fastcall SetCDKeyBit(uint32_t * pCdKeyData, uint32_t nBitIndex, uint8_t nBitValue) {
    uint32_t nShift = nBitIndex & 0x1f;
    uint32_t nWordIndex = 3 - (nBitIndex >> 5);
    pCdKeyData[nWordIndex] = (nBitValue & 1) << nShift | ~(1 << nShift) & pCdKeyData[nWordIndex];
}

int __fastcall GetCDKeyBit(uint32_t * pBits, int nBitIndex) {
    return NET_SID_CLIENT_GetCDKeyBitInline(pBits, nBitIndex);
}

uint32_t __fastcall BigNumMultiplyAccumulate(int32_t nWords, uint32_t multiplier, uint32_t * pSrc, uint32_t * pDst, uint32_t carryIn)
{
    uint32_t nRemaining = nWords;
    pSrc += nRemaining;
    pDst += nRemaining;
    while (nRemaining-- > 0) {
      uint64_t product = (uint64_t)*--pSrc * multiplier + carryIn;
      *--pDst = (uint32_t)product;
      carryIn = (uint32_t)(product >> 32);
    }

    return carryIn;
}

void __fastcall ExpandCdKeyToBase5(char * pCdKeyString, uint8_t * pOutBase5) {
    // Static local variables (originally global data)
    static uint8_t g_CdKeyCharToDigitTable[256] = {
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    '\x00',
    0xff,
    '\x01',
    0xff,
    '\x02',
    '\x03',
    '\x04',
    '\x05',
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    '\x06',
    '\x07',
    '\x08',
    '\x09',
    '\x0a',
    '\x0b',
    '\x0c',
    0xff,
    '\x0d',
    '\x0e',
    0xff,
    '\x0f',
    '\x10',
    0xff,
    '\x11',
    0xff,
    '\x12',
    0xff,
    '\x13',
    0xff,
    '\x14',
    '\x15',
    '\x16',
    '\x17',
    '\x18',
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    '\x06',
    '\x07',
    '\x08',
    '\x09',
    '\x0a',
    '\x0b',
    '\x0c',
    0xff,
    '\x0d',
    '\x0e',
    0xff,
    '\x0f',
    '\x10',
    0xff,
    '\x11',
    0xff,
    '\x12',
    0xff,
    '\x13',
    0xff,
    '\x14',
    '\x15',
    '\x16',
    '\x17',
    '\x18',
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff,
    0xff
}; D2_STATIC_GUARD(g_CdKeyCharToDigitTable, "Bnclient::_net_sid::ExpandCdKeyToBase5::g_CdKeyCharToDigitTable");

    uint32_t nextInIdx;
    uint8_t digitValue;
    uint32_t outIdx2 = 0x21;
    uint32_t inIdx = 0;
    do {
      uint32_t outIdx1;
      outIdx1 = (outIdx2 + 0x7b5) % 0x34;
      outIdx2 = (outIdx1 + 0x7b5) % 0x34;
      digitValue = g_CdKeyCharToDigitTable[(uint8_t)pCdKeyString[inIdx]];
      pOutBase5[outIdx1] = digitValue / 5;
      nextInIdx = inIdx + 1;
      pOutBase5[outIdx2] = digitValue % 5;
      inIdx = nextInIdx;
    } while (nextInIdx < 0x1a);
}

static void __fastcall PermuteBitsLFSR(uint32_t * pToken) {
    uint32_t aTokenCopy[4];
    aTokenCopy[0] = pToken[0];
    aTokenCopy[1] = pToken[1];
    aTokenCopy[2] = pToken[2];
    aTokenCopy[3] = pToken[3];
    uint32_t nSrcBit = 0;
    for (uint32_t nDstBit = 0; nDstBit < 120; nDstBit++) {
      SetCDKeyBit(pToken, nDstBit, (uint8_t)NET_SID_CLIENT_GetCDKeyBitInline(aTokenCopy, nSrcBit));
      nSrcBit += 11;
      if (nSrcBit >= 120) {
        nSrcBit -= 120;
        if ((int)nSrcBit < 0) {
          nSrcBit += 11;
        }
      }
    }
}

void __stdcall SubstitutionBoxShuffle(uint32_t * pToken) {
    // The box is 30 rows of 16 entries, one row per nibble position.
    for (int nNibble = 29; nNibble >= 0; nNibble--) {
      uint8_t nValue = (uint8_t)NET_SID_CLIENT_GetCDKeyNibbleInline(pToken, nNibble);
      for (int nOther = 29; nOther > nNibble; nOther--) {
        nValue = gaNetSidSubstitutionBox[nNibble * 16 + ((uint8_t)NET_SID_CLIENT_GetCDKeyNibbleInline(pToken, nOther) ^ gaNetSidSubstitutionBox[nNibble * 16 + nValue])];
      }

      for (int nOther = nNibble - 1; nOther >= 0; nOther--) {
        nValue = gaNetSidSubstitutionBox[nNibble * 16 + ((uint8_t)NET_SID_CLIENT_GetCDKeyNibbleInline(pToken, nOther) ^ gaNetSidSubstitutionBox[nNibble * 16 + nValue])];
      }

      SetCDKeyNibble(pToken, nNibble, gaNetSidSubstitutionBox[nNibble * 16 + nValue]);
    }
}

// 1.14d mac: 0005cc8d
void __fastcall TransformCdKeyToken(char * nCdKeyValue, uint32_t * pOutPublic, uint32_t * pOutProduct, uint16_t * pOutHash) {
    uint8_t abBase5Digits[52];
    if (nCdKeyValue && pOutHash) {
      ExpandCdKeyToBase5(nCdKeyValue, abBase5Digits);
      uint32_t aBigNum[4] = {0};
      for (int i = 0x34; i > 0; i--) {
        BigNumMultiplyAccumulate(4, 5, aBigNum, aBigNum, (uint32_t)abBase5Digits[i - 1]);
      }

      SubstitutionBoxShuffle(aBigNum);
      PermuteBitsLFSR(aBigNum);
      *pOutPublic = aBigNum[0] >> 10;
      *pOutProduct = (aBigNum[0] & 0x3ff) << 0x10 | aBigNum[1] >> 0x10;
      *pOutHash = (short int)aBigNum[1];
      *(uint32_t*)(pOutHash + 1) = aBigNum[2];
      *(uint32_t*)(pOutHash + 3) = aBigNum[3];
    }
}

}} // namespace Bnclient::_net_sid
