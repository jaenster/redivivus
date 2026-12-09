# Byte matching

Redivivus is the shipped 1.14d `Game.exe`, recovered as source that builds. Byte matching
is how that claim is checked, one function at a time: compile the tree with the compiler
that built the original, Visual C++ 2005 SP1, and compare the machine code of each
function with the code in the shipped executable.

Where the code comes out identical, the source is a faithful reading of that function. Where it
does not, the difference shows where the reading is still off.

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="asm_matching/msvc8/evidence/byte-match-dark.svg">
  <img alt="The original's code split by how closely the rebuild matches it" src="asm_matching/msvc8/evidence/byte-match-light.svg">
</picture>

## What is compared

Both sides are reduced to the same view before they are compared:

- **The original** is carved into functions and decoded instruction by instruction, so
  switch tables and padding are never read as code.
- **The rebuild** is read from the compiler's object files, one section per function, with
  the exact relocations.
- **Addresses are masked.** The rebuild links at different addresses, so every field that
  holds an address is compared by *what it names* instead: a function by its original
  address, an import by name, a string by its content, a switch table by its offset. A call
  to the wrong function still counts as a difference; a call to the right function at a
  different address does not.

Nothing else is masked. Register choice, instruction order, stack-frame layout and
constants must all be identical.

## The kinds of match

Each function gets one status, from strictest to loosest:

|Status|In plain words|
|-|-|
|`MATCH`|The whole function is identical, and every function, string and import it refers to is the right one|
|`REF_DIFF`|Identical bytes, but a reference names a different function, string or import|
|`INSN_MATCH`|The same instructions in the same order, but some registers or offsets differ|
|`INSN_COUNT_MATCH`|The same number of instructions, but some are different instructions|
|`OUR+N` / `OUR-N`|The rebuild has N more or N fewer instructions than the original|

The headline counts only `MATCH`. One differing instruction anywhere in a function, a
register picked differently, say, keeps the whole function out. That makes the headline
strict, and it is why it looks low next to the second figure below.

## Two figures

The headline counts the bytes of **whole matching functions**.

Inside functions that do not match yet, most instructions usually already do. The audit
aligns the two instruction sequences of every compared function and counts the original's
bytes that sit in identical instructions. That second figure is always higher. Both are
honest; they answer different questions:

- **Whole functions:** how much of the program is provably the original code?
- **Matching instructions:** how much of the code is already right, even in functions that still differ elsewhere?

Instructions match by chance too: every function starts and ends the same way, and
`push 0` is everywhere. As a control, each original function was paired with a *wrong*
function of similar size from the same source file and scored the same way; that comes
to about 7% of the code (measured on the Ghidra v1790 evidence). So nearly all of the
matching instructions come from the reconstruction, not from shared prologues and
idioms.

The diagram above splits the original's code into these kinds. Its numbers come from
the same run as [`audit.tsv.summary`](asm_matching/msvc8/evidence/audit.tsv.summary).

## What is counted

- **The denominator is the original's code**, function by function, at its real extent.
  Padding between functions is not counted. A switch table inside a function is counted the
  same way on both sides.
- **The C runtime is left out.** Visual C++ 2005 linked its runtime (libcmt) into the
  original statically, and the rebuild links a runtime instead of reconstructing it. Those
  functions are paired with the compiler's own libraries and still measured, but they are
  not in the headline. The whole-binary figures, runtime included, are in the summary as well.
- **Code the compiler generates for C++ exceptions is left out:** the `__ehhandler` stubs
  and the unwind funclets the binary's own exception tables name. No source line produces
  them on their own; they come with the function that has the `try` or the destructor.
- **The PKWARE Data Compression Library is left out.** Its 16 functions are byte-identical
  to the objects of the prebuilt 1997 `IMPLODE.LIB`, which no Visual C++ 2005 compile
  produced: they match only by linking that library, so they are not in the headline.
- **Original functions with no counterpart in the tree** count as not matching. They are
  real gaps.
- **Recovered unreferenced functions count as original functions.** They are code in 1.14d
  that nothing calls by a direct reference and that Ghidra never defined as a function, in the
  tree as placeholders named `Unreferenced_<address>`, or `<twin>_Unref_<address>` where the
  bytes repeat a named function. They stay in the denominator; the README's second row leaves
  the identical ones out of the identical count only.

Over the whole binary, runtime included, at this commit: 15,189 of 15,919
functions (95.4%), 2,456,818 of 2,765,476 bytes (88.84%). The function count fell from 16,021 when
the carve stopped splitting SEH filter, __except and __finally blocks off their functions
(`asm_matching/msvc8/evidence/seh-funclets.md`), and rose to 15,919 when it carved the unwind
funclets as their own pieces (`asm_matching/msvc8/evidence/eh-funclets.md`).

## Data

The function figures cannot see a table. `oracle data` (or `ORACLE_DATA=1` after the
function audit) compares every initialised data symbol of our objects (tables, globals,
their initialisers) with the bytes 1.14d holds at that symbol's address. A pointer in the
data counts as equal when both sides point at the same function, global or string.
Ghidra's `.rdata`/`.data` items are the denominator. The totals are in
[`data-audit.tsv.summary`](asm_matching/msvc8/evidence/data-audit.tsv.summary), the rate by
size in [`datatrend.tsv`](asm_matching/msvc8/evidence/datatrend.tsv).

It compares contents per symbol, not where the linker places them: the order of the
linked sections is a separate, later question. Uninitialised data (`.bss`) is compared by
size and alignment only. Items that exist only at run time, import slots and the
compiler's exception and RTTI tables are left out, and the summary counts them.

## What it does not say

- **A function that does not match is not necessarily wrong.** It may behave identically
  and differ in register allocation or block order. The reverse holds, though: a matching
  function is the original code.
- **It says nothing about the C++ around the code:** names, comments, how the source is
  split into files. Those come from the reverse engineering, not from the compiler.
- **Not every MATCH rests on evidence for its form.** Where only the match chose between
  equivalent ways of writing a function, the commit says so in a `codegen-chosen:` trailer
  (see [CONTRIBUTING.md](CONTRIBUTING.md)); `git log --grep=codegen-chosen` counts them.
- **It is one compiler's view.** The Mac build of 1.14 is the same game compiled by a
  different compiler, and would see different things.

## Running it

The oracle is in [`asm_matching/msvc8/`](asm_matching/msvc8/README.md). It needs the
original `Game.exe` and the compiler. It runs under wine on macOS and Linux, and in CI the
tree is compiled with the same compiler on every change. What the compiler sees is the tree
rewritten for C++03 by the generator's VC8 translation. That is committed as generated
source in `asm_matching/msvc8/translated/`, refreshed with every export, and
`oracle build` compiles it when no translator is installed. Its README covers setup, how
functions are paired and judged, the per-directory flags, and how to read `oracle diff`.
