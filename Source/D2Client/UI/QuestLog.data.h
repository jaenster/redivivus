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

extern D2QuestLogTextsStrc gaQuestDescData_SevenTombs;
extern D2QuestLogTextsStrc gaQuestDescData_LamEsensTome;
extern D2QuestLogTextsStrc gaQuestDescData_KhalimsWill;
extern D2QuestLogTextsStrc gaQuestDescData_BladeOfTheOldReligion;
extern D2QuestLogTextsStrc gaQuestDescData_GoldenBird;
extern D2QuestLogTextsStrc gaQuestDescData_BlackenedTemple;
extern D2QuestLogTextsStrc gaQuestDescData_TheGuardian;
extern D2QuestLogTextsStrc gaQuestDescData_FallenAngel;
extern D2QuestLogTextsStrc gaQuestDescData_TerrorsEnd;
extern D2QuestLogTextsStrc gaQuestDescData_HellsForge;
extern D2QuestLogTextsStrc gaQuestDescData_SiegeOnHarrogath;
extern D2QuestLogTextsStrc gaQuestDescData_RescueMountArreat;
extern D2QuestLogTextsStrc gaQuestDescData_PrisonOfIce;
extern D2QuestLogTextsStrc gaQuestDescData_BetrayalOfHarrogath;
extern D2QuestLogTextsStrc gaQuestDescData_RiteOfPassage;
extern D2QuestLogTextsStrc gaQuestDescData_EveOfDestruction;
extern D2QuestLogStrc sgQuestLog;
