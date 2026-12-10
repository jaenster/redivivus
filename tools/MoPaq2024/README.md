# MoPaq2024: the Mopaq-API and the MPQ tools, 2024

Blizzard's Mopaq-API and the command-line MPQ tools built on it, reconstructed from their 2024
release and debug builds and the debug builds' PDBs. The original tree is `Tools\MoPaq` (`h\`,
`src\` and one folder per tool); here it is `tools/MoPaq2024`, because `tools/MoPaq` is the Diablo II
era revision of the same library, the 2003 one ([its README](../MoPaq/README.md) lists every
revision in the tree and how they differ).

`tools/Signature`, the map signer, belongs to the same 2024 set. It stays at `tools/Signature` and
builds on this tree's `compat/`.

## Layout

|Path|What it is|
|-|-|
|`h/`, `src/`|the 2024 Mopaq-API (`MPQAPI.cpp`, `encrypt.cpp`, `sign.cpp`, `WAV.cpp`, `md5c.cpp`); `src/MpqImpl.cpp` belongs to `modump`|
|`mopaq/`, `modump/`, `mocheck/`, `moextract/`, `mounpaq/`, `MpqCmp/`|the tools. `mpqcrc` is `MpqCmp` linked under another name|
|`compat/`|ours, not original: the 2024 Storm, OsClient, `bc` and `blz` surface the tools were written against, over the tree's 1.14d Storm ([compat/README.md](compat/README.md))|
|`test/`|the harness that runs the 2024 executables and the rebuild on the same cases and compares their output ([test/README.md](test/README.md))|

The 1.14d Storm itself and `storm114`, the layer the compat units build on, are the shared
`tools/compat` ([its README](../compat/README.md)), which the installer and the patcher use too.

## Building

```sh
cmake -S . -B build -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-i686.cmake -DREDIVIVUS_TOOLS=ON
cmake --build build --target mopaq modump mocheck moextract mounpaq mpqcmp mpqcrc Signature
```

Standalone: `cmake -S tools/MoPaq2024 -B build-mopaq2024 -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-i686.cmake`.
i686 is the target; x86_64 (`cmake/mingw-x86_64.cmake`) is a compile check and gives the x64
`mpqcmp` the harness compares with the x64 original. The library target is `MoPaq2024Api`, the compat
layer `MoPaq2024Compat`; `-DMOPAQ2024_ASSERTS=ON` gives the assert-enabled shape of the `*ae.exe`
builds.

## Verification

Compiled with the compiler the 2024 originals were built with (MSVC 14.29), all 325 functions of
the library, the tools and Signature are byte-identical to the originals. The harness results, on
Windows and under wine, are in [test/README.md](test/README.md).
