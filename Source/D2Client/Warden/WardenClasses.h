// The Warden client's interface classes. A Warden module is handed a pointer to the game's
// WardenClient and calls back into it through the NWardenClient::Library interface, slot by slot
// in the order below. Both are polymorphic in the original (RTTI .?AULibrary@NWardenClient@@,
// vftable 006d8e38, every slot _purecall; .?AUWardenClient@@, vftable 006d8e68), so they are
// classes here and the compiler writes the vftables and stores the vfptr.

#pragma once

#include <cstdint>

#ifndef D2_DEFINED_Library
#define D2_DEFINED_Library
namespace NWardenClient {
// The abstract interface a Warden module calls.
struct Library {
    virtual void SendPacket(void * pData, uint32_t nLen) = 0;
    virtual bool CheckModule(uint8_t * pModuleHash, void * pRc4Key) = 0;
    virtual void LoadModule(uint8_t * pModuleHash, void * pData, uint32_t nSize) = 0;
    virtual void * AllocMemory(uint32_t nSize) = 0;
    virtual void FreeMemory(void * pMem) = 0;
    virtual void SetRC4Data(void * pData, uint32_t nSize) = 0;
    virtual bool GetRC4Data(void * pDest, uint32_t * pnSize) = 0;
};
} // namespace NWardenClient
#endif // D2_DEFINED_Library

#ifndef D2_DEFINED_WardenClient
#define D2_DEFINED_WardenClient
// WardenClient: the game's side of the interface (WARDEN\WardenClient.cpp).
struct WardenClient : NWardenClient::Library {
    virtual void SendPacket(void * pData, uint32_t nLen);
    virtual bool CheckModule(uint8_t * pModuleHash, void * pRc4Key);
    virtual void LoadModule(uint8_t * pModuleHash, void * pData, uint32_t nSize);
    virtual void * AllocMemory(uint32_t nSize);
    virtual void FreeMemory(void * pMem);
    virtual void SetRC4Data(void * pData, uint32_t nSize);
    virtual bool GetRC4Data(void * pDest, uint32_t * pnSize);
};
#endif // D2_DEFINED_WardenClient
