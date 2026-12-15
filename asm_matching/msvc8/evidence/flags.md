# Compiler flags: what was measured

Each flag decision here is an A/B: the whole tree built both ways, both audited
with the same function map, compared per module (`oracle abcompare`).
A flag is adopted only where it wins. Settled questions are marked DONE so
nobody re-runs them; numbers are as measured at the time and are not updated.

## /Oy- (keep the frame pointer) - DONE, adopted for every module

`/O2` implies `/Oy` (omit frame pointers). The original sets up EBP in most
of its functions, and our `/O2` build in almost none. Measured on tree
e52f3b7 with the map of that day:

```
module                            n  MATCH a  MATCH b  only a  only b    sim a    sim b
Bnclient                        223       53       68       0      15    0.636    0.713
D2CMP                           178       18       37       0      19    0.512    0.637
D2Client                       2932      534      647       1     114    0.581    0.643
D2Common                       1834      103      435       0     332    0.487    0.665
D2DDraw                          65       20       21       0       1    0.600    0.665
D2Direct3D                       75       12       13       0       1    0.557    0.613
D2Game                         2920      332      517       0     185    0.559    0.658
D2Gdi                            46       22       25       0       3    0.744    0.787
D2Glide                          54       16       18       0       2    0.607    0.663
D2Lang                           58        2        6       0       4    0.428    0.541
D2Launch                        265       90      101       0      11    0.750    0.794
D2MCPClient                      48       12       20       0       8    0.525    0.687
D2Multi                         190       41       47       0       6    0.640    0.697
D2Net                            41        4       19       0      15    0.619    0.820
D2Sound                          80       30       33       0       3    0.719    0.764
D2Win                           311       40       77       0      37    0.580    0.682
D2gfx                            86       21       51       0      30    0.640    0.843
Fog                             414       42       88       0      46    0.539    0.668
Storm                           532       59       90       0      31    0.451    0.533
total                         10352     1451     2313       1     863
```

a = `/O2 /EHsc /GS /MT ...`, b = the same plus `/Oy-`. `/Oy-` wins in every
module, by MATCH count and by mean similarity, and loses one function in the
whole tree. It is in the defaults (`scripts/oracle_config.py`), not in
`flags.tsv`. VC8 still omits the frame where a function needs none, which is
why the original's frameless functions match under `/Oy-` too. (D2's own crash
handler walks EBP chains, a plausible reason for the setting.)

## Compiler build: SP1 (14.00.50727.762) vs RTM (.42) - DONE, SP1

The linked CRT already says SP1 ([toolchain.md](toolchain.md), section 2).
The game code agrees. Tree e52f3b7, default flags with `/Oy-`, the same map;
a = SP1, b = RTM (`ORACLE_VC=rtm`):

```
module                            n  MATCH a  MATCH b  only a  only b    sim a    sim b
Bnclient                        211       59       59       0       0    0.716    0.716
D2CMP                           160       39       39       0       0    0.676    0.676
D2Client                       2859      653      621      33       1    0.656    0.651
D2Common                       1817      484      483       1       0    0.678    0.678
D2DDraw                          38       19       19       0       0    0.798    0.795
D2Direct3D                       88       14       14       0       0    0.612    0.612
D2Game                         2994      568      562       6       0    0.658    0.657
D2Gdi                            52       27       27       0       0    0.778    0.778
D2Glide                          56       18       18       0       0    0.665    0.665
D2Lang                           58        7        7       0       0    0.545    0.545
D2Launch                        269       96       96       0       0    0.760    0.760
D2MCPClient                      44       19       19       0       0    0.700    0.704
D2Multi                         176       47       46       1       0    0.700    0.698
D2Net                            38       16       16       0       0    0.806    0.806
D2Sound                          73       36       36       0       0    0.816    0.816
D2Win                           305       74       74       0       0    0.673    0.673
D2gfx                            87       56       56       0       0    0.876    0.875
Fog                             406       98       98       0       0    0.681    0.681
Storm                           446       84       84       0       0    0.541    0.541
total                         10177     2414     2374      41       1
```

SP1 matches 41 functions that RTM does not; RTM matches one that SP1 does
not. Two independent measurements, one answer.

## /Ob1 (inline only what is marked inline) - DONE, adopted for every module

VC6's `/O2` implied `/Ob1`; VC8's implies `/Ob2` (inline any suitable
function). Projects carried over from VC6 keep the former only if it was set
explicitly. Tree e52f3b7, `/O2 /Oy-` defaults, the same map; a = `/Ob2`
(implied), b = `/Ob1`:

```
module                            n  MATCH a  MATCH b  only a  only b    sim a    sim b
Bnclient                        211       59       61       0       2    0.716    0.722
D2CMP                           160       39       39       0       0    0.676    0.677
D2Client                       2859      653      656       0       3    0.656    0.658
D2Common                       1817      484      487       0       3    0.678    0.681
D2DDraw                          38       19       19       0       0    0.798    0.802
D2Direct3D                       88       14       15       0       1    0.612    0.627
D2Game                         2994      568      569       0       1    0.658    0.660
D2Gdi                            52       27       27       0       0    0.778    0.778
D2Glide                          56       18       19       0       1    0.665    0.689
D2Lang                           58        7        7       0       0    0.545    0.542
D2Launch                        269       96       97       0       1    0.760    0.762
D2MCPClient                      44       19       19       0       0    0.700    0.726
D2Multi                         176       47       47       0       0    0.700    0.701
D2Net                            38       16       16       0       0    0.806    0.812
D2Sound                          73       36       37       0       1    0.816    0.819
D2Win                           305       74       74       0       0    0.673    0.673
D2gfx                            87       56       58       0       2    0.876    0.880
Fog                             406       98       98       0       0    0.681    0.683
Storm                           446       84       85       0       1    0.541    0.563
total                         10177     2414     2430       0      16
```

Sixteen functions match only with `/Ob1`, none only without it, and mean
similarity rises in 17 of 19 modules. The mechanism is visible in each gained
function: under `/Ob2` VC8 expands a small callee inline where the original
calls it (e.g. `LoadAllPanelAssets` at 00453d90: two global stores
instead of `call 004b8720`).

## /GS- (no stack cookies) - DONE, adopted for the client-side modules

`/GS` is VC8's default and the original has security cookies (`mov eax,
[___security_cookie]; xor eax, ebp` in the prologue, `__security_check_cookie`
before each return) - but not everywhere. Counted over the mapped functions
on tree 288d593 (a cookie in the original's prologue / in our object's):

```
module        cookie in both   only ours   only original
Bnclient                  61           2               3
D2CMP                      6           2               0
D2Common                  27          15              12
D2Game                    95         187               5
D2Lang                    12           0               0
D2Launch                   1          51               0
D2Net                      3           0               0
Fog                       84           3              22
Storm                     35           5              12
D2Client                   0         370               0
D2DDraw                    0          12               0
D2Direct3D                 0          10               0
D2Gdi                      0           2               0
D2Glide                    0           6               0
D2MCPClient                0          19               0
D2Multi                    0          69               0
D2Sound                    0           2               0
D2Win                      0          53               0
D2gfx                      0           2               0
```

The client-side modules - before 1.14 each its own DLL project - have no
cookie in any function, while their char buffers (`char szPath[260]`) would
get one under `/GS`. The A/B, the whole tree with `/GS-` against the baseline
(a = `/GS`, b = `/GS-`), same map:

```
module                            n  MATCH a  MATCH b  only a  only b    sim a    sim b
Bnclient                        305      102      102       0       0    0.740    0.718
D2CMP                           183       47       47       0       0    0.676    0.674
D2Client                       3139      844      868       0      24    0.694    0.707
D2Common                       2032      562      563       0       1    0.696    0.695
D2DDraw                          68       25       25       0       0    0.708    0.722
D2Direct3D                      137       24       24       0       0    0.621    0.627
D2Game                         3693      849      868       0      19    0.706    0.710
D2Gdi                            66       33       34       0       1    0.769    0.775
D2Glide                         108       32       32       0       0    0.656    0.666
D2Lang                           62        8        8       0       0    0.567    0.559
D2Launch                        268      115      118       0       3    0.818    0.839
D2MCPClient                      77       39       40       0       1    0.766    0.812
D2Multi                         205       60       70       1      11    0.717    0.766
D2Net                            56       32       32       0       0    0.855    0.847
D2Sound                          90       43       43       0       0    0.813    0.815
D2Win                           306       77       80       0       3    0.704    0.722
D2gfx                            98       61       61       0       0    0.854    0.856
Fog                             485      120      118       2       0    0.666    0.645
Storm                           697      158      158       0       0    0.607    0.601
total                         12075     3231     3291       3      63
```

`/GS-` wins, losing nothing, in D2Client, D2Launch, D2MCPClient, D2Multi,
D2Win and D2Gdi, and raises similarity without a MATCH change in D2DDraw,
D2Direct3D, D2Glide, D2Sound and D2gfx, whose originals have no cookie
either: adopted for all eleven (`flags.tsv`). The one function D2Multi loses,
AppModeMultiplayerReturnAppModeCaller (00442150), calls
RunChatLobbyScreen, which a static promotion had made static; without
a cookie VC8 gives it a register convention of its own (EAX), where the
original passes ECX - the promotion is undone, not the flag. The single
cookie the original has in these modules, D2InitCheckCommandLineOrLoadItFromRegistry
(00405f00), lies in Fog's address range: Fog code filed under
D2Launch/Engine/, which keeps `/GS`.

D2Game gains under `/GS-` too, but its original has cookies (95 functions in
the census): it was built with `/GS`. Its functions with a cookie only on our side keep
packets in `uint8_t aPacket[N]` locals where the original had packet structs
(VC8 protects byte arrays, not structs of scalars) - a type in the database,
not a flag. Fog, Storm, Bnclient, D2Lang, D2Net and D2CMP get worse without
`/GS`.

## /O1 (minimise size) - DONE, rejected everywhere

Before 1.14 a module could have been built for size. The whole tree with
`/O1` in place of `/O2` (a = `/O2`, b = `/O1`), same map, on tree d618181
with the next commit applied:

```
module                            n  MATCH a  MATCH b  only a  only b    sim a    sim b
Bnclient                        320      107       43      64       0    0.745    0.552
D2CMP                           186       66       35      31       0    0.707    0.522
D2Client                       3203      971      417     554       0    0.724    0.538
D2Common                       2065      719      284     440       5    0.723    0.544
D2DDraw                          69       26       19       7       0    0.742    0.553
D2Direct3D                      138       31       11      20       0    0.666    0.481
D2Game                         3737      978      279     699       0    0.729    0.511
D2Gdi                            66       36       24      12       0    0.792    0.635
D2Glide                         118       35       15      20       0    0.684    0.506
D2Lang                           66        8        1       7       0    0.568    0.383
D2Launch                        271      127       19     108       0    0.847    0.582
D2MCPClient                      81       44       27      17       0    0.819    0.697
D2Multi                         216       78        9      69       0    0.786    0.558
D2Net                            56       33        5      28       0    0.856    0.577
D2Sound                          92       46       28      18       0    0.823    0.669
D2Win                           311      113       60      53       0    0.752    0.589
D2gfx                            98       69       20      49       0    0.879    0.633
Fog                             490      133       51      83       1    0.675    0.490
Storm                           711      171       70     103       2    0.623    0.454
total                         12294     3791     1417    2382       8
```

Every module loses most of its matches: `/O2` stays the default. The few
functions that match only under `/O1` are too few to say more than that some
object may have been built differently; they are not adopted.


## /O1 for D2Hell - DONE, adopted for D2Hell

The whole-tree `/O1` run above rejects it per module, but D2Hell was not a module
of its own there. In 1.14d the D2Hell library is one tightly packed block,
0x516d8b-0x517e2f (4260 bytes, about 31 functions):

- every function start in the block is unaligned with no padding between functions;
  every `/O2` module aligns its functions to 16 bytes (outside the CRT only this block
  starts functions unaligned);
- `push imm; pop reg` occurs 7 times in the block's 1380 instructions and nowhere else
  in the game code (the CRT, built for size, has 135).

A/B on the D2Hell TU and on the block's functions filed elsewhere, `/O2` against
`/O1 /Oy- /Ob1`, each TU built without the precompiled header: 12 functions newly
exact (729 bytes; in D2Hell GetFileSize, RegisterErrorHandler,
ShowFormattedErrorWithArgs), one worse (TSList_UnlinkAll). `/Os` and `/O1 /Oy-` give
the same code, so the two are not told apart. RTM and SP1 give identical code at `/O1`.

`/Y-` is required: under the precompiled header `/O1` is silently dropped (C4653).
Only the functions filed under `D2Hell/` get the row; the rest of the block is filed in
Fog/Archive, Storm/Source/SSystem, Bnclient, D2Common/DataTbls and D2Client and gains
only once its namespace moves to D2Hell. Pointed out by Mir Drualga (D2Hell was built
`/O1` in earlier versions).

## zlib, PKWARE and Bnclient SHA1 (Ghidra v1877 moves) - DONE, rejected

Ghidra v1871-v1877 moved the zlib 1.2.8 objects into `Storm::_3rdparty::zlib`, the
PKWARE DCL functions (006b01b0..006b1290) into `PKWARE` and SHA1
Init/Update/Final/Transform into `Bnclient::SHA1`, so each is a TU of its own and
can carry a row. Candidates: the genuine zlib 1.2.8 sources match 87/87 only
with `/Gr /Ob2`; PKWARE omits its frame pointer; SHA1 is fastcall throughout.
Tree a036800a1 (regen v1877), the same map; a = the rows above, b = a plus the
candidate row:

```
module                    n  MATCH a  MATCH b  only a  only b    sim a    sim b
Storm/3rdparty/zlib      87       30       30       0       0    0.713    0.713   b = /Y- /Ob2
PKWARE/PKWARE            16        0        0       0       0    0.261    0.286   b = /Y- /Oy
Bnclient/SHA1             4        1        1       0       0    0.518    0.518   b = /Gr
```

None gains a function; none is adopted.

- zlib `/Y- /Gr /Ob2` does not compile: under `/Gr` the CRT headers' `__cdecl`
  `_strrev` and d2_platform.h's redeclaration without a convention disagree
  (C2373) in all nine TUs, and Storm and Warden then lose ten zlib symbols at the
  link. `/Gr` is redundant anyway: the tree already spells `__fastcall` on 56 of
  zlib's functions, which is what `/Gr` gave the original sources. Without it,
  `/Ob2` (with `/Y-`, so the precompiled header does not drop it) changes no
  function's code: the 57 non-matching zlib functions differ for other reasons.
- PKWARE `/Y- /Oy` raises similarity but matches nothing.
- SHA1 under the precompiled header: `/Gr` changes no byte, since its four
  functions are explicitly `__fastcall`. Not tried with `/Y-`: it includes
  d2_platform.h, which is what made zlib's `/Gr` fail.

D2Hell's row (`/Y- /O1 /Oy- /Ob1`, above) now covers 36 mapped functions
instead of 17 after the v1871 move of the misfiled block: 18 MATCH, against 9 at
v1870 (897431ade).

## zlib 1.2.8 genuine sources - DONE, `/Y- /Ob2` adopted for zlib

With the genuine zlib 1.2.8 bodies (see 3rdparty/Storm/3rdparty/zlib/README.md) in
place of the generated ones, the original's inlining of static helpers shows: 1.14d's
deflate_stored, deflate_fast and the rest carry flush_pending inline, inflateReset2
carries inflateReset, as `/Ob2` (any function) gives and `/Ob1` (marked inline only)
does not. The generated bodies had that inlining spelled out by hand, which is why the
v1877 trial above saw no change. `/Y-` keeps the precompiled header from dropping it.

Measured on 96ad1a2d9 (drive v): the row alone, generated bodies, 0 gained / 0 lost.
With the genuine bodies, 9721 -> 9737 non-CRT MATCH (+16 / -0; zlib 61 -> 75 of its 92 rows
(87 functions and five one-byte tr_static_init stubs), Bnclient SHA1 +2).

## Symbol phase (the declarations ahead of a function) - DONE, not a flag

Not a flag but the compile context, measured the same way. VC8 breaks some
ties in scheduling and register allocation by the symbol numbers the front
end hands out in declaration order, modulo 64: a function's code can change
when nothing but the number of declarations ahead of a symbol it refers to
does. DestroyCompositeUnit (005041b0) matched on tree ece1012 and
stopped matching on 674b9c2, its TU untouched: that commit removed
declarations from headers the precompiled header includes. On the bench
(`oracle snippet`), `extern int` declarations inserted ahead of its TU's code
flip it back and forth - none to three of them differ, four to 52 match,
period 64 (68 and 132 match, 64 and 128 differ) - and so do function
declarations and a struct, while macros, comments and declarations after the
function do not. The symbol that matters is the `""` literal its assertion
pushes: declarations inserted before that literal's first use (in
sAssertNotNull) flip it, declarations after it do not, and creating the
literal first makes the inserted declarations inert. It matched again, its
TU still untouched, once `fix_static --demote` put five functions'
declarations back into headers the precompiled header includes.

The whole tree, every symbol shifted by k declarations force-included ahead
of everything (tree 674b9c2, the map of that day; a = baseline, b = shifted):

```
k     MATCH a   MATCH b   only a   only b
16       4153      4154        0        1
32       4153      4154        0        1
64       4153      4153        0        0
```

At k = 64, 159 of the tree's 14266 functions still compile differently
(`oracle objdiff`; the residue is not the only input for a few), all of them
differing from the original either way; at 16 and 32 the one function
gained is DestroyCompositeUnit. The effect is
real and rare: it decides about one function's match, and it is not
adopted - a phase tuned per TU would fit a free parameter per object for
almost nothing.

What it does settle:

* **The precompiled header is not codegen-neutral in the strict sense.** It
  numbers the symbols differently: without it, DestroyCompositeUnit
  matches, and its matching and differing residues are exactly those under
  the PCH shifted by 25. A PCH build is one phase among 64, as good as any;
  the 19 objects build.py's docstring cites as identical with and without it
  held no function this sensitive.
* **A header edit can flip an untouched function.** A declaration added to or
  removed from a header in the precompiled header shifts the phase of every
  TU. Before calling such a function's loss a regression of the source,
  shift its phase on the bench (a line of `extern int` declarations ahead of
  its TU's code, a few counts between 0 and 63): if one count brings the
  match back, the source is right and the edit only moved the phase.

Symbol-count sensitive, their TUs untouched: the crashy names and file split
took seven crashy declarations out of Fog.h and one out of Game.h (they now
live in crashy's own public headers), which moved the phase of every TU
including those headers. These functions matched before and differ after,
each `INSN_MATCH` (same instructions, other registers); none is in crashy:

```
00439210  D2Launch::CharSel::UpdateSelectedCharDisplay
0048dd90  D2Client::UI::Inv::LoadItemDesc
0049c9c0  D2Client::UI::Waypoint::DrawWaypoint
004bfdd0  D2Client::UI::UseItem::TextDrawCashDisplay
004e89a0  D2Client::UI::SkillDesc::CalcElemDamageRange
00504570  D2Win::Src::D2Comp::AllocTxtItems
0051d370  Bnclient::BnSend::NewsSaveToCache
0060a9d0  D2CMP::SRC::GfxHash::UnlinkCacheEntry
0061fcf0  D2Common::DATATBLS::LvlTbls::AllocTxtAutomap
00633730  D2Common::DATATBLS::ItemTbls::AllocTxtMagicAffixes
00633f40  D2Common::DATATBLS::ItemTbls::AllocTxtRareAffixes
006571a0  D2Common::DATATBLS::MonsterTbls::AllocTxtMonstats2
0065adc0  D2Common::DATATBLS::TokTbls::AllocTxtPlrmodePlrtype
00661b20  D2Common::DATATBLS::MissileTbls::AllocTxtMissiles
006b8950  D2Direct3D::Renderer::DrawWallTileWithPerspective
```

Keeping the seven Fog.h declarations under their new names (same count)
brought all but 0049c9c0 and 004bfdd0 back, and putting one declaration back
into Game.h made the Waypoint and UseItem objects identical again: the source
is right, the phase moved. They are not recovered by padding declarations;
the next header edit that shifts these TUs' phase may bring them back.

## Per-TU flag sweep - done, nothing adopted

Each candidate flag appended to the defaults for the whole tree (rows of
`flags.tsv` still applied after it), built and audited against the baseline
map, then compared TU by TU: a TU-level row would be adopted only where the
flag gains a function and loses none. Baseline 11815 MATCH (game code).

```
experiment   gained   lost   TUs that gain
/Ob2              0    361   none
/GS- (all)        2    229   PlayerSave2 (+1 -0), PlayerSave (+1 -5)
/Oi-              0    510   none
/O1 /Oy- /Ob1     0   9269   none (D2Hell keeps its row)
/Oy               1   6401   ErrorManager (+1 GetInstructionPointer, -16)
/EHa              0      5   none
```

* **/Ob2 + `__declspec(noinline)`.** Not a single function of the tree
  matches under `/Ob2` that does not match under `/Ob1`. Marking the called
  bodies `noinline` can at best restore the `/Ob1` result, so the pair adds
  nothing over `/Ob1` for the tree as it is; the inlining the original did do
  is spelled out in the bodies (and in zlib's genuine sources, which keep
  their row).
* **/GS per TU.** The cookie census per TU (original: a call to
  `__security_check_cookie`, 00681a48; ours: the function's code changes under
  `/GS-`) leaves no TU to flip. Every TU that has a cookie in one of our
  functions where the original has none also has functions whose cookie the
  original does have: 47 such functions in 27 TUs (Storm/SReg 5, D2Game
  PlayerSave 5, Fog/Debug 3, SUnitInactive 3, LvlTbls 3, ...). Those are
  locals typed as byte arrays where the original had scalars or structs, not a
  flag. The client-side modules' originals have no cookie in any TU, which
  their `/GS-` rows already give. PlayerSave2's gain under `/GS-`
  (SaveWaypoints, 005693e0) is of that kind: two of the TU's functions carry
  a cookie in the original.
* **/Oy.** GetInstructionPointer (00408090) matches only without a frame
  pointer; the rest of Fog/Src/ErrorManager needs one. Three Fog/Engine/Application
  module walkers (00404ab0, 00404c60, 00404dc0) and FileExists
  (00404330) also omit the frame in the original. A per-function setting
  (`#pragma optimize("y", on)` in the source), not a TU flag.
* **/Od.** PaletteLoadFromFile (006009c0) is unoptimised code in the original
  (every argument spilled, the path literal copied with `rep movsd`); under
  `/Od` alone it goes from OUR-32 to OUR-22, the rest is its body. The other
  seven functions of D2CMP/Pallete are optimised: again a per-function setting.
* **/Oi-.** The original calls `memset` 1097 times and `memcpy` 141 times and
  `strlen`/`strcmp`/`memcmp` never (always expanded); `/O2`'s intrinsics
  already reproduce that.

## /EHa for Fog - DONE, adopted for Fog

The sweep above found nothing for `/EHa` because the tree then spelled every C++ EH frame by hand
(`ExceptionList`, a try-level local, a `__GSHandlerCheck_EH_*` stub), and a hand-written frame is
the same under either model. Once LogManager's message queue was written as the classes it is (TSList,
TSLinkedNode and TSLink with real constructors and destructors), the frames told the models apart:

* `~TSLinkedNode` (0040faa0), `TSList()` (0040fb50) and `TSLinkedNode()` (0040fcb0) contain no call
  that can throw, yet the original gives each a FuncInfo frame with a state for the members built so
  far. Under `/EHsc` VC8 proves no exception can arise and drops the frame; under `/EHa` (any
  instruction may fault) it keeps it, byte for byte.
* `TSList::Clear` (0040fed0) inlines `~Message`, whose body is empty: the original still spills `this`
  to the frame and sets state -1 before the base destructor call. Only `/EHa` does that.

Measured with the row on `Source/Fog/`: all 24 Fog TUs rebuilt and checked, those five functions and
`~TSList` (0040fd90) MATCH, no function of the module loses its MATCH. The other modules keep `/EHsc`
until a class there is modelled and measured the same way.

## /GL (LTCG) per module - DONE, crashy adopted (below)

The flags table is keyed by original module (flags.tsv): a module's settings apply to every TU
of it, since before 1.14 each module was its own project. A module with `/GL` compiles to IL
and the build links all such objects `/LTCG` and cuts the generated code back into objects
(zig/src/ltcg.zig): the outside world is every other object's references plus the runtime's
entries, imports bind to the Platform SDK libraries, the rest to stubs. Checked on the plain
objects first: routed through the same link and cut, the whole tree audits identically
(13881 of 14901, 2173279 bytes, tree d43961f).

Evidence for /GL in the binary: the Rich header counts 12 `Utc1400_LTCG_CPP` objects against
512 `Utc1400_CPP`, so at most 12 objects, not a large module. Register-passed arguments between
our TUs in the crash block 00401000..004067d0 (objects.tsv: crashy 00401540 from
Fog/Engine/Application and Fog/File; Fog/Debug 00401df0, 004020d0 from Application;
Fog/File 00404010, 00404150 from crashy; Application 00405250 from Fog/File) and the lock
constructor taking `this` on the stack and returning it (00401a40) point there. Each module
that owns TUs in that block, measured whole-tree, `oracle check /`, against 13881:

```
module /GL           MATCH   gained                       lost
crashy               13881   00401000 CRT_LocalTime_Thunk 00401a30 ILT_strrchr
crashy + Game        13875   00401000                     00401a30; Game::Main 004059a0, 004059d0,
                                                          00405f00, 004064c0, 004065e0, 004066e0
Fog (24 TUs)         13636   net -245, in both Fog bands
```

* **Game**: LTCG gives Main's functions that only Main calls a convention of its own
  (PreInitApplication 004064c0 takes argc on the stack and argv in ECX;
  InitD2IniAndIgnorelist 004059a0 becomes `ret 4`). The original keeps the declared
  `__fastcall` (`cmp ecx, 1` on entry). So Main.obj was not `/GL`.
* **crashy**: one for, one against. ILT_strrchr keeps its frame and tail-jumps in the original;
  LTCG passes its arguments in registers. Net zero at the time; superseded by "/GL for crashy"
  below, which explains ILT_strrchr and adopts the flag.
* **Fog**: 24 TUs in two bands, more than the 12 objects the Rich header allows, and it loses
  245: rejected.

A per-TU subset (Fog/File, Fog/Engine/Application, Fog/Debug, linked together) gains nothing
of the 14 Fog/Debug and Application functions with the register traits and loses 8 more in
Fog/Debug's own band: their registers are better explained by the functions having shared one
object with their callers (file-static helpers, a TU-placement question) than by `/GL`. The 12
LTCG objects remain unlocated apart from crashy (below); none of the game modules is one.

The reference's /GL list (45 functions, 16 of them not MATCH: the 14 above and
D2Common's 00633f40, 0064d0d0) is no exclusion for the oracle: the other 29
(Collision, D2CMP) already MATCH without `/GL`, and the headline never left any of them out.

## /GL for crashy - DONE, adopted for crashy

crashy (3rdparty/crashy/src, 00401000..00405250; one object in the tree until it was split into its
source files) was built `/GL`. The
evidence is in its dbghelp wrappers, which each hold an empty `CDbgHelpLock` (enter the critical
section in the constructor, leave it in the destructor):

* the original gives the lock **no stack slot**: the cookie of LoadModuleSymbols, WalkStackFrame
  and the others sits 4 bytes higher than plain VC8 puts it, so every `_ehhandler$` reads it at
  another EBP offset (the ten "displacement" rows);
* the lock's unwind funclet is a **bare `jmp`** to the destructor (006ca570: `jmp 00401a60`), with
  no `lea ecx,[ebp-X]`.

VC8 `/O2` without LTCG always materialises the empty object and passes `this`, in every form
probed. Only `/GL` + `/LTCG` drops both. It is module-wide evidence: all ten wrappers show it.

Measured whole-tree, `oracle check /`, against 14370 of 14887 (tree 8c36d12):

```
step                                              headline   crashy TU incl. EH rows
/GL on the crashy row                             14372      +26 -6
ltcg.zig keeps addresses that data holds           14373      +26 -5   DebugThread back
inline COMDATs taken from an ordinary object       14374      +26 -4   00401a30 back
LoadModuleSymbols returns DWORD64                  14375      +27 -3   00402460, 006ca615
```

Gained (headline): 00401000 CRT_LocalTime_Thunk, 00401df0 GetModuleInfoForAddress, 00402280
SetSymbolSearchPath, 00402460 LoadModuleSymbols, 00402530 UnloadModuleSymbols, 004025f0
WalkStackFrame, 00402ae0 CleanupDebugSymbols, 004041f0 STRING_FormatVarArgs; and the
funclet/handler pairs of all ten wrappers. No other module's figures move (ltcg.zig runs only
for `/GL` modules). What each step corrects:

* **DebugThread (00401a70) was a measurement artifact.** Its `__except` filter and handler
  (00401adf, 00401ae3) are reached only through the SEH scope table, a data reference into the
  middle of the function. The cut threw that reference away, so the decoder took the filter bytes
  for dead padding (OUR-3 with 0 byte diffs). ltcg.zig now writes every address inside a cut
  function that the image's data holds as a reference against that function plus its offset
  (an `.xdata` section), as the compiler's own object holds its scope table, and the decoder starts
  there as it does for the original.
* **00401a30 is `<string.h>`'s inline overload `strrchr(char *, int)`, not a crashy function.**
  Probed (scratch `gl2/`): when a `/GL` object and an ordinary object both define an inline
  function's COMDAT, link.exe keeps the ordinary object's copy - declared convention, ordinary code
  - and places it among the LTCG code. The original's 00401a30 is that copy byte for byte
  (`push ebp; mov ebp,esp; pop ebp; jmp strrchr`); LTCG's own would take EAX/ECX. ltcg.zig now
  adds, for each inline COMDAT a `/GL` unit defines that an ordinary object of the build defines
  too, the first such object to the `/LTCG` link (a donor), so the cut holds the copy link.exe
  keeps. crashy's `ILT_strrchr` wrapper is gone; the source map names 00401a30 `strrchr`.
  (Ghidra still calls it ILT_strrchr.)
* **LoadModuleSymbols (00402460) returns SymLoadModule64's DWORD64.** The original keeps EDX in
  EDI across LeaveCriticalSection and zeroes EDX on the failure path. With the lock slot gone the
  missing `push edi` showed in the handler's cookie offset (006ca615); without `/GL` the slot had
  hidden it.

Lost under the module's `/GL` alone, recovered by `/GL-` (below):

```
00402b60 StackFrame              mov eax,ecx; zero 0x24 bytes     ECX in, LTCG gives EAX
00402bc0 ModuleInfo              mov eax,ecx; zero a 0x228 entry  ECX in, LTCG gives EAX
00402c30 CollectModulesCallback copy an entry into the table     ECX/EDX in, LTCG gives EAX/EDX
```

Nothing in Game.exe calls or points at them, and LTCG gives every uncalled function a register
convention of its own (probed: a free `__fastcall` function, a non-inline constructor and a member
function with an argument all move `this` or the first argument to EAX). Their neighbours 00402b50, 00402b80 and 00402ba0 do take
EAX, so they are LTCG code, and the three sit between them function by function: not a separate
object. So the three are COMDATs link.exe took from an ordinary object, as 00401a30 is: the shapes
are a `thiscall` constructor returning `this` (0x24 bytes = D2CrashFrameStrc, 0x228 =
D2FogDebugModuleEntryStrc) and an inline `__fastcall` table append (crashy's module enumeration
expands the same append). Which ordinary object defined them is not in the binary: no code outside
crashy holds an expanded copy of either constructor or the append. Net +5 at the time.

Inventing the non-`/GL` translation unit that used them (the structs' constructors and the append
as header inlines, and a use of each) would be steering. What the binary does show is that their
code is ordinary code, so each now sits in a file of its own beside its source file
(`src/win/Logging_<Function>.cpp`) with a `tu` row of `/GL-`: compiled as an ordinary object of
crashy, outside its `/LTCG` link. Measured `oracle check crashy` on tree c30529b8f: +3 (00402b60,
00402bc0, 00402c30), -0. The other crashy functions not MATCH were tried the same way on the
bench (`oracle snippet`, which compiles crashy without `/GL`, with `/Ob2`, `/GS-`, `/Oy`, `/EHa`,
`/EHsc`): none matches. EnumerateAndDumpAllFunctions (00402ee0) passes the module table to
00404dc0 in EDI, a convention only LTCG gives, so it is LTCG code itself; the rest differ in
frame and register allocation that no flag of an ordinary compile reproduces.

## LTCG groups of their own - DONE, no row left

A `/GL` module is code-generated by one `/LTCG` link of all its objects, so a function's
registers depend on every other function of the module: LTCG picks a custom convention for each
non-exported function from how its callers and callees allocate registers. That coupling is real
for crashy (an 8-byte aligned frame in the Toolhelp enumerator 00404dc0 alone loses seven MATCHes
elsewhere in the module: Report::AddAttachment, the stack capture, the path helpers, the unwinder), but a
function the original linked in a smaller LTCG unit cannot be expressed by the module link.

An `ltcg<TAB>path.cpp<TAB>group<TAB>evidence` row in flags.tsv gives a TU a link of its own:
the TU compiles `/GL` (`/Y- /GL` appended when its flags lack it), and every TU of the same group
is linked `/LTCG` together, before the module links, with the rest of the build as its outside
world (zig/src/ltcg.zig `materializeGroup`). Every public function of the group is a root, as an
`/INCLUDE` would make it, so an uncalled public function keeps its declared convention; static
functions still get LTCG's own. The group's code is then cut back into objects and placed and
compared like any other. A row with `/GL-` in the TU's `tu` row is refused.

Probe on tree 85db7c783: StackFrame (00402b60) moved from its `/GL-` row to a group of its
own stays MATCH (ECX in, as declared, where the module link gives an uncalled function EAX), and
`oracle check crashy` is unchanged otherwise (-0). The `/GL-` row stays: it is the simpler
explanation and the binary does not tell the two apart. No crashy function not MATCH was won by a
group of its own: the ones whose registers differ (GetSymbolNameForAddress 00401f10,
ParseModuleHeaders 004049a0, AddModuleToList 00404ab0, the module enumerators 00404c60, 00404dc0,
00404f20) are called within the module and take their convention from that call cluster, so a
group would have to carry the whole cluster.

No row is left (tree of 2026-12-13). The stack trace printer had the one row until crashy's
sources took the forms the executable's own link needs: one `CDbgHelpLock` for DebugHelp.cpp and
Logging_StackTrace.cpp (src/win/DbgHelpLock.h, 00401a40 and 00401a60), the three dbghelp lookups
asking `StackTraceSymbolsReady`, and the debugger query an inline function of its own. With these
the module link gives the printer (00403100), the describer (00405250) and the symbol-name lookup
(00401f10) the original's code, the audit is 14887 of 14887 without the row, and it compares the
lock's unwind funclet of PurgeSymbols (006ca570) as well. With the row the same tree loses nine
functions: the group's object defines the lock's constructor too, the module link takes an inline
function from an ordinary object that defines it (zig/src/ltcg.zig), and so the constructor
differs in 18 bytes, the seven dbghelp wrappers that take the lock (004021d0, 00402280, 00402380,
00402460, 00402530, 004025f0, 00402ae0) pass `this` with one more instruction, and
MiniDumpThreadWrite (004026d0) differs in one byte. The rest of this section describes the group
as it was.

The stack trace printer's group (tree of 2026-12-10, `ltcg` row `stacktrace`): the original links
the printer LogStackFrames (00403100), the address describer GetSymbol
(00405250), the symbol-name lookup GetSymbolNameForAddress (00401f10) and the lookups and
formatter they call as one `/LTCG` unit with the printer its only root. In crashy's module link the
symbol-name lookup takes its address on the stack and its name in ESI (OUR-3), the describer
differs in 348 bytes and the printer by two instructions. In a group of their own all three match,
given three things the group alone cannot supply:

* The dbghelp entry points take the address as one 64-bit argument (src/win/WinUtils.h's x86 typedefs
  pass two DWORDs). Its zero high half is what the original keeps in ESI; with two DWORDs LTCG
  gives the lookup another convention (bench: cl /GL and link /LTCG of the unit alone).
* The lookup enters the lock and calls SymGetModuleInfo64 through second names of the lock and the
  pointer (`/alternatename` under VC8, as Source/globals/D2Common.cpp does for sgtDataTable), which
  the code generator treats as other objects. A `volatile` reload instead loads the pointer into
  ECX and calls through it.
* An inline function is no root. The lock's destructor is an inline member; the unwind funclet
  jumps to its out-of-line copy (00401a60 in the original). As a root it costs the lookup 8 bytes of
  frame (0xac0 against 0xab8). `materializeGroup` now leaves out of the roots every function the
  first link's map flags `i`, which is what link.exe does with an inline function nothing outside
  references (zig/src/ltcg.zig).

The printer, the describer, the three lookups (00401df0, 00401f10, 004020d0) and the line formatter
(00402d60) live in the group's unit (3rdparty/crashy/src/win/Logging_StackTrace.cpp), the describer and
the formatter file-local as in the original; the thread-stack helpers (00401480, 00401540) stay in
src/win/BlizzardError.cpp, the unwinder in src/win/StackTrace.cpp calls them, and the unit has file-local copies of them. /Ob2 is not
needed (the filename helper and the symbol-engine check are forced inline).

## Per-function settings - DONE: a pragma where one exists, else a file of its own

What VC8 SP1 lets the source say about one function, measured on the bench (`oracle snippet`,
the function between the pragmas against the same function without them):

|in the source|under VC8 SP1|
|-|-|
|`#pragma optimize("y", on)`|works: that function alone without a frame pointer (/Oy)|
|`#pragma optimize("", off)`|works: that function unoptimised, intrinsics kept (as `/Od /Oi`)|
|`#pragma optimize("s", on)`, `("t", off)`|works: favour size|
|`__pragma(...)`|accepted, so the pragma can sit in a macro (`D2_VC8_OPTIMIZE`, d2_platform.h)|
|`#pragma strict_gs_check(on)`|accepted, but only adds cookies (an int array got one); cannot remove one|
|`__declspec(safebuffers)`|error C2485: VC8 has no per-function /GS-|
|`#pragma check_stack(off)`|no effect on the cookie|
|`#pragma auto_inline(off)`, `inline_depth(0)`|accepted; under /Ob1 nothing is expanded automatically anyway, and neither turns /Ob2 on|
|/EHa, /EHsc|no pragma|

So `/Oy`, `/Od` and `/O1`'s favour-size go in the source (`D2_VC8_OPTIMIZE(list, on|off)` ...
`D2_VC8_OPTIMIZE_END`, which only VC8 sees); `/GS-`, `/EH*` and `/Ob*` for one function need a
file of its own and a `tu` row in flags.tsv. In a `/GL` module the row's `/GL-` takes `/GL` away
(an ordinary object, outside the `/LTCG` link; zig/src/flagtable.zig); it is refused in a module
not built `/GL`. The `tu` row was checked on PaletteLoadFromFile
(006009c0) moved into a file of its own: `/Od` alone is ignored under the precompiled header
(C4653; the loader now refuses an `/O` row without `/Y-`), `/Y- /Od` calls strcpy/strcat instead
of expanding them, `/Y- /Od /Oi` matches - the same bytes the pragma gives in place, which is
what the tree keeps.

Neither a flag nor a unit of its own matches anything by itself on the tree of 2026-12-09
(14486 MATCH):

* `/GS-` for every TU: 0 gained, 474 lost; the four functions that come closer are crashy's,
  whose code LTCG decides. The earlier sweep (above) found the same for `/Ob2`, `/EHa`, `/O1`.
* 36 non-MATCH functions compiled as if alone (their TU with every other non-inline function
  reduced to a declaration; 20 more use file-local data and cannot be split without sharing
  it): none changed status.
* `D2_VC8_OPTIMIZE("y", on)` around crashy's three module walkers (00404ab0, 00404c60,
  00404dc0, which omit the frame pointer in the original): all three further off under `/GL`.

`/Ob2` for one file: BigBufferMul (004242c0) matches in `Source/Storm/Source/SBig_Mul.cpp` with a
`/Y- /Ob2` row, its container helpers written as inline members that `/Ob2` expands by its own
choice. It also needs BigBufferGetWord (004212d0), the callee, defined in the same file:
knowing the body, VC8 leaves the unused register slot of the thiscall-as-fastcall translation
unset and keeps values in the registers the callee does not touch. SBig.cpp's other callers of
GetWord match with only its declaration. `/GS-` on the whole of SBig.cpp changes none of the
SBig functions that differ and loses BigData's constructor and destructor and SBigNew with their
EH handlers.

`/Ob2` for a whole file with `#pragma auto_inline(off)`: SFileReadFileEx2 (0041aad0) loads its output
buffer (EDI) before the overlapped pointer (EDX) where the read-ahead target is set, only under `/Ob2`,
though nothing more is expanded into it (379 instructions either way). `/Ob2` on the whole of
SFile.cpp loses about 60 of its functions to automatic inlining; with `#pragma auto_inline(off)` at
the top of the file none is lost and SFileReadFileEx2 matches (`/GS-` alone: 7 lost, no gain).
So `/Ob2` decides more than what gets expanded, and the pragma keeps its inlining to what `/Ob1`
does. This gives `/Ob2` to one function without a file of its own, provided the rest of its file
matches the same way.

What did match: the original's unoptimised functions, written out in the form `/Od` keeps -
PaletteLoadFromFile (006009c0) and LoadMonsterPalShift (00477170) - and
TriggerManualStackDump (0040d7d0), whose register capture is inline assembly. Under `/Od` the
frame order follows the block nesting, not the declaration order (all 24 orders of
LoadMonsterPalShift's four scalars gave the same frame); a static callee's parameter
order decides which argument is loaded first.

## _USE_32BIT_TIME_T (32-bit time_t) - DONE, adopted for every module

With VC8 a C++ call to `time()` is the `static __inline` function of `<time.inl>`. It calls
`_time32` when `_USE_32BIT_TIME_T` is defined and `_time64` otherwise, and, being a
file-static inline, it leaves its out-of-line copy at the head of every object that calls it.

* Every call to the C runtime's clock from game code goes to `_time32` (006850e6): HighResTimer,
  CharSel, Launcher, BnSend, net_sid, grid, SRP, PlayerSave2 and Seed. No game function calls
  `_time64`, `_localtime64` or `_gmtime64`; only crashy does (00401010, 00401100), and its source
  names `_time64` and `__time64_t` itself, so the define does not touch it.
* Ten functions are that copy, `push eax; call _time32; add esp, 4; ret` (00410790, 004379c0,
  0043c530, 0051a470, 0051dc70, 00521b40, 00522bb0, 00527db0, 00568d60, 00650dd0). Each is the
  first function of an original object, and none has a caller.

So the game modules were built with `_USE_32BIT_TIME_T`, as projects carried over from VC6 (where
time_t had 32 bits) usually were. The define is in `vc8_compat.h`, the header every VC8 compile
includes first (beside `_WIN32_WINNT`, the other project-wide setting there), rather than in module
rows: no module of the game uses a 64-bit time_t, and the precompiled header must see it. Measured
with the precompiled header on the units above and on the 31 other units that include
`Source/Bnclient/SRP/SRP.h` (two of them also without it): no function changes, and each unit
that calls `time()` gains the copy, byte-identical at its address. VC8 rejects the define for an
x64 target (crtdefs.h), so `vc8_compat.h` defines it only without `_WIN64`; the sources build either
way, since they use `time_t` where the original did and keep `__time32_t` in the 4-byte record
fields.
