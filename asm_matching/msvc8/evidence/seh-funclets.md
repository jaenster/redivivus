# SEH __except and __finally blocks belong to their function

Measured 2026-12-06 on e595df114 (whole tree built, `oracle check /`, carve only changed).

## What the carve did

VC8 lays out an `__except` filter expression, an `__except` block and a `__finally` block
inside the function that holds the `__try`. The SEH scope table names them by address:
`{enclosing level, filter, handler}` per record, after 16 bytes of cookie offsets for SEH4
(`push -2`, `_except_handler4`, /GS) and from the table's start for SEH3 (`push -1`,
`_except_handler3`, /GS-, which D2Client and D2Sound use). The carve read them as starts:

- filter and handler are adjacent base-relocated pointers, which the vtable rule takes as two
  methods (DebugThread, DEBUG_EnumerateModulesViaPEB, DEBUG_UnwindStackFrames,
  EnqueueFormattedLogMessage, WARDEN_DecryptModule);
- the normal path calls the `__finally` block (`mov [ebp-4], -2; call $finally`), and the call
  rule took the target as a start (D2FILE_GetSignerOrganization 00517df5, two bytes past the
  handler 00517df3, whose `xor ebx, ebx` re-materialises the zero the block compares with;
  SOUNDUTIL_ReadVersionResource 00516c01);
- the SEH3 tables were not read at all, so 00516bfc came in through the data rule.

The parent was then compared without its funclets while our object holds them (VC8 emits the
funclets in the function's COMDAT), and the funclet pieces counted as 14 uncompared originals.
DebugThread showed this best: the reference "function" 00401ae3 held the parent's own epilogue.

One of the 14 is no SEH at all: 0040d80e in TriggerManualStackDump is the target of
`call $+5; pop [ebp-...]`, the original reading EIP for its CONTEXT. A call to the next
instruction that pops is no function start.

## Why pairing, not the "compiler EH code left out" class

The left-out class is the C++ EH machinery: `__ehhandler` stubs and the unwind funclets a
FuncInfo names. Those live apart from their function, in their own COMDATs, and the source
spells none of their bytes. SEH funclets are the opposite: the filter expression, the handler
block and the finally block are the source's own statements, compiled in the function's
frame (`[ebp-...]` locals) and in its COMDAT. So they are compared, as part of their function:
MATCH only when our function emits the same bytes for them too. They are not left out.

## The rule (zig/src/refimage.zig sehScopeTargets)

A scope table is read only behind a real SEH frame: the inline form
`push -2|-1; push table; push handler; mov eax, fs:[0]`, or `push size; push table; call P`
with P called from 8 or more such sites (the shared SEH prolog). A table's filters and
handlers are never vtable starts; a call target in the straight-line run from a handler
entry is no start when the call is from at most 64 bytes before it (a handler that is a
function of its own, the CRT's `__finally { _unlockexit(); }` naming `_unlockexit`, is called
from afar and stays a start). What the funclets call still counts as called, and a function
whose last funclet ends on the 16-byte grid still lets the next function start there.

## Effect (`oracle check /`, the same objects)

- before: 14131 of 14901 functions MATCH (94.83%), 2207571 of 2612809 bytes (84.49%)
- after:  14133 of 14887 functions MATCH (94.94%), 2208222 of 2612819 bytes (84.51%)

The 14 pieces join their 8 parents. No MATCH is lost. DebugThread and
EnqueueFormattedLogMessage MATCH: our source already had the original's `__try/__except`.
The others are now compared honestly: DEBUG_EnumerateModulesViaPEB OUR-1,
DEBUG_UnwindStackFrames INSN_COUNT_MATCH, TriggerManualStackDump INSN_COUNT_MATCH,
WARDEN_DecryptModule OUR+18, SOUNDUTIL_ReadVersionResource OUR-2,
D2FILE_GetSignerOrganization OUR+4. The total grows by 10 bytes that no carved function
held before (the tail of D2FILE_GetSignerOrganization's funclet run, 00517e2f..00517e39,
which only the funclet's own decode reached). In the runtime run (left out of the headline)
119 funclet starts merge the same way.
