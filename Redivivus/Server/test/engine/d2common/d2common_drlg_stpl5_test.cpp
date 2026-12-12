// Redivivus' own code, not recovered from any Blizzard binary.
//
// The Storm list templates instantiated for the ignore list's account mappings
// (Drlg/stpl_MappingEntryNode.cpp): an explicit list of MappingEntryNodes linked through a
// node's slot link, walked, relinked and unlinked, the hash object destructor taking a node out
// of both its lists, and the out-of-line list helpers. Pure: no tables.
#include "Source/globals/globals.h"
#include "Source/Storm/Storm.h"
#include "Source/Storm/H/stpl.h"
#include "Source/D2Common/Chat/Ignorelist/MappingEntryNode.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include <string>

// Out-of-line COMDAT copies in stpl_MappingEntryNode.cpp that no header declares.
uint8_t * __fastcall Unknown14(uint8_t * pBase, intptr_t nOffset);
StormLinkedListStrc * __fastcall Constructor2(StormLinkedListStrc * pList);

namespace {

typedef TSExplicitList<::MappingEntryNode, -572662307> MappingList;

// Byte offset of a node's slot link.
int SlotOffset(::MappingEntryNode * p) {
    return (int)((char *)&p->m_linktoslot - (char *)p);
}

int FullOffset(::MappingEntryNode * p) {
    return (int)((char *)&p->m_linktofull - (char *)p);
}

// The nodes of the list in order, by their tag (szMappedValue's first letter).
std::string Order(MappingList * l) {
    std::string s;
    int nGuard = 0;
    for (::MappingEntryNode * p = l->Next(nullptr); p && nGuard < 16; p = l->Next(p), ++nGuard) {
        s += p->szMappedValue[0];
    }
    return s;
}

}  // namespace

TEST_CASE("d2common: a mapping node list links, walks, relinks and unlinks through the slot link") {
    ::MappingEntryNode * aNodes = (::MappingEntryNode *)calloc(3, sizeof(::MappingEntryNode));
    REQUIRE(aNodes);
    char szA[] = "a";
    char szB[] = "b";
    char szC[] = "c";
    ::MappingEntryNode * a = &aNodes[0];
    ::MappingEntryNode * b = &aNodes[1];
    ::MappingEntryNode * c = &aNodes[2];
    a->szMappedValue = szA;
    b->szMappedValue = szB;
    c->szMappedValue = szC;
    const int nOffset = SlotOffset(a);

    // Assign gives an empty list the source's link offset: the terminator links to itself and
    // its next is the complement of its own address.
    MappingList src;
    memset(&src, 0, sizeof(src));
    src.m_linkoffset = nOffset;
    MappingList l;
    memset(&l, 0x55, sizeof(l));
    l.Assign(&src);
    const int nListOffset = l.m_linkoffset;
    CHECK(nListOffset == nOffset);
    CHECK(l.m_terminator.m_prevlink == &l.m_terminator);
    CHECK(l.m_terminator.m_next == (intptr_t)~(uintptr_t)&l.m_terminator);
    CHECK(l.Next(nullptr) == nullptr);
    CHECK(l.Link(nullptr) == &l.m_terminator);
    CHECK(l.Link(a) == &a->m_linktoslot);

    // Types other than 1 link before the node given (before the terminator: last); type 1 after
    // it (after the terminator: first).
    l.LinkNode(a, 2, nullptr);
    l.LinkNode(b, 2, nullptr);
    CHECK(Order(&l) == "ab");
    l.LinkNode(c, 1, nullptr);
    CHECK(Order(&l) == "cab");
    CHECK(l.RawNext(c) == a);
    CHECK(l.RawNext(a) == b);
    CHECK((intptr_t)l.RawNext(b) <= 0);  // the terminator, complemented
    CHECK(l.Next(b) == nullptr);
    // Relinking moves a linked node.
    l.LinkNode(c, 1, a);
    CHECK(Order(&l) == "acb");
    l.LinkNode(b, 2, a);
    CHECK(Order(&l) == "bac");
    l.UnlinkNode(a);
    CHECK(Order(&l) == "bc");
    CHECK(a->m_linktoslot.m_prevlink == nullptr);
    CHECK(a->m_linktoslot.m_next == 0);
    l.UnlinkNode(a);  // not linked: nothing
    CHECK(Order(&l) == "bc");
    l.UnlinkAll();
    CHECK(Order(&l) == "");
    CHECK(l.m_terminator.m_prevlink == &l.m_terminator);
    free(aNodes);
}

TEST_CASE("d2common: a mapping hash object's destructor leaves both of its lists") {
    ::MappingEntryNode * aNodes = (::MappingEntryNode *)calloc(3, sizeof(::MappingEntryNode));
    REQUIRE(aNodes);
    char szA[] = "a";
    char szB[] = "b";
    char szC[] = "c";
    aNodes[0].szMappedValue = szA;
    aNodes[1].szMappedValue = szB;
    aNodes[2].szMappedValue = szC;
    MappingList src;
    memset(&src, 0, sizeof(src));
    src.m_linkoffset = SlotOffset(&aNodes[0]);
    MappingList slots;
    slots.Assign(&src);
    src.m_linkoffset = FullOffset(&aNodes[0]);
    MappingList full;
    full.Assign(&src);
    for (int i = 0; i < 3; ++i) {
        slots.LinkNode(&aNodes[i], 2, nullptr);
        full.LinkNode(&aNodes[i], 2, nullptr);
    }
    CHECK(Order(&slots) == "abc");
    CHECK(Order(&full) == "abc");
    // No key string to free; the node comes out of the slot and the full list.
    aNodes[1].Destructor();
    CHECK(Order(&slots) == "ac");
    CHECK(Order(&full) == "ac");
    CHECK(aNodes[1].m_linktoslot.m_prevlink == nullptr);
    CHECK(aNodes[1].m_linktofull.m_prevlink == nullptr);
    // A node in no list is left as it is.
    aNodes[1].Destructor();
    CHECK(Order(&slots) == "ac");
    slots.UnlinkAll();
    full.UnlinkAll();
    free(aNodes);
}

TEST_CASE("d2common: the mapping list helpers round, offset and set up an empty list") {
    typedef TSGrowableArray<MappingList> SlotArray;
    CHECK(SlotArray::RoundToMultiple(7, 4) == 8u);
    CHECK(SlotArray::RoundToMultiple(8, 4) == 8u);
    CHECK(SlotArray::RoundToMultiple(0, 4) == 0u);
    CHECK(SlotArray::RoundToMultiple(17, 16) == 32u);
    uint8_t aBytes[16];
    CHECK(Unknown14(aBytes, 5) == aBytes + 5);
    CHECK(Unknown14(aBytes + 8, -8) == aBytes);
    StormLinkedListStrc tList;
    memset(&tList, 0x55, sizeof(tList));
    CHECK(Constructor2(&tList) == &tList);
    CHECK(tList.nLinkOffset == 0);
    CHECK(tList.head.pPrevLink == &tList.head);
    CHECK(tList.head.pNext == (intptr_t)~(uintptr_t)&tList.head);
}
