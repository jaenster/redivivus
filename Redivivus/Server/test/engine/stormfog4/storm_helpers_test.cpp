// Redivivus' own code, not recovered from any Blizzard binary.
//
// Storm's system options and shutdown flag (SSYSTEM.CPP) and SCOMP.CPP's small bit-reader and
// link helpers. Each option is read, changed, checked and put back; the shutdown flag is cleared
// again before the case ends. No tables.
#include "Source/Storm/Source/SSystem.h"
#include "Source/Storm/Source/SComp.h"
#include "Source/Storm/Source/SErr.h"
#include "Source/Storm/Source/SErr.data.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <string.h>

namespace stormfog4 {

namespace SY = Storm::Source::SSystem;
namespace C = Storm::Source::SComp;

int gnShutdownHandler;
BOOL __stdcall CountingHandler(uint32_t, char *, void *, int32_t, char *) {
    gnShutdownHandler++;
    return FALSE;
}

}  // namespace stormfog4

using namespace stormfog4;

TEST_CASE("storm: the system options are four-byte values and option 2 takes only powers of two") {
    for (uint32_t nId = 1; nId <= 5; nId++) {
        CAPTURE(nId);
        uint32_t nOld = 0xcccccccc, nSize = 4;
        REQUIRE(SY::GetSystemOption(nId, &nOld, &nSize) == 1);
        CHECK(nSize == 4u);
        // Option 2 wants a power of two; 0x1000 is one for all of them.
        uint32_t nNew = 0x1000;
        CHECK(SY::SetSystemOption(nId, &nNew, 4) == 1);
        uint32_t nRead = 0;
        nSize = 8;
        CHECK(SY::GetSystemOption(nId, &nRead, &nSize) == 1);
        CHECK(nRead == 0x1000u);
        CHECK(nSize == 4u);
        // The wrong size is refused both ways.
        CHECK(SY::SetSystemOption(nId, &nNew, 2) == 0);
        nSize = 3;
        CHECK(SY::GetSystemOption(nId, &nRead, &nSize) == 0);
        CHECK(nSize == 3u);
        CHECK(SY::SetSystemOption(nId, &nOld, 4) == 1);
    }
    // ((n - 1) ^ n) == 2n - 1 holds only for powers of two.
    uint32_t nOld = 0, nSize = 4;
    REQUIRE(SY::GetSystemOption(2, &nOld, &nSize));
    uint32_t nBad = 0x1800;
    CHECK(SY::SetSystemOption(2, &nBad, 4) == 0);
    nBad = 0;
    CHECK(SY::SetSystemOption(2, &nBad, 4) == 0);
    uint32_t nRead = 0;
    nSize = 4;
    CHECK(SY::GetSystemOption(2, &nRead, &nSize));
    CHECK(nRead == nOld);
    // Unknown options succeed and change nothing; null pointers are refused.
    nRead = 0x77;
    nSize = 4;
    CHECK(SY::GetSystemOption(99, &nRead, &nSize) == 1);
    CHECK(nRead == 0x77u);
    CHECK(SY::SetSystemOption(99, &nRead, 1) == 1);
    CHECK(SY::GetSystemOption(1, nullptr, &nSize) == 0);
    CHECK(SY::SetSystemOption(1, nullptr, 4) == 0);
}

TEST_CASE("storm: Shutdown sets the shutdown flag, which makes SErrDisplayError return at once") {
    gnShutdownHandler = 0;
    Storm::Source::SErr::SErrRegisterHandler(CountingHandler);
    CHECK(SY::Shutdown(3) == 0);
    CHECK(gbSSystemShutdownInProgress == 1);
    CHECK(Storm::Source::SErr::SErrDisplayError(0x8510007f, nullptr, 0, nullptr, 1, 1) == 0);
    CHECK(gnShutdownHandler == 0);
    SY::SetShutdownFlag(0);
    CHECK(gbSSystemShutdownInProgress == 0);
    Storm::Source::SErr::SErrUnregisterHandler(CountingHandler);
    char szText[] = "a,b;c";
    char szSet[] = ";,";
    CHECK(SY::ILT_strpbrk(szText, szSet) == szText + 1);
    StormLinkStrc tLink;
    tLink.pNext = -5;
    CHECK(SY::TSLinkRawNext(&tLink) == (uintptr_t)-5);
}

TEST_CASE("storm: SCOMP's bit readers take bits from the low end and refill a word at a time") {
    // The 32-bit reader refills a whole dword when its count runs out.
    uint32_t aWords[] = {0x80000001u};
    D2BitStreamReader32Strc t32 = {aWords, 0x5, 2};
    CHECK(C::BitBufferReadBit(&t32) == 1);
    CHECK(C::BitBufferReadBit(&t32) == 0);
    CHECK(t32.nBitCount == 32u);
    CHECK(t32.pCur == aWords + 1);
    CHECK(C::BitBufferReadBit(&t32) == 1);
    CHECK(t32.dwBitBuffer == 0x40000000u);

    // The 16-bit reader starts with a whole dword and refills 16 bits when it would run short.
    uint32_t aData[] = {0xabcd1234u, 0x00005678u};
    D2BitStreamReaderStrc t;
    CHECK(C::LinkedListUnlink(&t, aData) == &t);
    CHECK(t.dwBitBuffer == 0xabcd1234u);
    CHECK(t.nBitCount == 32u);
    CHECK(C::BitBufferReadBits(&t, 8, 0xff) == 0x34u);
    CHECK(C::BitBufferReadBits(&t, 16, 0xffff) == 0xcd12u);
    CHECK(t.nBitCount == 8u);
    // Eight left of eight wanted: the next 16 bits (0x5678 little-endian) go above them first.
    CHECK(C::BitBufferReadBits(&t, 8, 0xff) == 0xabu);
    CHECK(t.dwBitBuffer == 0x5678u);
    CHECK(t.nBitCount == 16u);
    CHECK(C::BitBufferPeekBits(&t, 4, 0xf) == 0x8u);
    CHECK(t.dwBitBuffer == 0x5678u);
    C::LinkedListClear((uint8_t *)&t, 4);
    CHECK(t.dwBitBuffer == 0x567u);
    CHECK(t.nBitCount == 12u);
    CHECK(C::BitBufferPeekBits(&t, 12, 0xfff) == 0x567u);
    CHECK(t.nBitCount == 28u);
}

TEST_CASE("storm: SCOMP's swap, stored-copy and link helpers") {
    int a = 3, b = 9;
    CHECK(C::Swap(&a, &b) == 3);
    CHECK(a == 9);
    CHECK(b == 3);
    // Equal sizes are a stored block: copied as is.
    uint32_t aSrc[2] = {0x11223344u, 0x55667788u};
    uint32_t aDst[2] = {0, 0};
    uint32_t nSize = 8;
    C::DecompressSimple(aDst, &nSize, aSrc, 8);
    CHECK(aDst[0] == 0x11223344u);
    CHECK(aDst[1] == 0x55667788u);
    CHECK(C::HuffmanGetNextNodeOrDefault(0x100, 0x300) == 0x300);
    CHECK(C::HuffmanGetNextNodeOrDefault(0x100, 0) == 0x104);
    uint32_t aPair[3] = {1, 2, 3};
    CHECK(C::TSLinkConstruct2(aPair) == aPair);
    CHECK(aPair[0] == 0u);
    CHECK(aPair[1] == 0u);
    CHECK(aPair[2] == 3u);
    // An end mark decodes to the link it complements; a positive next is returned by TSLinkNext.
    StormLinkStrc tEnd;
    tEnd.pNext = ~(intptr_t)&tEnd;
    CHECK(C::HuffmanGetDecodedOffset(&tEnd, 0) == &tEnd);
    CHECK(C::TSLinkNext(&tEnd) == 0);
    StormLinkStrc tNode;
    tNode.pNext = (intptr_t)&tEnd;
    CHECK(C::TSLinkNext(&tNode) == (intptr_t)&tEnd);
    CHECK(C::TSLinkNext2(&tNode) == (intptr_t)&tEnd);
    StormLinkStrc * pNode = &tNode;
    StormLinkStrc ** ppNode = &pNode;
    CHECK(C::Unknown2(&ppNode) == (intptr_t)&tEnd);
    // Unlinking a node or the list head that is not linked does nothing.
    StormLinkedListStrc tList;
    memset(&tList, 0, sizeof(tList));
    C::TSListInitTerminator(&tList);
    StormLinkStrc tLoose;
    memset(&tLoose, 0, sizeof(tLoose));
    C::LinkedListUnlinkNode(&tList, (int *)&tLoose);
    CHECK(tLoose.pPrevLink == nullptr);
    CHECK(tList.head.pNext == ~(intptr_t)&tList.head);
}
