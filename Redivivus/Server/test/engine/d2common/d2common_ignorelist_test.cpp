// Redivivus' own code, not recovered from any Blizzard binary.
//
// D2Common's chat ignore list (Chat/Ignorelist.cpp) and its Storm hash tables of strings
// (Drlg/stpl_StringEntryNode.cpp): the name pattern helpers, ignored names and accounts, account
// to character mappings, the tables growing past their first four slots, the list primitives on
// the table's full list, and the ignore file written, appended and read back. Each case makes
// its own IgnoreList, emptied and pointed at a file the case owns in the system temporary folder
// (GetTempPathA), or at that folder, which cannot be written. Pure: no tables.
#include "Source/globals/globals.h"
#include "Source/Storm/Storm.h"
#include "Source/Storm/H/stpl.h"
#include "Source/D2Common/Chat/Ignorelist.h"
#include "Source/D2Common/Chat/Ignorelist/IgnoreList.h"
#include "Source/D2Common/Chat/Ignorelist/StringEntryNode.h"
#include "Source/D2Common/Chat/Ignorelist/MappingEntryNode.h"
#include "Source/StormMac/Win32Posix/Win32PosixKernel.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <new>
#include <string>

// Out-of-line COMDAT copies in stpl_StringEntryNode.cpp that no header declares.
::StringEntryNode * __fastcall GameNext5(TSHashTable<::StringEntryNode, ::HASHKEY_STRI> * pTable);
StormLinkedListStrc * __fastcall Constructor3(StormLinkedListStrc * pList);

namespace Ign = D2Common::Chat::Ignorelist;
namespace IgnList = D2Common::Chat::Ignorelist::IgnoreList;

namespace {

typedef TSHashTable<::StringEntryNode, ::HASHKEY_STRI> StringTable;
typedef TSExplicitList<::StringEntryNode, -572662307> StringList;

std::string TempDir() {
    char szDir[512];
    const DWORD nDir = GetTempPathA(sizeof(szDir), szDir);
    if (nDir == 0 || nDir >= sizeof(szDir)) {
        return std::string();
    }
    return std::string(szDir);
}

// An ignore list with nothing in it, persistent, whose file is szPath (by default the temporary
// folder itself, which no file can be written to).
struct List {
    ::IgnoreList * p;
    explicit List(const std::string & sPath = std::string()) {
        // Made as GetIgnorelist makes it: its operator delete frees through Storm.
        p = ::new (Storm::Source::SMem::SMemAlloc(sizeof(::IgnoreList), __FILE__, __LINE__, 0)) ::IgnoreList;
        p->tIgnoredPatterns.Clear();
        p->tIgnoredAccounts.Clear();
        p->ClearAccountMappings();
        p->nPersistentIgnore = 1;
        std::string s = sPath.empty() ? TempDir() : sPath;
        snprintf(p->szIgnoreFilePath, sizeof(p->szIgnoreFilePath), "%s", s.c_str());
    }
    ~List() {
        // The destructor only unlinks the accounts' nodes: free them first.
        p->tIgnoredAccounts.Clear();
        delete p;
    }
    bool Ignored(const char * sz) {
        std::string s(sz);
        return p->CheckIgnored(&s[0]) != 0;
    }
    bool AccountIgnored(const char * sz) {
        std::string s(sz);
        return p->CheckAccountNameIgnored(&s[0]) != 0;
    }
    int AddPattern(const char * sz) {
        std::string s(sz);
        return p->AddByPattern(&s[0]);
    }
    int RemovePattern(const char * sz) {
        std::string s(sz);
        return p->RemoveByPattern(&s[0]);
    }
    int AddAccount(const char * sz) {
        std::string s(sz);
        return p->AddByAccountName(&s[0]);
    }
    int RemoveAccount(const char * sz) {
        std::string s(sz);
        return p->RemoveByAccountName(&s[0]);
    }
    BOOL Map(const char * sz) {
        std::string s(sz);
        return p->AddAccountMapping(&s[0], (int32_t)s.size() + 1);
    }
    std::string Mapped(const char * sz) {
        std::string s(sz);
        char szOut[64];
        memset(szOut, 0, sizeof(szOut));
        strcpy(szOut, "unset");
        if (!p->GetMappedValue(&s[0], szOut, sizeof(szOut))) {
            return "<none>";
        }
        return szOut;
    }
};

// The keys of a table's full list, in order, joined by '|'.
std::string Keys(StringTable * t) {
    std::string s;
    int nGuard = 0;
    for (::StringEntryNode * n = GameNext5(t); n && nGuard < 1000; n = t->Next(n), ++nGuard) {
        if (!s.empty()) {
            s += '|';
        }
        s += n->m_key.szString;
    }
    return s;
}

::StringEntryNode * Find(StringTable * t, const char * sz) {
    std::string s(sz);
    return t->Ptr2(&s[0]);
}

std::string Prefix(const char * szText, int32_t nBufLen) {
    std::string s(szText);
    char buf[256];
    memset(buf, 'x', sizeof(buf));
    Ign::ExtractPrefix(nullptr, &s[0], buf, nBufLen);
    return buf;
}

std::string Suffix(const char * szText) {
    std::string s(szText);
    char buf[256];
    memset(buf, 0, sizeof(buf));
    Ign::ExtractSuffix(nullptr, &s[0], buf, sizeof(buf));
    return buf;
}

std::string Parsed(const char * szText, int32_t nBufLen) {
    std::string s(szText);
    char buf[256];
    memset(buf, 'x', sizeof(buf));
    Ign::ParsePattern(nullptr, &s[0], buf, nBufLen);
    return buf;
}

}  // namespace

TEST_CASE("d2common: an ignore pattern is the part of a name before or from its star") {
    // The prefix stops at the star, after 17 characters, or one short of the buffer.
    CHECK(Prefix("Bob*Acct", 256) == "Bob");
    CHECK(Prefix("Bob", 256) == "Bob");
    CHECK(Prefix("*Acct", 256) == "");
    CHECK(Prefix("abcdefghijklmnopqrstuvwxyz", 256) == "abcdefghijklmnopq");
    CHECK(Prefix("Bobby", 4) == "Bob");
    // The suffix starts at the star; without one the buffer is not written.
    CHECK(Suffix("Bob*Acct") == "*Acct");
    CHECK(Suffix("*Acct") == "*Acct");
    CHECK(Suffix("*abcdefghijklmnopqrstuvwxyz") == "*abcdefghijklmnop");
    std::string s("Bob");
    char buf[8];
    memset(buf, 'y', sizeof(buf));
    Ign::ExtractSuffix(nullptr, &s[0], buf, sizeof(buf));
    CHECK(buf[0] == 'y');
    // The pattern of a name is its suffix when it has one, else its prefix.
    CHECK(Parsed("Bob*Acct", 256) == "*Acct");
    CHECK(Parsed("Bob", 256) == "Bob");
    CHECK(Parsed("", 256) == "");
    CHECK(Parsed("Bobby", 3) == "Bo");
}

TEST_CASE("d2common: an ignored name or account pattern silences the names that carry it") {
    List l;
    CHECK(l.AddPattern("Bob") == 1);
    CHECK(l.Ignored("Bob"));
    CHECK(l.Ignored("BOB"));  // the keys hash and compare without case
    CHECK(l.Ignored("Bob*Acct"));
    CHECK_FALSE(l.Ignored("Bobby"));
    CHECK_FALSE(l.Ignored("Jim*Acct"));
    // A name with a star adds its account part.
    CHECK(l.AddPattern("Jim*Acct") == 1);
    CHECK(Keys(&l.p->tIgnoredPatterns) == "Bob|*Acct");
    CHECK(l.Ignored("Ann*acct"));
    CHECK_FALSE(l.Ignored("Ann*Other"));
    // Adding again keeps one copy and still answers 1.
    CHECK(l.AddPattern("bob") == 1);
    CHECK(Keys(&l.p->tIgnoredPatterns) == "Bob|*Acct");
    // Removal by the same pattern.
    CHECK(l.RemovePattern("BOB") == 1);
    CHECK(l.RemovePattern("Bob") == 0);
    CHECK_FALSE(l.Ignored("Bob"));
    CHECK(l.RemovePattern("Kim*ACCT") == 1);
    CHECK(Keys(&l.p->tIgnoredPatterns) == "");
    CHECK_FALSE(l.Ignored("Ann*Acct"));
    // Nothing to add, check or remove.
    CHECK(l.AddPattern("") == 0);
    CHECK(l.p->AddByPattern(nullptr) == 0);
    CHECK(l.p->CheckIgnored(nullptr) == 0);
    CHECK_FALSE(l.Ignored(""));
    CHECK(l.RemovePattern("") == 0);
    CHECK(l.p->RemoveByPattern(nullptr) == 0);
}

TEST_CASE("d2common: an ignored account matches as a substring without case") {
    List l;
    CHECK(l.AddAccount("Acct") == 1);
    CHECK(l.AddAccount("ACCT") == 1);  // already there
    CHECK(Keys(&l.p->tIgnoredAccounts) == "Acct");
    CHECK(l.AccountIgnored("acct"));
    CHECK(l.AccountIgnored("xxACCTyy"));
    CHECK_FALSE(l.AccountIgnored("acc"));
    CHECK(l.AddAccount("Zed") == 1);
    CHECK(l.AccountIgnored("blitzed"));
    CHECK(l.RemoveAccount("acct") == 1);
    CHECK(l.RemoveAccount("acct") == 0);
    CHECK_FALSE(l.AccountIgnored("Acct"));
    CHECK(l.AccountIgnored("Zed"));
    CHECK(l.AddAccount("") == 0);
    CHECK(l.p->AddByAccountName(nullptr) == 0);
    CHECK(l.RemoveAccount("") == 0);
    CHECK_FALSE(l.AccountIgnored(""));
    CHECK(l.p->CheckAccountNameIgnored(nullptr) == 0);
}

TEST_CASE("d2common: an account maps to the star pattern of its character") {
    List l;
    // "Account(Character)": the account is the text before '(', the character the text in the
    // parentheses; the value kept is "*" and the character.
    CHECK(l.Map("Acct(Bob)"));
    CHECK(l.Mapped("acct") == "*Bob");
    CHECK(l.Mapped("Other") == "<none>");
    // Mapped again: the new value replaces the old.
    CHECK(l.Map("Acct(Jim)"));
    CHECK(l.Mapped("ACCT") == "*Jim");
    // No parentheses, no closing one within the length, or nothing: not mapped.
    CHECK_FALSE(l.Map("NoParens"));
    std::string s("Ann(Kim)");
    CHECK_FALSE(l.p->AddAccountMapping(&s[0], 6));
    CHECK(l.Mapped("Ann") == "<none>");
    CHECK_FALSE(l.Map(""));
    CHECK_FALSE(l.p->AddAccountMapping(nullptr, 8));
    // A name whose prefix is a mapped account is checked by the mapped pattern.
    CHECK_FALSE(l.Ignored("Acct"));
    CHECK(l.AddPattern("x*Jim") == 1);
    CHECK(l.Ignored("Acct"));
    CHECK(l.Ignored("acct*whatever"));
    l.p->ClearAccountMappings();
    CHECK(l.Mapped("Acct") == "<none>");
    CHECK_FALSE(l.Ignored("Acct"));
}

TEST_CASE("d2common: an ignore list that is not persistent ignores nobody") {
    List l;
    CHECK(l.AddPattern("Bob") == 1);
    CHECK(l.AddAccount("Acct") == 1);
    CHECK(l.Map("Acct(Bob)"));
    l.p->nPersistentIgnore = 0;
    CHECK(l.p->GetPersistentSetting() == 0);
    CHECK_FALSE(l.Ignored("Bob"));
    CHECK_FALSE(l.AccountIgnored("Acct"));
    CHECK(l.AddPattern("Jim") == 0);
    CHECK(l.AddAccount("Other") == 0);
    CHECK(l.RemovePattern("Bob") == 0);
    CHECK(l.RemoveAccount("Acct") == 0);
    CHECK_FALSE(l.Map("Ann(Kim)"));
    std::string s("line");
    CHECK(IgnList::AppendLineToFile(l.p, &s[0]) == 0);
    l.p->nPersistentIgnore = 1;
    CHECK(l.p->GetPersistentSetting() == 1);
    CHECK(Keys(&l.p->tIgnoredPatterns) == "Bob");
    CHECK(Keys(&l.p->tIgnoredAccounts) == "Acct");
    CHECK(l.Ignored("Bob"));
}

TEST_CASE("d2common: the ignore tables grow past four slots and keep every key") {
    // MonitorFullness grows the slot array (doubling it) once a chain is long enough; with 120
    // keys in 4 slots it must. Every key stays findable and the full list keeps insertion order.
    List l;
    StringTable * t = &l.p->tIgnoredPatterns;
    const uint32_t nMask0 = t->nSlotMask;
    CHECK(nMask0 == 3);
    std::string sExpected;
    for (int i = 0; i < 120; ++i) {
        char sz[16];
        snprintf(sz, sizeof(sz), "name%d", i);
        REQUIRE(l.AddPattern(sz) == 1);
        if (i) {
            sExpected += '|';
        }
        sExpected += sz;
    }
    const uint32_t nMask = t->nSlotMask;
    CHECK(nMask > 3);
    CHECK((nMask & (nMask + 1)) == 0);
    const uint32_t nSlots = t->tSlotListArray.m_count;
    CHECK(nSlots == nMask + 1);
    CHECK(Keys(t) == sExpected);
    for (int i = 0; i < 120; ++i) {
        char sz[16];
        snprintf(sz, sizeof(sz), "NAME%d", i);
        CAPTURE(i);
        CHECK(l.Ignored(sz));
    }
    // Every node sits in the slot its hash picks.
    for (::StringEntryNode * n = GameNext5(t); n; n = t->Next(n)) {
        CHECK(Find(t, n->m_key.szString) == n);
    }
    // Removing the even ones leaves the odd ones.
    for (int i = 0; i < 120; i += 2) {
        char sz[16];
        snprintf(sz, sizeof(sz), "name%d", i);
        CHECK(l.RemovePattern(sz) == 1);
    }
    CHECK_FALSE(l.Ignored("name10"));
    CHECK(l.Ignored("name11"));

    // The mapping table grows the same way.
    for (int i = 0; i < 60; ++i) {
        char sz[32];
        snprintf(sz, sizeof(sz), "acct%d(char%d)", i, i);
        REQUIRE(l.Map(sz));
    }
    const uint32_t nMapMask = l.p->tAccountMappings.nSlotMask;
    CHECK(nMapMask > 3);
    CHECK(l.Mapped("acct0") == "*char0");
    CHECK(l.Mapped("ACCT59") == "*char59");
    CHECK(l.Mapped("acct60") == "<none>");
}

TEST_CASE("d2common: the string table's full list links, unlinks and walks its nodes") {
    List l;
    StringTable * t = &l.p->tIgnoredPatterns;
    REQUIRE(l.AddPattern("a") == 1);
    REQUIRE(l.AddPattern("b") == 1);
    REQUIRE(l.AddPattern("c") == 1);
    ::StringEntryNode * a = Find(t, "a");
    ::StringEntryNode * b = Find(t, "b");
    ::StringEntryNode * c = Find(t, "c");
    REQUIRE(a);
    REQUIRE(b);
    REQUIRE(c);
    StringList * pFull = &t->tFullList;
    const int nOffset = pFull->m_linkoffset;
    CHECK(nOffset == (int)offsetof(::StringEntryNode, m_linktofull));
    // A node's link is at the list's offset; no node is the terminator.
    CHECK(pFull->Link(a) == &a->m_linktofull);
    CHECK(pFull->Link(nullptr) == &pFull->m_terminator);
    CHECK(pFull->Next(a) == b);
    CHECK(pFull->Next(c) == nullptr);
    CHECK(pFull->RawNext(a) == b);
    CHECK((intptr_t)pFull->RawNext(c) <= 0);  // the terminator, complemented
    CHECK(pFull->Next(nullptr) == a);

    pFull->UnlinkNode(b);
    CHECK(Keys(t) == "a|c");
    pFull->UnlinkNode(b);  // not linked: nothing
    CHECK(Keys(t) == "a|c");
    // Type 1 links after the node given (after the terminator: first); other types before it
    // (before the terminator: last).
    pFull->LinkNode(b, 1, a);
    CHECK(Keys(t) == "a|b|c");
    pFull->LinkNode(c, 1, nullptr);
    CHECK(Keys(t) == "c|a|b");
    pFull->LinkNode(c, 2, nullptr);
    CHECK(Keys(t) == "a|b|c");
    pFull->LinkNode(a, 2, c);
    CHECK(Keys(t) == "b|a|c");

    // Delete frees the node from both lists; DeleteNode answers the next one.
    t->Delete(a);
    CHECK(Keys(t) == "b|c");
    CHECK(Find(t, "a") == nullptr);
    CHECK(t->DeleteNode(b) == c);
    CHECK(Keys(t) == "c");
    CHECK(Find(t, "b") == nullptr);
    CHECK(pFull->DeleteNode(c) == nullptr);
    CHECK(Keys(t) == "");
    CHECK(GameNext5(t) == nullptr);
    CHECK(Find(t, "c") == nullptr);
}

TEST_CASE("d2common: an emptied string table can be destroyed") {
    List l;
    StringTable * t = &l.p->tIgnoredPatterns;
    REQUIRE(l.AddPattern("a") == 1);
    REQUIRE(l.AddPattern("b") == 1);
    t->Clear();
    CHECK(Keys(t) == "");
    CHECK_FALSE(l.Ignored("a"));
    t->Destroy();
    const uint32_t nMask = t->nSlotMask;
    const uint32_t nCount = t->tSlotListArray.m_count;
    const uint32_t nAlloc = t->tSlotListArray.m_alloc;
    CHECK(nMask == 0);
    CHECK(nCount == 0);
    CHECK(nAlloc == 0);
    CHECK(t->tSlotListArray.m_data == nullptr);
}

TEST_CASE("d2common: the Storm list helpers set up empty lists") {
    // An empty list's terminator points back at itself and its next is the complement of its
    // own address.
    StormLinkedListStrc tList;
    memset(&tList, 0x55, sizeof(tList));
    CHECK(Constructor3(&tList) == &tList);
    CHECK(tList.nLinkOffset == 0);
    CHECK(tList.head.pPrevLink == &tList.head);
    CHECK(tList.head.pNext == (intptr_t)~(uintptr_t)&tList.head);
    CHECK(Ign::RawNext(&tList.head) == (uintptr_t)tList.head.pNext);

    StringList src;
    memset(&src, 0, sizeof(src));
    src.m_linkoffset = 12;
    StringList dst;
    memset(&dst, 0x55, sizeof(dst));
    CHECK(CopyConstructor2(&dst, &src) == &dst);
    CHECK(dst.m_linkoffset == 12);
    CHECK(dst.m_terminator.m_prevlink == &dst.m_terminator);
    CHECK(dst.m_terminator.m_next == (intptr_t)~(uintptr_t)&dst.m_terminator);
    StringList dst2;
    memset(&dst2, 0x55, sizeof(dst2));
    src.m_linkoffset = 20;
    dst2.Assign(&src);
    CHECK(dst2.m_linkoffset == 20);
    CHECK(dst2.m_terminator.m_prevlink == &dst2.m_terminator);
    CHECK(dst2.m_terminator.m_next == (intptr_t)~(uintptr_t)&dst2.m_terminator);
    StringList dst3;
    memset(&dst3, 0x55, sizeof(dst3));
    dst3.Constructor2();
    CHECK(dst3.m_linkoffset == -0x22222223);
    CHECK(dst3.m_terminator.m_prevlink == &dst3.m_terminator);

    // The slot array rounds counts up to its chunk.
    typedef TSGrowableArray<StringList> SlotArray;
    CHECK(SlotArray::RoundToMultiple(7, 4) == 8u);
    CHECK(SlotArray::RoundToMultiple(8, 4) == 8u);
    CHECK(SlotArray::RoundToMultiple(0, 4) == 0u);
    CHECK(SlotArray::RoundToMultiple(9, 8) == 16u);
}

TEST_CASE("d2common: the ignore file is appended to, rewritten and read back") {
    const std::string sDir = TempDir();
    if (sDir.empty()) {
        MESSAGE("no temporary folder");
        return;
    }
    const std::string sPath = sDir + "rd_d2common_ignorelist_test.txt";
    DeleteFileA(sPath.c_str());
    {
        List l(sPath);
        // Each add appends a line: a pattern as it is, an account after '!'.
        CHECK(l.AddPattern("Bob") == 1);
        CHECK(l.AddPattern("Jim*Acct") == 1);
        CHECK(l.AddAccount("Zed") == 1);
        CHECK(l.AddPattern("!") == 1);  // a lone '!' is a pattern
        List r(sPath);
        IgnList::LoadFromFile(r.p);
        CHECK(Keys(&r.p->tIgnoredPatterns) == "Bob|*Acct|!");
        CHECK(Keys(&r.p->tIgnoredAccounts) == "Zed");
        // A removal rewrites the file: the patterns, then the accounts.
        CHECK(l.RemovePattern("Bob") == 1);
        List r2(sPath);
        IgnList::LoadFromFile(r2.p);
        CHECK(Keys(&r2.p->tIgnoredPatterns) == "*Acct|!");
        CHECK(Keys(&r2.p->tIgnoredAccounts) == "Zed");
        CHECK(r2.AccountIgnored("zed"));
        CHECK(l.RemoveAccount("Zed") == 1);
        CHECK(IgnList::SaveToFile(l.p) == 1);
        List r3(sPath);
        IgnList::LoadFromFile(r3.p);
        CHECK(Keys(&r3.p->tIgnoredAccounts) == "");
        CHECK(Keys(&r3.p->tIgnoredPatterns) == "*Acct|!");
        std::string sLine("Kim");
        CHECK(IgnList::AppendLineToFile(l.p, &sLine[0]) == 1);
        std::string sEmpty("");
        CHECK(IgnList::AppendLineToFile(l.p, &sEmpty[0]) == 0);
        CHECK(IgnList::AppendLineToFile(l.p, nullptr) == 0);
        List r4(sPath);
        IgnList::LoadFromFile(r4.p);
        CHECK(Keys(&r4.p->tIgnoredPatterns) == "*Acct|!|Kim");
    }
    DeleteFileA(sPath.c_str());
    // A file that cannot be opened: nothing written, nothing read.
    List l;
    CHECK(IgnList::SaveToFile(l.p) == 0);
    std::string sLine("Kim");
    CHECK(IgnList::AppendLineToFile(l.p, &sLine[0]) == 0);
    IgnList::LoadFromFile(l.p);
    CHECK(Keys(&l.p->tIgnoredPatterns) == "");
}

TEST_CASE("d2common: the global ignore list is made once and freed at shutdown") {
    ::IgnoreList * p = Ign::GetIgnorelist();
    REQUIRE(p != nullptr);
    CHECK(Ign::GetIgnorelist() == p);
    Ign::Shutdown();
    Ign::InitIgnorelist();
    ::IgnoreList * q = Ign::GetIgnorelist();
    CHECK(q != nullptr);
    CHECK(Ign::GetIgnorelist() == q);
    Ign::Shutdown();
}

namespace {

// An empty list points its terminator back at itself.
template<class L>
bool EmptyList(L * p) {
    return p->m_terminator.m_prevlink == &p->m_terminator &&
           p->m_terminator.m_next == (intptr_t)~(uintptr_t)&p->m_terminator;
}

// The slot array's growth: Reserve rounds up to a power-of-two chunk below the array's chunk
// size, SetCount builds and tears down empty lists, and a growth that cannot stay in place
// copies each list so it points at its own new terminator. Clear frees it all.
template<class L>
void GrowSlotArray() {
    typedef TSGrowableArray<L> Arr;
    Arr * a = (Arr *)calloc(1, sizeof(Arr));
    REQUIRE(a);
    // 5 elements: CalcChunkSize(5) keeps the top bit, 4; rounded up, 8.
    a->Reserve(5, 1);
    uint32_t nAlloc = a->m_alloc;
    uint32_t nCount = a->m_count;
    CHECK(nAlloc == 8u);
    CHECK(nCount == 0u);
    a->Reserve(3, 0);  // fits
    nAlloc = a->m_alloc;
    CHECK(nAlloc == 8u);
    SetCount2(a, 3);
    nCount = a->m_count;
    CHECK(nCount == 3u);
    for (uint32_t i = 0; i < 3; ++i) {
        CAPTURE(i);
        CHECK(EmptyList(&a->m_data[i]));
        const int nOffset = a->m_data[i].m_linkoffset;
        CHECK(nOffset == -572662307);
    }
    a->SetCount(1);
    nCount = a->m_count;
    CHECK(nCount == 1u);
    a->m_data[0].m_linkoffset = 8;
    a->SetCount(40);
    nAlloc = a->m_alloc;
    nCount = a->m_count;
    CHECK(nAlloc >= 40u);
    CHECK(nCount == 40u);
    const int nOffset0 = a->m_data[0].m_linkoffset;
    CHECK(nOffset0 == 8);
    for (uint32_t i = 0; i < 40; ++i) {
        CAPTURE(i);
        CHECK(EmptyList(&a->m_data[i]));
    }
    a->Clear();
    nAlloc = a->m_alloc;
    nCount = a->m_count;
    CHECK(nAlloc == 0u);
    CHECK(nCount == 0u);
    CHECK(a->m_data == nullptr);
    free(a);
}

template<class L>
void TearDownEmptyLists() {
    // The orphan destructors and the scalar deleting destructor (without freeing) take an empty
    // list's terminator out of itself.
    L * l = (L *)calloc(1, sizeof(L));
    REQUIRE(l);
    CopyConstructor2(l, l);
    REQUIRE(EmptyList(l));
    Destructor2(l);
    CHECK(l->m_terminator.m_prevlink == nullptr);
    CHECK(l->m_terminator.m_next == 0);
    CopyConstructor2(l, l);
    Destructor4(l);
    CHECK(l->m_terminator.m_prevlink == nullptr);
    CopyConstructor2(l, l);
    CHECK(l->ScalarDeletingDestructor(0) == l);
    CHECK(l->m_terminator.m_prevlink == nullptr);
    CHECK(l->m_terminator.m_next == 0);
    free(l);
}

}  // namespace

TEST_CASE("d2common: the ignore tables' slot arrays grow, shrink and clear") {
    GrowSlotArray<StringList>();
    GrowSlotArray<TSExplicitList<::MappingEntryNode, -572662307> >();
}

TEST_CASE("d2common: the ignore tables' list copies tear an empty list down") {
    TearDownEmptyLists<StringList>();
    TearDownEmptyLists<TSExplicitList<::MappingEntryNode, -572662307> >();
}

TEST_CASE("d2common: a cleared string table only unlinks its nodes when asked to") {
    List l;
    StringTable * t = &l.p->tIgnoredPatterns;
    REQUIRE(l.AddPattern("a") == 1);
    REQUIRE(l.AddPattern("b") == 1);
    ::StringEntryNode * a = Find(t, "a");
    ::StringEntryNode * b = Find(t, "b");
    REQUIRE(a);
    REQUIRE(b);
    t->InternalClear(1);
    CHECK(Keys(t) == "");
    CHECK(Find(t, "a") == nullptr);
    // The nodes are still there, out of both lists: the case frees them.
    CHECK(a->m_linktoslot.m_prevlink == nullptr);
    CHECK(a->m_linktofull.m_prevlink == nullptr);
    CHECK(std::string(b->m_key.szString) == "b");
    t->InternalDelete(a);
    t->InternalDelete(b);

    // A mapping deleted from the mappings' full list takes its value with it.
    REQUIRE(l.Map("Acct(Bob)"));
    REQUIRE(l.Map("Other(Jim)"));
    std::string s("acct");
    ::MappingEntryNode * m = l.p->tAccountMappings.Ptr2(&s[0]);
    REQUIRE(m);
    ::MappingEntryNode * pNext = l.p->tAccountMappings.tFullList.DeleteNode(m);
    std::string sNext("other");
    CHECK(pNext == l.p->tAccountMappings.Ptr2(&sNext[0]));
    CHECK(l.Mapped("Acct") == "<none>");
    CHECK(l.Mapped("Other") == "*Jim");
}
