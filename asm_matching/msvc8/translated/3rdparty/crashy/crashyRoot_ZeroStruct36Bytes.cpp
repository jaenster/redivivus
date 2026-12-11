// StackFrame (00402b60): a thiscall-shaped constructor of the 0x24-byte
// D2CrashFrameStrc. An ordinary object's COMDAT that the link kept
// among crashy's /LTCG code (evidence/flags.md "/GL for crashy"), so built without /GL.

#include "3rdparty/crashy/crashyRoot.h"
#include "Source/Fog/Fog.h"
#include "Source/D2Headers/d2_platform.h"
#include "Source/Fog/Debug.h"
#include "Source/D2Common/D2Common.h"

// StackFrame's constructor, built as a free function in a namespace named after the class.
namespace Fog { namespace _3rdparty { namespace crashy { namespace StackFrame {
uint32_t * __fastcall StackFrame(uint32_t * pStruct) {
    *pStruct = 0;
    pStruct[1] = 0;
    pStruct[2] = 0;
    pStruct[3] = 0;
    *(uint8_t*)(pStruct + 4) = 0;
    memset(pStruct + 5, 0, 4 * sizeof(pStruct[0]));
    return pStruct;
}
}}}} // namespace Fog::_3rdparty::crashy::StackFrame
