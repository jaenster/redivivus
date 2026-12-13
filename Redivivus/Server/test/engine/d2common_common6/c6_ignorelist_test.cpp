// Redivivus' own code, not recovered from any Blizzard binary.
//
// D2Common's chat ignore list (Chat/Ignorelist.cpp), the Storm template copies it carries that
// the other ignore-list cases leave alone: NewNode on the tables' full lists, the mapping table
// cleared by unlinking and destroyed, an empty mapping list set up by Constructor3, the slot
// arrays and lists deleted from the heap, and the name check by pattern. Pure: no tables.
#include "Source/globals/globals.h"
#include "Source/Storm/Storm.h"
#include "Source/Storm/H/stpl.h"
#include "Source/D2Common/Chat/Ignorelist.h"
#include "Source/D2Common/Chat/Ignorelist/IgnoreList.h"
#include "Source/D2Common/Chat/Ignorelist/StringEntryNode.h"
#include "Source/D2Common/Chat/Ignorelist/MappingEntryNode.h"
#include "Source/StormMac/Win32Posix/Win32PosixKernel.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <new>
#include <string>

// Out-of-line copies in Chat/Ignorelist.cpp that no header declares.
::HASHKEY_STRI * __thiscall Constructor4(::HASHKEY_STRI * pThis);
::HASHKEY_STRI * __thiscall Constructor5(::HASHKEY_STRI * pThis);
void __thiscall DestructorThunk(TSGrowableArray<TSExplicitList<::StringEntryNode, -572662307> > * pThis);
void __thiscall DestructorThunk(TSGrowableArray<TSExplicitList<::MappingEntryNode, -572662307> > * pThis);

namespace c6_ignorelist {

namespace IgnList = D2Common::Chat::Ignorelist::IgnoreList;

typedef TSExplicitList<::StringEntryNode, -572662307> StrList;
typedef TSExplicitList<::MappingEntryNode, -572662307> MapList;

// An empty, persistent ignore list whose file is the temporary folder (never written).
struct Owned {
    ::IgnoreList * p;
    Owned() {
        p = ::new (Storm::Source::SMem::SMemAlloc(sizeof(::IgnoreList), __FILE__, __LINE__, 0)) ::IgnoreList;
        p->tIgnoredPatterns.Clear();
        p->tIgnoredAccounts.Clear();
        p->ClearAccountMappings();
        p->nPersistentIgnore = 1;
        char szDir[260];
        DWORD n = GetTempPathA(sizeof(szDir), szDir);
        if (n == 0 || n >= sizeof(szDir)) {
            szDir[0] = '\0';
        }
        snprintf(p->szIgnoreFilePath, sizeof(p->szIgnoreFilePath), "%s", szDir);
    }
    ~Owned() {
        p->tIgnoredAccounts.Clear();
        delete p;
    }
    BOOL Map(const char * sz) {
        std::string s(sz);
        return p->AddAccountMapping(&s[0], (int32_t)s.size() + 1);
    }
    ::MappingEntryNode * Mapping(const char * sz) {
        std::string s(sz);
        return p->tAccountMappings.Ptr2(&s[0]);
    }
    int AddPattern(const char * sz) {
        std::string s(sz);
        return p->AddByPattern(&s[0]);
    }
    int CharIgnored(const char * sz) {
        std::string s(sz);
        return IgnList::CheckCharNameIgnored(p, &s[0]);
    }
};

}  // namespace c6_ignorelist

using namespace c6_ignorelist;

// NewNode allocates a zeroed node; location 1 links it at the head of the list (after the
// terminator), any other non-zero location at the tail, 0 not at all (STORM.H TSList::LinkNode).
TEST_CASE("d2common: c6 ignorelist NewNode links a zeroed node at the head or tail") {
    Owned l;
    REQUIRE(l.Map("Acct(Bob)"));
    ::MappingEntryNode * pBob = l.Mapping("acct");
    REQUIRE(pBob);
    MapList & full = l.p->tAccountMappings.tFullList;

    ::MappingEntryNode * pTail = full.NewNode(2, 0, 0);
    REQUIRE(pTail);
    CHECK(pTail->m_key.szString == nullptr);
    CHECK(pTail->szMappedValue == nullptr);
    CHECK(full.Next(pBob) == pTail);
    CHECK(full.Next(pTail) == nullptr);
    ::MappingEntryNode * pHead = full.NewNode(1, 0, 0);
    REQUIRE(pHead);
    CHECK(full.Next(pHead) == pBob);
    ::MappingEntryNode * pLoose = full.NewNode(0, 0, 0);
    REQUIRE(pLoose);
    CHECK(pLoose->m_linktofull.m_prevlink == nullptr);
    CHECK(full.Next(pTail) == nullptr);
    l.p->tAccountMappings.InternalDelete(pLoose);
    CHECK(full.DeleteNode(pHead) == pBob);
    CHECK(full.DeleteNode(pTail) == nullptr);
    CHECK(l.Mapping("acct") == pBob);

    REQUIRE(l.AddPattern("zed") == 1);
    std::string sZed("zed");
    ::StringEntryNode * pZed = l.p->tIgnoredPatterns.Ptr2(&sZed[0]);
    REQUIRE(pZed);
    StrList & sfull = l.p->tIgnoredPatterns.tFullList;
    ::StringEntryNode * pNew = sfull.NewNode(2, 0, 0);
    REQUIRE(pNew);
    CHECK(pNew->m_key.szString == nullptr);
    CHECK(sfull.Next(pZed) == pNew);
    ::StringEntryNode * pFront = sfull.NewNode(1, 0, 0);
    REQUIRE(pFront);
    CHECK(sfull.Next(pFront) == pZed);
    ::StringEntryNode * pFree = sfull.NewNode(0, 0, 0);
    REQUIRE(pFree);
    CHECK(pFree->m_linktofull.m_prevlink == nullptr);
    l.p->tIgnoredPatterns.InternalDelete(pFree);
    sfull.UnlinkNode(pNew);
    sfull.UnlinkNode(pFront);
    CHECK(sfull.Next(pZed) == nullptr);
    l.p->tIgnoredPatterns.InternalDelete(pNew);
    l.p->tIgnoredPatterns.InternalDelete(pFront);
}

// InternalClear(1) takes the mappings out of every list without freeing them; Clear frees them;
// Destroy leaves a table with no slot array.
TEST_CASE("d2common: c6 ignorelist the mapping table unlinks, clears and is destroyed") {
    Owned l;
    TSHashTable<::MappingEntryNode, ::HASHKEY_STRI> & t = l.p->tAccountMappings;
    REQUIRE(l.Map("Acct(Bob)"));
    REQUIRE(l.Map("Other(Jim)"));
    ::MappingEntryNode * a = l.Mapping("acct");
    ::MappingEntryNode * b = l.Mapping("other");
    REQUIRE(a);
    REQUIRE(b);
    t.InternalClear(1);
    CHECK(l.Mapping("acct") == nullptr);
    CHECK(l.Mapping("other") == nullptr);
    CHECK(a->m_linktoslot.m_prevlink == nullptr);
    CHECK(a->m_linktofull.m_prevlink == nullptr);
    CHECK(std::string(b->szMappedValue) == "*Jim");
    t.InternalDelete(a);
    t.InternalDelete(b);

    REQUIRE(l.Map("Third(Ann)"));
    REQUIRE(l.Mapping("third"));
    t.Clear();
    CHECK(l.Mapping("third") == nullptr);
    CHECK(t.tFullList.Next(nullptr) == nullptr);

    REQUIRE(l.Map("Fourth(Ted)"));
    t.Destroy();
    CHECK(t.nSlotMask == 0u);
    CHECK(t.tSlotListArray.m_count == 0u);
    CHECK(t.tSlotListArray.m_data == nullptr);
    CHECK(t.tFullList.Next(nullptr) == nullptr);
}

// Constructor3 makes an empty mapping list: the terminator links to itself, its next is the
// complement of its own address (the "no node" marker) and the link offset is 0xDDDDDDDD.
TEST_CASE("d2common: c6 ignorelist Constructor3 sets up an empty mapping list") {
    MapList * pList = (MapList *)Storm::Source::SMem::SMemAlloc(sizeof(MapList), __FILE__, __LINE__, 0);
    REQUIRE(pList);
    pList->Constructor3();
    CHECK(pList->m_terminator.m_prevlink == &pList->m_terminator);
    CHECK(pList->m_terminator.m_next == (intptr_t)~(uintptr_t)&pList->m_terminator);
    CHECK(pList->m_linkoffset == -0x22222223);
    CHECK(pList->Next(nullptr) == nullptr);
    // The scalar deleting destructor with bit 0 frees the list through Storm.
    CHECK(pList->ScalarDeletingDestructor(1) == pList);

    StrList * pStr = (StrList *)Storm::Source::SMem::SMemAlloc(sizeof(StrList), __FILE__, __LINE__, 0);
    REQUIRE(pStr);
    pStr->Constructor2();
    CHECK(pStr->m_terminator.m_prevlink == &pStr->m_terminator);
    CHECK(pStr->ScalarDeletingDestructor(1) == pStr);
}

// A slot array on the heap: the thunks tear the lists down and free the data, the scalar
// deleting destructor with bit 0 also frees the array object.
TEST_CASE("d2common: c6 ignorelist slot arrays are torn down and deleted") {
    typedef TSGrowableArray<StrList> StrArr;
    typedef TSGrowableArray<MapList> MapArr;
    StrArr * s = (StrArr *)Storm::Source::SMem::SMemAlloc(sizeof(StrArr), __FILE__, __LINE__, 0);
    MapArr * m = (MapArr *)Storm::Source::SMem::SMemAlloc(sizeof(MapArr), __FILE__, __LINE__, 0);
    REQUIRE(s);
    REQUIRE(m);
    memset((void *)s, 0, sizeof(StrArr));
    memset((void *)m, 0, sizeof(MapArr));
    s->SetCount(6);
    m->SetCount(6);
    CHECK(s->m_count == 6u);
    CHECK(m->m_count == 6u);
    CHECK(m->m_data[5].Next(nullptr) == nullptr);
    DestructorThunk(s);
    DestructorThunk(m);
    s->m_data = nullptr;
    s->m_count = 0;
    s->m_alloc = 0;
    m->m_data = nullptr;
    m->m_count = 0;
    m->m_alloc = 0;
    s->SetCount(3);
    m->SetCount(3);
    CHECK(s->ScalarDeletingDestructor(1) == s);
    CHECK(m->ScalarDeletingDestructor(1) == m);

    // A mapping array shrunk below its count tears the dropped lists down before reallocating.
    MapArr * g = (MapArr *)calloc(1, sizeof(MapArr));
    REQUIRE(g);
    g->SetCount(5);
    g->ReallocData(2);
    CHECK(g->m_alloc == 2u);
    g->m_count = 2;
    CHECK(g->m_data[1].Next(nullptr) == nullptr);
    g->Clear();
    CHECK(g->m_data == nullptr);
    free(g);
}

// The HASHKEY_STRI constructors start with no string.
TEST_CASE("d2common: c6 ignorelist HASHKEY_STRI constructors clear the key") {
    // Raw storage: no HASHKEY_STRI constructor or destructor of our own runs on it.
    void * aStore[1];
    ::HASHKEY_STRI * k = (::HASHKEY_STRI *)aStore;
    k->szString = (char *)"x";
    CHECK(Constructor4(k) == k);
    CHECK(k->szString == nullptr);
    k->szString = (char *)"y";
    CHECK(Constructor5(k) == k);
    CHECK(k->szString == nullptr);
}

// CheckCharNameIgnored looks the whole name up among the patterns, only while the list is
// persistent, and never for an empty name.
TEST_CASE("d2common: c6 ignorelist a character name is ignored by an exact pattern") {
    Owned l;
    REQUIRE(l.AddPattern("bob") == 1);
    CHECK(l.CharIgnored("bob") == 1);
    CHECK(l.CharIgnored("BOB") == 1);   // HASHKEY_STRI compares without case
    CHECK(l.CharIgnored("bobby") == 0);
    CHECK(l.CharIgnored("") == 0);
    CHECK(IgnList::CheckCharNameIgnored(l.p, nullptr) == 0);
    l.p->nPersistentIgnore = 0;
    CHECK(l.CharIgnored("bob") == 0);
}
