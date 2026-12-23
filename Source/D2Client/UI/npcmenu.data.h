/**
 * Data defined in D2Client/UI/npcmenu.cpp that other translation units name.
 * Binary: Game.exe
 */

#pragma once
#if defined(D2_MODULE_LIBRARIES) && defined(D2_MODULE_STRICT) && !defined(D2_GATE_FROM_ROOT) && !defined(D2_SEES_D2Client)
#error "D2Client header included by a module that may not use D2Client (original DLL import graph; see module-gates.tsv)"
#endif
#if defined(D2_MODULE_LIBRARIES) && defined(D2_MODULE_STRICT) && !defined(D2_GATE_FROM_ROOT) && !defined(D2_MODULE_D2Client) && !defined(D2_LOADS_D2Client)
#error "internal D2Client header included from another module; include D2Client's public header (see module-gates.tsv)"
#endif

#include "Source/D2Headers/d2_platform.h"
#include "Source/D2Client/D2SCmdTransactionResultsStrc.h"
#include "Source/D2Game/D2Game.h"

// Forward declarations
struct D2BitBufferStrc;
struct D2DialogStrc;
struct D2MercForHire;
struct D2NPCSpeechStrc;
struct D2SpeechBankStrc;
struct DC6;
struct ListBoxWrapper;

extern D2SpeechBankStrc gaNpcSpeechKashya[12];
extern D2SpeechBankStrc gaNpcSpeechWarrivAct1[11];
extern D2SpeechBankStrc gaNpcSpeechGheed[9];
extern D2SpeechBankStrc gaNpcSpeechCainAct1[7];
extern D2SpeechBankStrc gaNpcSpeechCainAct2[7];
extern D2SpeechBankStrc gaNpcSpeechCainAct3[8];
extern D2SpeechBankStrc gaNpcSpeechCharsi[9];
extern D2SpeechBankStrc gaNpcSpeechAkara[13];
extern D2SpeechBankStrc gaNpcSpeechAtma[10];
extern D2SpeechBankStrc gaNpcSpeechDrognan[12];
extern D2SpeechBankStrc gaNpcSpeechGreiz[14];
extern D2SpeechBankStrc gaNpcSpeechElzix[12];
extern D2SpeechBankStrc gaNpcSpeechGeglash[11];
extern D2SpeechBankStrc gaNpcSpeechJerhyn[10];
extern D2SpeechBankStrc gaNpcSpeechLysander[12];
extern D2SpeechBankStrc gaNpcSpeechFara[11];
extern D2SpeechBankStrc gaNpcSpeechMeshifAct2[12];
extern D2SpeechBankStrc gaNpcSpeechWarrivAct2[7];
extern D2SpeechBankStrc gaNpcSpeechMeshifAct3[11];
extern D2SpeechBankStrc gaNpcSpeechHratli[12];
extern D2SpeechBankStrc gaNpcSpeechAsheara[9];
extern D2SpeechBankStrc gaNpcSpeechAlkor[11];
extern D2SpeechBankStrc gaNpcSpeechOrmus[12];
extern D2SpeechBankStrc gaNpcSpeechTyrael[3];
extern D2SpeechBankStrc gaNpcSpeechCainAct4[3];
extern D2SpeechBankStrc gaNpcSpeechNatalya[6];
extern D2SpeechBankStrc gaNpcSpeechCainAct5[12];
extern D2SpeechBankStrc gaNpcSpeechAnya[12];
extern D2SpeechBankStrc gaNpcSpeechLarzuk[12];
extern D2SpeechBankStrc gaNpcSpeechMalah[16];
extern D2SpeechBankStrc gaNpcSpeechNihlathak[12];
extern D2SpeechBankStrc gaNpcSpeechQualKehk[11];
extern D2NPCSpeechStrc D2NPCSpeech[46];
extern int D2NPCSpeechCount;
extern DC6 * gpNpcMenuShopInventoryDC6;

// The NPC-menu state, 0x007c0c68 .. 0x007c0dc7 (0x160 bytes), one packed object: its members sit
// at odd addresses (geNpcUiState 007c0c6b, gnNpcMenuRepairCostGold 007c0c77), the Mac build lays
// it out at the same offsets (0044f17d), Init clears it with one
// memset(0x007c0c68, 0, 0x160), and its 16-bit members are read with word loads and
// incremented in memory (add word ptr [007c0dae], 1), which VC8 emits for a struct member and
// not for a lone global.
D2_PACKED_BEGIN struct __attribute__((packed)) D2NpcMenuStateStrc {
    /* 0x000 */ uint8_t bInitialized;
    /* 0x001 */ uint8_t nActiveMode;
    /* 0x002 */ uint8_t bRandomDialogSeed;
    /* 0x003 */ eD2NpcUiState eNpcUiState;
    /* 0x007 */ uint32_t dwUnk0x07;
    /* 0x00B */ int nPlayerGold;
    /* 0x00F */ uint16_t nRepairCostGold;
    /* 0x011 */ uint16_t nTradeActionGold;
    /* 0x013 */ uint16_t nScrollCompleteMode;
    /* 0x015 */ D2NPCSpeechStrc * pCurrentSpeech;
    /* 0x019 */ uint32_t nCainIdentifyGUID;
    /* 0x01D */ D2MercForHire aMercForHire[10];
    /* 0x0BD */ int nCurrentInteractedNpcGUID;
    /* 0x0C1 */ BOOL bInteractingWithNpc;
    /* 0x0C5 */ int nCurrentInteractedNpcClassId;
    /* 0x0C9 */ uint32_t nTransactionType;
    /* 0x0CD */ uint32_t dwUnk0xCD;
    /* 0x0D1 */ BOOL bTransactionMode1;
    /* 0x0D5 */ short bTransactionMode2;
    /* 0x0D7 */ uint32_t nPreviousGold;
    /* 0x0DB */ D2BitBufferStrc * pBitBuffer;
    /* 0x0DF */ D2BitBufferStrc * pGameQuestRecord;
    /* 0x0E3 */ int nPendingUnk;
    /* 0x0E7 */ int nPendingItemCost;
    /* 0x0EB */ uint32_t nCurrentNpcClassId;
    /* 0x0EF */ uint32_t nCurrentNpcGUID;
    /* 0x0F3 */ uint32_t nLastTransactionGold;
    /* 0x0F7 */ D2DialogStrc * pTransactionConfirmDialog;
    /* 0x0FB */ D2DialogStrc * pTradeErrorDialog;
    /* 0x0FF */ D2DialogStrc * pTransactionWaitDialog;
    /* 0x103 */ D2DialogStrc * pInteractionDialog;
    /* 0x107 */ D2DialogStrc * pGossipDialog;
    /* 0x10B */ D2DialogStrc * pActionConfirmDialog;
    /* 0x10F */ D2DialogStrc * pMercListDialog;
    /* 0x113 */ D2DialogStrc * hDialogMainMenu;
    /* 0x117 */ uint32_t nTransactionCost;
    /* 0x11B */ ::ListBoxWrapper * pMercListBox;
    /* 0x11F */ D2SCmdTransactionResultsStrc tTradePacket;
    /* 0x12E */ uint32_t nActiveContainer;
    /* 0x132 */ short aHandledMessageIds[9];
    /* 0x144 */ uint16_t wUnk0x144;
    /* 0x146 */ uint16_t nScrollMessageHead;
    /* 0x148 */ uint32_t nShopMode;
    /* 0x14C */ uint32_t nNpcSoundIndex;
    /* 0x150 */ uint32_t nNpcClassId;
    /* 0x154 */ uint32_t nDialogX;
    /* 0x158 */ uint32_t nDialogY;
    /* 0x15C */ uint32_t nDialogWidth;
}; D2_PACKED_END
static_assert(sizeof(void*) != 4 || sizeof(D2NpcMenuStateStrc) == 0x160, "D2NpcMenuStateStrc is 0x160 bytes in the 32-bit build");

namespace D2Client::UI::npcmenu {
extern uint16_t nMercNameId;
extern D2NpcMenuStateStrc gNpcMenuState;
} // namespace D2Client::UI::npcmenu
