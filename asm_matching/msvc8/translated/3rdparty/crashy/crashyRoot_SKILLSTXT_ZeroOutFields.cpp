// ModuleInfo (00402bc0): a thiscall-shaped constructor of the 0x228-byte
// D2FogDebugModuleEntryStrc. An ordinary object's COMDAT that the link kept
// among crashy's /LTCG code (evidence/flags.md "/GL for crashy"), so built without /GL.

#include "3rdparty/crashy/crashyRoot.h"
#include "Source/Fog/Fog.h"
#include "Source/D2Headers/d2_platform.h"
#include "Source/Fog/Debug.h"
#include "Source/D2Common/D2Common.h"

// ModuleInfo's constructor, built as a free function in a namespace named after the class.
namespace Fog { namespace _3rdparty { namespace crashy { namespace ModuleInfo {
D2SkillsTxt * __fastcall ModuleInfo(D2SkillsTxt * pSkillsTxt) {
    *(uint32_t*)pSkillsTxt = 0;
    *(uint32_t*)pSkillsTxt->aFlagBytes = 0;
    pSkillsTxt->EMaxLev[3] = 0;
    pSkillsTxt->EMaxLev[4] = 0;
    *(uint16_t*)&pSkillsTxt->EDmgSymPerCalc = 0;
    *(uint16_t*)((intptr_t)&pSkillsTxt->EDmgSymPerCalc + 2) = 0;
    pSkillsTxt->ELen = 0;
    pSkillsTxt->ELevLen[0] = 0;
    pSkillsTxt->ELevLen[1] = 0;
    pSkillsTxt->ELevLen[2] = 0;
    pSkillsTxt->ELenSymPerCalc = 0;
    pSkillsTxt->aFlagBytes[4] = 0;
    *(uint8_t*)&pSkillsTxt->tgtoverlay = 0;
    return pSkillsTxt;
}
}}}} // namespace Fog::_3rdparty::crashy::ModuleInfo
