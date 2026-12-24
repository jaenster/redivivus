# Build targets

Every build the repository supports, what it produces and what it is for. The step-by-step
instructions for the Windows builds are in [building.md](building.md),
[building-x64.md](building-x64.md) and [building-msvc.md](building-msvc.md); the original
compilers are in [original-compilers.md](original-compilers.md). CI runs each build from a clean
clone ([.github/workflows/](../.github/workflows/)).

|Build|Produces|Toolchain file|For|
|-|-|-|-|
|[Windows i686](#windows-i686)|`d2.exe`, `d2host.exe`|`cmake/mingw-i686.cmake`|shipping, the reference build|
|[Windows x86-64](#windows-x86-64)|`d2.exe`, `d2host.exe` (64-bit)|`cmake/mingw-x86_64.cmake`|the 64-bit Windows game and server|
|[Visual Studio](#visual-studio)|`d2.exe`, `d2host.exe`|`CMakePresets.json`, `cmake/msvc.cmake`|debugging in the IDE|
|[VC8 oracle](#vc8-byte-matching-oracle)|on the `byte-match` branch|Visual C++ 2005 SP1 under wine|byte-matching against `Game.exe`|
|[Original Mac i386](#original-mac-i386)|objects (no link)|`cmake/mac-i386-clang425.cmake`|instruction-matching the Mac-only code|
|[Modern macOS arm64](#modern-macos-arm64)|`Diablo II`, `Diablo II.app`, tests|`cmake/mac-appleclang.cmake`|running the game on a current Mac|
|[iOS](#ios)|`Redivivus.app`, `Redivivus.ipa`|`cmake/ios-appleclang.cmake`|playing on an iPhone or iPad|

## Windows i686

- **Produces:** `build/d2.exe`, a 32-bit Windows executable. `d2host.exe` (the windowless
  game-server loop) with `-DREDIVIVUS_SERVER=ON`.
- **Toolchain:** mingw-w64 `i686-w64-mingw32-g++` 13 on mingw-w64 11 headers (what CI uses),
  CMake 3.24 or later, Ninja.
- **Build:**

  ```sh
  cmake -S . -B build -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-i686.cmake
  cmake --build build
  ```

- **Targets:** `d2.exe` (default), `d2host` (`cmake --build build-server --target d2host`),
  `d2videotest` (`build/D2VidTst.exe`, Blizzard's video test rebuilt from the 1.13d
  `D2VidTst.exe` out of `Source/D2VideoTest/` and linked against the tree's Fog, Storm and
  D2Hell; opt-in, `cmake --build build --target d2videotest`, needs the module libraries).
  `diabinst` and `diiunin` (`INSTALL.exe` and `DIIUnin.exe`, the Diablo II 1.00 installer and
  uninstaller from `tools/DiabInst/`; opt-in with `-DREDIVIVUS_TOOLS=ON`, [tools/DiabInst/README.md](../tools/DiabInst/README.md)).
  `bnupdate`, `prepatch` and `prepatch_lod` (`BNUpdate.exe` and the classic and Lord of Destruction
  Prepatch stubs, the Battle.net patcher of 1.10-1.14d from `tools/Battle.net/Patcher/`; opt-in with
  `-DREDIVIVUS_TOOLS=ON`, [tools/Battle.net/Patcher/README.md](../tools/Battle.net/Patcher/README.md)).
  `launcher` (`Diablo II.exe`, the stub that starts `Game.exe`, rebuilt from the LoD 1.07
  build out of `Source/Launcher/`; opt-in with `-DREDIVIVUS_LAUNCHER=ON`, [Source/Launcher/README.md](../Source/Launcher/README.md)).
  `Redivivus/tools/check-build.sh` builds from a clean clone and checks the result.
- **For:** shipping. Copy `d2.exe` next to `Game.exe` and run `d2.exe -w`.
- **Status:** builds strict (`-std=c++17`, no `-fpermissive`) and links with no undefined symbol; a
  full playthrough has been completed on the VC8 build. CI job `mingw-i686`.

## Windows x86-64

- **Produces:** a 64-bit `d2.exe` and `d2host.exe`. The three licensed DLLs (Bink, Smacker, IJL) have
  no 64-bit originals; shims in `Redivivus/x64/` stand in, Bink and Smacker over FFmpeg.
- **Toolchain:** `x86_64-w64-mingw32-g++`, FFmpeg headers (`REDIVIVUS_FFMPEG_INCLUDE`).
- **Build:**

  ```sh
  cmake -S . -B build64 -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-x86_64.cmake \
        -DREDIVIVUS_FFMPEG_INCLUDE=<ffmpeg-shared>/include
  cmake --build build64 -j
  ```

- **Targets:** `d2.exe`, `d2host`, `x64deps_test`.
- **For:** playing and hosting as a 64-bit Windows program.
- **Status:** works; it passes the engine and map tests under Wine, and the server
  starts and creates games (the server test plays its joins on macOS and Linux only). See
  [building-x64.md](building-x64.md) for what replaces the 32-bit DLLs. CI job
  `mingw-x86_64-d2host` links `d2host`, checks it is a PE32+ file and runs the tests under Wine.

## Visual Studio

Visual Studio 2022 17.8 or later or 2026, cl or clang-cl, x86 and x64, from `CMakePresets.json`
(`cmake --preset msvc-x86-debug`, `cmake --build --preset msvc-x86-debug`). It exists to step
through the recovered source in the debugger. See [building-msvc.md](building-msvc.md).
CI builds the `msvc-x86-debug` and `msvc-x64-debug` presets.

## VC8 byte-matching oracle

The byte-matched build and its oracle live on the [`byte-match`](https://github.com/jaenster/redivivus/tree/byte-match) branch, which is
maintained: Visual C++ 2005 SP1 under wine compiles the tree and every function is compared with
the shipped `Game.exe` 1.14d. Main started from it and is no longer kept byte-identical or
compilable under VC8; see that branch's `asm_matching/msvc8/README.md`.

## Original Mac i386

- **Produces:** objects for the Mac-only code of 1.14d (`d2_mac_objs`) and the shared code the Mac
  binary also carries (`d2_mac_shared_objs`). Nothing links.
- **Toolchain:** Apple LLVM 4.2 (`clang-425.0.28`, Xcode 4.6.2 command line tools), i386, `-Os`,
  libc++, the 10.7 SDK. It is an x86_64 binary: on Apple silicon it runs under Rosetta. Node runs
  `cmake/mac-cxx.ts`, which rewrites C++17 nested namespaces for this C++11 compiler. The result
  does not run on a current macOS.
- **Build:** set `D2_MAC_TOOLCHAIN` (the extracted tools) and `D2_MAC_SDK` (a `MacOSX10.7.sdk`).

  ```sh
  cmake -S . -B build-mac -DCMAKE_TOOLCHAIN_FILE=cmake/mac-i386-clang425.cmake
  cmake --build build-mac --target d2_mac_objs
  ```

- **For:** compiling the Mac-only code with the original compiler. The instruction-by-instruction
  comparison with `DiabloII_macho` (`asm_matching/mac/cmp.ts`) is on the `byte-match` branch.
- **Status:** compile only. Getting the compiler: [original-compilers.md](original-compilers.md).

## Modern macOS arm64

- **Produces:**
  - `d2_modern`: the executable, named `Diablo II`;
  - `d2_modern_app`: `Diablo II.app` in the build directory, ad-hoc signed, with SDL3 in
    `Contents/Frameworks` reached through `@executable_path/../Frameworks`;
  - headless tests.
- **Toolchain:** Apple clang from Xcode, the current macOS SDK, CMake, Ninja, SDL3
  (`brew install sdl3 ninja cmake`). The renderer is D2Uni on SDL3 by default, D2OpenGL
  (OpenGL 2.1 compatibility context through SDL3) with `-opengl`.
- **SDK caveat:** the toolchain file takes the compiler and SDK from `D2_XCODE` (default
  `/Applications/Xcode.app/Contents/Developer`) and sets `CMAKE_OSX_SYSROOT` itself, because an
  `SDKROOT` in the environment can name a Command Line Tools SDK that is not installed. Pass
  `-DD2_XCODE=$(xcode-select -p)` if Xcode lives elsewhere, or `-DCMAKE_OSX_SYSROOT=<sdk>` to
  choose the SDK yourself, and do not rely on `SDKROOT`.
- **Build** (as CI does):

  ```sh
  cmake -G Ninja -S . -B build-modern \
        -DCMAKE_TOOLCHAIN_FILE=cmake/mac-appleclang.cmake -DD2_XCODE="$(xcode-select -p)"
  ninja -C build-modern d2_modern d2_modern_app
  ```

- **Targets:**

  |Target|What|
  |-|-|
  |`d2_modern`|the `Diablo II` executable|
  |`d2_modern_app`|`Diablo II.app`: Info.plist, SDL3 bundled, ad-hoc signature, verified|
  |`d2_modern_objs`|compile only: `ninja -k 0 d2_modern_objs` measures how much compiles|
  |`d2_win32posix_test`, `d2_win32posix_crt_test`, `d2_mpqdir_test`, `d2_smem_test`, `d2_scomp_test`, `d2_sockets_test`, `d2_directsound_test`, `d2_uni_test`, `d2_user_test`, `d2_touch_test`|headless tests (`SDL_AUDIO_DRIVER=dummy SDL_VIDEO_DRIVER=dummy`)|

  `-DREDIVIVUS_OPENGL=OFF` leaves D2OpenGL out. `-DCMAKE_OSX_ARCHITECTURES=x86_64` builds the
  objects for Intel, but the bundle takes the architectures of the SDL3 it copies.
- **Videos:** Bink and Smacker play through FFmpeg when its headers are found at configure time
  (`REDIVIVUS_FFMPEG_INCLUDE`, or Homebrew's `include/`); the dylibs are loaded at run time. Without
  them the videos are stubs and every video is skipped.
- **Game data:** the game needs your own 1.14d MPQs; the bundle contains none. It looks, in order:
  1. `D2_MPQ_DIR`;
  2. the folder holding `Diablo II.app` (the executable's own folder outside a bundle), if it has `d2data.mpq`;
  3. `~/Library/Application Support/Diablo II`, if it has it;
  4. the `MpqDir` remembered in `Win32Posix.ini`;
  5. otherwise a folder picker, which asks again for a folder without `d2data.mpq` and remembers the choice.

  Saves, the registry and logs go to `~/Library/Application Support/Diablo II`.
- **Run:** `-w` windowed, `-opengl` the D2OpenGL renderer; Cmd-F toggles full screen.
- **For:** playing and testing on a current Mac.
- **Status:** works; arm64 only for now (Homebrew's SDL3 is arm64). The trade window
  crash at Charsi (superior item mods read through a wrapping index) is fixed and covered by the
  engine test, not yet re-checked in game. D2OpenGL links but its first frame is not verified.
  CI job `macos-arm64` builds the bundle and runs the tests.

## iOS

The macOS build on iOS: the same game objects, Win32Posix and D2Uni on SDL3 (Metal), from the same
`cmake/mac-modern.cmake`. What is iOS's own is the bundle (`cmake/ios-bundle.cmake`), the touch
controls (`Win32Posix/UserTouch.cpp`) and saving on the way to the background
(`Win32Posix/UserSuspend.cpp`).

- **Produces:** `d2_modern`, `Redivivus.app`; `d2_ios_ipa`, the same packed as `Redivivus.ipa`
  (device builds). iPhone and iPad, arm64, iOS 15 or later.
- **Toolchain:** Xcode with the iOS platform, CMake 3.28, Ninja. SDL3 is downloaded at a pinned
  version and linked in; `-DD2_IOS_SDL3_SOURCE=<dir>` takes a source tree instead.
- **Build:**

  ```sh
  cmake -S . -B build-ios -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/ios-appleclang.cmake
  ninja -C build-ios d2_ios_ipa
  ```

  For the simulator: `-DD2_IOS_SIMULATOR=ON`, then `ninja d2_modern` and
  `xcrun simctl install booted build-ios/Redivivus.app`. Leave `CMAKE_BUILD_TYPE` empty: an
  optimised build does not link.
- **Install on a device:** there is no App Store release; you sign it yourself. Either give the
  `.ipa` to a sideloading tool, which signs it with your Apple account, or sign it in the build with
  `-DD2_IOS_SIGN_IDENTITY="Apple Development: ..."`, `-DD2_IOS_PROFILE=<file.mobileprovision>` and
  `-DD2_IOS_BUNDLE_ID=<the profile's id>`. An installation signed with a free account runs for seven
  days, then has to be signed again; install over the old one to keep the saves.
- **Game data:** your own 1.14d MPQs; the bundle has none. Start the application once, then copy the
  `.mpq` files into its folder with the Files app (On My iPhone, Redivivus) or the Finder (the
  device, Files) and choose Check Again. It needs `d2data`, `d2char`, `d2sfx`, `d2exp` and
  `patch_d2`; music and speech are in the others. Characters are in `Save` in the same folder. The
  archives are kept out of the device's backup, the characters are in it.
- **Controls:** a finger on the picture is the mouse: tap to click, hold to walk or drag, put two
  fingers down together for a right click. The buttons at the sides:

  |Button|Does|
  |-|-|
  |RMB|the finger is the right button: the right skill|
  |STAND|Shift: attack without walking|
  |ITEMS|Alt: names of the items on the ground|
  |LOOK|the finger moves the pointer and presses nothing: an item's description|
  |KEYS|shows and hides the on-screen keyboard, for a name or chat|
  |F1-F4, SKILL|the skill keys, the skill tree|
  |1-4, RUN, ESC, MAP, INV, CHAR, SWAP|the game's keys by their default bindings|

  RMB, STAND, ITEMS and LOOK work while held; a short tap keeps them on until the next one. A mouse
  hides the buttons until the next touch. `D2_TOUCH=1`, or `Controls=1` under `[Touch]` in
  `Win32Posix.ini`, turns the same controls on elsewhere.
- **Leaving the application** saves the character, also in the Esc menu, and holds the game until
  you are back. A multiplayer game does not survive a long absence: iOS stops the application and
  the server drops the connection.
- **Tests:** `d2_touch_test` runs with the macOS tests.
  `Redivivus/tools/ios-smoke.sh <Redivivus.app> [data folder]` starts a simulator build; with a full
  set of MPQs it makes a character, enters Act 1 and checks the save on leaving.
- **Status:** plays in the iPhone and iPad simulators: menus, Act 1, saving, leaving and coming back.
  Not yet run on a device. No videos (they are skipped), no D2OpenGL and no server. CI job
  `ios-arm64` builds the `.ipa` and starts the simulator build.
