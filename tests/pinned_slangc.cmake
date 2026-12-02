# Copyright (c) 2026 Ian Pike.
# SPDX-License-Identifier: LicenseRef-Azoth-Public-1.0 OR LicenseRef-Azoth-Commercial
#
# Licensed under the Azoth Public License, Version 1.0 (the "License"). You may
# not use this file except in compliance with the License. You may obtain a copy
# of the License in LICENSES/LicenseRef-Azoth-Public-1.0.txt or in a LICENSE
# file at the root of the repository or package that contains this file.
#
# Unless a Commercial License covers it, copying, modifying, distributing,
# deploying, installing, or running this file, or Training an AI System on it,
# with notice of the License accepts the License as its Section 8 provides. The
# License allows noncommercial use only, requires everything built from this
# file, including trained models and their weights, to be shared under the
# License with its source, and forbids Military Use and License Washing. Text
# and data mining of this file is reserved under Section 11.5 of the License.
#
# This file is provided "AS IS", WITHOUT WARRANTY OF ANY KIND. See the License
# for the terms governing it.
#
# Commercial licensing: ianpike98cs@gmail.com.

# rhi_pinned_slangc: the package takes Slang's headers and slangc from the package it resolved. One the user names is used as is.

cmake_minimum_required(VERSION 4.3)

foreach(_required AZOTH_FIXTURE_DIR AZOTH_WORK_DIR AZOTH_FIXTURE_SHADER_TOOLS AZOTH_LIBRARY_SOURCE_ROOT)
    if(NOT DEFINED ${_required})
        message(FATAL_ERROR "rhi_pinned_slangc: pass -D${_required}=<value>.")
    endif()
endforeach()

include("${AZOTH_LIBRARY_SOURCE_ROOT}/lib/src/rhi/slang.cmake")
file(REMOVE_RECURSE "${AZOTH_WORK_DIR}")
set(_failures "")

function(_fake_slangc directory version)
    file(WRITE "${directory}/slangc" "#!/bin/sh\necho ${version} >&2\n")
    file(CHMOD "${directory}/slangc" PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE)
endfunction()

# A package config at the pin whose library sits in lib and whose slangc sits in bin. with_target adds slang::slangc in tools.
function(_fake_package prefix with_target)
    file(WRITE "${prefix}/include/slang.h" "")
    file(WRITE "${prefix}/lib/libslang.dylib" "")
    _fake_slangc("${prefix}/bin" "${AZOTH_SLANG_PIN}")
    set(_config "${prefix}/lib/cmake/slang")
    file(WRITE "${_config}/slangConfigVersion.cmake"
            "set(PACKAGE_VERSION ${AZOTH_SLANG_PIN})\nset(PACKAGE_VERSION_COMPATIBLE TRUE)\n"
            "if(PACKAGE_FIND_VERSION STREQUAL PACKAGE_VERSION)\n    set(PACKAGE_VERSION_EXACT TRUE)\nendif()\n")
    set(_text "add_library(slang::slang SHARED IMPORTED)\n")
    string(APPEND _text "set_target_properties(slang::slang PROPERTIES IMPORTED_CONFIGURATIONS RELEASE "
            "IMPORTED_LOCATION_RELEASE [[${prefix}/lib/libslang.dylib]] INTERFACE_INCLUDE_DIRECTORIES [[${prefix}/include]])\n")
    if(with_target)
        # The search beside the library never reaches tools. So only the target can name this one.
        _fake_slangc("${prefix}/tools" "${AZOTH_SLANG_PIN}")
        string(APPEND _text "add_executable(slang::slangc IMPORTED)\n"
                "set_target_properties(slang::slangc PROPERTIES IMPORTED_CONFIGURATIONS RELEASE "
                "IMPORTED_LOCATION_RELEASE [[${prefix}/tools/slangc]])\n")
    endif()
    file(WRITE "${_config}/slangConfig.cmake" "${_text}")
endfunction()

# Every case also offers a decoy slangc on PATH and a decoy slang.h in an older configure's cache entry.
function(_expect name with_target cached expected)
    set(_case "${AZOTH_WORK_DIR}/${name}")
    _fake_package("${_case}/prefix" "${with_target}")
    _fake_slangc("${_case}/decoy" "2026.1")
    file(WRITE "${_case}/decoy/include/slang.h" "")

    set(_cached "-DAZOTH_RHI_SLANG_INCLUDE_DIR=${_case}/decoy/include")
    if(cached STREQUAL "user")
        list(APPEND _cached "-DAZOTH_RHI_SLANGC=${_case}/decoy/slangc")
    elseif(cached STREQUAL "legacy")
        file(WRITE "${_case}/legacy.cmake" "set(AZOTH_RHI_SLANGC [[${_case}/decoy/slangc]] CACHE FILEPATH "
                "\"The Slang ahead-of-time compiler used to build the imgui shaders\")\n")
        list(APPEND _cached -C "${_case}/legacy.cmake")
    endif()

    execute_process(COMMAND "${CMAKE_COMMAND}" -E env --unset=VULKAN_SDK "PATH=${_case}/decoy:/usr/bin:/bin"
            "${CMAKE_COMMAND}" -S "${AZOTH_FIXTURE_DIR}" -B "${_case}/build"
            "-DAZOTH_FIXTURE_SHADER_TOOLS=${AZOTH_FIXTURE_SHADER_TOOLS}"
            "-DAZOTH_LIBRARY_SOURCE_ROOT=${AZOTH_LIBRARY_SOURCE_ROOT}"
            "-DCMAKE_PREFIX_PATH=${_case}/prefix"
            # Only the fake package counts. A Slang the host installed must not decide a case.
            -DCMAKE_FIND_USE_CMAKE_SYSTEM_PATH=OFF
            ${_cached}
            RESULT_VARIABLE _result
            OUTPUT_VARIABLE _stdout
            ERROR_VARIABLE _stderr)

    set(_slangc "${_case}/prefix/bin/slangc")
    if(with_target)
        set(_slangc "${_case}/prefix/tools/slangc")
    endif()
    set(_reported 0)
    if(expected STREQUAL "user")
        set(_slangc "${_case}/decoy/slangc")
        string(FIND "${_stdout}" "reports '2026.1'" _reported)
    endif()
    string(FIND "${_stdout}" "fixture: slangc=[${_slangc}]" _found)
    string(FIND "${_stdout}" "fixture: includes=[${_case}/prefix/include]" _headers)
    # The decoy include entry must be gone from the cache and not merely outranked.
    set(_stale_include -1)
    if(EXISTS "${_case}/build/CMakeCache.txt")
        file(READ "${_case}/build/CMakeCache.txt" _cache)
        string(FIND "${_cache}" "\nAZOTH_RHI_SLANG_INCLUDE_DIR:" _stale_include)
    endif()
    if(NOT _result EQUAL 0 OR _found EQUAL -1 OR _headers EQUAL -1 OR _reported EQUAL -1 OR NOT _stale_include EQUAL -1)
        set(_failures "${_failures}  ${name}: expected the ${expected} slangc and the package's headers with no cached include entry\n${_stdout}${_stderr}\n"
                PARENT_SCOPE)
    endif()
endfunction()

_expect(target ON "" package)
_expect(beside OFF "" package)
_expect(legacy OFF legacy package)
_expect(user OFF user user)

if(NOT _failures STREQUAL "")
    message(FATAL_ERROR "rhi_pinned_slangc failed:\n${_failures}")
endif()

message(STATUS "AzothRHI: pinned slangc OK -- slangc and the headers come from the resolved package")
