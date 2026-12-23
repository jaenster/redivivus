# The iOS and iPadOS build: Apple clang from Xcode on the iOS SDK, arm64.
#
#   cmake -S . -B build-ios -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/ios-appleclang.cmake
#   ninja -C build-ios d2_ios_ipa
#
# The simulator: -DD2_IOS_SIMULATOR=ON. The target is cmake/mac-modern.cmake, shared with the
# modern macOS build; what is iOS's own there is under `if(IOS)`, and the bundle is
# cmake/ios-bundle.cmake.
#
# D2_XCODE   the Xcode developer directory (default /Applications/Xcode.app/Contents/Developer),
#            as in cmake/mac-appleclang.cmake: the SDK is taken from it, never from SDKROOT.

set(CMAKE_SYSTEM_NAME iOS)

set(D2_MAC_MODERN ON CACHE BOOL "The Win32Posix build on Apple's systems (cmake/mac-modern.cmake)" FORCE)
option(D2_IOS_SIMULATOR "Build for the iOS simulator instead of a device." OFF)

if(NOT D2_XCODE)
    set(D2_XCODE "/Applications/Xcode.app/Contents/Developer")
endif()
set(D2_XCODE "${D2_XCODE}" CACHE PATH "Xcode developer directory")
if(D2_IOS_SIMULATOR)
    set(_d2_platform iPhoneSimulator)
else()
    set(_d2_platform iPhoneOS)
endif()
set(_d2_clang "${D2_XCODE}/Toolchains/XcodeDefault.xctoolchain/usr/bin/clang")
set(_d2_sdk "${D2_XCODE}/Platforms/${_d2_platform}.platform/Developer/SDKs/${_d2_platform}.sdk")
if(NOT EXISTS "${_d2_clang}")
    message(FATAL_ERROR "No Apple clang at ${_d2_clang}: set D2_XCODE to an Xcode developer directory.")
endif()
if(NOT EXISTS "${_d2_sdk}")
    message(FATAL_ERROR "No iOS SDK at ${_d2_sdk}: install the iOS platform in Xcode.")
endif()

set(CMAKE_C_COMPILER   "${_d2_clang}")
set(CMAKE_CXX_COMPILER "${_d2_clang}++")
set(CMAKE_OSX_SYSROOT "${_d2_sdk}" CACHE PATH "")
set(CMAKE_OSX_ARCHITECTURES arm64 CACHE STRING "arm64")
set(CMAKE_OSX_DEPLOYMENT_TARGET 15.0 CACHE STRING "")
# compiler checks build a bundle otherwise, which wants a signature
set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)
# the variables a try_compile's own configure needs to come out the same
list(APPEND CMAKE_TRY_COMPILE_PLATFORM_VARIABLES D2_XCODE D2_IOS_SIMULATOR)
