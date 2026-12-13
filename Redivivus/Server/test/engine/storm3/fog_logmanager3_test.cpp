// Redivivus' own code, not recovered from any Blizzard binary.
//
// Fog's log manager (Src/LogManager.cpp) through its writer thread: formatted lines and hex dumps
// queued under log names of the case's own, written by LogWriterThreadProc into today's file of
// that name, read back through ReadLogFileRange (which closes the writer's slot under the file
// lock) and deleted. The line layouts are the format strings of LogToFile and WriteHexDumpLogEntry.
#include "Source/Fog/Src/LogManager.h"
#include "Source/Fog/Memory.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <string>

extern int gLogMessageQueueCount;

namespace storm3_log {

namespace Log = Fog::Src::LogManager;

std::string LogPath(const char * szName) {
    char szPath[260];
    szPath[0] = 0;
    SYSTEMTIME tTime;
    FILE * pProbe = Log::OpenLogFileWithTimestamp((char *)szName, &tTime, (char *)"r", nullptr, szPath, sizeof(szPath));
    if (pProbe) {
        fclose(pProbe);
    }
    return szPath;
}

// The whole log as it stands; GetLogFileSize and ReadLogFileRange close the writer's slot for
// the name under the file lock first, so the read sees everything written so far.
std::string ReadLog(const char * szName) {
    std::string s;
    const long nSize = Log::GetLogFileSize((uint8_t *)szName);
    if (nSize > 0) {
        char * p = Log::ReadLogFileRange((uint8_t *)szName, 0, (int32_t)nSize);
        s.assign(p, (size_t)nSize);
        Fog::Memory::FreeClientMemory(p, (char *)__FILE__, __LINE__, 0);
    }
    return s;
}

// The process runs the writer thread from start-up. It writes one record a pass, and a pass that
// leaves the queue non-empty waits up to a second in ExitOrCrashCleanup (DeleteOldLogFiles jumps
// there), so a backlog drains at about a record a second. Waits until the log holds szUntil.
std::string WaitForLog(const char * szName, const char * szUntil) {
    std::string s;
    for (int nTry = 0; nTry < 1200; nTry++) {
        s = ReadLog(szName);
        if (s.find(szUntil) != std::string::npos) {
            break;
        }
        if (gLogMessageQueueCount == 0) {
            // Drained: the last record popped may still be in the writer's hands.
            Sleep(300);
            s = ReadLog(szName);
            break;
        }
        Sleep(50);
    }
    return s;
}

void RemoveLog(const char * szName) {
    // GetLogFileSize closes the writer's handle first.
    Log::GetLogFileSize((uint8_t *)szName);
    std::string sPath = LogPath(szName);
    DeleteFileA(sPath.c_str());
}

// "HH:MM:SS.mmm  " at the start of a line.
bool IsTimePrefix(const std::string & s, size_t nAt) {
    if (nAt + 14 > s.size()) {
        return false;
    }
    const char * p = s.c_str() + nAt;
    return p[2] == ':' && p[5] == ':' && p[8] == '.' && p[12] == ' ' && p[13] == ' ';
}

}  // namespace storm3_log

using namespace storm3_log;

// 64-bit divergence (OURS): EnqueueFormattedLogMessage writes the file name after a LogMessage
// (pMessage + 1) and LogToFile reads it after a D2LogRecordStrc (pLogRecord + 1). Both are 0x24
// on i686, as the asm has it (00410469 LEA EAX,[EDI+0x24]; 0040f74e LEA ESI,[EDI+0x24]), but the
// packed record is 44 bytes on a 64-bit build and the unpacked LogMessage 48, so the writer reads
// four bytes early: the name comes out empty (or prefixed by garbage) and the text is lost. The
// hex-dump records use D2LogRecordStrc on both sides and are not affected.
TEST_CASE("fog: the writer thread writes formatted lines with and without the time of day"
          * doctest::may_fail(sizeof(void *) == 8)) {
    char szName[] = "st3fmtlog";
    RemoveLog(szName);
    Log::LogWithCategory(szName, (char *)"first %d %s|", 42, "x");
    Log::LogWithCategoryVarArgs(szName, (char *)"second %04X|", 0xbeef);
    Log::TraceToModuleLog(szName, (char *)"third %u", 7u);
    const std::string s = WaitForLog(szName, "third 7\n");
    RemoveLog(szName);
    // LogWithCategory: time prefix, no newline appended. VarArgs: neither. TraceToModuleLog: both.
    const size_t nFirst = s.find("first 42 x|");
    REQUIRE(nFirst != std::string::npos);
    REQUIRE(nFirst >= 14);
    CHECK(IsTimePrefix(s, nFirst - 14));
    CHECK(s.compare(nFirst + 11, 12, "second BEEF|") == 0);
    CHECK(IsTimePrefix(s, nFirst + 23));
    CHECK(s.compare(nFirst + 37, 8, "third 7\n") == 0);
    // Nothing after it but the zeroes a text-mode read leaves where Windows wrote CR-LF pairs.
    CHECK(s.find_first_not_of('\0', nFirst + 45) == std::string::npos);
}

// WriteHexDumpLogEntry: 16 bytes a line, " %02X" every fourth, then (unless verbose) spaces up to
// the text column, (16 - n) * 9 / 4 + 2, and the bytes as text with control characters as '.'.
TEST_CASE("fog: the writer thread writes hex dumps with offsets and a text column") {
    char szName[] = "st3hexlog";
    RemoveLog(szName);
    uint8_t aData[20];
    for (int i = 0; i < 20; i++) {
        aData[i] = (uint8_t)('A' + i);
    }
    aData[1] = 0x07;
    aData[2] = 0x9f;
    Log::EnqueueLogMessage(szName, (char *)"lbl", aData, sizeof(aData), (void *)1, FALSE, 0);
    // Verbose: no text column. Copied (bSkipData 0), so the record does not point at the stack.
    Log::EnqueueLogMessage(szName, (char *)"v", aData + 16, 4, (void *)1, FALSE, 1);
    const std::string s = WaitForLog(szName, "v0000: 51525354\n");
    RemoveLog(szName);
    const std::string sLine1 = "lbl0000: 41079F44 45464748 494A4B4C 4D4E4F50  A..DEFGHIJKLMNOP\n";
    const std::string sLine2 = std::string(14, ' ') + "lbl0010: 51525354" + std::string(29, ' ') + "QRST\n";
    const size_t nAt = s.find(sLine1);
    REQUIRE(nAt != std::string::npos);
    REQUIRE(nAt >= 14);
    CHECK(IsTimePrefix(s, nAt - 14));
    CHECK(s.compare(nAt + sLine1.size(), sLine2.size(), sLine2) == 0);
    const size_t nV = nAt + sLine1.size() + sLine2.size();
    CHECK(IsTimePrefix(s, nV));
    CHECK(s.compare(nV + 14, 16, "v0000: 51525354\n") == 0);
}
