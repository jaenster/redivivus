// Ours, not original: the 2024 Storm/OsClient/bc API the MoPaq tools were written against, mapped
// onto Redivivus's 1.14d Storm.
//
// Stand-in for the unrecovered precompiled header of Tools/MoPaq (build/lib/Tools/MoPaq/pch.h), which
// the library units and the mopaq, modump, mocheck and MpqCmp units include first. Its real contents
// are not in the PDBs; this is the set of headers the reconstructed units need.
#pragma once
#include <windows.h>
#include <mmsystem.h>
#include <wincrypt.h>
#include <ctype.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "storm.h"
#include "bc/debug.h"
#include "seh.h"

// zlib contrib blast 1.3 (zlib.dir/blast.obj in the 2024 build): compat/blast.cpp adapts the 1.2 in
// 3rdparty/blast.
int blast(unsigned (*infun)(void *, unsigned char **), void *inhow,
          int (*outfun)(void *, unsigned char *, unsigned), void *outhow, unsigned *left, unsigned char **in);

#if defined(MOPAQ_CDECL_PROCS)
// sign.cpp keeps the CryptoAPI entry points it looks up in pointers declared without a calling
// convention: right on x64, where there is one convention, wrong on x86, where the APIs are
// __stdcall. In that unit GetProcAddress hands back, for those names, a __cdecl trampoline with the
// pointer's own signature that calls the real __stdcall entry point (compat/cdecl_procs.cpp).
#include "cdecl_procs.h"
#define GetProcAddress MoPaqGetCdeclProcAddress
#endif
