// Redivivus' own code, not recovered from any Blizzard binary.
//
// Storm's command-line parser (SCMD.CPP) past the basic flags: the error callback and its
// messages, response files, flags run together and sharing a prefix, commands sharing an id,
// inverted and case-sensitive flags, required positional arguments, argument lists, a callback
// that stops parsing, and SCMD's own copies of the intrusive-list helpers. Each case ends with
// SCmdDestroy, which leaves both command lists empty (the server registers none). No tables.
#include "Source/Storm/Source/SCMD.h"
#include "Source/Storm/Source/SCMD.data.h"
#include "Source/Storm/Source/SComp.h"  // StormLinkedListStrc
#include "Source/Storm/WindowHandle.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <stdio.h>
#include <string.h>

#include <string>
#include <vector>

// SCMD.CPP's list-helper copies have no header declaration.
namespace Storm::Source {
uintptr_t __fastcall TSLinkRawNext(StormLinkStrc * pLink);
uintptr_t __fastcall TSListHead(StormLinkedListStrc * pList);
StormLinkStrc * __fastcall TSLinkConstruct(StormLinkStrc * pLink);
StormLinkStrc * __fastcall TSLinkConstruct2(StormLinkStrc * pLink);
void __fastcall LinkedListUnlinkSelf(StormLinkStrc * pNode);
void __fastcall LinkedListUnlinkSelf2(StormLinkStrc * pNode);
void __fastcall LinkedListUnlinkSelf3(StormLinkStrc * pNode);
void __fastcall LinkedListUnlinkSelf4(StormLinkStrc * pNode);
}  // namespace Storm::Source

namespace stormfog4 {

namespace C = Storm::Source;

// SCmdProcess error codes (GenerateError, SCMD.CPP).
const uint32_t kErrBadArgument = 0x85100065;
const uint32_t kErrSyntax = 0x8510006d;
const uint32_t kErrResponseFile = 0x6e;

struct SeenError {
    uint32_t dwCode;
    std::string sItem;
    std::string sText;
};
std::vector<SeenError> gaErrors;

// The callback gets a CMDERROR {code, item, text} (GenerateError's sCallbackArgs).
int32_t __stdcall CollectError(uint32_t * pErrorInfo) {
    const CMDERROR * p = (const CMDERROR *)pErrorInfo;
    SeenError t;
    t.dwCode = p->dwErrorCode;
    t.sItem = p->pszItem ? p->pszItem : "";
    t.sText = p->pszErrorText ? p->pszErrorText : "";
    gaErrors.push_back(t);
    return 0;
}

int gnCallbacks;
BOOL gbCallbackResult;
BOOL __stdcall CountingCallback(CMDPARAMS *, char *) {
    gnCallbacks++;
    return gbCallbackResult;
}

std::vector<std::string> gaUnknown;
int __stdcall CollectUnknown(char * szArg) {
    gaUnknown.push_back(szArg);
    return 1;
}

struct Node {
    StormLinkStrc link;
    int nValue;
};

// A two-item list on the {prev link, next item} model with the end as ~&terminator.
void BuildList(StormLinkedListStrc * pList, Node * a, Node * b) {
    C::Constructor(pList);
    a->link.pPrevLink = &pList->head;
    a->link.pNext = (intptr_t)b;
    b->link.pPrevLink = &a->link;
    b->link.pNext = ~(intptr_t)&pList->head;
    pList->head.pNext = (intptr_t)a;
    pList->head.pPrevLink = &b->link;
}

}  // namespace stormfog4

using namespace stormfog4;

TEST_CASE("storm: SCmdProcess reports unknown flags, missing arguments and response files to the error callback") {
    gaErrors.clear();
    REQUIRE(C::SCmdRegisterArgument(0, 301, (char *)"go", nullptr, 0, 1, 1, nullptr));
    char szBad[] = "-nosuch";
    CHECK(C::SCmdProcess(szBad, 0, nullptr, CollectError) == 0);
    REQUIRE(gaErrors.size() == 1u);
    CHECK(gaErrors[0].dwCode == kErrBadArgument);
    CHECK(gaErrors[0].sItem == "nosuch");
    // No string resource on the server: the fallback text, with the item and a newline.
    CHECK(gaErrors[0].sText == "Invalid argument: nosuch\n");
    CHECK(Storm::WindowHandle::SErrGetLastError() == kErrBadArgument);

    // A positional token with no slot and no unknown-argument callback.
    gaErrors.clear();
    char szStray[] = "stray";
    CHECK(C::SCmdProcess(szStray, 0, nullptr, CollectError) == 0);
    REQUIRE(gaErrors.size() == 1u);
    CHECK(gaErrors[0].dwCode == kErrBadArgument);
    CHECK(gaErrors[0].sItem == "stray");

    // A response file that does not exist.
    gaErrors.clear();
    char szMissing[] = "@stormfog4_no_such_response_file.txt";
    CHECK(C::SCmdProcess(szMissing, 0, nullptr, CollectError) == 0);
    REQUIRE(gaErrors.size() == 1u);
    CHECK(gaErrors[0].dwCode == kErrResponseFile);
    CHECK(gaErrors[0].sItem == "stormfog4_no_such_response_file.txt");
    CHECK(gaErrors[0].sText == "Unable to open response file: stormfog4_no_such_response_file.txt\n");
    C::SCmdDestroy();

    // A required positional argument (bits 24-25 = 2) not given: the syntax error, no item.
    gaErrors.clear();
    char szFile[32] = {};
    REQUIRE(C::SCmdRegisterArgument(0x2020000, 302, nullptr, szFile, sizeof(szFile), 0, 0, nullptr));
    char szEmpty[] = "";
    CHECK(C::SCmdProcess(szEmpty, 0, nullptr, CollectError) == 0);
    REQUIRE(gaErrors.size() == 1u);
    CHECK(gaErrors[0].dwCode == kErrSyntax);
    CHECK(gaErrors[0].sText == "The syntax of the command is incorrect.\n");
    // Given, it is filled and processing succeeds.
    gaErrors.clear();
    char szGiven[] = "save.d2s";
    CHECK(C::SCmdProcess(szGiven, 0, nullptr, CollectError) == 1);
    CHECK(strcmp(szFile, "save.d2s") == 0);
    CHECK(gaErrors.empty());
    C::SCmdDestroy();
}

TEST_CASE("storm: SCmdProcess reads a response file's arguments") {
    uint32_t dwBits = 0;
    int32_t nLevel = 0;
    REQUIRE(C::SCmdRegisterArgument(0, 311, (char *)"fast", &dwBits, 4, 4, 4, nullptr));
    REQUIRE(C::SCmdRegisterArgument(0x10000, 312, (char *)"level", &nLevel, 4, 0, 0, nullptr));
    char szPath[] = "stormfog4_scmd_response.txt";
    FILE * pFile = fopen(szPath, "wb");
    REQUIRE(pFile != nullptr);
    fputs("-fast\r\n-level 7\r\n", pFile);
    fclose(pFile);
    char szLine[] = "@stormfog4_scmd_response.txt";
    CHECK(C::SCmdProcess(szLine, 0, nullptr, nullptr) == 1);
    CHECK(dwBits == 4u);
    CHECK(nLevel == 7);
    remove(szPath);
    C::SCmdDestroy();
}

TEST_CASE("storm: SCmdProcess splits flags run together and takes the longest name") {
    uint32_t dwBits = 0;
    REQUIRE(C::SCmdRegisterArgument(0, 321, (char *)"d", &dwBits, 4, 1, 1, nullptr));
    REQUIRE(C::SCmdRegisterArgument(0, 322, (char *)"q", &dwBits, 4, 2, 2, nullptr));
    REQUIRE(C::SCmdRegisterArgument(0, 320, (char *)"x", nullptr, 0, 0, 0, nullptr));
    REQUIRE(C::SCmdRegisterArgument(0, 323, (char *)"xa", &dwBits, 4, 4, 4, nullptr));
    REQUIRE(C::SCmdRegisterArgument(0, 324, (char *)"xb", &dwBits, 4, 8, 8, nullptr));
    char szLine[] = "-dq";
    CHECK(C::SCmdProcess(szLine, 0, nullptr, nullptr) == 1);
    CHECK(dwBits == 3u);
    // The longest name that matches wins: "-xb" is xb, not a flag "x" with data.
    char szLine2[] = "-xb";
    CHECK(C::SCmdProcess(szLine2, 0, nullptr, nullptr) == 1);
    CHECK(dwBits == 11u);
    CHECK(C::SCmdCheckId(324) == 1u);
    CHECK(C::SCmdCheckId(323) == 0u);
    // A trailing '-' clears.
    char szLine3[] = "-xb-";
    CHECK(C::SCmdProcess(szLine3, 0, nullptr, nullptr) == 1);
    CHECK(dwBits == 3u);
    // Not tried: a second flag that reuses the first one's leading characters ("-xab" for xa and
    // xb). ProcessFlags (006c4a00) then steps szText by the whole flag length, past the shorter
    // remainder and its terminator, in 1.14d as here.
    C::SCmdDestroy();
}

TEST_CASE("storm: commands with one id share a value and inverted flags start set") {
    int32_t nShort = 0, nLong = 0;
    char szA[16] = {}, szB[16] = {};
    REQUIRE(C::SCmdRegisterArgument(0x10000, 331, (char *)"n", &nShort, 4, 0, 0, nullptr));
    REQUIRE(C::SCmdRegisterArgument(0x10000, 331, (char *)"number", &nLong, 4, 0, 0, nullptr));
    REQUIRE(C::SCmdRegisterArgument(0x20000, 332, (char *)"s", szA, sizeof(szA), 0, 0, nullptr));
    REQUIRE(C::SCmdRegisterArgument(0x20000, 332, (char *)"str", szB, sizeof(szB), 0, 0, nullptr));
    // Bit 0 on a bool: the flag clears its bits, and the default value is the set value.
    uint32_t dwBits = 0xff;
    REQUIRE(C::SCmdRegisterArgument(1, 333, (char *)"nosound", &dwBits, 4, 0x10, 0x10, nullptr));
    CHECK(C::SCmdGetNum(333) == 0x10);
    // Bit 8: matched case-sensitively.
    uint32_t dwCase = 0;
    REQUIRE(C::SCmdRegisterArgument(0x100, 334, (char *)"W", &dwCase, 4, 1, 1, nullptr));

    char szLine[] = "-number 12 -s hello -nosound";
    CHECK(C::SCmdProcess(szLine, 0, nullptr, nullptr) == 1);
    CHECK(nLong == 12);
    // The other command with the id is marked supplied and gets the value, not its variable.
    CHECK(C::SCmdCheckId(331) == 1u);
    CHECK(nShort == 0);
    CHECK(C::SCmdGetNum(331) == 12);
    CHECK(strcmp(szA, "hello") == 0);
    char szBuf[16];
    CHECK(C::SCmdGetString(332, szBuf, sizeof(szBuf)) == 1);
    CHECK(strcmp(szBuf, "hello") == 0);
    CHECK(dwBits == 0xefu);
    CHECK(C::SCmdGetNum(333) == 0);
    // "+" sets an inverted flag.
    char szLine2[] = "-nosound+";
    CHECK(C::SCmdProcess(szLine2, 0, nullptr, nullptr) == 1);
    CHECK(dwBits == 0xffu);

    char szLower[] = "-w";
    CHECK(C::SCmdProcess(szLower, 0, nullptr, nullptr) == 0);
    CHECK(dwCase == 0u);
    char szUpper[] = "/W";
    CHECK(C::SCmdProcess(szUpper, 0, nullptr, nullptr) == 1);
    CHECK(dwCase == 1u);
    // An id nothing has.
    CHECK(C::SCmdGetString(339, szBuf, sizeof(szBuf)) == 0);
    CHECK(C::SCmdGetString(332, szBuf, 0) == 0);
    C::SCmdDestroy();
    CHECK(C::SCmdCheckId(331) == 0u);
}

TEST_CASE("storm: SCmdRegisterArgList registers bool flags and a callback can stop parsing") {
    gnCallbacks = 0;
    gbCallbackResult = TRUE;
    // Each record becomes SCmdRegisterArgument(flags, id, name, null, 0, 1, -1, callback).
    ARGLIST aList[2] = {{0, 341, (char *)"alpha", CountingCallback}, {0, 342, (char *)"beta", nullptr}};
    REQUIRE(C::SCmdRegisterArgList(aList, 2) == 1);
    CHECK(C::SCmdRegisterArgList(aList, 0) == 1);
    CHECK(C::SCmdRegisterArgList(nullptr, 1) == 0);
    char szLine[] = "-alpha -beta";
    CHECK(C::SCmdProcess(szLine, 0, nullptr, nullptr) == 1);
    CHECK(gnCallbacks == 1);
    // Set value 1, mask all bits.
    CHECK(C::SCmdGetNum(341) == 1);
    CHECK(C::SCmdGetBool(342) == 1);
    // A callback that returns FALSE stops processing at its flag.
    gbCallbackResult = FALSE;
    char szLine2[] = "-alpha- -beta-";
    CHECK(C::SCmdProcess(szLine2, 0, nullptr, nullptr) == 0);
    CHECK(gnCallbacks == 2);
    CHECK(C::SCmdGetNum(342) == 1);
    // A record whose name is too long fails the list.
    ARGLIST aBad[1] = {{0, 343, (char *)"name_of_sixteen_", nullptr}};
    CHECK(C::SCmdRegisterArgList(aBad, 1) == 0);
    C::SCmdDestroy();
}

TEST_CASE("storm: an optional positional argument rules out a required one after it") {
    char szA[8] = {}, szB[8] = {};
    REQUIRE(C::SCmdRegisterArgument(0x1020000, 351, nullptr, szA, sizeof(szA), 0, 0, nullptr));
    // gbScmdHasPriorityCommand is set by the optional one.
    CHECK(C::SCmdRegisterArgument(0x2020000, 352, nullptr, szB, sizeof(szB), 0, 0, nullptr) == 0);
    CHECK(Storm::WindowHandle::SErrGetLastError() == 0x57u);
    // A positional argument without a name is fine, a flag without one is not.
    CHECK(C::SCmdRegisterArgument(0, 353, nullptr, nullptr, 0, 0, 0, nullptr) == 0);
    // A bool flag needs a 4-byte variable; a number may use fewer bytes.
    uint16_t nSmall = 0xffff;
    CHECK(C::SCmdRegisterArgument(0, 354, (char *)"b", &nSmall, 2, 1, 1, nullptr) == 0);
    REQUIRE(C::SCmdRegisterArgument(0x10000, 355, (char *)"small", &nSmall, 2, 0, 0, nullptr));
    CHECK(C::SCmdRegisterArgument(0x10000, 356, (char *)"nope", nullptr, 2, 0, 0, nullptr) == 0);
    gaUnknown.clear();
    char szLine[] = "first -small 0x1234 second";
    CHECK(C::SCmdProcess(szLine, 0, CollectUnknown, nullptr) == 1);
    CHECK(strcmp(szA, "first") == 0);
    CHECK(nSmall == 0x1234);
    REQUIRE(gaUnknown.size() == 1u);
    CHECK(gaUnknown[0] == "second");
    // The process's own command line goes through the same parser; with nothing registered it
    // changes nothing.
    C::SCmdDestroy();
    C::SCmdProcessCommandLine(nullptr, nullptr);
    CHECK(C::SCmdCheckId(351) == 0u);
}

TEST_CASE("storm: SCMD's list-helper copies link, walk and unlink on the shared model") {
    StormLinkedListStrc tList;
    memset(&tList, 0xcd, sizeof(tList));
    CHECK(C::Constructor(&tList) == &tList);
    CHECK(tList.head.pPrevLink == &tList.head);
    CHECK(tList.head.pNext == ~(intptr_t)&tList.head);
    CHECK(C::TSListHead(&tList) == 0u);
    CHECK(C::InitTerminator(&tList) == ~(intptr_t)&tList.head);

    Node a, b;
    a.nValue = 1;
    b.nValue = 2;
    BuildList(&tList, &a, &b);
    CHECK(C::TSListHead(&tList) == (uintptr_t)&a);
    CHECK(C::SourceNext(&a.link) == (intptr_t)&b);
    CHECK(C::SourceNext2(&a.link) == (intptr_t)&b);
    // The end is not a node: the "next" calls give 0, the raw one the terminator mark.
    CHECK(C::SourceNext(&b.link) == 0);
    CHECK(C::SourceNext2(&b.link) == 0);
    CHECK(C::TSLinkRawNext(&b.link) == ~(uintptr_t)&tList.head);

    typedef void(__fastcall * UnlinkFn)(StormLinkStrc *);
    const UnlinkFn aUnlinks[] = {C::LinkedListUnlinkSelf, C::LinkedListUnlinkSelf2, C::LinkedListUnlinkSelf3,
                                 C::LinkedListUnlinkSelf4};
    for (UnlinkFn pfn : aUnlinks) {
        BuildList(&tList, &a, &b);
        // Unlinking the first leaves the second as the head with its back link at the terminator.
        pfn(&a.link);
        CHECK(a.link.pPrevLink == nullptr);
        CHECK(a.link.pNext == 0);
        CHECK(tList.head.pNext == (intptr_t)&b);
        CHECK(b.link.pPrevLink == &tList.head);
        // Then the last: the list is empty again.
        pfn(&b.link);
        CHECK(tList.head.pNext == ~(intptr_t)&tList.head);
        CHECK(tList.head.pPrevLink == &tList.head);
        // An unlinked node is left alone.
        pfn(&b.link);
        CHECK(b.link.pPrevLink == nullptr);
    }

    typedef StormLinkStrc *(__fastcall * ConstructFn)(StormLinkStrc *);
    const ConstructFn aConstructs[] = {C::TSLinkConstruct, C::TSLinkConstruct2, C::Constructor2};
    for (ConstructFn pfn : aConstructs) {
        memset(&a.link, 0xcd, sizeof(a.link));
        CHECK(pfn(&a.link) == &a.link);
        CHECK(a.link.pPrevLink == nullptr);
        CHECK(a.link.pNext == 0);
    }

    // SCmdFreeNode unlinks a command node; bit 0 also frees it (never set here: it is on the stack).
    CMDDEF tA, tB;
    memset(&tA, 0, sizeof(tA));
    memset(&tB, 0, sizeof(tB));
    BuildList(&tList, (Node *)&tA, (Node *)&tB);
    CHECK(C::SCmdFreeNode(&tA, 0) == &tA);
    CHECK(tA.pPrev == nullptr);
    CHECK(tList.head.pNext == (intptr_t)&tB);
    CHECK(C::SCmdFreeNode(&tB, 0) == &tB);
    CHECK(tList.head.pNext == ~(intptr_t)&tList.head);
}

TEST_CASE("storm: the command-list teardown and set-up leave empty lists that still register") {
    C::SCmdDestroy();
    C::StaticFiniGStormCmdListSlash();
    C::StaticFiniGStormCmdListBackslash();
    // Unlinked, the heads are cleared.
    CHECK(gStormCmdListHeadSlash.head.pNext == 0);
    CHECK(gStormCmdListHeadSlash.head.pPrevLink == nullptr);
    // Set up again: an empty list points at itself (the static constructor's list state).
    gStormCmdListHeadSlash.head.pPrevLink = &gStormCmdListHeadSlash.head;
    gStormCmdListHeadBackslash.head.pPrevLink = &gStormCmdListHeadBackslash.head;
    C::StaticInitGStormCmdListSlash();
    C::StaticInitGStormCmdListBackslash();
    CHECK(gStormCmdListHeadSlash.head.pNext == ~(intptr_t)&gStormCmdListHeadSlash.head);
    CHECK(gStormCmdListHeadBackslash.head.pNext == ~(intptr_t)&gStormCmdListHeadBackslash.head);
    uint32_t dwBits = 0;
    REQUIRE(C::SCmdRegisterArgument(0, 361, (char *)"again", &dwBits, 4, 1, 1, nullptr));
    char szLine[] = "-again";
    CHECK(C::SCmdProcess(szLine, 0, nullptr, nullptr) == 1);
    CHECK(dwBits == 1u);
    C::SCmdDestroy();
}
