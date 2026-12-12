/**
 * Data defined in D2Lang/StrTable/strtable.cpp that other translation units name.
 * Binary: Game.exe
 */

#pragma once
#if defined(D2_MODULE_LIBRARIES) && defined(D2_MODULE_STRICT) && !defined(D2_GATE_FROM_ROOT) && !defined(D2_SEES_D2Lang)
#error "D2Lang header included by a module that may not use D2Lang (original DLL import graph; see module-gates.tsv)"
#endif
#if defined(D2_MODULE_LIBRARIES) && defined(D2_MODULE_STRICT) && !defined(D2_GATE_FROM_ROOT) && !defined(D2_MODULE_D2Lang) && !defined(D2_LOADS_D2Lang)
#error "internal D2Lang header included from another module; include D2Lang's public header (see module-gates.tsv)"
#endif

#include "Source/D2Headers/d2_platform.h"

extern char gaLangAbbreviation_ChineseTraditional[4];
extern char gaLangAbbreviation_Japanese[4];
extern char gszLangCodeSIN[4];
extern char gszLangCodeHAN[4];
extern char gaLangAbbreviation_Korean[4];
extern char gaLangAbbreviation_Cyrillic[4];
extern char gszLangCodeITA[4];
extern char gszLangCodeBRA[4];
extern char gszLangCodePOR[4];
extern char gszLangCodeFRA[4];
extern char gszLangCodeDEU[4];
extern char gaLangNameFormat_Nominative[4];
