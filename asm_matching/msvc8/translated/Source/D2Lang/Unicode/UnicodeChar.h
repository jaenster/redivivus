#pragma once

#include <cstdint>
#include "Source/D2Lang/D2Lang.globals.h"

// Unicode's lower-case table (0x730778), the 512 bytes after the upper-case one.
extern uint16_t gnNpcMenuQuestIdTable[256];

// The original's 2-byte wide character class. D2Lang passes it by value and builds it from a raw
// UTF-16 unit through its converting constructor, which VC8 compiles as a construct-in-place into the
// argument slot rather than a zero-extended push.
struct UnicodeChar {
    uint16_t wChar;

    UnicodeChar(uint16_t wValue = 0) : wChar(wValue) {}

    // Unicode::toUpper (D2Lang exports ?toUpper@Unicode@@QBE?AU1@XZ): only the first 256 code
    // points have an upper-case mapping (_toUpperTable); the rest map to themselves.
    UnicodeChar toUpper() const {
        return wChar < 0x100 ? D2Lang::Unicode::UNISYS::CharacterLookupTable[wChar] : wChar;
    }

    // Unicode::toLower (D2Lang exports ?toLower@Unicode@@QBE?AU1@XZ): the lower-case twin of
    // toUpper. 004b15f0 is the out-of-line copy, with no callers; NPCMENU_ShowMainMenuDialog
    // expands it.
    UnicodeChar toLower() const {
        return wChar < 0x100 ? gnNpcMenuQuestIdTable[wChar] : wChar;
    }

    // Unicode::isPipe (D2Lang exports ?isPipe@Unicode@@QBEHXZ): the 0xFF colour-code lead-in.
    // 1.14d has no out-of-line copy; both builds expand it.
    int isPipe() const {
        if (wChar < 0x100) {
            return wChar == 0xff;
        }

        return 0;
    }

    // Unicode::isASCII: below 0x80. 0049d2e0 is the out-of-line copy, with no callers;
    // TEXT_ConvertCharToWideWithLanguage expands it.
    int isASCII() const {
        return wChar < 0x80;
    }
};
