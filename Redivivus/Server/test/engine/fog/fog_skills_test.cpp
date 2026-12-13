// Redivivus' own code, not recovered from any Blizzard binary.
//
// Fog's calc compiler and evaluator (Skills.cpp): the skills.txt / missiles.txt formula language,
// compiled to stack bytecode (ParseCalcExpression) and run (EvaluateCalcExpression). A formula with
// no variable is folded to one constant. Opcodes: 0 end, 1 function, 4/5/6 variable (8/16/32-bit
// code), 7/8/9 constant (8/16/32-bit), 10..15 < > <= >= == !=, 16..21 + - * / ^ negate,
// 22 ternary. Pure: the keyword, function and variable lookups are this file's own.
#include "Source/Fog/Skills.h"
#include "Source/D2Client/Unit/Item.h"
#include "Redivivus/Server/test/engine/engine_test.h"

#include <string.h>

namespace {

namespace Skills = Fog::Skills;

// Functions: min(a,b) 0, max(a,b) 1, neg(a) 2, sum3(a,b,c) 3, five() 4.
int __fastcall KeyWordToNumber(char * szKey) {
    const char * aNames[] = {"min", "max", "neg", "sum3", "five"};
    for (int i = 0; i < 5; i++) {
        if (!strcmp(szKey, aNames[i])) {
            return i;
        }
    }
    return -1;
}

int __fastcall FunctionParameterCount(int nFunction) {
    const int aCounts[] = {2, 2, 1, 3, 0};
    return nFunction >= 0 && nFunction < 5 ? aCounts[nFunction] : 0;
}

// Variables: lvl is code 3, big is code 300; ln12 resolves to the constant 12.
int __fastcall LinkerIndex(char * szText, int * pOutHasResolvedToConstant, int nAST, int nKeywordNumber) {
    (void)nAST;
    (void)nKeywordNumber;
    if (!strcmp(szText, "lvl")) {
        return 3;
    }
    if (!strcmp(szText, "big")) {
        return 300;
    }
    if (!strcmp(szText, "ln12")) {
        *pOutHasResolvedToConstant = 1;
        return 12;
    }
    return -1;
}

// The variable reader: code 3 is the level in the context, 300 is 1000, 70000 is 7.
int __fastcall ReadVariable(int32_t nCode, void * pContext) {
    if (nCode == 3) {
        return *(int *)pContext;
    }
    if (nCode == 300) {
        return 1000;
    }
    if (nCode == 70000) {
        return 7;
    }
    return -999;
}

int __fastcall FnMin(int32_t a, int32_t b, uint32_t, void *) {
    return a < b ? a : b;
}
int __fastcall FnMax(int32_t a, int32_t b, uint32_t, void *) {
    return a > b ? a : b;
}
int __fastcall FnNeg(int32_t a, int32_t, uint32_t, void *) {
    return -a;
}
int __fastcall FnSum3(int32_t a, int32_t b, uint32_t c, void *) {
    return a + b + (int)c;
}
int __fastcall FnFive(int32_t, int32_t, uint32_t, void * pContext) {
    return pContext ? 5 : -5;
}

struct Compiled {
    int nSize;
    uint8_t aCode[64];
};

Compiled Compile(const char * szFormula, int nMaxOutput = 48) {
    Compiled tOut;
    memset(tOut.aCode, 0xcd, sizeof(tOut.aCode));
    char szText[128];
    strcpy(szText, szFormula);
    tOut.nSize = Skills::ParseCalcExpression(szText, tOut.aCode, nMaxOutput, KeyWordToNumber, FunctionParameterCount, LinkerIndex);
    return tOut;
}

int Run(const uint8_t * pCode, int nSize, int nLevel = 10) {
    D2ItemsEventMethodStrc aFunctions[5];
    aFunctions[0].pfnMethod = FnMin;
    aFunctions[0].nArgCount = 2;
    aFunctions[1].pfnMethod = FnMax;
    aFunctions[1].nArgCount = 2;
    aFunctions[2].pfnMethod = FnNeg;
    aFunctions[2].nArgCount = 1;
    aFunctions[3].pfnMethod = FnSum3;
    aFunctions[3].nArgCount = 3;
    aFunctions[4].pfnMethod = FnFive;
    aFunctions[4].nArgCount = 0;
    return (int)Skills::EvaluateCalcExpression((uint32_t *)pCode, nSize, ReadVariable, aFunctions, 5, &nLevel);
}

// Compiles and runs a formula.
int Calc(const char * szFormula, int nLevel = 10) {
    const Compiled t = Compile(szFormula);
    REQUIRE(t.nSize > 0);
    return Run(t.aCode, t.nSize, nLevel);
}

bool CodeIs(const Compiled & t, const uint8_t * pExpected, int nSize) {
    return t.nSize == nSize && !memcmp(t.aCode, pExpected, nSize);
}

}  // namespace

TEST_CASE("fog: calc folds a constant formula to one value") {
    const Compiled t = Compile("2+3*4");
    const uint8_t aExpected[] = {7, 14, 0};
    CHECK(CodeIs(t, aExpected, 3));
    CHECK(Run(t.aCode, t.nSize) == 14);
}

TEST_CASE("fog: calc operator precedence and associativity") {
    CHECK(Calc("2*3+4") == 10);
    CHECK(Calc("2+3*4") == 14);
    CHECK(Calc("(2+3)*4") == 20);
    CHECK(Calc("2*(3+4)*2") == 28);
    // Left to right at one level.
    CHECK(Calc("10-3-2") == 5);
    CHECK(Calc("100/10/5") == 2);
    CHECK(Calc("2^3^2") == 64);
    CHECK(Calc("2^10") == 1024);
    // Negation binds tighter than division.
    CHECK(Calc("-7/2") == -3);
    CHECK(Calc("3*-2") == -6);
    CHECK(Calc("4-(-1)") == 5);
}

TEST_CASE("fog: calc division by zero gives zero and powers below one give one") {
    CHECK(Calc("7/0") == 0);
    CHECK(Calc("7/2") == 3);
    CHECK(Calc("5^0") == 1);
    CHECK(Calc("5^(0-2)") == 1);
}

TEST_CASE("fog: calc comparisons and the ternary") {
    CHECK(Calc("3<5") == 1);
    CHECK(Calc("5<5") == 0);
    CHECK(Calc("5<=5") == 1);
    CHECK(Calc("6<=5") == 0);
    CHECK(Calc("5>5") == 0);
    CHECK(Calc("6>5") == 1);
    CHECK(Calc("5>=5") == 1);
    CHECK(Calc("4>=5") == 0);
    CHECK(Calc("4==4") == 1);
    CHECK(Calc("4==5") == 0);
    CHECK(Calc("4!=4") == 0);
    CHECK(Calc("4!=5") == 1);
    // Arithmetic binds tighter than a comparison.
    CHECK(Calc("4<1+4") == 1);
    CHECK(Calc("1?5:7") == 5);
    CHECK(Calc("0?5:7") == 7);
    CHECK(Calc("(2>1)?10:20") == 10);
}

TEST_CASE("fog: calc constants take the smallest of the three widths") {
    const uint8_t a8[] = {7, 0x7f, 0};
    CHECK(CodeIs(Compile("127"), a8, 3));
    const uint8_t aNeg[] = {7, 0xfb, 0};
    CHECK(CodeIs(Compile("-5"), aNeg, 3));
    const uint8_t a16[] = {8, 0xe8, 0x03, 0};
    CHECK(CodeIs(Compile("1000"), a16, 4));
    const uint8_t aNeg16[] = {8, 0x7f, 0xff, 0};
    CHECK(CodeIs(Compile("-129"), aNeg16, 4));
    const uint8_t a32[] = {9, 0xa0, 0x86, 0x01, 0x00, 0};
    CHECK(CodeIs(Compile("100000"), a32, 6));
    CHECK(Calc("100000") == 100000);
}

TEST_CASE("fog: calc skips spaces and double quotes and stops at an unknown character") {
    CHECK(Calc(" 2 +\t\"3\" ") == 5);
    CHECK(Calc("2+3#9") == 5);
}

TEST_CASE("fog: calc refuses an empty or unbalanced formula") {
    Compiled t = Compile("");
    CHECK(t.nSize == 0);
    CHECK(t.aCode[0] == 0);
    t = Compile("2)");
    CHECK(t.nSize == 0);
    CHECK(t.aCode[0] == 0);
    t = Compile(".nothing");
    CHECK(t.nSize == 0);
}

TEST_CASE("fog: calc refuses a formula longer than its output") {
    Compiled t = Compile("2+3", 2);
    CHECK(t.nSize == 0);
    CHECK(t.aCode[0] == 0);
    t = Compile("2+3", 16);
    CHECK(t.nSize == 3);
}

TEST_CASE("fog: calc variables stay as reads and are not folded") {
    const Compiled t = Compile("lvl*2");
    const uint8_t aExpected[] = {4, 3, 7, 2, 18, 0};
    CHECK(CodeIs(t, aExpected, 6));
    CHECK(Run(t.aCode, t.nSize, 10) == 20);
    CHECK(Run(t.aCode, t.nSize, -4) == -8);
    // A wide code takes the 16-bit read.
    const Compiled tBig = Compile("big+1");
    const uint8_t aBig[] = {5, 0x2c, 0x01, 7, 1, 16, 0};
    CHECK(CodeIs(tBig, aBig, 7));
    CHECK(Run(tBig.aCode, tBig.nSize) == 1001);
    // Quoted names are variables too.
    CHECK(Calc("'lvl'+1", 30) == 31);
    // A name the linker resolves to a constant folds.
    const uint8_t aFolded[] = {7, 13, 0};
    CHECK(CodeIs(Compile("ln12+1"), aFolded, 3));
    // A '.' name is always a constant: its index.
    CHECK(CodeIs(Compile(".lvl"), (const uint8_t *)"\x07\x03", 3));
    // An unknown name is the constant 0.
    CHECK(Calc("foo+2") == 2);
}

TEST_CASE("fog: calc functions call the table with their arguments") {
    const Compiled t = Compile("min(3,5)");
    const uint8_t aExpected[] = {7, 3, 7, 5, 1, 0, 0};
    CHECK(CodeIs(t, aExpected, 7));
    CHECK(Run(t.aCode, t.nSize) == 3);
    CHECK(Calc("max(3, lvl)", 10) == 10);
    CHECK(Calc("max(3, lvl)", 1) == 3);
    CHECK(Calc("neg(4)") == -4);
    CHECK(Calc("sum3(1,2,3)*2") == 12);
    CHECK(Calc("five()+1") == 6);
    CHECK(Calc("min(lvl,max(2,3))", 9) == 3);
}

TEST_CASE("fog: calc evaluator reads each operand width") {
    const uint8_t aInt32[] = {9, 0xc0, 0x1d, 0xfe, 0xff, 0};  // -123456
    CHECK(Run(aInt32, 6) == -123456);
    const uint8_t aInt16[] = {8, 0xfe, 0xff, 0};
    CHECK(Run(aInt16, 4) == -2);
    const uint8_t abyCalcCode70000[] = {6, 0x70, 0x11, 0x01, 0x00, 0};  // code 70000
    CHECK(Run(abyCalcCode70000, 6) == 7);
    const uint8_t abyCalcSmall[] = {4, 3, 0};
    CHECK(Run(abyCalcSmall, 3, 42) == 42);
    // No variable reader: the formula gives 0.
    CHECK(Skills::EvaluateCalcExpression((uint32_t *)abyCalcSmall, 3, nullptr, nullptr, 0, nullptr) == 0u);
    CHECK(Skills::EvaluateCalcExpression((uint32_t *)abyCalcSmall, 0, ReadVariable, nullptr, 0, nullptr) == 0u);
}

TEST_CASE("fog: calc evaluator edge cases") {
    // No end opcode: the formula runs off its size and gives 0.
    const uint8_t aNoEnd[] = {7, 5};
    CHECK(Run(aNoEnd, 2) == 0);
    // Popping an empty stack gives 0.
    const uint8_t aEmpty[] = {16, 0};
    CHECK(Run(aEmpty, 2) == 0);
    const uint8_t aNegate[] = {7, 5, 21, 0};
    CHECK(Run(aNegate, 4) == -5);
    const uint8_t aTernary[] = {7, 0, 7, 8, 7, 9, 22, 0};
    CHECK(Run(aTernary, 8) == 9);
    // A function index past the table pushes 0.
    const uint8_t aBadFunction[] = {7, 9, 1, 5, 16, 0};
    CHECK(Run(aBadFunction, 6) == 9);
    // The stack holds 64 values: later pushes are dropped.
    uint8_t aDeep[2 * 70 + 1];
    for (int i = 0; i < 70; i++) {
        aDeep[2 * i] = 7;
        aDeep[2 * i + 1] = (uint8_t)(i + 1);
    }
    aDeep[140] = 0;
    CHECK(Run(aDeep, (int)sizeof(aDeep)) == 64);
}

TEST_CASE("fog: calc evaluator pushes 0 for a function of an unknown arity") {
    D2ItemsEventMethodStrc tFunction;
    tFunction.pfnMethod = FnMin;
    tFunction.nArgCount = 4;
    // It pops nothing: 2, 3, 0, then + gives 3 and leaves 2 below it.
    const uint8_t aCode[] = {7, 2, 7, 3, 1, 0, 16, 0};
    CHECK(Skills::EvaluateCalcExpression((uint32_t *)aCode, 8, nullptr, &tFunction, 1, nullptr) == 3u);
}
