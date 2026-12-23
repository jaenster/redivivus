# Signs an iOS bundle (cmake/ios-bundle.cmake), as a script: cmake -P.
#
# In:  D2_BUNDLE (the .app), D2_IDENTITY (empty: any signature is dropped, a sideloading tool
#      signs it; "-": ad hoc, for the simulator), D2_PROFILE (the .mobileprovision to embed,
#      whose entitlements the signature takes).
if(NOT D2_BUNDLE)
    message(FATAL_ERROR "ios-sign: D2_BUNDLE is not set")
endif()

function(d2_run)
    execute_process(COMMAND ${ARGN} RESULT_VARIABLE _result ERROR_VARIABLE _error OUTPUT_QUIET)
    if(NOT _result EQUAL 0)
        message(FATAL_ERROR "ios-sign: ${ARGN}: ${_error}")
    endif()
endfunction()

file(REMOVE_RECURSE "${D2_BUNDLE}/_CodeSignature")
file(REMOVE "${D2_BUNDLE}/embedded.mobileprovision")
if(NOT D2_IDENTITY)
    message(STATUS "ios-sign: ${D2_BUNDLE} is unsigned (D2_IOS_SIGN_IDENTITY)")
    return()
endif()
set(_entitlements)
if(D2_PROFILE)
    file(COPY_FILE "${D2_PROFILE}" "${D2_BUNDLE}/embedded.mobileprovision")
    set(_profile_plist "${D2_BUNDLE}/../profile.plist")
    set(_entitlements_plist "${D2_BUNDLE}/../entitlements.plist")
    d2_run(security cms -D -i "${D2_PROFILE}" -o "${_profile_plist}")
    d2_run(plutil -extract Entitlements xml1 -o "${_entitlements_plist}" "${_profile_plist}")
    set(_entitlements --entitlements "${_entitlements_plist}")
endif()
d2_run(codesign --force --sign "${D2_IDENTITY}" --timestamp=none ${_entitlements} "${D2_BUNDLE}")
d2_run(codesign --verify --strict "${D2_BUNDLE}")
