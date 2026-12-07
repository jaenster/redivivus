// The NPC speech-entry lookup: its own 1.14d object (004b1d70..004b1db3), between the dialog
// placement and the empty dialog draw handler. It writes nothing, so a caller that sees this body drops
// a call whose result it discards; NPCMENU_ShowAkaraRespecConfirm_Unused and
// NPCMENU_AkaraRespecOptionCallback discard the result and the original still calls it, which only a
// caller compiled without this body does. It reads npcmenu's speech table and its count
// (0072554c, inside npcmenu's data). The name is from the content; no __FILE__ names it.

#include "Source/D2Client/UI/npcmenu.h"
#include "Source/D2Client/D2Client.globals.h"
#include "Source/D2Headers/d2_platform.h"
#include "Source/D2Client/UI/npcmenu.data.h"

namespace D2Client { namespace UI { namespace npcmenu {

BOOL __stdcall CheckSpeachVersusInteractedUnit() {
    int nSpeechIdx = 0;
    BOOL bFound = FALSE;
    while (nSpeechIdx < D2NPCSpeechCount) {
      if (bFound) {
        break;
      }
      if (D2NPCSpeech[nSpeechIdx].nNpcID == gNpcMenuState.nCurrentInteractedNpcClassId) {
        bFound = TRUE;
      } else {
        nSpeechIdx++;
      }
    }

    if (bFound == TRUE) {
      return nSpeechIdx;
    }

    return 0;
}

}}} // namespace D2Client::UI::npcmenu
