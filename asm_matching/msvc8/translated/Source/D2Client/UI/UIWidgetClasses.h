// What the sources of the widget classes (UIWidget.h) share besides the class declarations.

#pragma once

#include "Source/D2Client/UI/UIWidget.h"
#include "Source/Storm/Storm.h"

#if defined(_MSC_VER) && _MSC_VER < 1800
// STORM.H's inline global operator delete, Game.exe's replacement of the C runtime's (004053f0).
// The widgets' scalar deleting destructors expand it (SMemFree with the "delete" tag, skipped for
// null), while the unwind funclet of a `new` that throws calls its out-of-line copy, as funclets
// never expand a call. Units that do not include this header (Storm, D2Hell, D2Common, crashy and
// the C runtime) call that copy too. Only VC8 gets the replacement, as with Game::Main's operator
// new; a replacement global operator delete may not be inline in later C++, and elsewhere it would
// free every block of the program through Storm.
inline void __cdecl operator delete(void * pMem) {
    if (pMem) {
      Storm::Source::SMem::SMemFree(pMem, "delete", -1, 0);
    }
}
#endif
