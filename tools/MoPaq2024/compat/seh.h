// Ours, not original: the 2024 Storm/OsClient/bc API the MoPaq tools were written against, mapped
// onto Redivivus's 1.14d Storm.
//
// MSVC structured exception handling keywords for compilers that do not parse them (mingw g++). The
// sources keep the original text:
//
//     __try { ... __leave; ... } __finally { cleanup }
//
// becomes a block, a jump to a label in front of the cleanup, and the cleanup. On the normal path
// and on every __leave this runs the cleanup exactly as MSVC does. What it does not do: run the
// cleanup while an exception (an access violation, say) unwinds through the __try block. Under MSVC
// the __finally block runs and the exception continues; here the exception leaves the function
// without the cleanup. Only sign.cpp uses these keywords, and its cleanup releases CryptoAPI handles,
// wipes and unlocks the key buffer, and deletes the temporary key set, so after a crash inside
// SignFile the key container "Blizzard_Storm" may be left behind. One __try per function.
#pragma once

#if !defined(_MSC_VER)
#define __try
#define __leave goto seh_finally_
#define __finally seh_finally_:
#endif
