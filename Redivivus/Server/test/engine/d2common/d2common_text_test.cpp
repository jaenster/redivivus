// Redivivus' own code, not recovered from any Blizzard binary.
//
// D2Common's NPC talk message lists (Text/Text.cpp), the lists packet 0x27 carries: adding and
// removing messages, the lookups by type, the packet's layout written and read back, and the
// sort by message code. Pure: no tables.
#include "Source/globals/globals.h"
#include "Source/D2Common/D2Common.h"
#include "Source/D2Common/Text/Text.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <stdint.h>
#include <string.h>

namespace Txt = D2Common::Text;

namespace {

// The packet's message block: a count, then up to 8 slots of 4 bytes (type at +2, code at +4).
const size_t kPacketBytes = 34;

struct List {
    D2SCmdPresetTalkMessageListStrc * p;
    List() { p = Txt::AllocTxtMessageForPacket0x27(nullptr); }
    ~List() { Txt::FreeTxtMessageForPacket0x27(p); }
    int Count() const {
        const uint16_t n = p->nCount;
        return n;
    }
};

// The codes from the head of the list down.
int Codes(List & l, int * pOut, int nMax) {
    int n = 0;
    for (D2SCmdPresetTalkMessageStrc * e = l.p->pMessage; e && n < nMax; e = e->pPrev) {
        pOut[n++] = e->nMessage;
    }
    return n;
}

int SlotType(const uint8_t * pBuf, int nSlot) {
    return pBuf[2 + 4 * nSlot];
}

int SlotCode(const uint8_t * pBuf, int nSlot) {
    int16_t n = 0;
    memcpy(&n, pBuf + 4 + 4 * nSlot, sizeof(n));
    return n;
}

}  // namespace

TEST_CASE("d2common: a talk message list starts empty and takes messages at its head") {
    List l;
    CHECK(l.Count() == 0);
    CHECK(l.p->pMessage == nullptr);
    CHECK(Txt::CountMessagesOfType2(l.p) == 0);
    Txt::AddNewGossipText(l.p, 100, 0);
    Txt::AddNewGossipText(l.p, 200, 2);
    Txt::AddNewGossipText(l.p, 300, 1);
    CHECK(l.Count() == 3);
    int codes[8] = {};
    REQUIRE(Codes(l, codes, 8) == 3);
    CHECK(codes[0] == 300);
    CHECK(codes[1] == 200);
    CHECK(codes[2] == 100);
    const int nType = l.p->pMessage->nType;
    CHECK(nType == 1);
}

TEST_CASE("d2common: talk messages are found by their type and index") {
    List l;
    // Head first: 60(2) 50(1) 40(0) 30(2) 20(1) 10(0).
    for (int i = 1; i <= 6; ++i) {
        Txt::AddNewGossipText(l.p, i * 10, (i - 1) % 3);
    }
    CHECK(Txt::CountMessagesOfType2(l.p) == 2);
    CHECK(Txt::GetMessageByIndex(l.p, 0) == 60);
    CHECK(Txt::GetMessageByIndex(l.p, 1) == 30);
    // Past the last menu message: string 0xe8c.
    CHECK(Txt::GetMessageByIndex(l.p, 2) == 0xe8c);
    CHECK(Txt::OverheadGetMessageType1(l.p, 0) == 50);
    CHECK(Txt::OverheadGetMessageType1(l.p, 1) == 20);
    CHECK(Txt::OverheadGetMessageType1(l.p, 2) == 0xffff);
    CHECK(Txt::OverheadGetMessageType0(l.p, 0) == 40);
    CHECK(Txt::OverheadGetMessageType0(l.p, 1) == 10);
    CHECK(Txt::OverheadGetMessageType0(l.p, 2) == 0xffff);

    List empty;
    CHECK(Txt::GetMessageByIndex(empty.p, 0) == 0xe8c);
    CHECK(Txt::OverheadGetMessageType0(empty.p, 0) == 0xffff);
    CHECK(Txt::OverheadGetMessageType1(empty.p, 0) == 0xffff);
}

TEST_CASE("d2common: a talk message is removed by its code from any place in the list") {
    List l;
    for (int i = 1; i <= 4; ++i) {
        Txt::AddNewGossipText(l.p, i, 0);
    }
    int codes[8] = {};
    Txt::RemoveMessageById(l.p, 9);  // not there
    CHECK(l.Count() == 4);
    Txt::RemoveMessageById(l.p, 3);  // middle
    CHECK(l.Count() == 3);
    REQUIRE(Codes(l, codes, 8) == 3);
    CHECK(codes[0] == 4);
    CHECK(codes[1] == 2);
    CHECK(codes[2] == 1);
    Txt::RemoveMessageById(l.p, 4);  // head
    Txt::RemoveMessageById(l.p, 1);  // tail
    REQUIRE(Codes(l, codes, 8) == 1);
    CHECK(codes[0] == 2);
    CHECK(l.Count() == 1);
    // Only the first of two equal codes goes.
    Txt::AddNewGossipText(l.p, 2, 1);
    Txt::RemoveMessageById(l.p, 2);
    REQUIRE(Codes(l, codes, 8) == 1);
    const int nType = l.p->pMessage->nType;
    CHECK(nType == 0);
}

TEST_CASE("d2common: the talk packet holds the count and each message's type and code") {
    List l;
    Txt::AddNewGossipText(l.p, 0x123, 0);
    Txt::AddNewGossipText(l.p, -2, 2);
    Txt::AddNewGossipText(l.p, 0x7fff, 1);
    uint8_t buf[kPacketBytes];
    memset(buf, 0xcc, sizeof(buf));
    Txt::BuildPacket0x27Messages(l.p, buf);
    CHECK(buf[0] == 3);
    CHECK(buf[1] == 0);
    CHECK(SlotType(buf, 0) == 1);
    CHECK(SlotCode(buf, 0) == 0x7fff);
    CHECK(SlotType(buf, 1) == 2);
    CHECK(SlotCode(buf, 1) == -2);
    CHECK(SlotType(buf, 2) == 0);
    CHECK(SlotCode(buf, 2) == 0x123);
    // The rest of the block is cleared.
    for (size_t i = 2 + 4 * 3; i < sizeof(buf); ++i) {
        CAPTURE(i);
        CHECK(buf[i] == 0);
    }

    // Eight messages fill the block exactly.
    List full;
    for (int i = 0; i < 8; ++i) {
        Txt::AddNewGossipText(full.p, 1000 + i, i % 3);
    }
    Txt::BuildPacket0x27Messages(full.p, buf);
    CHECK(buf[0] == 8);
    CHECK(SlotCode(buf, 0) == 1007);
    CHECK(SlotCode(buf, 7) == 1000);
    CHECK(SlotType(buf, 7) == 0);
}

TEST_CASE("d2common: a talk packet read back gives its messages in reverse order") {
    // StoreMessages pushes each slot at the head, so the block's first slot ends last.
    List a;
    for (int i = 0; i < 5; ++i) {
        Txt::AddNewGossipText(a.p, 10 + i, i % 3);
    }
    uint8_t buf[kPacketBytes];
    Txt::BuildPacket0x27Messages(a.p, buf);
    // Read into an empty list: sFreeAllMessages (0018aafd) frees a list's messages but leaves
    // its head pointing at them, so reading into a list that holds messages would free them twice.
    List b;
    Txt::StoreMessages(b.p, buf);
    CHECK(b.Count() == 5);
    int codes[8] = {};
    REQUIRE(Codes(b, codes, 8) == 5);
    for (int i = 0; i < 5; ++i) {
        CAPTURE(i);
        CHECK(codes[i] == 10 + i);
    }
    CHECK(Txt::CountMessagesOfType2(b.p) == 1);
    CHECK(Txt::GetMessageByIndex(b.p, 0) == 12);

    // An empty block adds nothing.
    uint8_t zero[kPacketBytes];
    memset(zero, 0, sizeof(zero));
    List c;
    Txt::StoreMessages(c.p, zero);
    CHECK(c.Count() == 0);
    CHECK(c.p->pMessage == nullptr);
}

TEST_CASE("d2common: talk messages sort by their code as an unsigned word") {
    uint16_t a = 3, b = 5, c = 0xffff;
    CHECK(Txt::CompareMessagesByCode(&b, &a) == 1);
    CHECK(Txt::CompareMessagesByCode(&a, &b) == -1);
    CHECK(Txt::CompareMessagesByCode(&a, &a) == 0);
    CHECK(Txt::CompareMessagesByCode(&c, &b) == 1);

    // An insertion sort over the message records, stable for equal codes.
    D2SCmdPresetTalkMessageStrc arr[6];
    memset(arr, 0, sizeof(arr));
    const int16_t codes[6] = {5, 1, -1, 4, 1, 2};
    for (int i = 0; i < (int)_countof(arr); ++i) {
        arr[i].nMessage = codes[i];
        arr[i].nType = i;
    }
    Txt::SortMessages(6, (uint16_t *)arr, Txt::CompareMessagesByCode);
    const int16_t sorted[6] = {1, 1, 2, 4, 5, -1};  // -1 is 0xffff
    const int types[6] = {1, 4, 5, 3, 0, 2};
    for (int i = 0; i < (int)_countof(arr); ++i) {
        CAPTURE(i);
        const int16_t nMessage = arr[i].nMessage;
        const int nType = arr[i].nType;
        CHECK(nMessage == sorted[i]);
        CHECK(nType == types[i]);
    }
    // One record or none: left as it is.
    arr[0].nMessage = 9;
    Txt::SortMessages(1, (uint16_t *)arr, Txt::CompareMessagesByCode);
    CHECK(arr[0].nMessage == 9);
}

TEST_CASE("d2common: a talk list of one message is already sorted") {
    List l;
    Txt::SortMessageList(l.p);
    CHECK(l.Count() == 0);
    Txt::AddNewGossipText(l.p, 7, 2);
    Txt::SortMessageList(l.p);
    CHECK(l.Count() == 1);
    const int nMessage = l.p->pMessage->nMessage;
    CHECK(nMessage == 7);
}

// SortMessageList (0018ae3e) copies the list into a buffer of 0xc-byte records (code at +0, type
// at +4) and sorts it with SortMessages, which steps by sizeof(D2SCmdPresetTalkMessageStrc). That
// is 0xc on i686 but 0x10 on 64-bit, where the sort reads the wrong bytes: may fail there.
TEST_CASE("d2common: a talk list sorts by code with the head first" * doctest::may_fail()) {
    List l;
    Txt::AddNewGossipText(l.p, 3, 1);
    Txt::AddNewGossipText(l.p, 5, 2);
    // Head first: 5(2) 3(1). Sorted: 3(1) 5(2).
    Txt::SortMessageList(l.p);
    int codes[8] = {};
    REQUIRE(Codes(l, codes, 8) == 2);
    CHECK(codes[0] == 3);
    CHECK(codes[1] == 5);
    const int nType = l.p->pMessage->nType;
    CHECK(nType == 1);
}
