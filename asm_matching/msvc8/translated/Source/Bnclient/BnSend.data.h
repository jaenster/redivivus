/**
 * Data defined in Bnclient/BnSend.cpp and BNNews.cpp that other units name.
 * Binary: Game.exe
 */

#pragma once
#if defined(D2_MODULE_LIBRARIES) && defined(D2_MODULE_STRICT) && !defined(D2_GATE_FROM_ROOT) && !defined(D2_SEES_Bnclient)
#error "Bnclient header included by a module that may not use Bnclient (original DLL import graph; see module-gates.tsv)"
#endif
#if defined(D2_MODULE_LIBRARIES) && defined(D2_MODULE_STRICT) && !defined(D2_GATE_FROM_ROOT) && !defined(D2_MODULE_Bnclient) && !defined(D2_LOADS_Bnclient)
#error "internal Bnclient header included from another module; include Bnclient's public header (see module-gates.tsv)"
#endif

#include "Source/D2Headers/d2_platform.h"

extern uint32_t g_nBNetServerToken;
extern uint32_t g_nBNetClientToken;
extern void * g_pBNetGameListData;
extern void * gpBNetWriteUserData;
extern uint32_t g_dwNewsTimestamp;

namespace Bnclient { namespace BnSend {
extern char gszTypeNameNewsTableItem[24];
}} // namespace Bnclient::BnSend
extern uint32_t g_pfnNewsChannelCallback;
extern pfnNewsEntryCallback g_pfnMotdCallback;
extern pfnVoidNoArgCallback g_pfnNewsCallback;
extern D2BnNewsTableStrc g_nNewsMaxCacheSize;
extern uint32_t g_nFirstUnreadNewsIndex;
