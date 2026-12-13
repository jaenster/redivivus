// Redivivus' own code, not recovered from any Blizzard binary.
//
// The out-of-line STORM.H helpers SFILE.CPP carries for its archive records that the storm2 list
// cases do not reach: the eleven TSLink::Unlink copies on archive records (CloseAllOpenFiles1*),
// the archive record's unlink-and-delete wrappers, its reference count, the list and link
// constructors, the four-dword copy helpers and the null-link fallbacks. Each runs against the
// list model of storm2/storm_lists_test.cpp: a link is {prev link, next item}, the end of the
// list is ~&terminator, and unlinking joins the neighbours and clears the node's link.
#include "Source/Storm/Source/SFile.h"
#include "Source/Storm/Source/SErr.h"
#include "Source/Storm/Source/SMem.h"
#include "Source/Storm/StormRoot.h"
#include "Source/Storm/WindowHandle.h"
#include "Source/Storm/D2ArchiveStrc.h"
#include "Source/Storm/D2MPQFileStrc.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include <vector>

namespace Storm::Source::SFile {
// Defined in SFILE.CPP without a declaration in SFile.h (the header gives
// CheckArchiveHasBaseArchive an int parameter, the definition an intptr_t).
int __fastcall CheckArchiveHasBaseArchive(intptr_t param_1);
int __fastcall CheckArchiveHasBaseArchive2(intptr_t param_1);
int __fastcall CheckArchiveDontCloseHandle2(intptr_t param_1);
StormLinkStrc * __fastcall TSLinkConstruct6(StormLinkStrc * pLink);
StormLinkedListStrc * __fastcall TSListConstruct4(StormLinkedListStrc * pList);
StormLinkedListStrc * __fastcall TSListConstruct5(StormLinkedListStrc * pList);
StormLinkedListStrc * __fastcall TSListConstruct6(StormLinkedListStrc * pList);
uint32_t * __fastcall TSLinkConstruct(uint32_t * pData);
uint32_t * __fastcall TSLinkConstruct10(uint32_t * pData);
uint32_t * __fastcall TSLinkConstruct11(uint32_t * pData);
int __thiscall FreeFileRecord2(int32_t pThis, int32_t pLink);
int __thiscall FreeFileRecord3(int32_t pThis, int32_t pLink);
int __thiscall FreeFileRecord4(int32_t pThis, int32_t pLink);
}  // namespace Storm::Source::SFile

namespace cmp4_lists {

namespace F = Storm::Source::SFile;

// Three archive records on a list of the test's own; the record's link is its first two fields.
struct Records {
    StormLinkedListStrc list;
    D2ArchiveStrc * a[3];
    Records() {
        list.nLinkOffset = 0;
        list.head.pPrevLink = &list.head;
        list.head.pNext = ~(intptr_t)&list.head;
        for (int i = 0; i < 3; i++) {
            a[i] = (D2ArchiveStrc *)calloc(1, sizeof(D2ArchiveStrc));
            a[i]->hFile = INVALID_HANDLE_VALUE;
            StormLinkStrc * pLink = (StormLinkStrc *)a[i];
            pLink->pPrevLink = list.head.pPrevLink;
            pLink->pNext = list.head.pPrevLink->pNext;
            list.head.pPrevLink->pNext = (intptr_t)a[i];
            list.head.pPrevLink = pLink;
        }
    }
    ~Records() {
        for (int i = 0; i < 3; i++) {
            free(a[i]);
        }
    }
    // The records in list order, or {-1} when a back link or the terminator is wrong.
    std::vector<int> Order() {
        std::vector<int> v;
        StormLinkStrc * pPrev = &list.head;
        intptr_t nNext = list.head.pNext;
        while (nNext > 0 && v.size() < 8) {
            StormLinkStrc * pLink = (StormLinkStrc *)nNext;
            if (pLink->pPrevLink != pPrev) {
                return std::vector<int>(1, -1);
            }
            int nIndex = -1;
            for (int i = 0; i < 3; i++) {
                if ((intptr_t)a[i] == nNext) {
                    nIndex = i;
                }
            }
            v.push_back(nIndex);
            pPrev = pLink;
            nNext = pLink->pNext;
        }
        if (nNext != ~(intptr_t)&list.head || list.head.pPrevLink != pPrev) {
            return std::vector<int>(1, -1);
        }
        return v;
    }
    bool Unlinked(int i) {
        return a[i]->pPrevLink == nullptr && a[i]->pNext == nullptr;
    }
};

typedef void(__fastcall * UnlinkFn)(D2ArchiveStrc *);

std::vector<int> Seq(int a, int b) {
    std::vector<int> v;
    v.push_back(a);
    v.push_back(b);
    return v;
}

}  // namespace cmp4_lists

using namespace cmp4_lists;

TEST_CASE("storm: every archive-record unlink copy joins the neighbours and clears the link") {
    const UnlinkFn aFns[] = {
        F::CloseAllOpenFiles1, F::CloseAllOpenFiles1B, F::CloseAllOpenFiles1C, F::CloseAllOpenFiles1D,
        F::CloseAllOpenFiles1E, F::CloseAllOpenFiles1F, F::CloseAllOpenFiles1G, F::CloseAllOpenFiles1H,
        F::CloseAllOpenFiles1I, F::CloseAllOpenFiles1J,
    };
    for (size_t n = 0; n < sizeof(aFns) / sizeof(aFns[0]); n++) {
        CAPTURE(n);
        Records r;
        REQUIRE(r.Order() == std::vector<int>({0, 1, 2}));
        // The middle record, then the last (its next is the terminator), then an unlinked one.
        aFns[n](r.a[1]);
        CHECK(r.Unlinked(1));
        CHECK(r.Order() == Seq(0, 2));
        aFns[n](r.a[2]);
        CHECK(r.Unlinked(2));
        CHECK(r.Order() == std::vector<int>(1, 0));
        aFns[n](r.a[2]);
        CHECK(r.Unlinked(2));
        aFns[n](r.a[0]);
        CHECK(r.Order().empty());
    }
}

TEST_CASE("storm: the archive record's delete wrappers unlink it and free it on flag 1") {
    {
        Records r;
        // FreeArchiveRecord1 releases the record's buffers (none here) and unlinks it.
        CHECK(F::FreeArchiveRecord1(r.a[1], 0) == r.a[1]);
        CHECK(r.Unlinked(1));
        CHECK(r.Order() == Seq(0, 2));
        CHECK(F::FreeArchiveRecord2(r.a[0], 0) == r.a[0]);
        CHECK(r.Unlinked(0));
        CHECK(r.Order() == std::vector<int>(1, 2));
        CHECK(F::FreeArchiveRecord2(r.a[0], 0) == r.a[0]);
        CHECK(r.Order() == std::vector<int>(1, 2));
    }
    {
        // Flag 1 frees the record through SMemFree.
        D2ArchiveStrc * p = (D2ArchiveStrc *)Storm::Source::SMem::SMemAlloc(sizeof(D2ArchiveStrc), "cmp4", 0, 8);
        REQUIRE(p != nullptr);
        p->hFile = INVALID_HANDLE_VALUE;
        CHECK(F::FreeArchiveRecord2(p, 1) == p);
        D2ArchiveStrc * q = (D2ArchiveStrc *)Storm::Source::SMem::SMemAlloc(sizeof(D2ArchiveStrc), "cmp4", 0, 8);
        REQUIRE(q != nullptr);
        q->hFile = INVALID_HANDLE_VALUE;
        CHECK(F::FreeArchiveRecord1(q, 1) == q);
    }
}

TEST_CASE("storm: archive references count up and the last release frees the record") {
    D2ArchiveStrc * p = (D2ArchiveStrc *)Storm::Source::SMem::SMemAlloc(sizeof(D2ArchiveStrc), "cmp4", 0, 8);
    REQUIRE(p != nullptr);
    p->hFile = INVALID_HANDLE_VALUE;
    p->nRefCount = 1;
    F::AddRefArchiveRecord(p);
    CHECK(p->nRefCount == 2);
    F::AddRefArchiveRecord(nullptr);
    // DestroyFileRecord is the archive record's release: one reference left keeps it.
    F::DestroyFileRecord((D2MPQFileStrc *)p);
    CHECK(p->nRefCount == 1);
    F::DestroyFileRecord((D2MPQFileStrc *)p);
    F::DestroyFileRecord(nullptr);

    // The archive predicates read the base archive and the owning-file fields.
    D2ArchiveStrc t;
    memset(&t, 0, sizeof(t));
    CHECK(F::CheckArchiveHasBaseArchive((intptr_t)&t) == 0);
    CHECK(F::CheckArchiveHasBaseArchive2((intptr_t)&t) == 0);
    CHECK(F::CheckArchiveDontCloseHandle((intptr_t)&t) == 0);
    CHECK(F::CheckArchiveDontCloseHandle2((intptr_t)&t) == 0);
    t.pBaseArchive = &t;
    t.bDontCloseHandle = (D2MPQFileStrc *)&t;
    CHECK(F::CheckArchiveHasBaseArchive((intptr_t)&t) == 1);
    CHECK(F::CheckArchiveHasBaseArchive2((intptr_t)&t) == 1);
    CHECK(F::CheckArchiveDontCloseHandle((intptr_t)&t) == 1);
    CHECK(F::CheckArchiveDontCloseHandle2((intptr_t)&t) == 1);
    CHECK(F::CheckArchiveHasBaseArchive((intptr_t)0) == 0);
    CHECK(F::CheckArchiveDontCloseHandle2((intptr_t)0) == 0);
}

TEST_CASE("storm: SFILE's list and link constructors build empty lists and unlinked links") {
    typedef StormLinkedListStrc *(__fastcall * ListFn)(StormLinkedListStrc *);
    const ListFn aLists[] = {F::TSListConstruct4, F::TSListConstruct5, F::TSListConstruct6};
    for (size_t n = 0; n < 3; n++) {
        CAPTURE(n);
        StormLinkedListStrc l;
        memset(&l, 0xcd, sizeof(l));
        CHECK(aLists[n](&l) == &l);
        CHECK(l.nLinkOffset == 0);
        CHECK(l.head.pPrevLink == &l.head);
        CHECK(l.head.pNext == ~(intptr_t)&l.head);
    }
    typedef uint32_t *(__fastcall * DwordFn)(uint32_t *);
    const DwordFn aDwords[] = {F::TSLinkConstruct, F::TSLinkConstruct3, F::TSLinkConstruct7, F::TSLinkConstruct10, F::TSLinkConstruct11};
    for (size_t n = 0; n < 5; n++) {
        CAPTURE(n);
        uint32_t a[3] = {0xAAAAAAAAu, 0xBBBBBBBBu, 0xCCCCCCCCu};
        CHECK(aDwords[n](a) == a);
        CHECK(a[0] == 0u);
        CHECK(a[1] == 0u);
        CHECK(a[2] == 0xCCCCCCCCu);
    }
    StormLinkStrc link;
    link.pPrevLink = &link;
    link.pNext = 5;
    CHECK(F::TSLinkConstruct6(&link) == &link);
    CHECK(link.pPrevLink == nullptr);
    CHECK(link.pNext == 0);

    // A file record starts unlinked, with no handle, archive, sector table or read buffer.
    D2MPQFileStrc f;
    memset(&f, 0x5a, sizeof(f));
    CHECK(F::InitFileRecord(&f) == &f);
    CHECK(f.pPrevLink == nullptr);
    CHECK(f.pNext == nullptr);
    CHECK(f.hFile == INVALID_HANDLE_VALUE);
    CHECK(f.pArchive == nullptr);
    CHECK(f.pSectorTable == nullptr);
    CHECK(f.pReadBuffer == nullptr);
}

TEST_CASE("storm: the four-dword helpers and the null-link fallbacks") {
    uint32_t a[5] = {0, 0, 0, 0, 0x99};
    CHECK(F::SetStreamBuffer4(a, 1, 2, 3, 4) == a);
    CHECK(a[0] == 1u);
    CHECK(a[3] == 4u);
    CHECK(a[4] == 0x99u);
    uint32_t b[5] = {9, 9, 9, 9, 9};
    CHECK(F::CopyStreamBuffer4(b, a) == b);
    CHECK(b[0] == 1u);
    CHECK(b[1] == 2u);
    CHECK(b[2] == 3u);
    CHECK(b[3] == 4u);
    CHECK(b[4] == 9u);

    // A null link stands for the list's own terminator, 4 bytes into the list.
    typedef int(__thiscall * LinkFn)(int32_t, int32_t);
    const LinkFn aFns[] = {F::AllocFileRecord1, F::FreeFileRecord1, F::FreeFileRecord2, F::FreeFileRecord3, F::FreeFileRecord4};
    for (size_t n = 0; n < 5; n++) {
        CAPTURE(n);
        CHECK(aFns[n](0x1000, 0) == 0x1004);
        CHECK(aFns[n](0x1000, 0x2340) == 0x2340);
    }

    // The first-node readers: the head link's next when positive, else 0.
    StormLinkedListStrc l;
    F::TSListConstruct4(&l);
    StormLinkStrc * pHead = &l.head;
    StormLinkStrc ** ppHead = &pHead;
    CHECK(F::Unknown3(&ppHead) == 0);
    CHECK(F::Unknown6(&ppHead) == 0);
    StormLinkStrc node;
    node.pPrevLink = &l.head;
    node.pNext = ~(intptr_t)&l.head;
    l.head.pNext = (intptr_t)&node;
    l.head.pPrevLink = &node;
    CHECK(F::Unknown3(&ppHead) == (intptr_t)&node);
    CHECK(F::Unknown6(&ppHead) == (intptr_t)&node);
}

TEST_CASE("storm: the async cancels refuse a null handle and find no request for an idle buffer") {
    namespace F = Storm::Source::SFile;
    // A null handle: 0x57 (ERROR_INVALID_PARAMETER) and 0.
    Storm::Source::SErr::SErrSetLastError(0);
    CHECK(F::CancelAsyncRequestWithStatus(nullptr) == 0);
    CHECK(Storm::WindowHandle::SErrGetLastError() == 0x57u);
    Storm::Source::SErr::SErrSetLastError(0);
    F::CancelAsyncRequestNoReturn(nullptr);
    CHECK(Storm::WindowHandle::SErrGetLastError() == 0x57u);
    // A buffer no queued request reads into: nothing is cancelled.
    char aBuffer[16];
    CHECK(F::CancelAsyncRequestWithStatus(aBuffer) == 0);
    F::CancelAsyncRequestNoReturn(aBuffer);
    CHECK(F::CancelRequest(nullptr, nullptr) == 0);
}
