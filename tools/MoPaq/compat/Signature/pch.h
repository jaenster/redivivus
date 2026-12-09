// Ours, not original: the 2024 Storm/OsClient/bc API the MoPaq tools were written against, mapped
// onto Redivivus's 1.14d Storm.
//
// Stand-in for the unrecovered precompiled header of Engine/Tools/Signature (pch.obj in Signature.dir).
// Its contents are not in the PDB; this is the set of headers the Signature units need.
#pragma once
// The C++ library headers first: compat/storm.h gives windows.h's min and max back as macros, which
// libstdc++ headers included after it cannot take.
#include "blz/iostream.h"

#include <windows.h>
#include <wincrypt.h>
#include <errno.h>
#include <malloc.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "storm.h"
#include "bc/string_ops.h"
