// Redivivus' own code, not recovered from any Blizzard binary.
//
// D2Lang's UTF-8 reader StringConvertCharToWchar (Unicode/UNISYS.cpp, 1.14d mac 002b79ee) when
// Storm's decoder (Utf8ToUTF16) reports an error: a sequence cut by the end of the text, or more
// than its 1023-unit buffer holds. Either way 1.14d drops the whole text. Pure: no tables.
#include "Source/D2Lang/Unicode/UNISYS.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <string.h>

#include <string>

namespace {

namespace U = D2Lang::Unicode::UNISYS;

const uint16_t kUntouched = 0x7777;

}  // namespace

TEST_CASE("d2lang: StringConvertCharToWchar drops a text with a cut UTF-8 sequence") {
    uint16_t d[16];
    for (int i = 0; i < (int)_countof(d); i++) {
        d[i] = kUntouched;
    }
    // 0xE2 starts a 3-byte sequence; only the terminator follows it, so the decoder fails and the
    // decoded "ab" is thrown away with it.
    U::StringConvertCharToWchar(d, (char *)"ab\xe2", 16);
    CHECK(d[0] == 0);
    CHECK(d[1] == kUntouched);
    // The same bytes whole decode.
    U::StringConvertCharToWchar(d, (char *)"ab\xe2\x82\xac", 16);
    CHECK(d[0] == 'a');
    CHECK(d[1] == 'b');
    CHECK(d[2] == 0x20ac);
    CHECK(d[3] == 0);
}

TEST_CASE("d2lang: StringConvertCharToWchar drops a text longer than 1023 units") {
    uint16_t d[8];
    // 1023 characters and the terminator fit the 0x3ff-unit buffer only without the terminator:
    // the decoder runs out of room on it.
    std::string sFits(1022, 'x');
    U::StringConvertCharToWchar(d, (char *)sFits.c_str(), 4);
    CHECK(d[0] == 'x');
    CHECK(d[3] == 0);
    std::string sLong(1023, 'x');
    U::StringConvertCharToWchar(d, (char *)sLong.c_str(), 4);
    CHECK(d[0] == 0);
}
