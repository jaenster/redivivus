#pragma once
// Ours, not original: the 2024 Storm/OsClient/bc API the MoPaq tools were written against, mapped
// onto Redivivus's 1.14d Storm.
//
// Stand-in for the parts of bc 1.1.18 (bc/debug.h, bc/error.h) that the MoPaq
// sources use. The real headers are not available; the types below carry the
// PDB layouts, and the macros reproduce the code shape every use site in
// mopaqd.exe compiles to. This is the only place these macros are defined.

#include <intrin.h>

// VALIDATEEND calls SErrSetLastError with ERROR_INVALID_PARAMETER: include windows.h and storm.h
// first (pch.h does).

enum class bcError : int {
    Unknown = 0,
    Assert = 1,
    Verify = 2,
    Expect = 3,
};

struct bcSourceLoc {                    // bc/debug.h:101, 16 bytes
    const char *file;
    unsigned line;
    bcSourceLoc(const char *file, unsigned line);
};

struct bcErrorRecord {                  // bc/error.h:43, 48 bytes
    const char *file;
    unsigned line;
    bool ignored;
    const char *extra;
    const char *title;
    const char *message;
    bcError kind;
    bool operator()();
};

// One error site: a captureless variadic lambda `(bcSourceLoc, ...) const`,
// invoked immediately with the source location, holding a thread-safe
// function-local static record. Returns true when the caller should break.
#define BC_ERROR_SITE_(title_, message_, ...)                                              \
    [](bcSourceLoc _bc_errloc, ...) -> bool {                                              \
        static bcErrorRecord _e = { _bc_errloc.file, _bc_errloc.line, false,               \
                                    "" __VA_ARGS__, title_, message_, (bcError)1 };        \
        return _e();                                                                       \
    }(bcSourceLoc(__FILE__, __LINE__))

// The shipped tools come in three builds: release (mopaq.exe), release with asserts (mopaqae.exe) and
// debug (mopaqd.exe). Release compiles BC_ASSERT and the VALIDATE report out (its image has none of
// their strings) and keeps VALIDATE's test. MOPAQ_BC_ASSERTS (CMake option MOPAQ2024_ASSERTS) selects the
// assert-enabled shape; without it the build is the release one.
#if defined(MOPAQ_BC_ASSERTS)
#define BC_REPORT_(title_, message_, ...) \
    (void)(BC_ERROR_SITE_(title_, message_, __VA_ARGS__) && (__debugbreak(), 0))
#else
#define BC_REPORT_(title_, message_, ...) (void)0
#endif

// BC_ASSERT(e, ...): message "BC_ASSERT: <e>".
#if defined(MOPAQ_BC_ASSERTS)
#define BC_ASSERT(e, ...) ((void)((e) || (BC_REPORT_("Assertion Failed", "BC_ASSERT: " #e, __VA_ARGS__), 0)))
#else
#define BC_ASSERT(e, ...) ((void)0)
#endif

// Unconditional report with a literal message (no "BC_ASSERT: " prefix, no test).
#define BC_ASSERT_MESSAGE(msg) BC_REPORT_("Assertion Failed", msg)

// Parameter validation block (local `intrn_valresult`). VALIDATE(x) reports
// "<x>" and leaves the block; a failed block sets ERROR_INVALID_PARAMETER
// (0x57) through SErrSetLastError and returns 0 from the enclosing function.
#define VALIDATEBEGIN                                                                     \
    {                                                                                      \
        int intrn_valresult = 0;                                                           \
        while (true) {
#define VALIDATE(x)                                                                        \
            if (!(x)) {                                                                    \
                BC_REPORT_("Assertion Failed", #x);                                        \
                break;                                                                     \
            }
#define VALIDATEEND                                                                       \
            intrn_valresult = 1;                                                           \
            break;                                                                         \
        }                                                                                  \
        if (!intrn_valresult) {                                                            \
            SErrSetLastError(ERROR_INVALID_PARAMETER);                                                        \
            return 0;                                                                      \
        }                                                                                  \
    }
