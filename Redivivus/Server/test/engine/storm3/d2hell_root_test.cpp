// Redivivus' own code, not recovered from any Blizzard binary.
//
// D2Hell's root unit (D2HellRoot.cpp): the decimal field parser and string helpers, the row copy
// and byte compare, the TSList<TMESSAGESOURCE> helpers on a list of the case's own, the fault
// error-string handlers, the archive file wrappers on Patch_D2.mpq's books.bin, and ArchiveLoadMPQ.
// Expected values follow the 1.14d asm at the address named on each case.
#include "Source/D2Hell/D2HellRoot.h"
#include "Source/D2Hell/D2HellRoot.data.h"
#include "Source/Fog/Fog.h"
#include "Source/Storm/Storm.h"
#include "Source/Storm/Source/SFile.h"
#include "Source/Storm/Source/SMem.h"
#include "Source/Storm/3rdparty/zlib/crc32.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <stdlib.h>
#include <string.h>

#include <string>
#include <vector>

namespace storm3_d2hell {

// An element whose link sits 8 bytes in, so the list's link offset is not 0.
struct Node {
    uint8_t aPad[8];
    StormLinkStrc tLink;
    int32_t nValue;
};

struct OwnList {
    StormLinkedListStrc tList;
    explicit OwnList(int32_t nOffset) {
        memset(&tList, 0, sizeof(tList));
        D2Hell::LinkedListSetNodeValue(&tList, nOffset);
    }
};

std::string Values(OwnList & l) {
    std::string s;
    intptr_t nNext = l.tList.head.pNext;
    int nGuard = 0;
    while (nNext > 0 && nGuard++ < 16) {
        Node * p = (Node *)nNext;
        s += (char)('0' + p->nValue);
        nNext = p->tLink.pNext;
    }
    return s;
}

void InitNode(Node & n, int32_t nValue) {
    memset(&n, 0, sizeof(n));
    n.nValue = nValue;
}

int gnHandlerCalls = 0;

BOOL __stdcall FirstHandler(DWORD dwCode, char * szBuffer, DWORD dwSize) {
    gnHandlerCalls++;
    if (dwCode != 0x5eed0001u) {
        return FALSE;
    }
    strncpy(szBuffer, "storm3 handler", dwSize);
    szBuffer[dwSize - 1] = '\0';
    return TRUE;
}

int gnUserActionCalls = 0;

BOOL NoUserAction() {
    gnUserActionCalls++;
    return FALSE;
}

std::string DataPath(const char * szName) {
    const char * szDir = getenv("RD_TEST_DATA_DIR");
    if (!szDir || !*szDir) {
        szDir = getenv("D2_MPQ_DIR");
    }
    std::string s = szDir ? szDir : "";
    s += "/";
    s += szName;
    return EngineTest::HostPath(s.c_str());
}

}  // namespace storm3_d2hell

using namespace storm3_d2hell;

// 006c9a76: digits while the char-type table has bit 2 ('0'..'9'), value*10 + c - '0'.
TEST_CASE("d2hell: FogParseFieldValue reads leading decimal digits and stops the cursor after them") {
    char szA[] = "1234,rest";
    char * pCursor = nullptr;
    int nOut = -7;
    CHECK(D2Hell::FogParseFieldValue(szA, &pCursor, &nOut) == 1u);
    CHECK(nOut == 1234);
    CHECK(pCursor == szA + 4);
    // A field that ends the string: the cursor rests on the terminator.
    char szB[] = "0042";
    CHECK(D2Hell::FogParseFieldValue(szB, &pCursor, &nOut) == 1u);
    CHECK(nOut == 42);
    CHECK(pCursor == szB + 4);
    // No digit first (a space has only bit 1, '-' none): 0, the output untouched, the cursor not moved.
    char szC[] = " 12";
    nOut = 99;
    CHECK(D2Hell::FogParseFieldValue(szC, &pCursor, &nOut) == 0u);
    CHECK(nOut == 99);
    CHECK(pCursor == szC);
    char szD[] = "-5";
    CHECK(D2Hell::FogParseFieldValue(szD, &pCursor, &nOut) == 0u);
    CHECK(pCursor == szD);
    char szE[] = "";
    CHECK(D2Hell::FogParseFieldValue(szE, &pCursor, &nOut) == 0u);
    // 2147483647 is the largest value that fits.
    char szF[] = "2147483647x";
    CHECK(D2Hell::FogParseFieldValue(szF, &pCursor, &nOut) == 1u);
    CHECK(nOut == 2147483647);
    CHECK(*pCursor == 'x');
}

// 006c9aff keeps the last match; 002b7202 (mac) counts to the terminator.
TEST_CASE("d2hell: FogFindCharInString returns the last match and StringLength counts to the terminator") {
    char sz[] = "data\\global\\excel\\x.txt";
    CHECK(D2Hell::FogFindCharInString(sz, '\\') == sz + 17);
    CHECK(D2Hell::FogFindCharInString(sz, '.') == sz + 19);
    CHECK(D2Hell::FogFindCharInString(sz, 'q') == nullptr);
    char szEmpty[] = "";
    CHECK(D2Hell::FogFindCharInString(szEmpty, 'a') == nullptr);
    CHECK(D2Hell::StringLength(sz) == 23);
    CHECK(D2Hell::StringLength(szEmpty) == 0);
}

// 00517abb: BSF + 1, and 0 for an empty mask.
TEST_CASE("d2hell: D2MemFindLowestSetBit is one-based") {
    CHECK(D2Hell::D2MemFindLowestSetBit(0) == 0);
    CHECK(D2Hell::D2MemFindLowestSetBit(1) == 1);
    CHECK(D2Hell::D2MemFindLowestSetBit(0x18) == 4);
    CHECK(D2Hell::D2MemFindLowestSetBit(0x80000000u) == 32);
}

// 00517a36: up to three leading bytes one by one, then REPE CMPSD over the dwords.
TEST_CASE("d2hell: D2MemCompareBytes compares the odd head bytes and then dwords") {
    uint8_t a[40], b[40];
    for (int i = 0; i < 40; i++) {
        a[i] = b[i] = (uint8_t)(i * 13 + 1);
    }
    for (uint32_t n = 0; n <= 19; n++) {
        CAPTURE(n);
        CHECK(D2Hell::D2MemCompareBytes(a, b, n) == TRUE);
    }
    // A difference anywhere inside the compared range is found, whatever the head length.
    for (uint32_t nLen = 1; nLen <= 19; nLen++) {
        for (uint32_t nAt = 0; nAt < nLen; nAt++) {
            CAPTURE(nLen);
            CAPTURE(nAt);
            b[nAt] ^= 0x40;
            CHECK(D2Hell::D2MemCompareBytes(a, b, nLen) == FALSE);
            b[nAt] ^= 0x40;
        }
    }
    // A difference just past the range does not count.
    b[7] ^= 1;
    CHECK(D2Hell::D2MemCompareBytes(a, b, 7) == TRUE);
    b[7] ^= 1;
}

// 005179b3: per row, nBytesPerRow & 3 single bytes, then the dwords; both pointers then skip to the
// next row by their stride.
TEST_CASE("d2hell: D2MemCopyRows copies a rectangle between strides") {
    uint8_t aSrc[16 * 5];
    for (int i = 0; i < (int)sizeof(aSrc); i++) {
        aSrc[i] = (uint8_t)(i + 1);
    }
    for (uint32_t nWidth = 4; nWidth <= 11; nWidth++) {
        CAPTURE(nWidth);
        uint8_t aDst[20 * 5];
        memset(aDst, 0xee, sizeof(aDst));
        D2Hell::D2MemCopyRows((char *)aDst, aSrc, 20, 16, 5, nWidth);
        for (int y = 0; y < 5; y++) {
            for (int x = 0; x < 20; x++) {
                const uint8_t nWant = (uint32_t)x < nWidth ? aSrc[y * 16 + x] : 0xee;
                if (aDst[y * 20 + x] != nWant) {
                    FAIL_CHECK("row ", y, " col ", x);
                }
            }
        }
    }
}

// 0051755c (insert), 005174c0 (next link), the unlink and the alloc/clear helpers around them.
TEST_CASE("d2hell: the TSList<TMESSAGESOURCE> helpers insert, walk and unlink at a link offset") {
    OwnList l((int32_t)offsetof(Node, tLink));
    // An empty list: the head points back at itself and its next is the terminator.
    CHECK(l.tList.head.pPrevLink == &l.tList.head);
    CHECK(l.tList.head.pNext == ~(intptr_t)&l.tList.head);
    CHECK(D2Hell::LinkedListGetNodeAt((int *)&l.tList, nullptr) == 0);

    Node a, b, c, d;
    InitNode(a, 1);
    InitNode(b, 2);
    InitNode(c, 3);
    InitNode(d, 4);
    // Mode 2 links before the anchor (the head: the tail), mode 1 after it (the head: the front).
    D2Hell::LinkedListInsertNode(&l.tList, &a, 2, nullptr);
    D2Hell::LinkedListInsertNode(&l.tList, &b, 2, nullptr);
    D2Hell::LinkedListInsertNode(&l.tList, &c, 1, nullptr);
    CHECK(Values(l) == "312");
    // Before and after a node of the list.
    D2Hell::LinkedListInsertNode(&l.tList, &d, 2, &b);
    CHECK(Values(l) == "3142");
    D2Hell::LinkedListInsertNode(&l.tList, &d, 1, &c);
    CHECK(Values(l) == "3412");
    // The next item after the head is c; after b (the last) there is none.
    CHECK(D2Hell::LinkedListGetNodeAt((int *)&l.tList, nullptr) == (intptr_t)&c);
    CHECK(D2Hell::LinkedListGetNodeAt((int *)&l.tList, &b) == 0);
    CHECK(D2Hell::LinkedListGetNodeLinkAtOffset((int *)&l.tList, &b) == ~(intptr_t)&l.tList.head);
    // The link after a's, from a positive next plus the offset, or the head from the terminator.
    CHECK(D2Hell::LinkedListGetNodePointer(&a.tLink, (intptr_t)offsetof(Node, tLink)) == &b.tLink);
    CHECK(D2Hell::LinkedListGetNodePointer(&b.tLink, (intptr_t)offsetof(Node, tLink)) == &l.tList.head);
    // With offset -1 the offset is worked out from the previous link (d's, which points at a).
    CHECK(D2Hell::LinkedListGetNodePointer(&a.tLink, -1) == &b.tLink);
    // Remove one; removing it again leaves the list alone.
    D2Hell::LinkedListRemoveNode((int *)&l.tList, (StormFaultHandlerNodeStrc *)&d);
    CHECK(Values(l) == "312");
    CHECK(d.tLink.pPrevLink == nullptr);
    CHECK(d.tLink.pNext == 0);
    D2Hell::LinkedListRemoveNode((int *)&l.tList, (StormFaultHandlerNodeStrc *)&d);
    CHECK(Values(l) == "312");
    D2Hell::TSListTMessageSourceUnlinkAll(&l.tList);
    CHECK(Values(l).empty());
    CHECK(l.tList.head.pPrevLink == &l.tList.head);
    CHECK(a.tLink.pPrevLink == nullptr);
    CHECK(c.tLink.pPrevLink == nullptr);
    // The destructors unlink everything and then the head itself.
    D2Hell::LinkedListInsertNode(&l.tList, &a, 2, nullptr);
    D2Hell::TSListTMessageSourceDestructor(&l.tList);
    CHECK(a.tLink.pPrevLink == nullptr);
    CHECK(l.tList.head.pPrevLink == nullptr);
    CHECK(l.tList.head.pNext == 0);
    D2Hell::LinkedListSetNodeValue(&l.tList, (int32_t)offsetof(Node, tLink));
    D2Hell::LinkedListInsertNode(&l.tList, &b, 2, nullptr);
    D2Hell::TSListTMessageSourceDestructor2(&l.tList);
    CHECK(b.tLink.pPrevLink == nullptr);
    CHECK(l.tList.head.pPrevLink == nullptr);
}

TEST_CASE("d2hell: LinkedListAllocAndInsertNode allocates linked nodes that Clear and FindNode free") {
    OwnList l(0);
    // Mode 0 only allocates: the link is cleared and not in the list.
    StormLinkStrc * p0 = (StormLinkStrc *)D2Hell::LinkedListAllocAndInsertNode(&l.tList, 0, 4, 0);
    REQUIRE(p0 != nullptr);
    CHECK(p0->pPrevLink == nullptr);
    CHECK(l.tList.head.pNext == ~(intptr_t)&l.tList.head);
    // Mode 1 puts each new node first, mode 2 last.
    StormLinkStrc * p1 = (StormLinkStrc *)D2Hell::LinkedListAllocAndInsertNode(&l.tList, 1, 0, 0);
    StormLinkStrc * p2 = (StormLinkStrc *)D2Hell::LinkedListAllocAndInsertNode(&l.tList, 1, 0, 0);
    StormLinkStrc * p3 = (StormLinkStrc *)D2Hell::LinkedListAllocAndInsertNode(&l.tList, 2, 0, 0);
    REQUIRE(p1 != nullptr);
    REQUIRE(p2 != nullptr);
    REQUIRE(p3 != nullptr);
    CHECK(l.tList.head.pNext == (intptr_t)p2);
    CHECK(p2->pNext == (intptr_t)p1);
    CHECK(p1->pNext == (intptr_t)p3);
    CHECK(p3->pNext == ~(intptr_t)&l.tList.head);
    // FindNode returns the next item and frees the node (00517a2a).
    CHECK(D2Hell::LinkedListFindNode((int *)&l.tList, p2) == (intptr_t)p1);
    CHECK(l.tList.head.pNext == (intptr_t)p1);
    // DetachNode unlinks without freeing; Clear frees the rest.
    D2Hell::LinkedListDetachNode((FILE *)p3, 0);
    CHECK(p1->pNext == ~(intptr_t)&l.tList.head);
    CHECK(p3->pPrevLink == nullptr);
    D2Hell::LinkedListDetachNode((FILE *)p3, 1);
    D2Hell::TSListTMessageSourceClear(&l.tList);
    CHECK(l.tList.head.pNext == ~(intptr_t)&l.tList.head);
    CHECK(l.tList.head.pPrevLink == &l.tList.head);
    Storm::Source::SMem::SMemFree(p0, "storm3", 0, 0);
}

// 00517804: the handlers in list order until one returns TRUE, else "D2Hell Fault.cpp error.".
TEST_CASE("d2hell: FaultFindErrorString asks the registered handlers before the default text") {
    char sz[64];
    gnHandlerCalls = 0;
    D2Hell::FaultRegisterErrorHandler(FirstHandler);
    // The new node is first (mode 1 after the head).
    StormFaultHandlerNodeStrc * pNode = (StormFaultHandlerNodeStrc *)gFaultHandlerList.head.pNext;
    REQUIRE((intptr_t)pNode > 0);
    CHECK(pNode->pfnHandler == FirstHandler);
    D2Hell::FaultFindErrorString(0x5eed0001u, sz, sizeof(sz));
    CHECK(std::string(sz) == "storm3 handler");
    CHECK(gnHandlerCalls == 1);
    D2Hell::FaultFindErrorString(0x5eed0002u, sz, sizeof(sz));
    CHECK(std::string(sz) == "D2Hell Fault.cpp error.");
    CHECK(gnHandlerCalls == 2);
    // The default text is cut to the buffer.
    D2Hell::FaultFindErrorString(0x5eed0002u, sz, 7);
    CHECK(std::string(sz) == "D2Hell");
    // Take the handler out again.
    D2Hell::LinkedListRemoveNode(&gFaultHandlerList.nLinkOffset, pNode);
    Storm::Source::SMem::SMemFree(pNode, "storm3", 0, 0);
    gnHandlerCalls = 0;
    D2Hell::FaultFindErrorString(0x5eed0001u, sz, sizeof(sz));
    CHECK(gnHandlerCalls == 0);
    CHECK(std::string(sz) == "D2Hell Fault.cpp error.");
}

TEST_CASE("d2hell: RegisterExitFunc returns the callback it replaces") {
    pfnFaultError pOld = D2Hell::RegisterExitFunc(nullptr);
    CHECK(D2Hell::RegisterExitFunc(pOld) == nullptr);
}

// 00517015 and 00516f14: open, size, read and seek through Fog's SFile thunks. books.bin is the
// Patch_D2.mpq entry, 100 bytes with CRC-32 766b3d3a (an independent MPQ reader).
TEST_CASE("d2hell: the archive file wrappers read and seek books.bin") {
    ENGINE_TEST_REQUIRE_DATA();
    char szName[] = "data\\global\\excel\\books.bin";
    uint8_t aBuf[100];
    CHECK(D2Hell::D2FileOpenAndReadFile(nullptr, szName, aBuf, sizeof(aBuf)) == 100u);
    CHECK(Storm::_3rdparty::zlib::crc32::crc32(0, aBuf, sizeof(aBuf)) == 0x766b3d3au);

    D2MPQFileStrc * pFile = nullptr;
    REQUIRE(D2Hell::CheckIfFileExists(nullptr, szName, &pFile, 0));
    REQUIRE(pFile != nullptr);
    DWORD dwHigh = 0xdead;
    CHECK(D2Hell::D2FileGetFileSize(nullptr, pFile, &dwHigh) == 100u);
    CHECK(dwHigh == 0u);
    CHECK(D2Hell::D2FileSeekFile(nullptr, pFile, 60, nullptr, 0) == 60u);
    uint8_t aTail[40];
    D2Hell::D2FileReadFile(nullptr, pFile, aTail, sizeof(aTail));
    CHECK(memcmp(aTail, aBuf + 60, sizeof(aTail)) == 0);
    // FILE_CURRENT back 50 and FILE_END minus 10.
    CHECK(D2Hell::D2FileSeekFile(nullptr, pFile, -50, nullptr, 1) == 50u);
    CHECK(D2Hell::D2FileSeekFile(nullptr, pFile, -10, nullptr, 2) == 90u);
    D2Hell::D2FileReadFile(nullptr, pFile, aTail, 10);
    CHECK(memcmp(aTail, aBuf + 90, 10) == 0);
    D2Hell::D2FileCloseFile(nullptr, pFile);
    // A missing file, logged or not, is reported as such.
    char szMissing[] = "data\\global\\excel\\storm3-missing.bin";
    pFile = nullptr;
    CHECK(!D2Hell::CheckIfFileExists(nullptr, szMissing, &pFile, 1));
    CHECK(D2Hell::D2FileAllocAndLoadD2File(nullptr, szMissing, nullptr, (char *)__FILE__, __LINE__) == nullptr);
}

// 00517332: SFileOpenArchive with flag 2 (CD media) on the name as given, then the program's own
// directory, then each CD drive; the user-action callback decides whether to try again.
TEST_CASE("d2hell: ArchiveLoadMPQ opens an archive by path and gives up on a missing one") {
    ENGINE_TEST_REQUIRE_DATA();
    std::string sPath = DataPath("Patch_D2.mpq");
    D2FogArchiveStrc * pFog = D2Hell::ArchiveLoadMPQ((char *)sPath.c_str(), 0, nullptr, 1);
    REQUIRE(pFog != nullptr);
    REQUIRE(pFog->hArchive != nullptr);
    // The archive is the one asked for: its name comes back and books.bin is in it.
    char szName[MAX_PATH];
    CHECK(Storm::Source::SFile::SFileGetArchiveName(pFog->hArchive, szName, sizeof(szName)));
    CHECK(std::string(szName).find("Patch_D2.mpq") != std::string::npos);
    CHECK(Storm::Source::SFile::SFileFileExistsEx(pFog->hArchive, (char *)"data\\global\\excel\\books.bin", 0) == 1);
    D2Hell::ArchiveFreeMpqFile(pFog);

    char szMissing[] = "storm3-no-such-archive.mpq";
    gnUserActionCalls = 0;
    CHECK(D2Hell::ArchiveLoadMPQ(szMissing, 0, nullptr, 1) == nullptr);
    CHECK(D2Hell::ArchiveLoadMPQ(szMissing, 0, NoUserAction, 1) == nullptr);
    CHECK(gnUserActionCalls == 1);
    // A non-zero second argument asks for CD media only (flag 3): a disk file is refused.
    CHECK(D2Hell::ArchiveLoadMPQ((char *)sPath.c_str(), 1, nullptr, 1) == nullptr);
}
