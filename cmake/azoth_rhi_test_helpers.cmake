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

# Unit directories mirror public modules and tests/support holds the harness.

include_guard(GLOBAL)

include(azoth_rhi_diagnostics)
include(azoth_rhi_test_sinks)

if(NOT DEFINED AZOTH_RHI_TESTS_ROOT)
    message(FATAL_ERROR "azoth_rhi_test_helpers: set AZOTH_RHI_TESTS_ROOT before including this module.")
endif()

# Shared Windows Debug discovery can exceed CMake's five-second default.
set(AZOTH_RHI_TEST_DISCOVERY_TIMEOUT "" CACHE STRING
        "Seconds a suite gets to answer --gtest_list_tests. Empty means 60")
mark_as_advanced(AZOTH_RHI_TEST_DISCOVERY_TIMEOUT)

function(azoth_rhi_discovery_timeout out_var)
    if(NOT AZOTH_RHI_TEST_DISCOVERY_TIMEOUT STREQUAL "")
        set(${out_var} "${AZOTH_RHI_TEST_DISCOVERY_TIMEOUT}" PARENT_SCOPE)
    else()
        set(${out_var} 60 PARENT_SCOPE)
    endif()
endfunction()

function(azoth_rhi_discover_tests target)
    azoth_rhi_discovery_timeout(_timeout)
    gtest_discover_tests(${target} DISCOVERY_TIMEOUT ${_timeout} ${ARGN})
endfunction()

# Collects the test sources of one directory relative to the tests root.
function(azoth_rhi_collect_test_sources source_dir out_var)
    cmake_parse_arguments(ARG "" "" "EXCLUDE;PATTERNS" ${ARGN})

    if(IS_ABSOLUTE "${source_dir}")
        set(_dir "${source_dir}")
    else()
        set(_dir "${AZOTH_RHI_TESTS_ROOT}/${source_dir}")
    endif()

    if(NOT EXISTS "${_dir}")
        message(FATAL_ERROR "azoth_rhi_collect_test_sources: no such directory: ${_dir}")
    endif()

    if(NOT ARG_PATTERNS)
        set(ARG_PATTERNS "*_test.cpp")
    endif()

    set(_found "")
    foreach(_pattern IN LISTS ARG_PATTERNS)
        # Reconfigure when a test file is added.
        file(GLOB _matches
                CONFIGURE_DEPENDS
                LIST_DIRECTORIES false
                RELATIVE "${AZOTH_RHI_TESTS_ROOT}"
                "${_dir}/${_pattern}")
        list(APPEND _found ${_matches})
    endforeach()

    foreach(_path IN LISTS ARG_EXCLUDE)
        list(REMOVE_ITEM _found "${_path}")
    endforeach()

    list(REMOVE_DUPLICATES _found)
    list(SORT _found)
    set(${out_var} ${_found} PARENT_SCOPE)
endfunction()

function(azoth_rhi_prefix_test_sources prefix sources out_var)
    set(_prefixed "")
    foreach(_source IN LISTS sources)
        list(APPEND _prefixed "${prefix}${_source}")
    endforeach()
    set(${out_var} ${_prefixed} PARENT_SCOPE)
endfunction()

# One label per suite: gtest_discover_tests forwards list elements as arguments.
function(azoth_rhi_add_gtest_suite target)
    cmake_parse_arguments(ARG "" "TIMEOUT;LABEL" "SOURCES;COMPILE_DEFINITIONS;COMPILE_OPTIONS;LINK_LIBRARIES" ${ARGN})

    if(NOT ARG_SOURCES)
        message(FATAL_ERROR "azoth_rhi_add_gtest_suite(${target}): SOURCES is required.")
    endif()

    if(NOT ARG_LABEL)
        message(FATAL_ERROR "azoth_rhi_add_gtest_suite(${target}): LABEL is required.")
    endif()

    add_executable(${target})
    azoth_rhi_use_tracy_lifetime(${target})

    # Compile main per suite so its validation banner matches that suite.
    target_sources(${target} PRIVATE ${ARG_SOURCES} "${AZOTH_RHI_TESTS_ROOT}/main.cpp")
    target_link_libraries(${target} PRIVATE azoth::rhi-test ${ARG_LINK_LIBRARIES})

    # The build-wide mode. A suite overrides it by calling this again.
    include(azoth_rhi_test_options)
    azoth_rhi_apply_validation_mode(${target} ${AZOTH_RHI_TEST_VALIDATION_MODE})

    if(ARG_COMPILE_DEFINITIONS)
        target_compile_definitions(${target} PRIVATE ${ARG_COMPILE_DEFINITIONS})
    endif()

    if(ARG_COMPILE_OPTIONS)
        target_compile_options(${target} PRIVATE ${ARG_COMPILE_OPTIONS})
    endif()

    set(_properties LABELS ${ARG_LABEL})
    if(ARG_TIMEOUT)
        list(APPEND _properties TIMEOUT ${ARG_TIMEOUT})
    endif()

    # CTest cases and launcher runs get the same diagnostic environment.
    azoth_rhi_diagnostic_environment(_diagnostic_environment)
    if(_diagnostic_environment)
        list(APPEND _properties ENVIRONMENT "${_diagnostic_environment}")
    endif()

    azoth_rhi_apply_diagnostic_scheme(${target})

    azoth_rhi_stage_test_runtime(${target})

    # Probe devices at test time so cross builds run no target binaries.
    azoth_rhi_discovery_timeout(_timeout)
    gtest_discover_tests(${target}
            DISCOVERY_MODE PRE_TEST
            DISCOVERY_TIMEOUT ${_timeout}
            PROPERTIES ${_properties}
    )

    set_property(GLOBAL APPEND PROPERTY AZOTH_RHI_TEST_TARGETS ${target})
endfunction()

# A module is a directory under tests/unit whose name mirrors the part of the public API it covers.
function(azoth_rhi_add_unit_module)
    cmake_parse_arguments(ARG "" "TARGET;MODULE;LABEL" "EXCLUDE;PATTERNS;EXTRA_SOURCES;COMPILE_DEFINITIONS" ${ARGN})

    if(NOT ARG_TARGET OR NOT ARG_MODULE)
        message(FATAL_ERROR "azoth_rhi_add_unit_module: TARGET and MODULE are both required.")
    endif()

    if(NOT ARG_LABEL)
        set(ARG_LABEL unit)
    endif()

    azoth_rhi_collect_test_sources("unit/${ARG_MODULE}" _sources
            EXCLUDE ${ARG_EXCLUDE}
            PATTERNS ${ARG_PATTERNS})
    azoth_rhi_prefix_test_sources("../" "${_sources}" _prefixed)

    if(ARG_EXTRA_SOURCES)
        list(APPEND _prefixed ${ARG_EXTRA_SOURCES})
    endif()

    if(NOT _prefixed)
        message(FATAL_ERROR "azoth_rhi_add_unit_module(${ARG_TARGET}): tests/unit/${ARG_MODULE} holds no test sources.")
    endif()

    azoth_rhi_add_gtest_suite(${ARG_TARGET}
            SOURCES ${_prefixed}
            LABEL ${ARG_LABEL}
            COMPILE_DEFINITIONS ${ARG_COMPILE_DEFINITIONS})
endfunction()

# Flat conformance cases cover the library as a whole.
function(azoth_rhi_add_conformance_suite target)
    cmake_parse_arguments(ARG "" "LABEL" "EXCLUDE;EXTRA_SOURCES;COMPILE_DEFINITIONS" ${ARGN})

    if(NOT ARG_LABEL)
        set(ARG_LABEL conformance)
    endif()

    azoth_rhi_collect_test_sources(conformance _sources EXCLUDE ${ARG_EXCLUDE})
    azoth_rhi_prefix_test_sources("../" "${_sources}" _prefixed)

    if(ARG_EXTRA_SOURCES)
        list(APPEND _prefixed ${ARG_EXTRA_SOURCES})
    endif()

    if(NOT _prefixed)
        message(FATAL_ERROR "azoth_rhi_add_conformance_suite(${target}): tests/conformance holds no test sources.")
    endif()

    azoth_rhi_add_gtest_suite(${target}
            SOURCES ${_prefixed}
            LABEL ${ARG_LABEL}
            COMPILE_DEFINITIONS ${ARG_COMPILE_DEFINITIONS})
endfunction()

# Compiles each public header alone. native/ is excluded because it needs SDKs.
function(azoth_rhi_add_header_self_containment_library target)
    foreach(_required AZOTH_RHI_INCLUDE_ROOT AZOTH_RHI_TESTS_DIR)
        if(NOT DEFINED ${_required})
            message(FATAL_ERROR "azoth_rhi_add_header_self_containment_library(${target}): ${_required} is not set, call azoth_rhi_layout first.")
        endif()
    endforeach()

    set(_include_root "${AZOTH_RHI_INCLUDE_ROOT}")

    # Reconfigure when a public header is added.
    file(GLOB_RECURSE _headers
            CONFIGURE_DEPENDS
            LIST_DIRECTORIES false
            RELATIVE "${_include_root}"
            "${_include_root}/azoth/rhi/*.hpp")

    # The uninstalled conformance headers must stand alone too.
    set(_conformance_root "${AZOTH_RHI_TESTS_DIR}/support")
    file(GLOB_RECURSE _conformance_headers
            CONFIGURE_DEPENDS
            LIST_DIRECTORIES false
            RELATIVE "${_conformance_root}"
            "${_conformance_root}/conformance/*.hpp")

    # Skip dot files. They are filesystem metadata.
    list(FILTER _headers EXCLUDE REGEX "(^|/)\\.")
    list(FILTER _conformance_headers EXCLUDE REGEX "(^|/)\\.")

    list(SORT _headers)
    list(SORT _conformance_headers)

    set(_generated_dir "${CMAKE_CURRENT_BINARY_DIR}/header_self_containment")
    file(MAKE_DIRECTORY "${_generated_dir}")

    set(_sources "")
    set(_covered 0)
    foreach(_header IN LISTS _headers)
        if(_header MATCHES "/native/")
            continue()
        endif()

        # imgui/ is a separate library outside the backend SDK.
        string(FIND "${_header}" "azoth/rhi/imgui/" _imgui_at)
        if(_imgui_at EQUAL 0)
            continue()
        endif()

        # Without the Tracy sink this header rejects inclusion.
        set(_guard "")
        if(_header MATCHES "/host/tracy_profiler\\.hpp$")
            set(_guard "TRACY_ENABLE")
        endif()

        string(REGEX REPLACE "[/.]" "_" _stem "${_header}")
        set(_generated "${_generated_dir}/${_stem}.cpp")

        set(_body "// Generated by azoth_rhi_add_header_self_containment_library. Do not edit.\n")
        if(_guard)
            string(APPEND _body "#ifdef ${_guard}\n")
        endif()
        string(APPEND _body "#include \"${_header}\"\n")
        if(_guard)
            string(APPEND _body "#endif\n")
        endif()
        string(APPEND _body "namespace\n{\n\t[[maybe_unused]] constexpr int azothRhiHeaderIsSelfContained = ${_covered};\n} // namespace\n")

        file(CONFIGURE OUTPUT "${_generated}" CONTENT "${_body}" @ONLY)
        list(APPEND _sources "${_generated}")
        math(EXPR _covered "${_covered} + 1")
    endforeach()

    foreach(_header IN LISTS _conformance_headers)
        string(REGEX REPLACE "[/.]" "_" _stem "${_header}")
        set(_generated "${_generated_dir}/${_stem}.cpp")

        set(_body "// Generated by azoth_rhi_add_header_self_containment_library. Do not edit.\n")
        string(APPEND _body "#include \"${_header}\"\n")
        string(APPEND _body "namespace\n{\n\t[[maybe_unused]] constexpr int azothRhiHeaderIsSelfContained = ${_covered};\n} // namespace\n")

        file(CONFIGURE OUTPUT "${_generated}" CONTENT "${_body}" @ONLY)
        list(APPEND _sources "${_generated}")
        math(EXPR _covered "${_covered} + 1")
    endforeach()

    if(NOT _sources)
        message(FATAL_ERROR "azoth_rhi_add_header_self_containment_library(${target}): no public headers were found under ${_include_root}.")
    endif()

    if(NOT _conformance_headers)
        message(FATAL_ERROR "azoth_rhi_add_header_self_containment_library(${target}): no conformance headers were found under ${_conformance_root}.")
    endif()

    add_library(${target} STATIC ${_sources})
    target_include_directories(${target} PRIVATE "${_conformance_root}")

    # Links the backend SDK. The conformance headers also need GoogleTest.
    target_link_libraries(${target} PRIVATE azoth::rhi-backend-sdk GTest::gtest)
    message(STATUS "AzothRHI: ${_covered} public headers checked for self-containment")
endfunction()

# Give slow driver-backed cases a longer timeout.
function(azoth_rhi_add_rigorous_suite target)
    cmake_parse_arguments(ARG "" "MODULE;TIMEOUT;LABEL" "SOURCES;EXCLUDE;PATTERNS;COMPILE_DEFINITIONS" ${ARGN})

    if(NOT ARG_LABEL)
        set(ARG_LABEL rigorous)
    endif()

    if(NOT ARG_TIMEOUT)
        set(ARG_TIMEOUT 600)
    endif()

    set(_prefixed ${ARG_SOURCES})
    if(ARG_MODULE)
        azoth_rhi_collect_test_sources("rigorous/${ARG_MODULE}" _sources
                EXCLUDE ${ARG_EXCLUDE}
                PATTERNS ${ARG_PATTERNS})
        azoth_rhi_prefix_test_sources("../" "${_sources}" _module_sources)
        list(APPEND _prefixed ${_module_sources})
    endif()

    if(NOT _prefixed)
        message(FATAL_ERROR "azoth_rhi_add_rigorous_suite(${target}): no sources.")
    endif()

    azoth_rhi_add_gtest_suite(${target}
            SOURCES ${_prefixed}
            LABEL ${ARG_LABEL}
            TIMEOUT ${ARG_TIMEOUT}
            COMPILE_DEFINITIONS ${ARG_COMPILE_DEFINITIONS})
endfunction()
