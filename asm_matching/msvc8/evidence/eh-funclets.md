# C++ unwind funclets are pieces of their own

Measured 2026-12-06 on 17b8e53ef (whole tree built, `oracle check /`, carve only changed).

## What the carve did

VC8 emits a C++ EH frame's helpers apart from the function, in `.text$x`: for each function
the unwind funclets (`__unwindfunclet$f$0..n`, the code each FuncInfo unwind-map entry names)
and then its `__ehhandler$f` stub. The linker lays these out back to back, so a run reads

    006ca570  jmp ...                   __unwindfunclet$CleanupDebugSymbols$0
    006ca575  mov edx,[esp+8] ... jmp   __ehhandler$CleanupDebugSymbols
    006ca590  jmp ...                   __unwindfunclet$WriteCrashDumpViaThread$0
    006ca595  mov edx,[esp+8] ... jmp   __ehhandler$WriteCrashDumpViaThread

The carve took every code address data points at but that is no start as a root of the piece
before it (the rule for SEH funclets and catch blocks, which VC8 lays out inside their
function). A funclet on the 16-byte grid after padding was a start through the pad rule; one
right after a stub or after another funclet was not, so it joined the stub or funclet before
it. The stub then compared with the next function's first funclet glued to its end
(`__ehhandler$CleanupDebugSymbols` 006ca575..006ca595, 8 insns against our 7: OUR-1), and a
funclet piece held its function's later funclets (006c9df0 held three, 006ca026 a stub and
four).

## The rule (zig/src/refimage.zig ehTargets, carve)

Every unwind-map target of a FuncInfo (magic 0x19930520..22, the unwind map base-relocated)
that lies in `.text` is a start, reason `unwind`. Catch blocks (try-map handler entries) and
SEH filters, `__except` and `__finally` blocks stay roots of their function: VC8 compiles
those in the function's frame and COMDAT (evidence/seh-funclets.md). All 83 unwind-map
targets of the image lie in the `.text$x` run 006c9bf0..006ca6c5; 52 were starts already
(pad rule), 31 were roots and are now pieces of their own. No other piece changes extent;
two pieces only gain a reason (0060f930 `jmp+next`: a funclet decoded on its own now tail-jumps
there; 006c9d70, 006c9ff0 `fptr+next`).

## Effect (`oracle check /`, the same objects)

- headline before: 14142 of 14887 functions MATCH (95.00%), 2213513 of 2612819 bytes (84.72%)
- headline after:  14142 of 14887 functions MATCH (95.00%), 2213513 of 2612819 bytes (84.72%)

The headline does not move, and must not: every piece the change touches is an
`__ehhandler` stub or an unwind funclet, and those are in the "compiler EH code left out"
class (audit.zig ehStarts), outside both the function and the byte denominator. That class
grows from 117 to 148 pieces with the same 2245 bytes (the 31 funclets were already counted
inside the pieces they were glued to). Original functions 15888 -> 15919.

Whole binary (left-out classes included), every changed row:

|piece|before|after|
|-|-|-|
|9 Fog::Debug `__ehhandler$` stubs 006ca575..006ca675|OUR-1 (8 vs 7 insns)|8 INSN_MATCH, 006ca615 MATCH|
|006ca026 `__GSHandlerCheck_EH_6ca026`|OUR-20 (stub + 4 funclets)|INSN_COUNT_MATCH (2 vs 2)|
|006ca170 EditBoxWrapperClass ctor funclets|one piece, OUR-2|$0 and $1 both MATCH|
|006c9df0 LogList::NewNode funclets $0 $2 $1|one piece, unmapped|three pieces, all MATCH|

Mapped and compared 15575 -> 15579, MATCH 14780 -> 14786. The eight stubs that are
INSN_MATCH differ in one byte: the /GS cookie displacement in `mov ecx, [edx-N]`
(CleanupDebugSymbols: ours -8, the original -0x18), which follows the parent's frame layout,
so it is the parent's to fix, not the stub's. No MATCH is lost.
