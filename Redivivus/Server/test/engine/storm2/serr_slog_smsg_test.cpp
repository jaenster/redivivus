// Redivivus' own code, not recovered from any Blizzard binary.
//
// Storm's error reporting (SERR.CPP: last error, error strings, the display path through a
// registered handler), its logger (SLOG.CPP: lines, timestamps, indent, hex dumps, pending lines)
// and its window-message dispatcher (SMSG.CPP over SEVT). Expected text comes from the format
// strings in the decompiled bodies. No tables.
#include "Source/Storm/Source/SErr.h"
#include "Source/Storm/Source/SLog.h"
#include "Source/Storm/Source/SMsg.h"
#include "Source/D2Client/UI/EscMenu.h"  // PARAMS, the record SMsgDispatchMessage passes
#include "Redivivus/Server/test/engine/engine_test.h"

#include <stdio.h>
#include <string.h>

#include <string>
#include <vector>

namespace storm2_serr {

namespace E = Storm::Source::SErr;
namespace L = Storm::Source::SLog;
namespace W = Storm::Source::SMsg;

std::string ReadText(const char * szPath) {
    std::string s;
    FILE * f = fopen(szPath, "rb");
    if (!f) {
        return s;
    }
    char aBuf[4096];
    size_t n;
    while ((n = fread(aBuf, 1, sizeof(aBuf), f)) > 0) {
        s.append(aBuf, n);
    }
    fclose(f);
    return s;
}

// What the display handler and the Blizzard error function saw.
struct Seen {
    int nHandlerCalls;
    uint32_t nCode;
    std::string sText;
    std::string sObject;
    int32_t nTrace;
    std::string sCustom;
    uint32_t bDialogActive;
    int nBlizzardCalls;
    std::string sSummary;
    std::string sFull;
};
Seen gSeen;
BOOL gbHandlerChains;

BOOL __stdcall Handler(uint32_t dwErrorCode, char * szErrorText, void * pStackTrace, int32_t nTraceFlags, char * szCustomMsg) {
    gSeen.nHandlerCalls++;
    gSeen.nCode = dwErrorCode;
    gSeen.sText = szErrorText ? szErrorText : "";
    gSeen.sObject = pStackTrace ? (const char *)pStackTrace : "";
    gSeen.nTrace = nTraceFlags;
    gSeen.sCustom = szCustomMsg ? szCustomMsg : "";
    gSeen.bDialogActive = W::SErrIsErrorDialogActive();
    // FALSE stops the chain before any message box; the display then counts as "No".
    return gbHandlerChains;
}

int gnSecondCalls;
BOOL __stdcall SecondHandler(uint32_t, char *, void *, int32_t, char *) {
    gnSecondCalls++;
    return FALSE;
}

void __fastcall BlizzardError(const char * szMessage, const char * szTitle, const char ** const ppszButtons, uint32_t, uint32_t, bool) {
    (void)ppszButtons;
    gSeen.nBlizzardCalls++;
    gSeen.sSummary = szMessage ? szMessage : "";
    gSeen.sFull = szTitle ? szTitle : "";
}

// The server never runs Fog's InitErrorManager (only Game/Main.cpp does), so the Blizzard error
// function starts and ends null.
void RestoreBlizzardError() { ::SErrSetBlizzardErrorFunction(nullptr); }

// Handlers for the SMsg cases.
struct MsgSeen {
    int nCalls;
    uint32_t uMsg;
    WPARAM nWParam;
    LPARAM nLParam;
    uint32_t nCmdCode;
};
MsgSeen gMsg;

void __stdcall MsgHandler(void * pData) {
    PARAMS * p = (PARAMS *)pData;
    gMsg.nCalls++;
    gMsg.uMsg = p->message;
    gMsg.nWParam = p->wparam;
    gMsg.nLParam = p->lparam.nLParam;
    gMsg.nCmdCode = p->notifycode;
    p->useresult = 1;
    p->result = 0x1234;
}

int gnOther;
void __stdcall OtherHandler(void *) { gnOther++; }

}  // namespace storm2_serr

using namespace storm2_serr;

TEST_CASE("storm: SErrSetLastError and SErrGetLastError keep the code") {
    E::SErrSetLastError(0x8510007f);
    CHECK(W::SErrGetLastError() == 0x8510007fu);
    E::SErrSetLastError(0);
    CHECK(W::SErrGetLastError() == 0u);
}

TEST_CASE("storm: SErrGetErrorStr asks the system for plain codes and refuses bad buffers") {
    char szText[256];
    // ERROR_FILE_NOT_FOUND has no facility: the system message table answers.
    CHECK(E::SErrGetErrorStr(2, szText, sizeof(szText)) == 1);
    // The text is the system's own (Windows and Wine word it differently), so ask the system.
    char szExpected[256];
    REQUIRE(FormatMessageA(0x1000, nullptr, 2, 0x400, szExpected, sizeof(szExpected), nullptr) != 0);
    CHECK(strcmp(szText, szExpected) == 0);
    // Storm's own facility (0x510) is looked up in Storm's module, which has no message table.
    strcpy(szText, "junk");
    CHECK(E::SErrGetErrorStr(0x8510007f, szText, sizeof(szText)) == 0);
    CHECK(szText[0] == '\0');
    CHECK(E::SErrGetErrorStr(2, nullptr, 10) == 0);
    CHECK(W::SErrGetLastError() == 0x57u);
    CHECK(E::SErrGetErrorStr(2, szText, 0) == 0);
    // A registered message source is the module searched for its facility.
    CHECK(E::SErrRegisterMessageSource(0x7e5, nullptr, 0) == 1);
    CHECK(E::SErrGetErrorStr(0x87e50001, szText, sizeof(szText)) == 0);
}

TEST_CASE("storm: SErrDisplayError formats the report and stops at a handler that returns FALSE") {
    gSeen = Seen();
    gbHandlerChains = FALSE;
    gnSecondCalls = 0;
    E::SErrRegisterHandler(SecondHandler);
    E::SErrRegisterHandler(Handler);
    ::SErrSetBlizzardErrorFunction(BlizzardError);
    CHECK(W::SErrIsErrorDialogActive() == 0);

    // nMessageFlags 1 asks "terminate?"; the handler's FALSE leaves IDNO, so it returns 1.
    char szObject[] = "storm2.cpp";
    char szCustom[] = "the custom text";
    CHECK(E::SErrDisplayError(0x8510007f, szObject, 77, szCustom, 1, 1) == 1);
    CHECK(W::SErrIsErrorDialogActive() == 0);
    // Handlers run newest first; the first one stopped the chain.
    CHECK(gSeen.nHandlerCalls == 1);
    CHECK(gnSecondCalls == 0);
    CHECK(gSeen.bDialogActive == 1);
    CHECK(gSeen.nCode == 0x8510007fu);
    // No message table: GetString(0) "ERROR #%u (0x%08x)" with the low word and the whole code.
    CHECK(gSeen.sText == "ERROR #127 (0x8510007f)");
    CHECK(gSeen.sObject == "storm2.cpp");
    CHECK(gSeen.nTrace == 77);
    CHECK(gSeen.sCustom == "the custom text");
    // The Blizzard error function gets "%s %s:%i" and the full report.
    CHECK(gSeen.nBlizzardCalls == 1);
    CHECK(gSeen.sSummary == "ERROR #127 (0x8510007f) storm2.cpp:77");
    const std::string & s = gSeen.sFull;
    CHECK(s.find("This application has encountered a critical error:\n\nERROR #127 (0x8510007f)\n") == 0);
    CHECK(s.find("Program:\t") != std::string::npos);
    // A positive trace value is a line number (GetString(3)).
    CHECK(s.find("File:\tstorm2.cpp\nLine:\t77\n") != std::string::npos);
    CHECK(s.find("\nthe custom text\n\n") != std::string::npos);
    CHECK(s.size() >= 41);
    CHECK(s.compare(s.size() - 41, 41, "Do you wish to terminate the application?") == 0);

    // The trace kinds -1..-4 pick the Function/Object/Handle/File lines; -2 undecorates a type name.
    struct {
        int32_t nTrace;
        const char * szObject;
        const char * szLine;
    } aKinds[] = {
        {-1, "WinMain", "Function:\tWinMain\n"},
        {-2, ".?AUWNDREC@@", "Object:\tWNDREC (.?AUWNDREC@@)\n"},
        {-3, "HSLOG", "Handle:\tHSLOG\n"},
        {-4, "d2data.mpq", "File:\td2data.mpq\n"},
    };
    for (auto & k : aKinds) {
        CAPTURE(k.nTrace);
        char szObj[64];
        strcpy(szObj, k.szObject);
        CHECK(E::SErrDisplayError(0x85100083, szObj, k.nTrace, nullptr, 1, 1) == 1);
        CHECK(gSeen.sFull.find(k.szLine) != std::string::npos);
        CHECK(gSeen.sCustom == "");
    }
    CHECK(gSeen.sObject == "d2data.mpq");
    // The assertion code 0x85100000 puts the custom text on an "Expr:" line.
    char szExpr[] = "pUnit != NULL";
    E::SErrDisplayErrorFmt(0x85100000, nullptr, 0, 1, 1, (char *)"%s (%d)", szExpr, 3);
    CHECK(gSeen.sCustom == "pUnit != NULL (3)");
    CHECK(gSeen.sFull.find("Expr:\tpUnit != NULL (3)\n\n") != std::string::npos);

    // Once unregistered the handler is not called; the next one in the chain is.
    E::SErrUnregisterHandler(Handler);
    int nBefore = gSeen.nHandlerCalls;
    CHECK(E::SErrDisplayError(0x8510007f, nullptr, 0, nullptr, 1, 1) == 1);
    CHECK(gSeen.nHandlerCalls == nBefore);
    CHECK(gnSecondCalls == 1);
    E::SErrUnregisterHandler(SecondHandler);
    RestoreBlizzardError();
}

TEST_CASE("storm: SLog writes lines, indents, pending lines and hex dumps") {
    const char * szPath = "storm2_slog_test.log";
    int nLog = 0;
    REQUIRE(L::SLogCreate(szPath, 0, &nLog));
    REQUIRE(nLog != 0);
    // Without timestamps a line is the text and CR LF (indent is written only after a time).
    L::SLogSetTimestamp(nLog, 0);
    L::SLogWrite(nLog, (char *)"hello %d %s", 5, "world");
    // A pending line is replaced by the next pending line and kept by the next write.
    L::SLogPend(nLog, (char *)"pending %d", 1);
    L::SLogPend(nLog, (char *)"pending %d", 2);
    L::SLogWrite(nLog, (char *)"after");
    // Dump (SLogDump format strings "%04x: ", "%02x ", "   " past the end, "  " after each
    // group of four, then the bytes as text with a space after the fourth): offset, eight hex bytes in two groups, then the printable bytes ('.' for others,
    // ' ' for zero and past the end).
    uint8_t aData[10] = {'A', 'B', 'C', 'D', 0x01, 'F', 'G', 'H', 0x00, 'J'};
    L::SLogDump(nLog, aData, sizeof(aData));
    CHECK(L::SLogSetIndent(nLog, 4) == 0);
    CHECK(L::SLogSetIndent(nLog, -1) == 4);
    CHECK(L::SLogSetAbsIndent(nLog, 2) == 3);
    // With timestamps: "M/D HH:MM:SS.mmm  " and the indent before the text.
    L::SLogSetTimestamp(nLog, 1);
    L::SLogWrite(nLog, (char *)"stamped");
    L::SLogDump(nLog, aData, 2);
    L::SLogFlush(nLog);
    L::SLogFlushAll();
    L::SLogClose(nLog);
    // A closed or zero handle is ignored.
    L::SLogWrite(nLog, (char *)"ignored");
    L::SLogClose(0);
    CHECK(L::SLogSetIndent(nLog, 1) == 0);

    std::string s = ReadText(szPath);
    remove(szPath);
    const char * szPlain =
        "hello 5 world\r\n"
        "pending 2\r\n"
        "after\r\n"
        "0000: 41 42 43 44   01 46 47 48   ABCD .FGH\r\n"
        "0008: 00 4a                        J       \r\n";
    REQUIRE(s.size() > strlen(szPlain));
    CHECK(s.compare(0, strlen(szPlain), szPlain) == 0);
    std::string sRest = s.substr(strlen(szPlain));
    // "%u/%u %02u:%02u:%02u.%03u  ": the month, a slash, ..., two spaces; then 2 spaces of indent.
    size_t nStamp = sRest.find("  ");
    REQUIRE(nStamp != std::string::npos);
    std::string sStamp = sRest.substr(0, nStamp + 2);
    CHECK(sStamp.find('/') != std::string::npos);
    CHECK(sStamp[sStamp.size() - 6] == '.');
    CHECK(sStamp[sStamp.size() - 9] == ':');
    CHECK(sRest.compare(nStamp + 2, 9, "  stamped") == 0);
    // The dump row starts with as many spaces as the stamp is long, then the indent.
    size_t nRow = sRest.find("\r\n") + 2;
    std::string sBlank(sStamp.size() + 2, ' ');
    CHECK(sRest.compare(nRow, sBlank.size(), sBlank) == 0);
    CHECK(sRest.compare(nRow + sBlank.size(), 18, "0000: 41 42       ") == 0);

    // A bad name is refused.
    int nBad = 7;
    CHECK(!L::SLogCreate("", 0, &nBad));
    CHECK(nBad == 0);
}

TEST_CASE("storm: SMsgDispatchMessage routes commands, keys and messages to their handlers") {
    HWND hWnd = (HWND)(uintptr_t)0x7e57a000;
    HWND hSaved = W::SMsgGetDefaultWindow();
    gMsg = MsgSeen();
    gnOther = 0;
    // WM_COMMAND handlers key on LOWORD(wParam), key handlers on the virtual key, message
    // handlers on the message id.
    W::SMsgRegisterCommand(hWnd, 1001, MsgHandler);
    W::SMsgRegisterKeyDown(hWnd, 0x41, MsgHandler);
    W::SMsgRegisterKeyUp(hWnd, 0x42, MsgHandler);
    W::SMsgRegisterMessage(hWnd, 0x200, MsgHandler);
    W::SMsgRegisterMessage(hWnd, 0x201, OtherHandler);
    CHECK(W::FindWindow(hWnd) != nullptr);

    BOOL bHandled = 9;
    LRESULT nResult = 9;
    CHECK(W::SMsgDispatchMessage(hWnd, 0x111, (5 << 16) | 1001, 0x77, &bHandled, &nResult));
    CHECK(gMsg.nCalls == 1);
    CHECK(gMsg.uMsg == 0x111u);
    // nCmdCode is HIWORD(wParam) for WM_COMMAND.
    CHECK(gMsg.nCmdCode == 5u);
    CHECK(gMsg.nLParam == 0x77);
    CHECK(bHandled == 1);
    CHECK(nResult == 0x1234);
    CHECK(W::SMsgDispatchMessage(hWnd, 0x100, 0x41, 0, &bHandled, &nResult));
    CHECK(gMsg.nCalls == 2);
    CHECK(gMsg.nCmdCode == 0u);
    CHECK(W::SMsgDispatchMessage(hWnd, 0x101, 0x42, 0, &bHandled, &nResult));
    CHECK(gMsg.nCalls == 3);
    CHECK(W::SMsgDispatchMessage(hWnd, 0x200, 0, 0x00100020, &bHandled, &nResult));
    CHECK(gMsg.nCalls == 4);
    CHECK(gMsg.uMsg == 0x200u);
    // An unregistered key reaches nobody and reports not handled.
    CHECK(W::SMsgDispatchMessage(hWnd, 0x100, 0x43, 0, &bHandled, &nResult));
    CHECK(gMsg.nCalls == 4);
    CHECK(bHandled == 0);
    CHECK(nResult == 0);
    CHECK(W::SMsgDispatchMessage(hWnd, 0x201, 0, 0, nullptr, nullptr));
    CHECK(gnOther == 1);

    // The active window's handlers run, then the null window's: a handler registered for the
    // null window sees messages sent to the active one.
    HWND hNull = nullptr;
    W::SMsgRegisterMessage(hNull, 0x202, OtherHandler);
    W::SMsgSetDefaultWindow(hWnd);
    CHECK(W::SMsgGetDefaultWindow() == hWnd);
    CHECK(W::SMsgDispatchMessage(hWnd, 0x202, 0, 0, &bHandled, &nResult));
    CHECK(gnOther == 2);
    W::SMsgSetDefaultWindow(hSaved);
    W::SMsgUnregisterMessage(hNull, 0x202, OtherHandler);
    // WM_NCDESTROY to the null window drops the record the registration added.
    W::SMsgDispatchMessage(hNull, 0x82, 0, 0, nullptr, nullptr);
    CHECK(W::FindWindow(hNull) == nullptr);

    // Push saves the handler set; new handlers live until the pop.
    W::SMsgPushRegisterState(hWnd);
    W::SMsgRegisterKeyDown(hWnd, 0x44, OtherHandler);
    CHECK(W::SMsgDispatchMessage(hWnd, 0x100, 0x44, 0, &bHandled, &nResult));
    CHECK(gnOther == 3);
    W::SMsgPopRegisterState(hWnd);
    CHECK(W::SMsgDispatchMessage(hWnd, 0x100, 0x44, 0, &bHandled, &nResult));
    CHECK(gnOther == 3);
    // The handlers from before the push are back.
    CHECK(W::SMsgDispatchMessage(hWnd, 0x100, 0x41, 0, &bHandled, &nResult));
    CHECK(gMsg.nCalls == 5);

    // Unregistering stops each kind.
    W::SMsgUnregisterCommand(hWnd, 1001, MsgHandler);
    W::SMsgUnregisterKeyDown(hWnd, 0x41, MsgHandler);
    W::SMsgUnregisterKeyUp(hWnd, 0x42, MsgHandler);
    W::SMsgUnregisterMessage(hWnd, 0x200, MsgHandler);
    CHECK(W::SMsgDispatchMessage(hWnd, 0x111, 1001, 0, &bHandled, &nResult));
    CHECK(W::SMsgDispatchMessage(hWnd, 0x100, 0x41, 0, &bHandled, &nResult));
    CHECK(W::SMsgDispatchMessage(hWnd, 0x101, 0x42, 0, &bHandled, &nResult));
    CHECK(W::SMsgDispatchMessage(hWnd, 0x200, 0, 0, &bHandled, &nResult));
    CHECK(gMsg.nCalls == 5);

    // WM_NCDESTROY forgets the window and its remaining handlers.
    CHECK(W::SMsgDispatchMessage(hWnd, 0x82, 0, 0, &bHandled, &nResult));
    CHECK(W::FindWindow(hWnd) == nullptr);
    CHECK(W::SMsgDispatchMessage(hWnd, 0x201, 0, 0, &bHandled, &nResult));
    CHECK(gnOther == 3);
    // SMsgGetGenericWndProc only knows resource 0, which is GenericWndProc.
    CHECK(W::SMsgGetGenericWndProc(0) == (uint8_t *)W::GenericWndProc);
    CHECK(W::SMsgGetGenericWndProc(1) == nullptr);
    CHECK(W::SErrGetLastError() == 0x57u);
}

TEST_CASE("storm: GenericWndProc returns a handler's result for a handled message") {
    HWND hWnd = (HWND)(uintptr_t)0x7e57b000;
    gMsg = MsgSeen();
    W::SMsgRegisterMessage(hWnd, 0x400, MsgHandler);
    CHECK(W::GenericWndProc(hWnd, 0x400, 1, 2) == 0x1234);
    CHECK(gMsg.nCalls == 1);
    CHECK(gMsg.nWParam == 1);
    W::SMsgDispatchMessage(hWnd, 0x82, 0, 0, nullptr, nullptr);
    CHECK(W::FindWindow(hWnd) == nullptr);
}
