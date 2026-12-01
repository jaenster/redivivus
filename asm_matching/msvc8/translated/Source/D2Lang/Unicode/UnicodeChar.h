#pragma once

#include <cstdint>
#include "Source/D2Lang/D2Lang.globals.h"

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
};
