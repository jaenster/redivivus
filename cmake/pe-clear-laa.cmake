# Clear IMAGE_FILE_LARGE_ADDRESS_AWARE in a PE file's COFF header, in place.
#
#   cmake -DPE=<image> -P cmake/pe-clear-laa.cmake
#
# GNU ld cannot leave the flag off a PE32+ image (--disable-large-address-aware is i386
# only), so REDIVIVUS_X64_LOWMEM_SMOKE clears it after the link. Without the flag Windows
# and wine keep a 64-bit process below 2 GB.
#
# CMake reads a file's bytes as hex but writes only text, so the image is put back together
# from byte ranges of itself: the bytes before the flag's byte and the bytes after it, read
# with file(DOWNLOAD) of a file:// URL and a range, and between them one byte of the image
# that already holds the new value; `cmake -E cat` joins the three into the image.
cmake_minimum_required(VERSION 3.24)

if(NOT DEFINED PE OR PE STREQUAL "")
    message(FATAL_ERROR "usage: cmake -DPE=<image> -P pe-clear-laa.cmake")
endif()
get_filename_component(PE "${PE}" ABSOLUTE)
set(LARGE_ADDRESS_AWARE 32) # 0x0020, in the low byte of Characteristics

# The bytes at offset as a number, little-endian.
function(read_le out offset size)
    file(READ "${PE}" hex OFFSET ${offset} LIMIT ${size} HEX)
    string(LENGTH "${hex}" n)
    math(EXPR want "${size} * 2")
    if(NOT n EQUAL want)
        message(FATAL_ERROR "${PE}: not a PE image")
    endif()
    set(v 0)
    math(EXPR i "${n} - 2")
    while(i GREATER_EQUAL 0)
        string(SUBSTRING "${hex}" ${i} 2 b)
        math(EXPR v "(${v} << 8) | 0x${b}")
        math(EXPR i "${i} - 2")
    endwhile()
    set(${out} ${v} PARENT_SCOPE)
endfunction()

read_le(pe 60 4) # e_lfanew
file(READ "${PE}" sig OFFSET ${pe} LIMIT 4 HEX)
if(NOT sig STREQUAL "50450000")
    message(FATAL_ERROR "${PE}: not a PE image")
endif()
# COFF header: Machine..SizeOfOptionalHeader, then Characteristics
math(EXPR at "${pe} + 4 + 18")
read_le(old ${at} 1)
math(EXPR new "${old} & ~${LARGE_ADDRESS_AWARE}")
if(new EQUAL old)
    return()
endif()

file(SIZE "${PE}" size)
string(REPLACE "%" "%25" url "${PE}")
string(REPLACE " " "%20" url "${url}")
string(REPLACE "#" "%23" url "${url}")
string(REPLACE "?" "%3F" url "${url}")
if(url MATCHES "^/")
    set(url "file://${url}")
else()
    set(url "file:///${url}")
endif()

set(tmp "${PE}.laa")
function(range out first last)
    if(last STREQUAL "")
        file(DOWNLOAD "${url}" "${out}" RANGE_START ${first} STATUS st)
    else()
        file(DOWNLOAD "${url}" "${out}" RANGE_START ${first} RANGE_END ${last} STATUS st)
    endif()
    list(GET st 0 rc)
    if(NOT rc EQUAL 0)
        message(FATAL_ERROR "${PE}: reading bytes ${first}..${last}: ${st}")
    endif()
endfunction()

# A byte of the image that holds the new value, from the first 64 KB (the headers and the
# start of the code have every value a Characteristics byte can take).
file(READ "${PE}" head LIMIT 65536 HEX)
string(REGEX MATCHALL ".." bytes "${head}")
math(EXPR want "0x100 | ${new}")
math(EXPR want "${want}" OUTPUT_FORMAT HEXADECIMAL)
string(SUBSTRING "${want}" 3 2 want)
list(FIND bytes "${want}" donor)
if(donor LESS 0)
    message(FATAL_ERROR "${PE}: no byte 0x${want} in the first 64 KB to write the flags with")
endif()

math(EXPR before "${at} - 1")
math(EXPR after "${at} + 1")
range("${tmp}.0" 0 ${before})
range("${tmp}.1" ${donor} ${donor})
if(after LESS size)
    range("${tmp}.2" ${after} "")
else()
    file(WRITE "${tmp}.2" "")
endif()
execute_process(COMMAND "${CMAKE_COMMAND}" -E cat "${tmp}.0" "${tmp}.1" "${tmp}.2"
    OUTPUT_FILE "${PE}" RESULT_VARIABLE rc)
file(REMOVE "${tmp}.0" "${tmp}.1" "${tmp}.2")
if(NOT rc EQUAL 0)
    message(FATAL_ERROR "${PE}: writing the image failed (${rc})")
endif()

file(SIZE "${PE}" size2)
read_le(check ${at} 1)
if(NOT size2 EQUAL size OR NOT check EQUAL new)
    message(FATAL_ERROR "${PE}: the image did not come back as written")
endif()
