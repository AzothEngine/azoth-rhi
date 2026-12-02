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

# Each arm gets a fixture only it refuses. The test asserts the bracketed arm name.

cmake_minimum_required(VERSION 4.3)

# Each format gets the same arms. ELF reads readelf where Mach-O reads otool.
set(_format Mach-O)
set(_second_tool AZOTH_OTOOL_EXECUTABLE)
set(_library_suffix dylib)
set(_data_word s_FakeEngineCount)
# An ELF map names the input section and its file. Mach-O's names the symbol.
if(DEFINED AZOTH_RHI_MODULE_FORMAT AND AZOTH_RHI_MODULE_FORMAT STREQUAL "ELF")
    set(_format ELF)
    set(_second_tool AZOTH_READELF_EXECUTABLE)
    set(_library_suffix .so)
    set(_data_word fake_engine_state)
endif()

foreach(_required AZOTH_RHI_MODULE_CHECK AZOTH_RHI_TEST_MAP_DIR AZOTH_RHI_ENGINE_TARGETS AZOTH_RHI_ENGINE_TARGETS_RESOLVED
        AZOTH_NM_EXECUTABLE ${_second_tool}
        AZOTH_ENGINE_LINKED_MODULE AZOTH_UNVERSIONED_MODULE AZOTH_ENTRYLESS_MODULE AZOTH_ENGINE_IMPORT_MODULE
        AZOTH_AZO_NAMED_DATA_MODULE AZOTH_ENGINE_LIBRARY_DATA_MODULE AZOTH_ENGINE_OBJECT_DATA_MODULE
        AZOTH_ENGINE_LOADING_MODULE AZOTH_EXPORTED_FORWARDERS_MODULE)
    if(NOT DEFINED ${_required})
        message(FATAL_ERROR "module_check_refusals: pass -D${_required}=<value>.")
    endif()
endforeach()

set(_failures "")

# The helper derives the engine targets. The package's must hold the RHI library and the fixture named here.
string(REPLACE "|" ";" _engine_targets "${AZOTH_RHI_ENGINE_TARGETS}")
foreach(_expected AzothRHI rhi_test_fake_engine_objects)
    if(NOT _expected IN_LIST _engine_targets)
        set(_failures "${_failures}  engine targets: '${AZOTH_RHI_ENGINE_TARGETS}' lacks ${_expected}\n")
    endif()
endforeach()
if(NOT AZOTH_RHI_ENGINE_TARGETS_RESOLVED)
    set(_failures "${_failures}  engine targets: the helper did not mark them resolved\n")
endif()

# Each fixture target is named after its file and links its map into the test binary dir.
function(_run_check module map out_result out_output)
    cmake_path(GET module STEM _target)
    set(_nm "${AZOTH_NM_EXECUTABLE}")
    set(_second "${${_second_tool}}")
    set(_resolved "${AZOTH_RHI_ENGINE_TARGETS_RESOLVED}")
    if(DEFINED _UNRESOLVED)
        set(_resolved OFF)
    endif()
    if(DEFINED _TOOLS_OVERRIDE)
        list(GET _TOOLS_OVERRIDE 0 _nm)
        list(GET _TOOLS_OVERRIDE 1 _second)
    endif()
    execute_process(COMMAND "${CMAKE_COMMAND}"
            "-DAZOTH_RHI_MODULE_FORMAT=${_format}"
            "-DAZOTH_RHI_MODULE_FILE=${module}"
            "-DAZOTH_RHI_MODULE_MAP=${map}"
            "-DAZOTH_RHI_MODULE_TARGET=${_target}"
            "-DAZOTH_RHI_ENGINE_TARGETS=${AZOTH_RHI_ENGINE_TARGETS}"
            "-DAZOTH_RHI_ENGINE_TARGETS_RESOLVED=${_resolved}"
            "-DAZOTH_NM_EXECUTABLE=${_nm}"
            "-D${_second_tool}=${_second}"
            -P "${AZOTH_RHI_MODULE_CHECK}"
            RESULT_VARIABLE _result
            OUTPUT_VARIABLE _stdout
            ERROR_VARIABLE _stderr)
    set(${out_result} "${_result}" PARENT_SCOPE)
    set(${out_output} "${_stdout}${_stderr}" PARENT_SCOPE)
endfunction()

function(_map_of module out_map)
    cmake_path(GET module STEM _target)
    set(${out_map} "${AZOTH_RHI_TEST_MAP_DIR}/${_target}.map" PARENT_SCOPE)
endfunction()

function(_expect_refusal label module map)
    _run_check("${module}" "${map}" _result _output)
    if(_result EQUAL 0)
        set(_failures "${_failures}  ${label}: the check accepted ${module}\n" PARENT_SCOPE)
        return()
    endif()

    # CMake wraps messages between words. Each expected word is found on its own.
    foreach(_word IN LISTS ARGN)
        string(FIND "${_output}" "${_word}" _found)
        if(_found EQUAL -1)
            set(_failures "${_failures}  ${label}: refused without '${_word}'\n${_output}\n" PARENT_SCOPE)
            return()
        endif()
    endforeach()
endfunction()

function(_expect_accept label module map)
    _run_check("${module}" "${map}" _result _output)
    if(NOT _result EQUAL 0)
        set(_failures "${_failures}  ${label}: the check refused ${module}\n${_output}\n" PARENT_SCOPE)
    endif()
endfunction()

foreach(_module UNVERSIONED ENTRYLESS ENGINE_IMPORT AZO_NAMED_DATA ENGINE_LIBRARY_DATA ENGINE_OBJECT_DATA ENGINE_LOADING
        ENGINE_LINKED EXPORTED_FORWARDERS)
    _map_of("${AZOTH_${_module}_MODULE}" _${_module}_MAP)
endforeach()

_expect_refusal("unversioned entry" "${AZOTH_UNVERSIONED_MODULE}" "${_UNVERSIONED_MAP}" "[unversioned-entry]"
        azoRhiDescribeModule)
_expect_refusal("no entry" "${AZOTH_ENTRYLESS_MODULE}" "${_ENTRYLESS_MAP}" "[entry]" AZO_RHI_DEFINE_MODULE)
_expect_refusal("engine import" "${AZOTH_ENGINE_IMPORT_MODULE}" "${_ENGINE_IMPORT_MAP}" "[imports]" profiler_slot)
_expect_refusal("exported forwarders" "${AZOTH_EXPORTED_FORWARDERS_MODULE}" "${_EXPORTED_FORWARDERS_MAP}" "[exports]"
        get_graphics_api_id)
_expect_accept("module data named in azo" "${AZOTH_AZO_NAMED_DATA_MODULE}" "${_AZO_NAMED_DATA_MAP}")
_expect_refusal("engine archive data" "${AZOTH_ENGINE_LIBRARY_DATA_MODULE}" "${_ENGINE_LIBRARY_DATA_MAP}"
        "[engine-data]" ${_data_word})
_expect_refusal("engine object data" "${AZOTH_ENGINE_OBJECT_DATA_MODULE}" "${_ENGINE_OBJECT_DATA_MAP}"
        "[engine-data]" ${_data_word})
# A map line with a CMake list character must not hide engine data on the next line. The lines doctored are Mach-O's.
set(_engine_line -2)
if(NOT _format STREQUAL "ELF")
    file(READ "${_ENGINE_OBJECT_DATA_MAP}" _map_text)
    string(FIND "${_map_text}" "s_FakeEngineCount" _engine_line)
endif()
if(_engine_line EQUAL -2)
elseif(_engine_line EQUAL -1)
    set(_failures "${_failures}  doctored maps: ${_ENGINE_OBJECT_DATA_MAP} lists no s_FakeEngineCount\n")
else()
    string(SUBSTRING "${_map_text}" 0 ${_engine_line} _before)
    string(FIND "${_before}" "\n" _line_start REVERSE)
    math(EXPR _insert "${_line_start} + 1")
    string(SUBSTRING "${_map_text}" 0 ${_insert} _before)
    string(SUBSTRING "${_map_text}" ${_insert} -1 _after)
    foreach(_case trailing_backslash unmatched_open unmatched_close semicolon)
        if(_case STREQUAL "trailing_backslash")
            set(_literal "C:\\")
        elseif(_case STREQUAL "unmatched_open")
            set(_literal "[%s")
        elseif(_case STREQUAL "unmatched_close")
            set(_literal "%s]")
        else()
            string(ASCII 59 _semicolon)
            set(_literal "a${_semicolon}b")
        endif()
        set(_doctored_map "${AZOTH_RHI_TEST_MAP_DIR}/rhi_test_${_case}.map")
        file(WRITE "${_doctored_map}" "${_before}0x00000000\t0x00000004\t[  0] literal string: ${_literal}\n${_after}")
        _expect_refusal("map line with ${_case}" "${AZOTH_ENGINE_OBJECT_DATA_MODULE}" "${_doctored_map}" "[engine-data]"
                s_FakeEngineCount)
    endforeach()
endif()
_expect_refusal("engine loading" "${AZOTH_ENGINE_LOADING_MODULE}" "${_ENGINE_LOADING_MAP}" "[engine-libraries]" ${_library_suffix})
# The integration fixture links the compiled RHI. Whichever arm refuses first must name the fix.
_expect_refusal("engine linked" "${AZOTH_ENGINE_LINKED_MODULE}" "${_ENGINE_LINKED_MAP}" azoth::rhi-module-sdk
        azoth_rhi_add_backend_module module_host)
# On the accepted fixture only a missing tool can refuse.
set(_TOOLS_OVERRIDE "azoth-no-such-nm;${${_second_tool}}")
_expect_refusal("no nm" "${AZOTH_AZO_NAMED_DATA_MODULE}" "${_AZO_NAMED_DATA_MAP}" "[no-tools]" AZOTH_NM_EXECUTABLE)
set(_TOOLS_OVERRIDE "${AZOTH_NM_EXECUTABLE};${AZOTH_RHI_TEST_MAP_DIR}/azoth-no-such-tool")
_expect_refusal("no ${_second_tool}" "${AZOTH_AZO_NAMED_DATA_MODULE}" "${_AZO_NAMED_DATA_MAP}" "[no-tools]" ${_second_tool})
unset(_TOOLS_OVERRIDE)
set(_UNRESOLVED ON)
_expect_refusal("unresolved engine targets" "${AZOTH_AZO_NAMED_DATA_MODULE}" "${_AZO_NAMED_DATA_MAP}" "[engine-targets]")
unset(_UNRESOLVED)
_expect_refusal("no map" "${AZOTH_AZO_NAMED_DATA_MODULE}" "${_AZO_NAMED_DATA_MAP}.absent" "[no-map]")
file(WRITE "${AZOTH_RHI_TEST_MAP_DIR}/rhi_test_empty.map" "")
_expect_refusal("empty map" "${AZOTH_AZO_NAMED_DATA_MODULE}" "${AZOTH_RHI_TEST_MAP_DIR}/rhi_test_empty.map" "[map-format]")
_expect_refusal("missing file" "${AZOTH_ENGINE_LINKED_MODULE}.absent" "${_ENGINE_LINKED_MAP}" exist)

if(NOT _failures STREQUAL "")
    message(FATAL_ERROR "module_check_refusals failed:\n${_failures}")
endif()

message(STATUS "azoth_rhi_module_check refusals OK: every arm refused the fixture made for it and module-owned data passed")
