// Redivivus' own code, not recovered from any Blizzard binary.
//
// D2Lang's wide-string helpers (Unicode/UNISYS.cpp), the UnicodeChar class (not toLower: its
// table lives in D2Client, outside the server library) and the UTF-8
// conversions of D2LangRoot.cpp (cases of redivivus_engine_test, engine_test.h). The KAMAP
// code-page map is loaded with the string tables (TablesLoadStrings), so the cases that read
// it hold for both states: ASCII maps to itself in the Latin map and in the fallbacks.
#include "Source/D2Lang/Unicode/UNISYS.h"
#include "Source/D2Lang/Unicode/UnicodeChar.h"
#include "Source/D2Lang/D2LangRoot.h"
#include "Source/D2Lang/StrTable/strtable.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <string.h>

#include <string>

// Defined in UNISYS.cpp without a declaration in its header (unreferenced in 1.14d).
namespace D2Lang::Unicode::UNISYS {
int __fastcall GetBidiClass(const uint16_t * pChar);
}

namespace {

namespace U = D2Lang::Unicode::UNISYS;

// A writable wide string built from a UTF-16 literal, with room to grow.
struct WStr {
    uint16_t a[128];
    explicit WStr(const char16_t * s = u"") {
        memset(a, 0, sizeof(a));
        for (int i = 0; s[i] && i < 127; i++) {
            a[i] = (uint16_t)s[i];
        }
    }
    uint16_t * p() { return a; }
};

std::string Narrow(const uint16_t * w) {
    std::string s;
    if (!w) {
        return "(null)";
    }
    for (; *w; w++) {
        if (*w < 0x80) {
            s += (char)*w;
        } else {
            char b[12];
            snprintf(b, sizeof(b), "\\u%04x", (unsigned)*w);
            s += b;
        }
    }
    return s;
}

bool WEq(const uint16_t * w, const char16_t * s) {
    if (!w) {
        return false;
    }
    int i = 0;
    for (; s[i]; i++) {
        if (w[i] != (uint16_t)s[i]) {
            return false;
        }
    }
    return w[i] == 0;
}

#define CHECK_WSTR(w, s) CHECK_MESSAGE(WEq((w), (s)), Narrow(w))

// The 1.14d D2Bidi classes (UNISYS.cpp's D2BidiClass).
const int kLtr = 0xf0;
const int kRtl = 0xf1;
const int kNeutral = 0xf2;

int Bidi(uint16_t w) {
    return U::GetBidiClass(&w);
}

}  // namespace

TEST_CASE("d2lang: StringCompareWideStrings orders by unsigned code unit") {
    CHECK(U::StringCompareWideStrings(WStr(u"abc").p(), WStr(u"abc").p()) == 0);
    CHECK(U::StringCompareWideStrings(WStr(u"abc").p(), WStr(u"abd").p()) == -1);
    CHECK(U::StringCompareWideStrings(WStr(u"b").p(), WStr(u"abc").p()) == 1);
    CHECK(U::StringCompareWideStrings(WStr(u"ab").p(), WStr(u"abc").p()) == -1);
    CHECK(U::StringCompareWideStrings(WStr(u"abc").p(), WStr(u"ab").p()) == 1);
    CHECK(U::StringCompareWideStrings(WStr(u"").p(), WStr(u"").p()) == 0);
    // Case matters: 'A' (0x41) sorts before 'a' (0x61).
    CHECK(U::StringCompareWideStrings(WStr(u"A").p(), WStr(u"a").p()) == -1);
    // Unsigned: U+FFFF is above every ASCII letter.
    CHECK(U::StringCompareWideStrings(WStr(u"\xffff").p(), WStr(u"A").p()) == 1);
}

TEST_CASE("d2lang: CompareWideStringsN compares at most n characters") {
    CHECK(U::CompareWideStringsN(WStr(u"abcX").p(), WStr(u"abcY").p(), 3) == 0);
    CHECK(U::CompareWideStringsN(WStr(u"abcX").p(), WStr(u"abcY").p(), 4) == -1);
    CHECK(U::CompareWideStringsN(WStr(u"abcY").p(), WStr(u"abcX").p(), 4) == 1);
    CHECK(U::CompareWideStringsN(WStr(u"x").p(), WStr(u"y").p(), 0) == 0);
    CHECK(U::CompareWideStringsN(WStr(u"").p(), WStr(u"y").p(), 5) == 0);
    // The loop ends at either string's end without comparing the terminator (002b9e68): a
    // prefix compares equal.
    CHECK(U::CompareWideStringsN(WStr(u"ab").p(), WStr(u"abc").p(), 5) == 0);
    CHECK(U::CompareWideStringsN(WStr(u"abc").p(), WStr(u"ab").p(), 5) == 0);
}

TEST_CASE("d2lang: CompareWideStringsNoCase folds through the upper-case table") {
    CHECK(U::CompareWideStringsNoCase(WStr(u"Hello").p(), WStr(u"hELLO").p()) == 0);
    CHECK(U::CompareWideStringsNoCase(WStr(u"abc").p(), WStr(u"ABD").p()) == -1);
    CHECK(U::CompareWideStringsNoCase(WStr(u"abd").p(), WStr(u"ABC").p()) == 1);
    CHECK(U::CompareWideStringsNoCase(WStr(u"ab").p(), WStr(u"abc").p()) == -1);
    CHECK(U::CompareWideStringsNoCase(WStr(u"abc").p(), WStr(u"ab").p()) == 1);
    CHECK(U::CompareWideStringsNoCase(WStr(u"").p(), WStr(u"").p()) == 0);
    // Windows-1252 letters fold too: e-acute (0xE9) to E-acute (0xC9).
    CHECK(U::CompareWideStringsNoCase(WStr(u"café").p(), WStr(u"CAFÉ").p()) == 0);
    // Above 0xFF characters compare as they are.
    CHECK(U::CompareWideStringsNoCase(WStr(u"Ā").p(), WStr(u"ā").p()) == -1);
}

TEST_CASE("d2lang: CompareWideStringsNNoCase compares n characters without case") {
    UnicodeChar a1[] = {'a', 'b', 'c', 0};
    UnicodeChar a2[] = {'A', 'B', 'D', 0};
    CHECK(U::CompareWideStringsNNoCase(a1, a2, 2) == 0);
    CHECK(U::CompareWideStringsNNoCase(a1, a2, 3) == -1);
    CHECK(U::CompareWideStringsNNoCase(a2, a1, 3) == 1);
    UnicodeChar a3[] = {'A', 'b', 'C', 0};
    CHECK(U::CompareWideStringsNNoCase(a1, a3, 10) == 0);
    UnicodeChar aEmpty[] = {0};
    CHECK(U::CompareWideStringsNNoCase(aEmpty, a1, 10) == -1);
    CHECK(U::CompareWideStringsNNoCase(a1, aEmpty, 10) == 1);
}

TEST_CASE("d2lang: FindWideChar returns the first occurrence or null") {
    WStr s(u"hello");
    CHECK(U::FindWideChar(s.p(), 'l') == s.p() + 2);
    CHECK(U::FindWideChar(s.p(), 'h') == s.p());
    CHECK(U::FindWideChar(s.p(), 'o') == s.p() + 4);
    CHECK(U::FindWideChar(s.p(), 'z') == nullptr);
    // The terminator is never found.
    CHECK(U::FindWideChar(s.p(), 0) == nullptr);
}

TEST_CASE("d2lang: toUnicode concatenates and returns the destination") {
    WStr d(u"ab");
    CHECK(U::toUnicode(d.p(), WStr(u"cd").p()) == d.p());
    CHECK_WSTR(d.p(), u"abcd");
    U::toUnicode(d.p(), WStr(u"").p());
    CHECK_WSTR(d.p(), u"abcd");
    WStr e;
    U::toUnicode(e.p(), WStr(u"xyz").p());
    CHECK_WSTR(e.p(), u"xyz");
}

TEST_CASE("d2lang: AppendWideStringN appends at most n characters and terminates") {
    WStr d(u"ab");
    CHECK(U::AppendWideStringN(d.p(), WStr(u"cdef").p(), 2) == d.p());
    CHECK_WSTR(d.p(), u"abcd");
    U::AppendWideStringN(d.p(), WStr(u"xyz").p(), 0);
    CHECK_WSTR(d.p(), u"abcd");
    U::AppendWideStringN(d.p(), WStr(u"ef").p(), 10);
    CHECK_WSTR(d.p(), u"abcdef");
}

TEST_CASE("d2lang: strncpy pads with NULs and does not terminate a full copy") {
    uint16_t d[8];
    for (int i = 0; i < 8; i++) {
        d[i] = 0x7777;
    }
    CHECK(U::strncpy(d, WStr(u"abc").p(), 5) == d);
    CHECK(d[0] == 'a');
    CHECK(d[2] == 'c');
    CHECK(d[3] == 0);
    CHECK(d[4] == 0);
    CHECK(d[5] == 0x7777);

    for (int i = 0; i < 8; i++) {
        d[i] = 0x7777;
    }
    U::strncpy(d, WStr(u"abcdef").p(), 3);
    CHECK(d[0] == 'a');
    CHECK(d[2] == 'c');
    CHECK(d[3] == 0x7777);
}

TEST_CASE("d2lang: strcpy and strlen") {
    WStr d(u"zzzzzzzz");
    CHECK(U::strcpy(d.p(), WStr(u"hi").p()) == d.p());
    CHECK_WSTR(d.p(), u"hi");
    CHECK(U::strlen(d.p()) == 2);
    CHECK(U::strlen(WStr(u"").p()) == 0);
    CHECK(U::strlen(WStr(u"hello world").p()) == 11);
    CHECK(U::strlen(nullptr) == 0);
}

TEST_CASE("d2lang: strstr finds a needle in the middle") {
    WStr h(u"hello world");
    CHECK(U::strstr(h.p(), WStr(u"o w").p()) == h.p() + 4);
    CHECK(U::strstr(h.p(), WStr(u"hello").p()) == h.p());
    CHECK(U::strstr(h.p(), WStr(u"world").p()) == h.p() + 6);
    CHECK(U::strstr(h.p(), WStr(u"World").p()) == nullptr);
    CHECK(U::strstr(h.p(), WStr(u"worlds").p()) == nullptr);
    CHECK(U::strstr(h.p(), WStr(u"xyz").p()) == nullptr);
    // A partial match restarts one character on.
    WStr a(u"aab");
    CHECK(U::strstr(a.p(), WStr(u"ab").p()) == a.p() + 1);
    // An empty needle is never found (its first character, NUL, is the end).
    CHECK(U::strstr(h.p(), WStr(u"").p()) == nullptr);
    CHECK(U::strstr(nullptr, h.p()) == nullptr);
    CHECK(U::strstr(h.p(), nullptr) == nullptr);
}

TEST_CASE("d2lang: strstri finds a needle without case") {
    WStr h(u"Hello World");
    CHECK(U::strstri(h.p(), WStr(u"WORLD").p()) == h.p() + 6);
    CHECK(U::strstri(h.p(), WStr(u"hello").p()) == h.p());
    CHECK(U::strstri(h.p(), WStr(u"lo w").p()) == h.p() + 3);
    CHECK(U::strstri(h.p(), WStr(u"worlds").p()) == nullptr);
    CHECK(U::strstri(h.p(), WStr(u"xyz").p()) == nullptr);
    WStr a(u"aAb");
    CHECK(U::strstri(a.p(), WStr(u"AB").p()) == a.p() + 1);
    WStr b(u"abab");
    CHECK(U::strstri(b.p(), WStr(u"ABC").p()) == nullptr);
    CHECK(U::strstri(nullptr, h.p()) == nullptr);
    CHECK(U::strstri(h.p(), nullptr) == nullptr);
}

TEST_CASE("d2lang: sprintf formats %d %u %s and %%") {
    WStr d;
    U::sprintf(64, d.p(), WStr(u"a%db").p(), 42, 0);
    CHECK_WSTR(d.p(), u"a42b");

    d = WStr();
    U::sprintf(64, d.p(), WStr(u"%d").p(), -17, 0);
    CHECK_WSTR(d.p(), u"-17");

    d = WStr();
    U::sprintf(64, d.p(), WStr(u"%u!").p(), 4000000000u, 0);
    CHECK_WSTR(d.p(), u"4000000000!");

    d = WStr();
    WStr arg(u"hi");
    U::sprintf(64, d.p(), WStr(u"<%s>").p(), arg.p(), 0);
    CHECK_WSTR(d.p(), u"<hi>");

    d = WStr();
    U::sprintf(64, d.p(), WStr(u"100%%").p(), 0, 0);
    CHECK_WSTR(d.p(), u"100%");

    // A lone % at the end is written as it is.
    d = WStr();
    U::sprintf(64, d.p(), WStr(u"50%").p(), 0, 0);
    CHECK_WSTR(d.p(), u"50%");

    d = WStr();
    U::sprintf(64, d.p(), WStr(u"no conversions").p(), 0);
    CHECK_WSTR(d.p(), u"no conversions");

    d = WStr();
    U::sprintf(64, d.p(), WStr(u"%d and %d").p(), 3, 4, 0);
    CHECK_WSTR(d.p(), u"3 and 4");
}

TEST_CASE("d2lang: sprintf stops at the buffer's size") {
    WStr d;
    // Literal text: the last slot is the terminator.
    U::sprintf(4, d.p(), WStr(u"abcdef").p(), 0);
    CHECK_WSTR(d.p(), u"abc");

    // A string argument that does not fit is appended up to the size and ends the output.
    d = WStr();
    WStr arg(u"cdefgh");
    U::sprintf(6, d.p(), WStr(u"ab%sZ").p(), arg.p(), 0);
    CHECK_WSTR(d.p(), u"abcde");

    // A number that does not fit is left out.
    d = WStr();
    U::sprintf(4, d.p(), WStr(u"ab%d").p(), 12345, 0);
    CHECK_WSTR(d.p(), u"ab");

    // An empty string argument ends the output there (002ba1dc: !nLen appends and returns).
    d = WStr();
    WStr empty(u"");
    U::sprintf(64, d.p(), WStr(u"a%sb").p(), empty.p(), 0);
    CHECK_WSTR(d.p(), u"a");

    // The text before a conversion fills the buffer: its last character gives way to the end.
    d = WStr();
    U::sprintf(2, d.p(), WStr(u"ab%d").p(), 7, 0);
    CHECK_WSTR(d.p(), u"a");

    // No room for a %% either.
    d = WStr();
    U::sprintf(3, d.p(), WStr(u"ab%%").p(), 0, 0);
    CHECK_WSTR(d.p(), u"ab");

    // An empty format clears the destination; a null one leaves it alone.
    d = WStr(u"xyz");
    U::sprintf(64, d.p(), WStr(u"").p(), 0);
    CHECK(d.a[0] == 0);
    d = WStr(u"xyz");
    U::sprintf(64, d.p(), nullptr, 0);
    CHECK_WSTR(d.p(), u"xyz");
}

TEST_CASE("d2lang: StringConvertCharToWchar decodes UTF-8") {
    uint16_t d[16];
    U::StringConvertCharToWchar(d, (char *)"abc", 16);
    CHECK_WSTR(d, u"abc");
    U::StringConvertCharToWchar(d, (char *)"caf\xc3\xa9", 16);
    CHECK_WSTR(d, u"café");
    U::StringConvertCharToWchar(d, (char *)"\xe2\x82\xac", 16);
    CHECK_WSTR(d, u"€");
    // Above the BMP: a surrogate pair (U+1F600 is D83D DE00).
    U::StringConvertCharToWchar(d, (char *)"\xf0\x9f\x98\x80", 16);
    CHECK(d[0] == 0xd83d);
    CHECK(d[1] == 0xde00);
    CHECK(d[2] == 0);
    // Truncated to the size, the last slot is the terminator.
    U::StringConvertCharToWchar(d, (char *)"abcdef", 4);
    CHECK_WSTR(d, u"abc");
    U::StringConvertCharToWchar(d, (char *)"", 4);
    CHECK(d[0] == 0);
}

TEST_CASE("d2lang: win2Unicode widens bytes without sign extension") {
    uint16_t d[16];
    CHECK(U::win2Unicode(d, (char *)"abc", 16) == d);
    CHECK_WSTR(d, u"abc");
    U::win2Unicode(d, (char *)"\xe9\xff", 16);
    CHECK(d[0] == 0x00e9);
    CHECK(d[1] == 0x00ff);
    CHECK(d[2] == 0);
    // Truncated: the last character written is replaced by the terminator.
    U::win2Unicode(d, (char *)"abcdef", 3);
    CHECK_WSTR(d, u"ab");
    U::win2Unicode(d, (char *)"abc", 3);
    CHECK_WSTR(d, u"abc");
}

TEST_CASE("d2lang: WideToMultiByte narrows to the low byte within the size") {
    char d[16];
    CHECK(U::WideToMultiByte(d, WStr(u"abc").p(), 16) == d);
    CHECK(strcmp(d, "abc") == 0);
    U::WideToMultiByte(d, WStr(u"abcdef").p(), 3);
    CHECK(strcmp(d, "ab") == 0);
    U::WideToMultiByte(d, WStr(u"€é").p(), 16);
    CHECK((uint8_t)d[0] == 0xac);
    CHECK((uint8_t)d[1] == 0xe9);
    CHECK(d[2] == 0);
    U::WideToMultiByte(d, WStr(u"abc").p(), 1);
    CHECK(d[0] == 0);
}

TEST_CASE("d2lang: GetBidiClass sorts characters by direction") {
    CHECK(Bidi('a') == kLtr);
    CHECK(Bidi('z') == kLtr);
    CHECK(Bidi('A') == kLtr);
    CHECK(Bidi('@') == kLtr);
    CHECK(Bidi('0') == kLtr);
    CHECK(Bidi('9') == kLtr);
    CHECK(Bidi('&') == kLtr);
    CHECK(Bidi(' ') == kNeutral);
    CHECK(Bidi('?') == kNeutral);
    CHECK(Bidi('[') == kNeutral);
    CHECK(Bidi(0x7f) == kNeutral);
    // Hebrew alef, Arabic alef, the end of the right-to-left block.
    CHECK(Bidi(0x05d0) == kRtl);
    CHECK(Bidi(0x0627) == kRtl);
    CHECK(Bidi(0x08ff) == kRtl);
    // Latin-1 letters, but not the multiplication and division signs.
    CHECK(Bidi(0x00e9) == kLtr);
    CHECK(Bidi(0x00d7) == kNeutral);
    CHECK(Bidi(0x00f7) == kNeutral);
    // Hiragana, Devanagari.
    CHECK(Bidi(0x3042) == kLtr);
    CHECK(Bidi(0x0905) == kLtr);
    // General punctuation: LRM, RLM, Roman numeral one, combining marks; a dash is neutral.
    CHECK(Bidi(0x200e) == kLtr);
    CHECK(Bidi(0x200f) == kRtl);
    CHECK(Bidi(0x2160) == kLtr);
    CHECK(Bidi(0x20d0) == kLtr);
    CHECK(Bidi(0x2010) == kNeutral);
}

TEST_CASE("d2lang: IsLeftToRightChar is false only for Hebrew and Arabic") {
    uint16_t w = 'a';
    CHECK(U::IsLeftToRightChar(&w) == 1);
    w = 0x058f;
    CHECK(U::IsLeftToRightChar(&w) == 1);
    w = 0x0590;
    CHECK(U::IsLeftToRightChar(&w) == 0);
    w = 0x05ff;
    CHECK(U::IsLeftToRightChar(&w) == 0);
    w = 0x0600;
    CHECK(U::IsLeftToRightChar(&w) == 0);
    w = 0x06ff;
    CHECK(U::IsLeftToRightChar(&w) == 0);
    w = 0x0700;
    CHECK(U::IsLeftToRightChar(&w) == 1);
}

TEST_CASE("d2lang: CheckTrailingPunctuation tests a character against a set") {
    uint16_t w = 'e';
    CHECK(U::CheckTrailingPunctuation((char *)"aeiou", &w));
    w = 'x';
    CHECK_FALSE(U::CheckTrailingPunctuation((char *)"aeiou", &w));
    w = 'E';
    CHECK_FALSE(U::CheckTrailingPunctuation((char *)"aeiou", &w));
    // The set holds 20 characters with its terminator: the 20th character and later are dropped.
    w = 's';
    CHECK(U::CheckTrailingPunctuation((char *)"abcdefghijklmnopqrstuvwxy", &w));
    w = 't';
    CHECK_FALSE(U::CheckTrailingPunctuation((char *)"abcdefghijklmnopqrstuvwxy", &w));
}

TEST_CASE("d2lang: Personalize joins owner and item in English") {
    WStr d;
    U::Personalize(d.p(), WStr(u"Bob").p(), WStr(u"Sword").p(), 64, 0);
    CHECK_WSTR(d.p(), u"Bob's Sword");
    U::Personalize(d.p(), WStr(u"Boris").p(), WStr(u"Sword").p(), 64, 0);
    CHECK_WSTR(d.p(), u"Boris' Sword");
    // Language 12 (Korean's second row) takes the English form.
    U::Personalize(d.p(), WStr(u"Bob").p(), WStr(u"Sword").p(), 64, 0xc);
    CHECK_WSTR(d.p(), u"Bob's Sword");
}

TEST_CASE("d2lang: Personalize joins owner and item in German") {
    WStr d;
    U::Personalize(d.p(), WStr(u"Anna").p(), WStr(u"Schwert").p(), 64, 2);
    CHECK_WSTR(d.p(), u"Annas Schwert");
    U::Personalize(d.p(), WStr(u"Hans").p(), WStr(u"Schwert").p(), 64, 2);
    CHECK_WSTR(d.p(), u"Hans' Schwert");
    U::Personalize(d.p(), WStr(u"Fritz").p(), WStr(u"Schwert").p(), 64, 2);
    CHECK_WSTR(d.p(), u"Fritz' Schwert");
}

TEST_CASE("d2lang: Personalize joins item and owner in French, Spanish and Italian") {
    WStr d;
    // French elides "de" before a lower-case vowel (the owner's first character).
    U::Personalize(d.p(), WStr(u"anna").p(), WStr(u"Epee").p(), 64, 3);
    CHECK_WSTR(d.p(), u"Epee d'anna");
    U::Personalize(d.p(), WStr(u"Bob").p(), WStr(u"Epee").p(), 64, 3);
    CHECK_WSTR(d.p(), u"Epee de Bob");
    U::Personalize(d.p(), WStr(u"Bob").p(), WStr(u"Espada").p(), 64, 1);
    CHECK_WSTR(d.p(), u"Espada de Bob");
    U::Personalize(d.p(), WStr(u"Bob").p(), WStr(u"Spada").p(), 64, 5);
    CHECK_WSTR(d.p(), u"Spada di Bob");
}

TEST_CASE("d2lang: Personalize uses the bracketed owner for the other languages") {
    WStr d;
    // Polish (10): item, then the owner in brackets.
    U::Personalize(d.p(), WStr(u"Bob").p(), WStr(u"Miecz").p(), 64, 10);
    CHECK_WSTR(d.p(), u"Miecz(Bob) ");
    // The default form: the owner in brackets, then the item.
    U::Personalize(d.p(), WStr(u"Bob").p(), WStr(u"Sword").p(), 64, 4);
    CHECK_WSTR(d.p(), u"(Bob) Sword");
    U::Personalize(d.p(), WStr(u"Bob").p(), WStr(u"Sword").p(), 64, 6);
    CHECK_WSTR(d.p(), u"(Bob) Sword");
}

TEST_CASE("d2lang: Personalize writes the bare item when the result would not fit") {
    // 3 + 5 + 5 > 12: the item alone, as it fits.
    WStr d(u"untouched");
    U::Personalize(d.p(), WStr(u"Bob").p(), WStr(u"Sword").p(), 12, 0);
    CHECK_WSTR(d.p(), u"Sword");
    // 3 + 5 + 5 == 13 fits.
    U::Personalize(d.p(), WStr(u"Bob").p(), WStr(u"Sword").p(), 13, 0);
    CHECK_WSTR(d.p(), u"Bob's Sword");
    // Not even the item fits: the destination is left alone.
    d = WStr(u"untouched");
    U::Personalize(d.p(), WStr(u"Bob").p(), WStr(u"Sword").p(), 5, 0);
    CHECK_WSTR(d.p(), u"untouched");
}

TEST_CASE("d2lang: the KAMAP range and entry helpers") {
    uint8_t aRange[2] = {0x80, 0x9f};
    CHECK(U::CheckByteInRange(aRange, 0x80) == 1);
    CHECK(U::CheckByteInRange(aRange, 0x9f) == 1);
    CHECK(U::CheckByteInRange(aRange, 0x7f) == 0);
    CHECK(U::CheckByteInRange(aRange, 0xa0) == 0);

    // An entry reads the code from byte 0 and the character from byte 2.
    uint8_t aBytes[4] = {0x41, 0x99, 0x61, 0x99};
    D2UnicodeKamapEntryStrc tEntry;
    tEntry.wCode = 0;
    tEntry.wUnicode = 0;
    U::ReadByteRange(&tEntry, aBytes);
    CHECK(tEntry.wCode == 0x41);
    CHECK(tEntry.wUnicode == 0x61);

    // bsearch's comparator orders entries by character.
    D2UnicodeKamapEntryStrc tLow;
    tLow.wCode = 9;
    tLow.wUnicode = 0x100;
    D2UnicodeKamapEntryStrc tHigh;
    tHigh.wCode = 1;
    tHigh.wUnicode = 0x200;
    CHECK(U::CompareKamapEntry(&tLow, &tHigh) < 0);
    CHECK(U::CompareKamapEntry(&tHigh, &tLow) > 0);
    CHECK(U::CompareKamapEntry(&tLow, &tLow) == 0);
}

TEST_CASE("d2lang: the code-page conversions keep ASCII as it is") {
    // Either the Latin map (loaded with the tables) or, without it, the byte-for-byte fallbacks.
    const char * szText = "Hello, World! 0123 ~{}";
    const int nLen = (int)strlen(szText);
    uint16_t w[64];
    for (int i = 0; i < 64; i++) {
        w[i] = 0x7777;
    }
    U::ConvertMultiByteToWide(w, (uint8_t *)szText, 64);
    CHECK_WSTR(w, u"Hello, World! 0123 ~{}");
    CHECK(U::GetMultiByteLength(w, 64) == nLen);
    if (EngineTest::DataLoaded()) {
        // With the map the length stops at nMaxChars; the fallback (strlen) does not take it.
        CHECK(U::GetMultiByteLength(w, 5) == 5);
    }
    CHECK(U::unicodeWidth((char *)szText, nLen) == nLen);
    char sz[64];
    memset(sz, 0x77, sizeof(sz));
    U::ConvertWideToMultiByte(sz, w, 64);
    CHECK(strcmp(sz, szText) == 0);
    // Control characters below 0x20 pass through in both.
    uint16_t wTab[8];
    U::ConvertMultiByteToWide(wTab, (uint8_t *)"a\tb", 8);
    CHECK_WSTR(wTab, u"a\tb");
}

TEST_CASE("d2lang: without the code-page map the conversions are byte for byte") {
    if (EngineTest::DataLoaded()) {
        // The string tables loaded the Latin map (TablesLoadStrings): its own case above.
        MESSAGE("skipped: the KAMAP map is loaded with the tables");
        return;
    }
    uint16_t w[8];
    U::ConvertMultiByteToWide(w, (uint8_t *)"\xe9\x80", 8);
    CHECK(w[0] == 0xe9);
    CHECK(w[1] == 0x80);
    CHECK(w[2] == 0);
    CHECK(U::unicodeWidth((char *)"\x7f\x80\xff", 3) == 3);
    char sz[8];
    U::ConvertWideToMultiByte(sz, WStr(u"éz").p(), 8);
    CHECK((uint8_t)sz[0] == 0xe9);
    CHECK(sz[1] == 'z');
    CHECK(sz[2] == 0);
}

TEST_CASE("d2lang: UnicodeChar toUpper, isPipe and isASCII") {
    CHECK(UnicodeChar('a').toUpper().wChar == 'A');
    CHECK(UnicodeChar('z').toUpper().wChar == 'Z');
    CHECK(UnicodeChar('A').toUpper().wChar == 'A');
    CHECK(UnicodeChar('1').toUpper().wChar == '1');
    // Windows-1252: e-acute to E-acute, y-diaeresis (0xFF) to Y-diaeresis (0x9F), s-caron to S-caron.
    CHECK(UnicodeChar(0xe9).toUpper().wChar == 0xc9);
    CHECK(UnicodeChar(0xff).toUpper().wChar == 0x9f);
    CHECK(UnicodeChar(0x9a).toUpper().wChar == 0x8a);
    // The division sign has no case.
    CHECK(UnicodeChar(0xf7).toUpper().wChar == 0xf7);
    CHECK(UnicodeChar(0x101).toUpper().wChar == 0x101);

    CHECK(UnicodeChar(0xff).isPipe() == 1);
    CHECK(UnicodeChar('|').isPipe() == 0);
    CHECK(UnicodeChar(0x1ff).isPipe() == 0);

    CHECK(UnicodeChar(0x7f).isASCII() == 1);
    CHECK(UnicodeChar(0).isASCII() == 1);
    CHECK(UnicodeChar(0x80).isASCII() == 0);
    CHECK(UnicodeChar(0x20ac).isASCII() == 0);
}

TEST_CASE("d2lang: UICompareCharsUsingLookupTable compares without case") {
    CHECK(D2Lang::UICompareCharsUsingLookupTable('a', 'A'));
    CHECK(D2Lang::UICompareCharsUsingLookupTable('Q', 'q'));
    CHECK(D2Lang::UICompareCharsUsingLookupTable(0xe9, 0xc9));
    CHECK_FALSE(D2Lang::UICompareCharsUsingLookupTable('a', 'b'));
    CHECK_FALSE(D2Lang::UICompareCharsUsingLookupTable(0x100, 0x101));
    CHECK(D2Lang::UICompareCharsUsingLookupTable(0x100, 0x100));
}

TEST_CASE("d2lang: toUnicode decodes UTF-8 up to the size") {
    uint16_t w[16];
    D2Lang::toUnicode(w, (char *)"abc", 16);
    CHECK_WSTR(w, u"abc");
    D2Lang::toUnicode(w, (char *)"caf\xc3\xa9 \xe2\x82\xac", 16);
    CHECK_WSTR(w, u"café €");
    // The size counts the terminator.
    D2Lang::toUnicode(w, (char *)"abcdef", 4);
    CHECK_WSTR(w, u"abc");
    D2Lang::toUnicode(w, (char *)"", 4);
    CHECK(w[0] == 0);
    // An overlong NUL (C0 80) stops the decoding: its slot is left unwritten and then terminated.
    for (int i = 0; i < 16; i++) {
        w[i] = 'X';
    }
    D2Lang::toUnicode(w, (char *)"a\xc0\x80z", 16);
    CHECK(w[0] == 'a');
    CHECK(w[1] == 'X');
    CHECK(w[2] == 0);
}

TEST_CASE("d2lang: WideCharToUTF8 and Utf8GetEncodedLength encode UTF-8") {
    UnicodeChar a[] = {'A', 0xe9, 0x20ac, 0};
    char sz[16];
    D2Lang::WideCharToUTF8(sz, a, 16);
    CHECK(strcmp(sz, "A\xc3\xa9\xe2\x82\xac") == 0);
    CHECK(D2Lang::Utf8GetEncodedLength(a, 10) == 6);
    CHECK(D2Lang::Utf8GetEncodedLength(a, 2) == 3);
    CHECK(D2Lang::Utf8GetEncodedLength(a, 0) == 0);
    UnicodeChar b[] = {'a', 'b', 'c', 'd', 'e', 'f', 0};
    D2Lang::WideCharToUTF8(sz, b, 4);
    CHECK(strcmp(sz, "abc") == 0);
    // Round trip through toUnicode.
    uint16_t w[16];
    D2Lang::WideCharToUTF8(sz, a, 16);
    D2Lang::toUnicode(w, sz, 16);
    CHECK_WSTR(w, u"Aé€");
}

TEST_CASE("d2lang: Utf8GetStringLength counts characters, not bytes") {
    CHECK(D2Lang::Utf8GetStringLength((char *)"hello", 100) == 5);
    CHECK(D2Lang::Utf8GetStringLength((char *)"h\xc3\xa9llo", 100) == 5);
    CHECK(D2Lang::Utf8GetStringLength((char *)"\xe2\x82\xac\xe2\x82\xac", 100) == 2);
    CHECK(D2Lang::Utf8GetStringLength((char *)"hello", 3) == 3);
    CHECK(D2Lang::Utf8GetStringLength((char *)"", 10) == 0);
    // A stray continuation byte is skipped.
    CHECK(D2Lang::Utf8GetStringLength((char *)"\x80" "a", 10) == 1);
}

TEST_CASE("d2lang: UIFormatNumberWithCommas groups thousands") {
    uint16_t w[32];
    D2Lang::UIFormatNumberWithCommas(w, 1234567, 32);
    CHECK_WSTR(w, u"1,234,567");
    D2Lang::UIFormatNumberWithCommas(w, -1234567, 32);
    CHECK_WSTR(w, u"-1,234,567");
    D2Lang::UIFormatNumberWithCommas(w, 999, 32);
    CHECK_WSTR(w, u"999");
    D2Lang::UIFormatNumberWithCommas(w, 1000, 32);
    CHECK_WSTR(w, u"1,000");
    D2Lang::UIFormatNumberWithCommas(w, 0, 32);
    CHECK_WSTR(w, u"0");
    // "1,234,567" needs 10 slots: a smaller buffer gets the "*" fallback.
    D2Lang::UIFormatNumberWithCommas(w, 1234567, 5);
    CHECK_WSTR(w, u"*");
}
