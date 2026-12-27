# Testing

The tree's test programs run under CTest. Each is a target outside `all`: build it, then run
`ctest` in the build directory. A Windows program built on macOS or Linux runs under wine, found
on `PATH` at configure time. The tests that need the game's tables read the 1.14d MPQs from
`REDIVIVUS_TEST_DATA_DIR`, which defaults to `RD_TEST_DATA_DIR` or `D2_MPQ_DIR` from the
environment at configure time. Without the MPQs those tests say they skipped.

|Test|Target|Builds|What it checks|
|-|-|-|-|
|`redivivus_engine_test`|`redivivus_engine_test`|every server build (`REDIVIVUS_SERVER=ON`)|doctest cases on the engine's own tables: item rolling and map generation, below|
|`redivivus_drlg_test`|`redivivus_drlg_test`|every server build|map generation next to the retail engine ([server-api.md](server-api.md))|
|`redivivus_client_test`|`redivivus_client_test`|the i686 mingw game build|the client's own code without a window or the MPQs: how long rain and snow last|

```sh
# arm64 macOS
cmake -S . -B build-mac -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/mac-appleclang.cmake \
      -DD2_XCODE="$(xcode-select -p)" -DREDIVIVUS_SERVER=ON -DREDIVIVUS_TEST_DATA_DIR=<MPQ dir>
cmake --build build-mac --target redivivus_engine_test redivivus_drlg_test
ctest --test-dir build-mac --output-on-failure

# i686 (the reference) and x86-64, mingw, run under wine
cmake -S . -B build-i686 -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-i686.cmake \
      -DREDIVIVUS_SERVER=ON -DREDIVIVUS_TEST_DATA_DIR=<MPQ dir>
cmake --build build-i686 --target redivivus_engine_test redivivus_drlg_test
ctest --test-dir build-i686 --output-on-failure
```

### Under the sanitizers

`REDIVIVUS_CHECKED` selects the one checked build a build directory makes; none is a release.

|Value|Compiler|What it adds|
|-|-|-|
|`OFF`|any|nothing (the default)|
|`loud`|mingw-w64 GCC|0xFE-filled locals, stack canaries, array index checks and guard zones between globals, each reported at the defect (`Redivivus/d2_loud.cpp`)|
|`loud-playable`|mingw-w64 GCC|`loud` without the stack canaries, so a long session keeps running|
|`asan`|clang|AddressSanitizer and UndefinedBehaviorSanitizer on every unit and test program|
|`ubsan`|clang|UndefinedBehaviorSanitizer alone|

A `-DREDIVIVUS_CHECKED=asan` build instruments every unit and test program. Fog's pools then take every block from malloc (`REDIVIVUS_SANITIZE_MALLOC`), so
AddressSanitizer sees each block's bounds; the cases on the pools' slot layout skip. Storm's own
heap (SMem) stays invisible to it. `Redivivus/tools/sanitize.sh <build>` runs the tests with every
report logged and none fatal, and writes them to `<build>/sanitize/report.<pid>`; a clean run writes
none. The reads 1.14d makes past an object itself are left out: `Redivivus/tools/sanitize-ignore.txt`
(compile time), `ubsan.supp` and `asan.supp` (run time), each line with the asm address.

```sh
cmake -S . -B build-san -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/mac-appleclang.cmake \
      -DD2_XCODE="$(xcode-select -p)" -DREDIVIVUS_SERVER=ON -DREDIVIVUS_TEST_DATA_DIR=<MPQ dir> \
      -DREDIVIVUS_CHECKED=asan
cmake --build build-san --target d2_tests
Redivivus/tools/sanitize.sh build-san
```

## The engine tests

`Redivivus/Server/test/engine` is one program with doctest cases ([3rdparty/doctest](../3rdparty/doctest)).
`engine_test_main.cpp` starts the server library on the MPQs. It runs the cases on the server
thread from the first tick, so a case can call any engine function the server itself calls. The
tables load once per run. A game and its seeds are each case's own step: `EngineTest::CreateGame`
in `engine_test.h` makes a game whose map seed is set before an act loads. A new kind of test is a
new `.cpp` beside the others; CMake picks it up.

The program takes doctest's arguments: `-tc='sweep*'` runs one case, `-ltc` lists them and `-s`
prints the passing checks too.

### Item rolling

`itemroll_test.cpp` makes items with the functions the game server makes them with, from fixed
seeds, and writes each one as one line: the case, a digest (code, quality, item level, file
index, affixes, flags, sockets, seeds, the stat list) and the save file's bitstream
(`SerializeItem`) in hex. Nothing in a line depends on a pointer, the clock or memory layout.

- Templates (`CreateFromTemplate`): 53 base items across the kinds (weapons, armor, jewelry,
  charms, jewels, runes, gems, gold, ammunition, potions, scrolls, books, keys), times the
  qualities a server asks for each, times item levels 1, 25, 52, 85 and 99, times two seeds.
- Generation contexts (`CreateItemInstance`): ten gear bases at each difficulty, forced
  ethereal and socketed or not, at four qualities.
- Treasure classes (`RollItemAndGetTreasureClass`): every 13th treasure class from a
  monster, at magic find 0, 300 and 1000, on Normal and Hell, up to 16 drops each.
- Indestructible (`ind` keys): the bases of the 16 uniques and 5 set items whose rows carry
  `indestruct` (Properties.txt func 20, stat 152), from a template at item levels 75 and 99 and
  through the drop context on Hell, ethereal or not; seeds that roll the magic suffix "of Ages"
  (alvl 50), and the same seeds at item level 49 on bases where that is below its alvl; and 384
  low, normal, superior and rare items on bases with durability (and the phase blade, which has
  none) that must never be indestructible.

The `sweep:` case compares every line with `Redivivus/Server/test/engine/itemroll.golden`.
That file holds 5002 lines (4534 items, 1.1 MB, 224 KB gzipped). On a difference it names
the first line that differs, the field, and for the bitstream the bit. The other cases
check the seed generator, magic find's diminishing returns, two rolls of one seed, and that
every template item reads back from its own bitstream bit for bit.

The `indestructible:` case reads every item of the matrix as it rolls. An item is indestructible
when the client would write "Indestructible" under it: stat 152, or a base with durability (items.txt
`durability`, not `nodurability`) whose max durability is 0. That must hold exactly for the unique
and set rows that carry `indestruct` and for "of Ages" at an affix level of 50 or more, and never
for the `ind never` items, which keep their durability. The stat digest of a line lists the
item's own stats, not its affixes', so stat 152 shows in the bitstream, not in `stats=`. Runewords
(Eternity, Oath, Death) and a socketed Zod rune are the sources the matrix does not make: none of
the three entry points sockets an item.

|Variable|Meaning|
|-|-|
|`RD_ITEMROLL_GOLDEN`|the golden file the sweep compares with (ctest sets it)|
|`RD_ITEMROLL_OUT`|write this run's lines there too|
|`RD_ITEMROLL_TRACE=1`|print each case's key before it rolls: a halt then names its case|
|`RD_ITEMROLL_CASES`|the case file the sweep runs and the `cases:` case checks (ctest sets it)|
|`RD_ITEMROLL_CASES_OUT`|write the case matrix this build makes there|

The matrix is also a file, `Redivivus/Server/test/engine/itemroll.cases`: the fixture on its first
line, then per case the engine call, its numbers (class, quality, item level, seeds, difficulty,
the drop context's flags, treasure class, magic find, monster level) and the key its lines carry.
The sweep runs it, the `cases:` case fails when it is not what `itemroll_test.cpp` builds, and a run
of the original 1.14d `Game.exe` reads the same file (d2gs, `D2GS_ITEM_DUMP`), so the two cannot
drift apart. After a change to the matrix, write it again with
`RD_ITEMROLL_CASES_OUT=Redivivus/Server/test/engine/itemroll.cases ... -tc='cases*'`.

The golden file comes from an i686 build only, and only when a change means to alter what an
item rolls:

```sh
RD_TEST_DATA_DIR=<MPQ dir> RD_ITEMROLL_OUT=Redivivus/Server/test/engine/itemroll.golden \
  wine build-i686/redivivus_engine_test.exe -tc='sweep*'
```

### The original engine rolls the golden file

The golden file is also what the original 1.14d `Game.exe` rolls. On 2026-12-08 d2gs
(jaenster/d2-dedicated-server, branch `itemdump`, `tools/item-dump.sh`, `D2GS_ITEM_DUMP`) ran
`itemroll.cases` inside the original engine under wine: the same fixture and seeds, the same entry
points at their 1.14d addresses, the digest from the engine's own item accessors and the bitstream
from its own `SerializeItem`. Its 4491 lines were byte for byte `itemroll.golden`. On the same
day it ran the matrix with the indestructible cases, and its 5002 lines are byte for byte the
golden file the i686 and the arm64 builds roll:

|What|Value|
|-|-|
|`Game.exe` (1.14d)|md5 `2b3600c10ee0d6387675a2f6cf0ebed2`|
|MPQs|`d2-clean-114d`, the ones `RD_TEST_DATA_DIR` names for the tree|
|the original's lines = `itemroll.golden`|sha256 `0ac14d6e43845033b69b9bf6ec392e9607ecfc56f98a3417f395fae4863e9954`|
|the capture, kept outside git|`~/code/re/diablo2/oracle/captures/itemroll-114d/itemroll.original.lines.gz` (the 4491-line run beside it as `itemroll-4491.*`)|

A change that alters the golden file has to show the original rolling the new lines too:
`D2_INSTALL=<1.14d dir> tools/item-dump.sh <itemroll.cases> <out>` in d2gs, then compare.

### Why the i686 build is the reference

The golden file is only as good as the functions that rolled it. These figures show how much of
that code is the original's machine code byte for byte (`asm_matching/msvc8/evidence/audit.tsv`).
`asm_matching/msvc8/oracle closure` (oracle-zig's `closure`) measures it in two ways. Both live on
the [`byte-match`](https://github.com/jaenster/redivivus/tree/byte-match) branch; the commands below run in a checkout of it, and the figures
were measured there.

- What the cases ran: a build with `-DCMAKE_CXX_FLAGS="-finstrument-functions
  -DD2_ENGINE_TEST_CALLS=1"` records every function entered while the cases run
  (`RD_TEST_CALLS_OUT=<file>`). The tool then names each one from the program's symbols and looks
  it up in `audit.tsv`. CMake's compiler check cannot link with that flag, so configure with
  `-DCMAKE_TRY_COMPILE_TARGET_TYPE=STATIC_LIBRARY` as well:

  ```sh
  RD_TEST_CALLS_OUT=calls.txt wine build-i686-calls/redivivus_engine_test.exe
  asm_matching/msvc8/oracle closure --calls calls.txt --binary build-i686-calls/redivivus_engine_test.exe
  ```

- What the entry points can reach, from Game.exe alone, with no run: calls, jumps and function
  addresses, plus up to 64 dwords of every data table the code references (`--no-tables` leaves
  the tables out). This over-approximates.

  ```sh
  D2_GAME_EXE=<1.14d Game.exe> asm_matching/msvc8/oracle closure CreateFromTemplate CreateItemInstance \
      RollItemAndGetTreasureClass SerializeItem ITEMSCreateEx ExtractItemDetails
  ```

Measured on the i686 build:

|Closure|Functions|MATCH|Bytes MATCH|
|-|-|-|-|
|run by the engine cases, game setup included|866|823 (95.0%)|146,798 of 170,952 (85.9%)|
|static, calls and address operands|2968|2839 (95.7%)|455,406 of 528,523 (86.2%)|
|static, with data tables|10109|9743 (96.4%)|1,779,992 of 2,016,250 (88.3%)|

The run also entered 913 functions that have no row in `audit.tsv`: inline helpers, Redivivus'
own code and doctest. These are the functions the cases ran that are not MATCH. Where the tree
could still roll differently from 1.14d, it is in one of these:

|Address|Function|Status|Bytes|
|-|-|-|-|
|`005566b0`|D2Game::ITEMS::Items::Drop::RollUniqueItem|OUR-3|942|
|`0055a6d0`|D2Game::ITEMS::Items::Drop::RollItemToDrop|OUR+11|2253|
|`005c1560`|D2Game::SKILLS::Items::RollMagicAffix|OUR+2|883|
|`0062fff0`|D2Common::ITEMS::Items::SerializeComplexItem|OUR-73|4800|
|`0065c730`|D2Common::ITEMS::ItemMods::sGetPropertyFromAffix|OUR+8|112|
|`0065ea50`|D2Common::ITEMS::ItemMods::AddStatToItem|OUR-1|223|
|`0065f470`|D2Common::ITEMS::ItemMods::AddSkillOnEvent|INSN_COUNT_MATCH|288|
|`0065fec0`|D2Common::ITEMS::ItemMods::ApplyRuneAndGemStats|OUR-1|476|
|`00626200`|D2Common::Stats::StatsEx::CalcCombinedStatValue|OUR+8|1212|
|`00627340`|D2Common::Stats::StatsEx::RemoveAllStats|INSN_MATCH|195|
|`00553060`|D2Game::UNIT::SUnit::InsertUnitIntoHashTable|OUR-2|137|
|`005416b0`|D2Game::GAME::Event::sSetEventInternal|INSN_COUNT_MATCH|276|
|`005b2a00`|D2Game::Monster::Create::CreateMonster|OUR+9|1300|
|`005739d0`|D2Game::Monster::RollComponentAppearance|OUR-4|260|
|`005475e0`|D2Game::Monster::MonsterRegion::sPopulateMonsterTypes|OUR+8|991|
|`00536070`|D2Game::UNIT::sunitproxy::AllocNpcControl|OUR+1|1176|
|`00623f50`|D2Common::Units::UpdateAnimSpeed|OUR-4|1086|
|`0061bb80`|D2Common::Environment::sDrlgEnvUpdateLightIntensity|OUR+1|344|
|`00642da0`|D2Common::Drlg::AllocDrlgActMisc|OUR+3|460|
|`0066ac40`|D2Common::Drlg::DrlgRoom::GetRandomPresetSpawnPoint|INSN_MATCH|316|
|`0066c220`|D2Common::Drlg::DrlgRoom::LinkNearRoomsByVis|OUR+1|329|
|`006772c0`|D2Common::Drlg::OutPlace::sParseLevelData|OUR+8|762|
|`00680200`|D2Common::Drlg::OutWild::FillBorderCornersAndPresets|INSN_COUNT_MATCH|451|
|`00681000`|D2Common::Drlg::CalcExitTargetPositions|OUR-1|576|
|`00681630`|D2Common::Drlg::PathSearchStep|OUR+1|406|
|`004107d0`|Fog::Src::LogManager::Atomic64Load|OUR+5|20|
|`00413800`|Storm::Source::SSTR::SStrPack|OUR-4|502|
|`0041aad0`|Storm::Source::SFile::SFileReadFileEx2|OUR-8|1165|
|`006b0330`|Storm::_3rdparty::PKWARE::explode::Expand|OUR+26|250|
|`006b0430`|Storm::_3rdparty::PKWARE::explode::DecodeLit|OUR-35|426|
|`006b05e0`|Storm::_3rdparty::PKWARE::explode::DecodeDist|OUR-1|126|
|`006b0660`|Storm::_3rdparty::PKWARE::explode::WasteBits|OUR+3|144|
|`006b06f0`|Storm::_3rdparty::PKWARE::explode::GenDecodeTabs|OUR+7|58|
|`006b0830`|Storm::_3rdparty::PKWARE::explode::lmemcpy|OUR+2|55|
|`00451000`|TSHashTableReuse<>::InternalNew|OUR-2|170|
|`0052e650` `006030e0` `0060f1d0` `0060f590`|TSHashTable<>::Ptr (four instances)|OUR-9, OUR-9, OUR-3, OUR-3|85, 85, 119, 119|
|`00530600` `006045b0` `00610840` `00610ca0`|TSHashTable<>::MonitorFullness (four instances)|OUR-5|144 each|

The first ten are on the item path itself. The rest build the game, its first act and the two
monsters, or read the MPQs.

### What the 64-bit builds got wrong

Each of these made the arm64 build roll differently from the golden file. Both are fixed, and the
sweep catches them again if they come back.

- **Bool fields holding counts.** The tree declared some Items.txt and Objects.txt columns
  `bool` that the game fills with small numbers: `gemsockets` (up to 6), `durwarning` (7),
  `qntwarning` (5), `gemapplytype` (2) and Objects.txt `DrawUnder` (2). Reading a `bool`, clang
  on arm64 keeps bit 0 only, while gcc on i686 happens to read the whole byte. On arm64, items
  with an even socket maximum got no sockets, and every later roll on the seed moved. The
  fields are `uint8_t` now.
- **A stride written as a number.** `RollItemToDrop` indexed its treasure-class
  stack as `depth * 0x14`, the entry's size on 32-bit. On 64-bit the entry is 0x18 bytes, so a
  nested class read its parent's quality ratios and drop flags from the wrong entry. It is
  `sizeof` now, with a `static_assert` that the 32-bit size stays 0x14.
- **Two pointers read as a rectangle.** The road search of the Act I wilderness
  (`PathSearchStep`) checks each step against the bounds of the level's 8-tile grid,
  which it reads as a `D2DrlgCoordsStrc` at offset 0x54 of the wilderness data: on 32-bit the
  two grid pointers there (always null) are the origin, then the width and height. With 8-byte
  pointers the width and height read as zero, every step failed, the Act I wilderness levels got
  no roads, and everything rolled after them moved. Found by the map test below; the 64-bit
  builds now spell the rectangle out, the 32-bit code is unchanged.

### Map generation

`drlg_golden_test.cpp` generates every level of all five acts, as the retail engine did for its
dump ([drlg.md](drlg.md), "The oracle"): per seed the game's map seed is set, then per act the act
is freed, made again (`AllocAct`, as `InitDrlgAct` makes it) and every level of the act is
generated in level order (`GetLevelAndAlloc`, then `InitLevel` when it has no rooms yet). Each
level is written as the dump's own JSON line, byte for byte: the level's type, seed, room count
and rectangle; per room its rectangle, seed, flags, other flags, DT1 mask, the DS1 selection (the
LvlPrest row and picked file, or the maze or outdoor sub-type, sub-theme and picked sub-theme), the
near rooms `DefineRoomsNear` finds (as indices into the level's room list) and the count of
orthogonal links; for a wilderness level the vertex chain of each road. Tile coordinates
throughout, as the dump has them. Two things the dump did through a hook are done by hand: its
`oflags` predate `sApplyRoomExStateFlags`, so the bit that sets is taken back out, and the
near list is `DefineRoomsNear`'s, which is file-static in the tree, so the test follows it with
the same distance test and bubble pass.

The golden data is the engine's `cross100_roads.jsonl` (101 seeds, 13,737 level lines, 131 MB).
It is not in the repository: `Redivivus/Server/test/engine/drlg.golden` (279 KB) keeps, per seed
and level, the FNV-1a 64 hash of the engine's line, written by `drlg_golden.ts` from the dump. A
hash that differs names the seed and level; to name the room and field, run against the dump
itself. The seed 305419896 block of the dump holds level 109 twice (the second from the live
spawn act, room flag 0x40000 set); the first one counts.

|Variable|Meaning|
|-|-|
|`RD_DRLG_GOLDEN`|`drlg.golden` (ctest sets it)|
|`RD_DRLG_JSONL`|compare with an engine dump instead: every seed in it, a difference named down to the room (or road vertex) and field, both values. The long run is the decompressed `cross1000_roads.jsonl` (1001 seeds, 1.3 GB)|
|`RD_DRLG_SEEDS=<n>`|only the first n seeds|
|`RD_DRLG_OUT`|also write this run's lines, in the dump's format|

```sh
gunzip -k cross1000_roads.jsonl.gz      # d2-drlg/src/golden, beside cross100_roads.jsonl
RD_TEST_DATA_DIR=<MPQ dir> RD_DRLG_JSONL=<dir>/cross1000_roads.jsonl \
  build-mac/redivivus_engine_test -tc='drlg*'
```

|Build|cross100 (ctest)|cross1000|
|-|-|-|
|arm64 macOS|13,736 of 13,736 levels, 6 s|136,136 of 136,136, 78 s|
|i686 mingw under wine|13,736 of 13,736, 20 s|136,136 of 136,136, 3 min|
|x86-64 mingw under wine|13,736 of 13,736|not run|

Before the rectangle fix above, arm64 matched 390 of 408 levels on the first three seeds: the six
Act I wilderness levels (2 to 7) of each differed.

What the map case runs, measured as for the items (an instrumented i686 build, `-tc='drlg*'`,
game setup included), and the static closure of `AllocAct`, `GetLevelAndAlloc`, `InitLevel` and
`FreeAct`:

|Closure|Functions|MATCH|Bytes MATCH|
|-|-|-|-|
|run by the map case|516|487 (94.4%)|92,306 of 105,931 (87.1%)|
|static, calls and address operands|812|754 (92.9%)|138,806 of 166,800 (83.2%)|
|static, with data tables|10109|9744 (96.4%)|1,780,534 of 2,016,250 (88.3%)|

The run also entered 1124 functions with no row in `audit.tsv`. The functions it ran that are
not MATCH:

|Address|Function|Status|Bytes|
|-|-|-|-|
|`00642da0`|D2Common::Drlg::AllocDrlgActMisc|OUR+3|460|
|`006772c0`|D2Common::Drlg::OutPlace::sParseLevelData|OUR+8|762|
|`00677880`|D2Common::Drlg::OutPlace::sFixDrlgLevelForSpiderForest|OUR-18|4232|
|`00670eb0`|D2Common::Drlg::Maze::sAddSpecialPreset|INSN_COUNT_MATCH|164|
|`0067d830`|D2Common::Drlg::OrientedFixedOffset|INSN_MATCH|163|
|`00680200`|D2Common::Drlg::OutWild::FillBorderCornersAndPresets|INSN_COUNT_MATCH|451|
|`00681000`|D2Common::Drlg::CalcExitTargetPositions|OUR-1|576|
|`00681630`|D2Common::Drlg::PathSearchStep|OUR+1|406|
|`0061bb80`|D2Common::Environment::sDrlgEnvUpdateLightIntensity|OUR+1|344|
|`00536070`|D2Game::UNIT::sunitproxy::AllocNpcControl|OUR+1|1176|
|`005475e0`|D2Game::Monster::MonsterRegion::sPopulateMonsterTypes|OUR+8|991|
|`004107d0`|Fog::Src::LogManager::Atomic64Load|OUR+5|20|
|`00413800`|Storm::Source::SSTR::SStrPack|OUR-4|502|
|`0041aad0`|Storm::Source::SFile::SFileReadFileEx2|OUR-8|1165|
|`006b0330` `006b0430` `006b05e0` `006b0660` `006b06f0` `006b0830`|Storm::_3rdparty::PKWARE::explode: Expand, DecodeLit, DecodeDist, WasteBits, GenDecodeTabs, lmemcpy|OUR+26, OUR-35, OUR-1, OUR+3, OUR+7, OUR+2|250, 426, 126, 144, 58, 55|
|`00451000`|TSHashTableReuse<>::InternalNew|OUR-2|170|
|`0052e650` `006030e0` `0060f1d0` `0060f590`|TSHashTable<>::Ptr (four instances)|OUR-9, OUR-9, OUR-3, OUR-3|85, 85, 119, 119|
|`00530600` `006045b0` `00610840` `00610ca0`|TSHashTable<>::MonitorFullness (four instances)|OUR-5|144 each|

The first eight lay out the maps; the rest make the game or read the MPQs. None of them is
MATCH, so the golden dump, not the byte match, is what holds them to 1.14d.

### libd2

With `LIBD2_DIR` (or `-DREDIVIVUS_LIBD2_DIR=`) pointing at a built libd2 `packages/item`
(`zig build`, which gives `zig-out/include/d2item.h` and the shared library), the POSIX builds
also compile the `libd2:` case. It rolls 25 treasure classes at four monster levels and two
magic-find values, six seeds each, through `d2item_roll` and through the tree. It uses the seeds
`d2item_roll` starts from: the dropping unit's seed, and the game's seed XOR 0x5eed, both with
high word 666. It compares what libd2 models: code, quality, affixes, rare names, the
unique/set/superior/low-quality row, sockets, ethereal and quantity.

The tree is the reference and libd2 the secondary, so the case reports its differences and does
not fail the run. A difference is libd2's when every tree function it runs through is MATCH.
Otherwise it stays undecided and names the tree function that is not MATCH.

`RD_ITEMROLL_LIBD2_CASES_OUT=<file>` writes the case's tree drops as an `itemroll.cases` file, which
the sweep (`RD_ITEMROLL_CASES=<file> RD_ITEMROLL_OUT=<lines>`) and d2gs's dump both run. On
2026-12-08 the original 1.14d engine rolled those 1200 drops (2516 items, 3716 lines) exactly as the
i686 and arm64 trees do, so libd2's differences from the tree are its differences from the original:
940 of the 1200 drops differ (by first field: code 418, quantity 209, quality 117, prefix 77, suffix
48, drop count 63, sockets 4, row 3, kind 1). Gold amounts differ per drop, not by a fixed factor:
over the 48 drops of the "Gold" treasure class the original gives 7480 gold and libd2 8147, and one
amount of the 48 is the same.

The same `LIBD2_DIR` (packages/item, packages/drlg, or the libd2 checkout) also finds libd2's map
generator (`packages/drlg`, `zig-out/lib/libd2drlg`), and the POSIX builds then compile the
`libd2:` map case: for each seed of `drlg.golden` it generates the five acts through
`d2drlg_gen_act` and compares what its C API gives with the tree: each level's type, origin and
size, and per room the rectangle, the two type fields and the picked file (or picked sub-theme).
The map case above holds the tree to the engine's dump on those seeds, so a difference here is
libd2's. It reports and does not fail the run. On arm64: 13,736 of 13,736 levels the same.
