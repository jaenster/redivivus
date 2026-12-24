/**
 * Data defined in D2Client/UI/QuestLog.cpp that other translation units name.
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

// Forward declarations
struct D2QuestLogStrc;
struct DC6;

extern uint16_t gaQuestDescData_SevenTombs[32];
extern uint16_t gaQuestDescData_LamEsensTome[32];
extern uint16_t gaQuestDescData_KhalimsWill[32];
extern uint16_t gaQuestDescData_BladeOfTheOldReligion[32];
extern uint16_t gaQuestDescData_GoldenBird[32];
extern uint16_t gaQuestDescData_BlackenedTemple[32];
extern uint16_t gaQuestDescData_TheGuardian[32];
extern uint16_t gaQuestDescData_FallenAngel[32];
extern uint16_t gaQuestDescData_TerrorsEnd[32];
extern uint16_t gaQuestDescData_HellsForge[32];
extern uint16_t gaQuestDescData_SiegeOnHarrogath[32];
extern uint16_t gaQuestDescData_RescueMountArreat[32];
extern uint16_t gaQuestDescData_PrisonOfIce[32];
extern uint16_t gaQuestDescData_BetrayalOfHarrogath[32];
extern uint16_t gaQuestDescData_RiteOfPassage[32];
extern uint16_t gaQuestDescData_EveOfDestruction[32];
extern D2QuestLogStrc sgQuestLog;
