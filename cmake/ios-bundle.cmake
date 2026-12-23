# The iOS application, from the objects cmake/mac-modern.cmake defines (which includes this).
#
# d2_modern     "Redivivus.app" in the build directory: the game, D2Uni on SDL3 (Metal), the
#               Win32Posix layer and SDL3 itself, linked in. Signed ad hoc for the simulator;
#               for a device left unsigned unless D2_IOS_SIGN_IDENTITY names an identity.
# d2_ios_ipa    "Redivivus.ipa", the same bundle packed the way a sideloading tool takes it.
#
# The bundle holds no game data: the player copies the MPQs into the application's folder with
# the Files app or the Finder (Win32Posix/GameData.cpp).
#
# D2_IOS_SDL3_SOURCE     an SDL3 source tree to build instead of the pinned release tarball.
# D2_IOS_BUNDLE_ID       CFBundleIdentifier. A free Apple account needs one of its own.
# D2_IOS_SIGN_IDENTITY   the codesign identity ("Apple Development: ..."), with
# D2_IOS_PROFILE         the .mobileprovision it goes with.

set(D2_IOS_BUNDLE_ID "app.redivivus.diablo2" CACHE STRING "CFBundleIdentifier of Redivivus.app")
set(D2_IOS_SIGN_IDENTITY "" CACHE STRING "codesign identity for a device build (empty: unsigned)")
set(D2_IOS_PROFILE "" CACHE FILEPATH "The .mobileprovision embedded in a signed device build")
set(D2_IOS_SDL3_SOURCE "" CACHE PATH "An SDL3 source tree (empty: the pinned release, downloaded)")

# ---- SDL3, linked in: an embedded framework would need a signature of its own ----
cmake_minimum_required(VERSION 3.28)  # FetchContent_Declare(EXCLUDE_FROM_ALL)
include(FetchContent)
set(SDL_SHARED OFF CACHE BOOL "" FORCE)
set(SDL_STATIC ON CACHE BOOL "" FORCE)
set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
set(SDL_TESTS OFF CACHE BOOL "" FORCE)
set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
set(SDL_INSTALL OFF CACHE BOOL "" FORCE)
# Not used by the game, and each links a framework (the camera, Bluetooth) iOS asks the player about.
foreach(_part CAMERA JOYSTICK HAPTIC HIDAPI SENSOR OPENGLES VULKAN)
    set(SDL_${_part} OFF CACHE BOOL "" FORCE)
endforeach()
if(D2_IOS_SDL3_SOURCE)
    add_subdirectory("${D2_IOS_SDL3_SOURCE}" "${CMAKE_BINARY_DIR}/SDL3" EXCLUDE_FROM_ALL)
else()
    FetchContent_Declare(SDL3
        URL https://github.com/libsdl-org/SDL/releases/download/release-3.4.22/SDL3-3.4.22.tar.gz
        URL_HASH SHA256=60311d7eb782ba4db8dcf29c01c25e04071973a464a31dd96016dcdbe3ec9427
        EXCLUDE_FROM_ALL)
    FetchContent_MakeAvailable(SDL3)
endif()

# ---- the objects that read SDL3 ----
add_library(d2_uni_objs OBJECT EXCLUDE_FROM_ALL ${_uni_sources})
d2_modern_game_setup(d2_uni_objs)
target_link_libraries(d2_uni_objs PRIVATE SDL3::SDL3-static)
add_library(d2_win32posix OBJECT EXCLUDE_FROM_ALL ${_posix_rest})
d2_win32posix_setup(d2_win32posix)
target_link_libraries(d2_win32posix PRIVATE SDL3::SDL3-static)

# ---- the application ----
# UIKit owns the process's main; the game's is called from the application delegate SDL runs
# (Win32Posix/IosMain.mm), under the name it is given here.
set_source_files_properties("${CMAKE_SOURCE_DIR}/Source/Game/Main.cpp" PROPERTIES
    COMPILE_DEFINITIONS "main=D2_GameMain")

add_executable(d2_modern MACOSX_BUNDLE EXCLUDE_FROM_ALL
    $<TARGET_OBJECTS:d2_modern_objs> $<TARGET_OBJECTS:d2_uni_objs> $<TARGET_OBJECTS:d2_win32posix_kernel>
    $<TARGET_OBJECTS:d2_win32posix> $<TARGET_OBJECTS:d2_modern_link_deps>)
set(D2_BUNDLE_ID "${D2_IOS_BUNDLE_ID}")
set(D2_BUNDLE_VERSION "1.14.3")  # Game.exe 1.14d's file version
set(D2_BUNDLE_BUILD "1.14.3.71")
set(D2_BUNDLE_MIN_OS "${CMAKE_OSX_DEPLOYMENT_TARGET}")
set(_plist "${CMAKE_BINARY_DIR}/ios-Info.plist")
if(D2_IOS_SIMULATOR)
    set(D2_BUNDLE_PLATFORM iPhoneSimulator)
else()
    set(D2_BUNDLE_PLATFORM iPhoneOS)
endif()
configure_file("${CMAKE_SOURCE_DIR}/cmake/ios-Info.plist.in" "${_plist}" @ONLY)
set_target_properties(d2_modern PROPERTIES
    OUTPUT_NAME "Redivivus"
    LINK_DEPENDS "${_plist}"
    MACOSX_BUNDLE_INFO_PLIST "${_plist}"
    XCODE_ATTRIBUTE_CODE_SIGNING_ALLOWED NO)
target_link_libraries(d2_modern PRIVATE SDL3::SDL3-static ${_posix_frameworks})
# Pointers on 4-byte boundaries in the packed static tables: see d2_modern in mac-modern.cmake.
target_link_options(d2_modern PRIVATE "LINKER:-no_fixup_chains")

set(_sign_args)
if(D2_IOS_SIMULATOR)
    set(_sign_args "-DD2_IDENTITY=-")
elseif(D2_IOS_SIGN_IDENTITY)
    if(NOT EXISTS "${D2_IOS_PROFILE}")
        message(FATAL_ERROR "D2_IOS_SIGN_IDENTITY needs D2_IOS_PROFILE, the .mobileprovision to embed.")
    endif()
    set(_sign_args "-DD2_IDENTITY=${D2_IOS_SIGN_IDENTITY}" "-DD2_PROFILE=${D2_IOS_PROFILE}")
endif()
add_custom_command(TARGET d2_modern POST_BUILD
    COMMAND "${CMAKE_COMMAND}" "-DD2_BUNDLE=$<TARGET_BUNDLE_DIR:d2_modern>" ${_sign_args}
        -P "${CMAKE_SOURCE_DIR}/cmake/ios-sign.cmake"
    VERBATIM)

if(NOT D2_IOS_SIMULATOR)
    add_custom_target(d2_ios_ipa
        COMMAND "${CMAKE_COMMAND}" -E rm -rf "${CMAKE_BINARY_DIR}/ipa" "${CMAKE_BINARY_DIR}/Redivivus.ipa"
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${CMAKE_BINARY_DIR}/ipa/Payload"
        COMMAND ditto "$<TARGET_BUNDLE_DIR:d2_modern>" "${CMAKE_BINARY_DIR}/ipa/Payload/Redivivus.app"
        COMMAND ditto -c -k --norsrc --keepParent "${CMAKE_BINARY_DIR}/ipa/Payload" "${CMAKE_BINARY_DIR}/Redivivus.ipa"
        DEPENDS d2_modern
        VERBATIM)
endif()
