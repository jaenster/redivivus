#pragma once

#include <cstdint>

// The original's 2-byte wide character class. D2Lang passes it by value and builds it from a raw
// UTF-16 unit through its converting constructor, which VC8 compiles as a construct-in-place into the
// argument slot rather than a zero-extended push.
struct UnicodeChar {
    uint16_t wChar;

    UnicodeChar(uint16_t wValue = 0) : wChar(wValue) {}
};
