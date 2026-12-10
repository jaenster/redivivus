# The Mopaq-API BNUpdate 2.72 links statically (MPQAPI.cpp, SIGN.CPP, Encrypt.cpp, CRC.cpp, plus md5c,
# 0x420a00-0x42436c): the 2003 copy between tools/DiabInst/Mopaq2000 and tools/MoPaq2024. Its Storm and
# PKWARE calls (mpqimports.h) go through the patcher's compat/storm.h; the list templates are
# common/stpl.h (both from the include root tools/Battle.net/Patcher). The target that links this one
# supplies the compat implementation and implode. __FILE__ is the bare name, as
# the lines passed to SMemAlloc are the binary's.
#
# md5c is tools/MoPaq2024/src/md5c.cpp itself, compiled here as tools/MoPaq2024 compiles it (-w, its compat
# and h include directories): the 2003 functions are the same and in the same order (0x4233a0-
# 0x423eac). Its pch.h only brings in declarations, so nothing of tools/MoPaq2024 is linked.
get_filename_component(_mopaq2003_dir "${CMAKE_CURRENT_LIST_DIR}" ABSOLUTE)
get_filename_component(_mopaq2003_mopaq "${_mopaq2003_dir}/../../../MoPaq2024" ABSOLUTE)

add_library(PatcherMopaq2003 STATIC
    "${_mopaq2003_dir}/MPQAPI.cpp"
    "${_mopaq2003_dir}/Encrypt.cpp"
    "${_mopaq2003_dir}/CRC.cpp"
    "${_mopaq2003_dir}/SIGN.CPP"
    "${_mopaq2003_mopaq}/src/md5c.cpp")
set_source_files_properties("${_mopaq2003_dir}/SIGN.CPP" PROPERTIES LANGUAGE CXX)
target_compile_features(PatcherMopaq2003 PRIVATE cxx_std_17)
target_include_directories(PatcherMopaq2003
    PUBLIC "${_mopaq2003_dir}"
    PRIVATE "${_mopaq2003_dir}/.." "${_mopaq2003_mopaq}/h")
target_compile_options(PatcherMopaq2003 PRIVATE
    "$<$<COMPILE_LANGUAGE:CXX>:-g;-Wall;-Wextra;-Werror;-fmacro-prefix-map=${_mopaq2003_dir}/=>")
# GetSectorSize bounds its strncpy by the whole buffer, as the original does.
set_source_files_properties("${_mopaq2003_dir}/SIGN.CPP" PROPERTIES COMPILE_OPTIONS "-Wno-stringop-truncation")
# tools/MoPaq2024's unit, under tools/MoPaq2024's flags.
set_source_files_properties("${_mopaq2003_mopaq}/src/md5c.cpp" PROPERTIES
    COMPILE_OPTIONS "-w"
    INCLUDE_DIRECTORIES "${_mopaq2003_mopaq}/compat")
