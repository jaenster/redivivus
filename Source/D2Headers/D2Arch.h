// Target of this build, for the hand-maintained code that has to differ between
// targets (register names in a CONTEXT, the SEH frame handler, pointer-width
// shims, the Mac-only Storm layer). Generated code never tests these: it is one
// source for every target.
//
// Operating system, exactly one defined, to 1:
//   D2_OS_WIN     Windows (mingw, VC8)
//   D2_OS_MAC     Mac OS X (Apple clang; 1.14d Mac shipped i386 built with clang-425)
//                 and iOS, where D2_OS_IOS is defined to 1 beside it: the game code is the Mac's,
//                 and only the layer (Win32Posix) and the build ask for D2_OS_IOS
//   D2_OS_LINUX   Linux (clang; the native build, cmake/linux-modern.cmake). It takes the 1.14d
//                 Windows game's behaviour where the Mac build differs, on the Win32Posix layer.
//
// The layer beneath the game off Windows, defined to 0 or 1 there (Source/StormMac/README.md):
//   D2_MAC_CARBON     the 1.14d build's Carbon, Win32Mac and StormMac layer: a 32-bit Mac
//                     (i386 or PowerPC, cmake/mac.cmake)
//   D2_BACKEND_POSIX  the Win32Posix layer: every other non-Windows build (the modern Mac and
//                     Linux builds)
//
// Architecture, exactly one defined, to 1:
//   D2_ARCH_X86   32-bit x86: the 1.14d Game.exe target (mingw i686, VC8) and the
//                 1.14d Intel Mac build
//   D2_ARCH_X64   64-bit x86-64 (mingw x86_64, the modern Intel Mac build)
//   D2_ARCH_ARM64 64-bit ARM (the modern Apple silicon Mac build); in hand-maintained code
//                 it takes the x86-64 branch wherever that branch is about pointer width
//   D2_ARCH_PPC   32-bit PowerPC: the Mac builds before the Intel move
//
// Byte order: D2_BIG_ENDIAN is defined, to 1, on PowerPC only. The file, wire and
// archive formats are little-endian on every target, so big-endian code swaps.
//
// Any other target is a hard error: nothing in the tree has been checked against it.
//
// Every value comes from the compiler's own macros; no build defines one by hand. d2_platform.h,
// which every unit includes first, includes this file. The one exception is
// cmake/check-macppc.sh, which syntax-checks the PowerPC renderers with a host compiler and
// passes the axes it checks against: a given D2_OS_* or D2_ARCH_* skips that detection.
#pragma once

#if defined(D2_OS_WIN) || defined(D2_OS_MAC) || defined(D2_OS_LINUX)
// given (cmake/check-macppc.sh)
#elif defined(_WIN32)
#define D2_OS_WIN 1
#elif defined(__APPLE__) && defined(__MACH__)
#define D2_OS_MAC 1
#elif defined(__linux__)
#define D2_OS_LINUX 1
#else
#error "D2Arch.h: unsupported target operating system (expected Windows, Mac OS X or Linux)"
#endif

#if D2_OS_MAC && !defined(D2_OS_IOS) && defined(__ENVIRONMENT_IPHONE_OS_VERSION_MIN_REQUIRED__)
#define D2_OS_IOS 1
#endif

#if defined(D2_ARCH_X86) || defined(D2_ARCH_X64) || defined(D2_ARCH_ARM64) || defined(D2_ARCH_PPC)
// given (cmake/check-macppc.sh)
#elif defined(_M_IX86) || defined(__i386__)
#define D2_ARCH_X86 1
#elif defined(_M_X64) || defined(__x86_64__)
#define D2_ARCH_X64 1
#elif (defined(__ppc__) || defined(__POWERPC__) || defined(_M_PPC)) && !defined(__ppc64__)
#define D2_ARCH_PPC 1
#define D2_BIG_ENDIAN 1
#elif defined(__aarch64__) || defined(__arm64__)
#define D2_ARCH_ARM64 1
#else
#error "D2Arch.h: unsupported target architecture (expected x86, x86-64, ARM64 or PowerPC)"
#endif

#if !defined(_WIN32)
#  ifndef D2_MAC_CARBON
#    if D2_OS_MAC && (D2_ARCH_X86 || D2_ARCH_PPC)
#      define D2_MAC_CARBON 1
#    else
#      define D2_MAC_CARBON 0
#    endif
#  endif
#  ifndef D2_BACKEND_POSIX
#    if D2_MAC_CARBON
#      define D2_BACKEND_POSIX 0
#    else
#      define D2_BACKEND_POSIX 1
#    endif
#  endif
#endif
