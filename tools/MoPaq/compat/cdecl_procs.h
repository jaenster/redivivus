// Ours, not original: the 2024 Storm/OsClient/bc API the MoPaq tools were written against, mapped
// onto Redivivus's 1.14d Storm.
//
// GetProcAddress for a unit that calls what it looks up through pointers without a calling convention
// (see pch.h). On x86 the CryptoAPI names sign.cpp asks for come back as __cdecl trampolines; every
// other name, and every name on x64, is the real GetProcAddress.
#pragma once
#include <windows.h>

FARPROC __cdecl MoPaqGetCdeclProcAddress(HMODULE module, LPCSTR name);
