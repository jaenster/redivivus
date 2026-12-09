// Ours, not original: the 2024 Storm/OsClient/bc API the MoPaq tools were written against, mapped
// onto Redivivus's 1.14d Storm.
//
// SCmd: the 2024 SCmdRegisterArgument and SCmdProcessCommandLine on the 1.14d parser. The 1.14d
// parser has the same flag bits (type 0x30000, positional 0x3000000, 0x100 case-sensitive, bit 0 bool
// default on), the same tokenizer and the same error codes, so the differences are:
//   - callbacks. 2024 callbacks are plain functions taking the 2024 _CMDPARAMS / _CMDERROR; on x86 the
//     1.14d parser calls __stdcall callbacks with its own CMDPARAMS / CMDERROR. Each registration with a
//     callback gets its own __stdcall trampoline from a fixed pool (one per slot, so the trampoline
//     knows its target without a lookup), which builds the 2024 record and calls the tool's callback.
//     The extra (unknown positional) and error callbacks of a processing call get one trampoline each.
//   - the 2024 checks (name under 24 characters; a bool with a variable needs 4 bytes, so a 1-byte
//     bool is refused in 2024 as in 1.14d) are made here first, with error 87 as 2024 sets it.
//   - the command line. 2024 reads GetCommandLineW as UTF-8 (1.14d: GetCommandLineA), and only '-'
//     starts a flag (1.14d also takes '/'). Tokens starting with '/' are passed to 1.14d quoted, which
//     makes them data there as a '/' token is in 2024.
//   - SCMD_IGNORE_UNKNOWN_ARGS: unclaimed positionals are skipped. An unknown flag still stops 1.14d's
//     parser, where 2024 would skip it. No tool passes this option.
//   - 2024 returns the parse result; 1.14d's SCmdProcessCommandLine returns nothing, so SCmdProcess
//     is called directly with skip-first set, as 1.14d's own wrapper does.
#include <windows.h>
#include <string.h>
#include <string>
#include "storm.h"
#include "storm114/Storm114.h"

namespace {

const int kSlots = 64;
SCMDCALLBACK s_callbacks[kSlots];
int s_used;

void ToParams(const storm114::CmdParams *src, _CMDPARAMS *dst) {
    dst->flags = src->flags;
    dst->id = src->id;
    dst->name = src->name;
    dst->variable = src->variable;
    dst->setvalue = src->setvalue;
    dst->setmask = src->setmask;
    dst->value.unsignedvalue64 = 0;
    if ((src->flags & 0x30000) == 0x20000)
        dst->value.stringvalue = (const char *)(uintptr_t)src->value;
    else
        dst->value.unsignedvalue = src->value;
}

template <int I> int STORM114_CALLBACK CallbackTrampoline(storm114::CmdParams *params, char *data) {
    _CMDPARAMS params2024;
    ToParams(params, &params2024);
    return s_callbacks[I](&params2024, data);
}

typedef int(STORM114_CALLBACK *Trampoline)(storm114::CmdParams *, char *);

template <int... I> struct TrampolineTable {
    static constexpr Trampoline table[sizeof...(I)] = {&CallbackTrampoline<I>...};
};
template <int... I> constexpr Trampoline TrampolineTable<I...>::table[sizeof...(I)];

template <int N, int... I> struct MakeTable : MakeTable<N - 1, N - 1, I...> {};
template <int... I> struct MakeTable<0, I...> : TrampolineTable<I...> {};

const Trampoline *s_trampolines = MakeTable<kSlots>::table;

SCMDEXTRACALLBACK s_extracallback;
SCMDERRORCALLBACK s_errorcallback;
SCMD_OPTIONS s_options;

int STORM114_CALLBACK ExtraTrampoline(char *data) {
    if (s_extracallback)
        return s_extracallback(data);
    return (s_options & SCMD_IGNORE_UNKNOWN_ARGS) ? 1 : 0;
}

int STORM114_CALLBACK ErrorTrampoline(storm114::CmdError *error) {
    _CMDERROR error2024;
    error2024.errorcode = error->errorcode;
    error2024.itemstr = error->itemstr;
    error2024.errorstr = error->errorstr;
    s_errorcallback(&error2024);
    return 0;
}

// The process command line as UTF-8, with every unquoted token that starts with '/' quoted.
std::string CommandLine() {
    const wchar_t *wide = GetCommandLineW();
    int bytes = WideCharToMultiByte(CP_UTF8, 0, wide, -1, NULL, 0, NULL, NULL);
    std::string utf8(bytes > 0 ? bytes : 1, '\0');
    if (bytes > 0)
        WideCharToMultiByte(CP_UTF8, 0, wide, -1, &utf8[0], bytes, NULL, NULL);
    utf8.resize(strlen(utf8.c_str()));

    static const char delimiters[] = " ,;\"\t\n\r\x1a";
    std::string out;
    std::string token(utf8.size() + 1, '\0');
    char *cursor = &utf8[0];
    while (*cursor) {
        char *start = cursor;
        uint32_t quoted = 0;
        storm114::StrTokenize(&cursor, &token[0], (uint32_t)token.size(), delimiters, &quoted);
        if (cursor == start)
            break;
        const char *text = token.c_str();
        if (!*text)
            continue;
        if (!out.empty())
            out += ' ';
        if (quoted || *text == '/') {
            out += '"';
            out += text;
            out += '"';
        } else {
            out += text;
        }
    }
    return out;
}

} // namespace

extern "C" int STORMAPI SCmdRegisterArgument(unsigned flags, unsigned id, const char *name, void *variableptr,
                                             unsigned variablebytes, unsigned setvalue, unsigned setmask,
                                             SCMDCALLBACK callback) {
    size_t namelength = name ? strlen(name) : 0;
    if (namelength >= 24 || (variablebytes && !variableptr) ||
        (!(flags & 0x3000000) && !namelength) ||
        ((flags & 0x30000) == 0 && variableptr && variablebytes != 4)) {
        SErrSetLastError(87);
        return 0;
    }

    Trampoline trampoline = NULL;
    int slot = -1;
    if (callback) {
        if (s_used == kSlots) {
            SErrDisplayAppFatal(__FILE__, __LINE__, "SCmdRegisterArgument: more than %d callbacks", kSlots);
            return 0;
        }
        slot = s_used;
        s_callbacks[slot] = callback;
        trampoline = s_trampolines[slot];
    }

    int result = storm114::CmdRegisterArgument(flags, id, name, variableptr, variablebytes, setvalue, setmask,
                                               trampoline);
    if (result && slot >= 0)
        ++s_used;
    return result;
}

extern "C" int STORMAPI SCmdProcessCommandLine(SCMDEXTRACALLBACK extracallback, SCMDERRORCALLBACK errorcallback,
                                               SCMD_OPTIONS options) {
    s_extracallback = extracallback;
    s_errorcallback = errorcallback;
    s_options = options;
    std::string cmdline = CommandLine();
    storm114::CmdUnknownCallback extra =
        (extracallback || (options & SCMD_IGNORE_UNKNOWN_ARGS)) ? ExtraTrampoline : NULL;
    storm114::CmdErrorCallback error = errorcallback ? ErrorTrampoline : NULL;
    // The program name was the first token; CommandLine keeps it, so skip it as 1.14d does.
    return storm114::CmdProcess(&cmdline[0], 1, extra, error);
}
