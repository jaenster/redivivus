// Redivivus' own code, not recovered from any Blizzard binary.
//
// Small Storm and Fog helpers: the list-node copies kept in SERR.CPP and Storm's WindowHandle.cpp
// (link, relink, unlink, the node allocator), SMsgGetGenericWndProc, Fog's calc bytecode evaluator on
// hand-assembled formulas (each opcode's stack effect, cut-short operands, the function table's
// argument counts), and Fog::Debug's executable folder. No tables.
#include "Source/Storm/Source/SErr.h"
#include "Source/Storm/Source/SComp.h"  // StormLinkedListStrc
#include "Source/Storm/WindowHandle.h"
#include "Source/Fog/Skills.h"
#include "Source/D2Client/Unit/Item.h"
#include "Source/Fog/Debug.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <string.h>

#include <vector>

namespace stormfog4 {

namespace SE = Storm::Source::SErr;
namespace WH = Storm::WindowHandle;

struct MiscNode {
    StormLinkStrc link;
    int nValue;
};

int __fastcall TwiceCode(int32_t nCode, void * pContext) {
    (void)pContext;
    return nCode * 2;
}
int __fastcall SumArgs(int32_t a, int32_t b, uint32_t c, void * pContext) {
    return a + b + (int)c + (pContext ? 1000 : 0);
}

int Eval(const std::vector<uint8_t> & v, fnSkillCalcMethod pfn = TwiceCode, D2ItemsEventMethodStrc * pTable = nullptr, int nTable = 0) {
    // Room past the end so a cut-short operand reads stay inside the buffer.
    std::vector<uint8_t> vPad(v);
    vPad.resize(v.size() + 8, 0xee);
    return (int)Fog::Skills::EvaluateCalcExpression((uint32_t *)vPad.data(), (int)v.size(), pfn, pTable, nTable, nullptr);
}

}  // namespace stormfog4

using namespace stormfog4;

TEST_CASE("storm: SERR's list-node copies link, relink, unlink and free nodes") {
    StormLinkedListStrc tList;
    memset(&tList, 0, sizeof(tList));
    CHECK(SE::TSListConstruct(&tList) == &tList);
    SE::TSListInitTerminator(&tList);
    CHECK(tList.head.pNext == ~(intptr_t)&tList.head);
    MiscNode a, b;
    memset(&a, 0, sizeof(a));
    memset(&b, 0, sizeof(b));
    // Mode 1 puts a node after the anchor (the terminator by default), others before it.
    SE::SSystemListUnlinkAndInsert((int **)&tList, (int **)&a, 2, nullptr);
    SE::SSystemListUnlinkAndInsert((int **)&tList, (int **)&b, 1, nullptr);
    CHECK(tList.head.pNext == (intptr_t)&b);
    CHECK(b.link.pNext == (intptr_t)&a);
    CHECK(a.link.pNext == ~(intptr_t)&tList.head);
    CHECK(SE::SSystemListGetNext(&tList, nullptr) == (uintptr_t)&b);
    CHECK(SE::SSystemListGetNext(&tList, &a.link) == 0u);
    CHECK(SE::SSystemListGetData(&tList, nullptr) == (intptr_t)&b);
    CHECK(SE::SSystemListGetData(&tList, &b.link) == (intptr_t)&a);
    CHECK(SE::SSystemListGetPointer(0x200, 0) == 0x204);
    CHECK(SE::SSystemListGetPointer(0x200, 0x300) == 0x300);
    CHECK(SE::SSystemListOffsetToPointer(&a.link, 0) == (uintptr_t)&tList.head);
    // Relinking moves a node: a goes to the front.
    SE::SSystemListUnlinkAndInsert((int **)&tList, (int **)&a, 1, nullptr);
    CHECK(tList.head.pNext == (intptr_t)&a);
    SE::SSystemListUnlink(&tList, &b.link);
    CHECK(b.link.pPrevLink == nullptr);
    CHECK(a.link.pNext == ~(intptr_t)&tList.head);
    CHECK(SE::SSystemListFreeNode(&a.link, 0) == (int *)&a);
    CHECK(tList.head.pNext == ~(intptr_t)&tList.head);
    // The allocator links a zeroed node when given a mode and leaves it loose with 0.
    int ** pNode = SE::SSystemListAllocNode((int **)&tList, 2, 8, 0);
    REQUIRE(pNode != nullptr);
    CHECK(tList.head.pNext == (intptr_t)pNode);
    int ** pLoose = SE::SSystemListAllocNode((int **)&tList, 0, 8, 0);
    REQUIRE(pLoose != nullptr);
    CHECK(((StormLinkStrc *)pLoose)->pPrevLink == nullptr);
    SE::SSystemListFreeNode((StormLinkStrc *)pLoose, 1);
    SE::SSystemListFreeNode((StormLinkStrc *)pNode, 1);
    CHECK(tList.head.pNext == ~(intptr_t)&tList.head);
    StormLinkStrc tLink;
    memset(&tLink, 0xcd, sizeof(tLink));
    CHECK(SE::TSLinkConstruct2(&tLink) == &tLink);
    CHECK(tLink.pPrevLink == nullptr);
    CHECK(tLink.pNext == 0);
}

TEST_CASE("storm: WindowHandle's list-node copies and SMsgGetGenericWndProc") {
    StormLinkedListStrc tList;
    memset(&tList, 0, sizeof(tList));
    CHECK(WH::TSListConstruct2(&tList) == &tList);
    CHECK(tList.head.pNext == ~(intptr_t)&tList.head);
    MiscNode a, b;
    memset(&a, 0, sizeof(a));
    memset(&b, 0, sizeof(b));
    WH::WndInsertListNode((int **)&tList, (int **)&a, 2, nullptr);
    WH::WndInsertListNode((int **)&tList, (int **)&b, 1, nullptr);
    CHECK(tList.head.pNext == (intptr_t)&b);
    CHECK(b.link.pNext == (intptr_t)&a);
    CHECK(WH::WndGetNodeMaskedOffset(&tList, nullptr) == (uintptr_t)&b);
    CHECK(WH::WndGetNodeMaskedOffset(&tList, &a.link) == 0u);
    CHECK(WH::WndGetNodeData(&tList, nullptr) == (intptr_t)&b);
    CHECK(WH::WndGetNodeData(&tList, &b.link) == (intptr_t)&a);
    CHECK(WH::WndGetNodeOrDefault(0x10, 0) == 0x14);
    CHECK(WH::WndGetNodeOrDefault(0x10, 0x20) == 0x20);
    WH::WndInsertListNode((int **)&tList, (int **)&a, 1, nullptr);
    CHECK(tList.head.pNext == (intptr_t)&a);
    WH::WndUnlinkListNode(&tList, &a.link);
    WH::WndUnlinkListNode(&tList, &b.link);
    WH::WndUnlinkListNode(&tList, &b.link);
    CHECK(tList.head.pNext == ~(intptr_t)&tList.head);
    // Resource 0 is the generic window procedure; anything else is refused.
    CHECK(WH::SMsgGetGenericWndProc(0) == (uint8_t *)WH::GenericWndProc);
    CHECK(WH::SMsgGetGenericWndProc(7) == nullptr);
    CHECK(WH::SErrGetLastError() == 0x57u);
    uint32_t aTriple[3] = {1, 2, 3};
    CHECK(WH::Unknown1(aTriple) == 0);
    CHECK(aTriple[0] == 0u);
    CHECK(aTriple[2] == 0u);
}

// Opcodes (eD2SkillCalcOp): 1 table call, 4/5/6 callback with an 8/16/32-bit code, 7/8/9 an
// 8/16/32-bit constant, 10..15 < > <= >= == !=, 16..20 + - * / ^, 21 negate, 22 ternary; 0 (or
// any other) ends the formula with the top of the stack.
TEST_CASE("fog: the calc evaluator runs hand-assembled bytecode") {
    CHECK(Eval({7, 5, 7, 3, 16, 0}) == 8);
    CHECK(Eval({7, 5, 7, 3, 17, 0}) == 2);
    CHECK(Eval({7, 6, 7, 7, 18, 0}) == 42);
    CHECK(Eval({7, 50, 7, 7, 19, 0}) == 7);
    CHECK(Eval({7, 50, 7, 0, 19, 0}) == 0);
    CHECK(Eval({7, 3, 21, 0}) == -3);
    CHECK(Eval({7, 1, 7, 10, 7, 20, 22, 0}) == 10);
    CHECK(Eval({7, 0, 7, 10, 7, 20, 22, 0}) == 20);
    CHECK(Eval({7, 2, 7, 10, 20, 0}) == 1024);
    CHECK(Eval({7, 2, 7, 0, 20, 0}) == 1);
    CHECK(Eval({7, 1, 7, 2, 10, 0}) == 1);
    CHECK(Eval({7, 1, 7, 2, 11, 0}) == 0);
    CHECK(Eval({7, 2, 7, 2, 12, 0}) == 1);
    CHECK(Eval({7, 1, 7, 2, 13, 0}) == 0);
    CHECK(Eval({7, 2, 7, 2, 14, 0}) == 1);
    CHECK(Eval({7, 2, 7, 2, 15, 0}) == 0);
    // Little-endian 16- and 32-bit constants, sign-extended.
    CHECK(Eval({8, 0x34, 0x12, 0}) == 0x1234);
    CHECK(Eval({8, 0xff, 0xff, 0}) == -1);
    CHECK(Eval({9, 0x78, 0x56, 0x34, 0x12, 0}) == 0x12345678);
    // Callbacks get the code; with no callback the formula is 0.
    CHECK(Eval({4, 21, 0}) == 42);
    CHECK(Eval({5, 0x00, 0x01, 0}) == 512);
    CHECK(Eval({6, 0x10, 0x00, 0x00, 0x00, 0}) == 32);
    CHECK(Eval({4, 21, 0}, nullptr) == 0);
    CHECK(Eval({5, 1, 0, 0}, nullptr) == 0);
    CHECK(Eval({6, 1, 0, 0, 0, 0}, nullptr) == 0);
    // Cut short: an operand at the very end, or no terminator, gives 0; so does size 0.
    CHECK(Eval({7}) == 0);
    CHECK(Eval({8}) == 0);
    CHECK(Eval({9}) == 0);
    CHECK(Eval({4}) == 0);
    CHECK(Eval({5}) == 0);
    CHECK(Eval({6}) == 0);
    CHECK(Eval({7, 5}) == 0);
    CHECK(Eval({}) == 0);
    // An empty stack ends as 0, and popping it gives 0.
    CHECK(Eval({0}) == 0);
    CHECK(Eval({16, 0}) == 0);

    // The table: entry 0 takes three arguments, 1 two, 2 one, 3 none, 4 an unknown count (0).
    D2ItemsEventMethodStrc aTable[5] = {{SumArgs, 3}, {SumArgs, 2}, {SumArgs, 1}, {SumArgs, 0}, {SumArgs, 7}};
    CHECK(Eval({7, 1, 7, 2, 7, 3, 1, 0, 0}, TwiceCode, aTable, 5) == 6);
    CHECK(Eval({7, 1, 7, 2, 1, 1, 0}, TwiceCode, aTable, 5) == 3);
    CHECK(Eval({7, 9, 1, 2, 0}, TwiceCode, aTable, 5) == 9);
    CHECK(Eval({1, 3, 0}, TwiceCode, aTable, 5) == 0);
    CHECK(Eval({7, 9, 1, 4, 0}, TwiceCode, aTable, 5) == 0);
    // An index past the table pushes 0.
    CHECK(Eval({7, 9, 1, 5, 16, 0}, TwiceCode, aTable, 5) == 9);
}

TEST_CASE("fog: the executable folder is the module path without its last component") {
    char sz[1024];
    REQUIRE(Fog::Debug::FileToolsGetExecutableFolderPath(sz, sizeof(sz)) == 1);
    const size_t n = strlen(sz);
    REQUIRE(n > 0);
    char szFull[1024];
    szFull[0] = 0;
    GetModuleFileNameA(nullptr, szFull, sizeof(szFull));
    // The folder is a prefix of the full path, followed by a separator.
    CHECK(strncmp(szFull, sz, n) == 0);
    CHECK((szFull[n] == '/' || szFull[n] == '\\'));
    CHECK(strlen(szFull + n) > 1);
    Fog::Debug::FreeModuleList(nullptr);
}
