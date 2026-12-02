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

include(FetchContent)

azoth_library_pin(lib/pins/googletest.cmake _azoth_rhi_pin)
include("${_azoth_rhi_pin}")
azoth_library_pin(lib/pins/pinned_version.cmake _azoth_rhi_pin)
include("${_azoth_rhi_pin}")
set(AZOTH_RHI_GOOGLETEST_TAG "${AZOTH_GOOGLETEST_TAG}" CACHE STRING "GoogleTest version")
mark_as_advanced(AZOTH_RHI_GOOGLETEST_TAG)

azoth_pinned_find_args(_azoth_rhi_googletest_pinned "${AZOTH_RHI_GOOGLETEST_TAG}")
set(_azoth_rhi_googletest_find "")
if(_azoth_rhi_googletest_pinned)
    set(_azoth_rhi_googletest_find FIND_PACKAGE_ARGS ${_azoth_rhi_googletest_pinned} NAMES GTest)
endif()
FetchContent_Declare(googletest
        GIT_REPOSITORY ${AZOTH_GOOGLETEST_REPOSITORY}
        GIT_TAG ${AZOTH_RHI_GOOGLETEST_TAG}
        GIT_SHALLOW TRUE
        ${_azoth_rhi_googletest_find}
)
set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)

# Under MSVC gmock compiles its own gtest
set(_azoth_rhi_shared_libs ${BUILD_SHARED_LIBS})
set(BUILD_SHARED_LIBS OFF)
FetchContent_MakeAvailable(googletest)
set(BUILD_SHARED_LIBS ${_azoth_rhi_shared_libs})
unset(_azoth_rhi_shared_libs)

# GoogleTest compiles itself with -Werror.
foreach (_gtest_target IN ITEMS gtest gtest_main gmock gmock_main)
    if (TARGET ${_gtest_target})
        target_compile_options(${_gtest_target} PRIVATE
                $<$<CXX_COMPILER_ID:GNU,Clang,AppleClang>:-Wno-error>
                $<$<CXX_COMPILER_ID:MSVC>:/WX->)
    endif ()
endforeach ()

include(GoogleTest)

set(AZOTH_RHI_TESTS_ROOT ${AZOTH_RHI_TESTS_DIR})
include(azoth_rhi_test_helpers)
include(azoth_rhi_test_options)

add_executable(rhi_tracy_lifetime "${AZOTH_RHI_TESTS_ROOT}/tracy_lifetime.cpp")
azoth_rhi_use_tracy_lifetime(rhi_tracy_lifetime)
target_link_libraries(rhi_tracy_lifetime PRIVATE azoth::rhi)
azoth_rhi_stage_test_runtime(rhi_tracy_lifetime)
add_test(NAME tracy_lifetime COMMAND rhi_tracy_lifetime)
set_tests_properties(tracy_lifetime PROPERTIES LABELS unit)

if(AZOTH_RHI_FETCHED_TRACY_MANUAL_LIFETIME)
    target_compile_definitions(rhi_tracy_lifetime PRIVATE AZOTH_RHI_TEST_MANUAL_TRACY)
endif()

# The library builds without RTTI. This links only while no public polymorphic class has an out-of-line key function.
add_executable(rhi_key_function_probe "${AZOTH_RHI_TESTS_ROOT}/key_function_probe.cpp")
target_link_libraries(rhi_key_function_probe PRIVATE azoth::rhi)
target_compile_features(rhi_key_function_probe PRIVATE cxx_std_23)
azoth_rhi_stage_test_runtime(rhi_key_function_probe)
add_test(NAME key_function_probe COMMAND rhi_key_function_probe)
set_tests_properties(key_function_probe PROPERTIES LABELS unit)

add_test(NAME gate_key_function_contract.refuses_unnamed COMMAND ${CMAKE_COMMAND} ${AZOTH_RHI_GATE_ARGS}
        "-DAZOTH_RHI_KEY_FUNCTION_PROBE=${CMAKE_CURRENT_SOURCE_DIR}/key_function_fixture/unnamed_probe.cpp"
        -P "${AZOTH_RHI_CMAKE_DIR}/azoth_rhi_key_functions.cmake")
set_tests_properties(gate_key_function_contract.refuses_unnamed PROPERTIES
        LABELS conformance
        PASS_REGULAR_EXPRESSION "azo::rhi::profiler")

foreach(_case IN ITEMS host package package_versionless source_tree source_tree_versionless)
    set(_expect "")
    if(_case STREQUAL "package" OR _case STREQUAL "source_tree")
        set(_expect 0.15.0)
    endif()
    add_test(NAME rhi_tracy_install.${_case} COMMAND ${CMAKE_COMMAND} --fresh
            -S "${CMAKE_CURRENT_SOURCE_DIR}/tracy_install_fixture"
            -B "${CMAKE_CURRENT_BINARY_DIR}/tracy_install_fixture_${_case}"
            "-DAZOTH_RHI_CMAKE_DIR=${AZOTH_RHI_CMAKE_DIR}"
            "-DAZOTH_FIXTURE_CASE=${_case}"
            "-DAZOTH_FIXTURE_EXPECT=${_expect}")
    set_tests_properties(rhi_tracy_install.${_case} PROPERTIES LABELS unit)
endforeach()
set_tests_properties(rhi_tracy_install.host PROPERTIES
        PASS_REGULAR_EXPRESSION "links[ \n]+host_tracy,[ \n]+which[ \n]+the[ \n]+installed")

foreach(_front_end IN ITEMS gnu cl clang-cl)
    set(_fixture_front_end "${_front_end}")
    if(_front_end STREQUAL "gnu")
        set(_fixture_front_end "")
    endif()
    add_test(NAME rhi_system_prefix_demotion.${_front_end} COMMAND ${CMAKE_COMMAND} -Werror=author
            -S "${CMAKE_CURRENT_SOURCE_DIR}/system_prefix_fixture"
            -B "${CMAKE_CURRENT_BINARY_DIR}/system_prefix_fixture_${_front_end}"
            "-DAZOTH_RHI_SYSTEM_PREFIXES=${CMAKE_CURRENT_BINARY_DIR}/system_prefix_fixture_prefix"
            "-DAZOTH_FIXTURE_FRONT_END=${_fixture_front_end}")
    set_tests_properties(rhi_system_prefix_demotion.${_front_end} PROPERTIES LABELS unit)
endforeach()

# The fake slangc builds are shell scripts.
if(NOT CMAKE_HOST_WIN32)
    add_test(NAME rhi_pinned_slangc COMMAND ${CMAKE_COMMAND}
            "-DAZOTH_FIXTURE_DIR=${CMAKE_CURRENT_SOURCE_DIR}/pinned_slangc_fixture"
            "-DAZOTH_WORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/pinned_slangc"
            "-DAZOTH_FIXTURE_SHADER_TOOLS=${AZOTH_RHI_CMAKE_DIR}/azoth_rhi_shader_tools.cmake"
            "-DAZOTH_LIBRARY_SOURCE_ROOT=${AZOTH_LIBRARY_SOURCE_ROOT}"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/pinned_slangc.cmake")
    set_tests_properties(rhi_pinned_slangc PROPERTIES LABELS unit)
endif()

add_library(AzothRHITest STATIC
        ${AZOTH_RHI_TESTS_ROOT}/support/conformance/backend_contract.cpp
        ${AZOTH_RHI_TESTS_ROOT}/support/conformance/backend_contract.hpp
        ${AZOTH_RHI_TESTS_ROOT}/support/conformance/block_contract.cpp
        ${AZOTH_RHI_TESTS_ROOT}/support/conformance/block_contract.hpp
        ${AZOTH_RHI_TESTS_ROOT}/support/conformance/matchers.hpp
        ${AZOTH_RHI_TESTS_ROOT}/support/conformance/overload_contract.cpp
        ${AZOTH_RHI_TESTS_ROOT}/support/conformance/overload_contract.hpp
        ${AZOTH_RHI_TESTS_ROOT}/support/conformance/recording.hpp
        ${AZOTH_RHI_TESTS_ROOT}/support/conformance/samples.hpp
        ${AZOTH_RHI_TESTS_ROOT}/support/fixtures/minimal_backend.cpp
        ${AZOTH_RHI_TESTS_ROOT}/support/fixtures/minimal_backend.hpp
        ${AZOTH_RHI_TESTS_ROOT}/support/harness/backends.cpp
        ${AZOTH_RHI_TESTS_ROOT}/support/harness/backends.hpp
        ${AZOTH_RHI_TESTS_ROOT}/support/harness/environment.cpp
        ${AZOTH_RHI_TESTS_ROOT}/support/harness/environment.hpp
        ${AZOTH_RHI_TESTS_ROOT}/support/harness/local_devices.hpp
        ${AZOTH_RHI_TESTS_ROOT}/support/harness/native_zones.hpp
        ${AZOTH_RHI_TESTS_ROOT}/support/harness/selection.cpp
        ${AZOTH_RHI_TESTS_ROOT}/support/harness/spans.hpp
        ${AZOTH_RHI_TESTS_ROOT}/support/harness/spies.hpp
)
add_library(azoth::rhi-test ALIAS AzothRHITest)

target_link_libraries(AzothRHITest PUBLIC azoth::rhi azoth::rhi-backend-sdk GTest::gtest GTest::gmock)

target_include_directories(AzothRHITest PUBLIC
        ${AZOTH_RHI_TESTS_ROOT}
        ${AZOTH_RHI_TESTS_ROOT}/support
)

target_compile_features(AzothRHITest PUBLIC cxx_std_23)

include(azoth_rhi_module)

azoth_rhi_add_backend_module(rhi_test_loadable_backend SOURCES "${AZOTH_RHI_TESTS_ROOT}/support/modules/loadable_backend.cpp")

# Fixtures for the host refusals and the module check. They skip azoth_rhi_add_backend_module and its check on purpose.
function(_azoth_rhi_check_fixture target)
    cmake_parse_arguments(ARG "UNSEALED" "VARIANT" "LINK_LIBRARIES" ${ARGN})
    add_library(${target} MODULE "${AZOTH_RHI_TESTS_ROOT}/support/modules/unchecked_module.cpp")
    # An unsealed probe takes the SDK's headers without the link options that seal an ELF module.
    set(_links "")
    foreach (_link IN LISTS ARG_LINK_LIBRARIES)
        if (ARG_UNSEALED AND _link STREQUAL "azoth::rhi-module-sdk")
            set(_link "$<COMPILE_ONLY:azoth::rhi-module-sdk>")
        endif ()
        list(APPEND _links "${_link}")
    endforeach ()
    target_link_libraries(${target} PRIVATE ${_links})
    if (ARG_VARIANT)
        target_compile_definitions(${target} PRIVATE ${ARG_VARIANT})
    endif ()
    target_compile_features(${target} PRIVATE cxx_std_23)
    set_target_properties(${target} PROPERTIES
            PREFIX ""
            CXX_VISIBILITY_PRESET hidden
            VISIBILITY_INLINES_HIDDEN ON)
    _azoth_rhi_fixture_map(${target})
endfunction()

# The module check reads the map beside the image.
function(_azoth_rhi_fixture_map target)
    if (APPLE)
        target_link_options(${target} PRIVATE "LINKER:-map,${CMAKE_CURRENT_BINARY_DIR}/${target}.map")
    elseif (UNIX AND NOT CYGWIN)
        target_link_options(${target} PRIVATE "LINKER:-Map=${CMAKE_CURRENT_BINARY_DIR}/${target}.map")
    endif ()
endfunction()

_azoth_rhi_check_fixture(rhi_test_unversioned_module VARIANT AZOTH_RHI_TEST_UNVERSIONED_ENTRY LINK_LIBRARIES azoth::rhi-module-sdk)
_azoth_rhi_check_fixture(rhi_test_unstamped_module LINK_LIBRARIES azoth::rhi-module-sdk)

azoth_rhi_module_check_tools(_check_skipped)
set(_check_format ELF)
if (APPLE)
    set(_check_format Mach-O)
endif ()
if (_check_skipped STREQUAL "")
    add_library(rhi_test_engine_linked_module MODULE "${AZOTH_RHI_TESTS_ROOT}/support/modules/engine_linked_module.cpp")
    target_link_libraries(rhi_test_engine_linked_module PRIVATE azoth::rhi)
    target_compile_features(rhi_test_engine_linked_module PRIVATE cxx_std_23)
    set_target_properties(rhi_test_engine_linked_module PROPERTIES
            PREFIX ""
            CXX_VISIBILITY_PRESET hidden
            VISIBILITY_INLINES_HIDDEN ON)
    _azoth_rhi_fixture_map(rhi_test_engine_linked_module)

    _azoth_rhi_check_fixture(rhi_test_entryless_module VARIANT AZOTH_RHI_TEST_NO_ENTRY LINK_LIBRARIES azoth::rhi-module-sdk)
    _azoth_rhi_check_fixture(rhi_test_engine_loading_module LINK_LIBRARIES azoth::rhi)

    # Writable azo data the module compiled itself is accepted.
    _azoth_rhi_check_fixture(rhi_test_azo_named_data_module VARIANT AZOTH_RHI_TEST_AZO_NAMED_DATA LINK_LIBRARIES azoth::rhi-module-sdk)

    # A hidden declaration cannot be looked up at load time. The import probe keeps default visibility.
    _azoth_rhi_check_fixture(rhi_test_engine_import_module UNSEALED VARIANT AZOTH_RHI_TEST_ENGINE_IMPORT
            LINK_LIBRARIES azoth::rhi-module-sdk)
    set_target_properties(rhi_test_engine_import_module PROPERTIES CXX_VISIBILITY_PRESET default VISIBILITY_INLINES_HIDDEN OFF)
    if (APPLE)
        target_link_options(rhi_test_engine_import_module PRIVATE "LINKER:-undefined,dynamic_lookup")
    endif ()

    # Default visibility exports the forwarders as an import AZO_RHI_API in the module SDK would.
    _azoth_rhi_check_fixture(rhi_test_exported_forwarders_module UNSEALED VARIANT AZOTH_RHI_TEST_EXPORTED_FORWARDERS
            LINK_LIBRARIES azoth::rhi-module-sdk)
    set_target_properties(rhi_test_exported_forwarders_module PROPERTIES CXX_VISIBILITY_PRESET default VISIBILITY_INLINES_HIDDEN OFF)

    # The lib prefix and azoth name make this archive look like an engine library to the link map.
    add_library(rhi_test_fake_engine STATIC "${AZOTH_RHI_TESTS_ROOT}/support/modules/fake_engine_state.cpp")
    set_target_properties(rhi_test_fake_engine PROPERTIES OUTPUT_NAME azoth_test_engine_state)
    target_compile_features(rhi_test_fake_engine PRIVATE cxx_std_23)
    _azoth_rhi_check_fixture(rhi_test_engine_library_data_module VARIANT AZOTH_RHI_TEST_ENGINE_LIBRARY_DATA
            LINK_LIBRARIES azoth::rhi-module-sdk rhi_test_fake_engine)

    # The same engine state as bare object files from a target named as engine code.
    add_library(rhi_test_fake_engine_objects OBJECT "${AZOTH_RHI_TESTS_ROOT}/support/modules/fake_engine_state.cpp")
    target_compile_features(rhi_test_fake_engine_objects PRIVATE cxx_std_23)
    _azoth_rhi_check_fixture(rhi_test_engine_object_data_module VARIANT AZOTH_RHI_TEST_ENGINE_LIBRARY_DATA
            LINK_LIBRARIES azoth::rhi-module-sdk rhi_test_fake_engine_objects)
    azoth_rhi_module_engine_targets(rhi_test_engine_object_data_module rhi_test_fake_engine_objects)

    add_test(NAME rhi_module_check_refusals
            COMMAND ${CMAKE_COMMAND}
            "-DAZOTH_RHI_MODULE_CHECK=${AZOTH_RHI_CMAKE_DIR}/azoth_rhi_module_check.cmake"
            "-DAZOTH_RHI_TEST_MAP_DIR=${CMAKE_CURRENT_BINARY_DIR}"
            "-DAZOTH_NM_EXECUTABLE=${CMAKE_NM}"
            "-DAZOTH_OTOOL_EXECUTABLE=${AZOTH_RHI_OTOOL}"
            "-DAZOTH_READELF_EXECUTABLE=${CMAKE_READELF}"
            "-DAZOTH_RHI_MODULE_FORMAT=${_check_format}"
            "-DAZOTH_RHI_ENGINE_TARGETS=$<JOIN:$<TARGET_PROPERTY:rhi_test_engine_object_data_module,AZOTH_RHI_ENGINE_TARGETS>,|>"
            "-DAZOTH_RHI_ENGINE_TARGETS_RESOLVED=$<BOOL:$<TARGET_PROPERTY:rhi_test_engine_object_data_module,AZOTH_RHI_ENGINE_TARGETS_RESOLVED>>"
            "-DAZOTH_ENGINE_LINKED_MODULE=$<TARGET_FILE:rhi_test_engine_linked_module>"
            "-DAZOTH_UNVERSIONED_MODULE=$<TARGET_FILE:rhi_test_unversioned_module>"
            "-DAZOTH_ENTRYLESS_MODULE=$<TARGET_FILE:rhi_test_entryless_module>"
            "-DAZOTH_ENGINE_IMPORT_MODULE=$<TARGET_FILE:rhi_test_engine_import_module>"
            "-DAZOTH_AZO_NAMED_DATA_MODULE=$<TARGET_FILE:rhi_test_azo_named_data_module>"
            "-DAZOTH_ENGINE_LIBRARY_DATA_MODULE=$<TARGET_FILE:rhi_test_engine_library_data_module>"
            "-DAZOTH_ENGINE_OBJECT_DATA_MODULE=$<TARGET_FILE:rhi_test_engine_object_data_module>"
            "-DAZOTH_ENGINE_LOADING_MODULE=$<TARGET_FILE:rhi_test_engine_loading_module>"
            "-DAZOTH_EXPORTED_FORWARDERS_MODULE=$<TARGET_FILE:rhi_test_exported_forwarders_module>"
            -P "${AZOTH_RHI_TESTS_ROOT}/support/modules/module_check_refusals.cmake")
    set_tests_properties(rhi_module_check_refusals PROPERTIES LABELS unit)
else ()
    message(STATUS "AzothRHI: rhi_module_check_refusals is skipped because ${_check_skipped}.")
endif ()

add_library(rhi_test_object_backend OBJECT "${AZOTH_RHI_TESTS_ROOT}/support/backends/object_library_backend.cpp")
target_link_libraries(rhi_test_object_backend PUBLIC azoth::rhi)
target_compile_features(rhi_test_object_backend PUBLIC cxx_std_23)

add_library(rhi_test_static_backend STATIC "${AZOTH_RHI_TESTS_ROOT}/support/backends/static_library_backend.cpp")
target_link_libraries(rhi_test_static_backend PUBLIC azoth::rhi)
target_compile_features(rhi_test_static_backend PUBLIC cxx_std_23)

if (AZOTH_RHI_BUILD_UNIT_TESTS)
    add_subdirectory("${AZOTH_RHI_TESTS_ROOT}/unit" "${CMAKE_CURRENT_BINARY_DIR}/unit")
endif ()

if (AZOTH_RHI_BUILD_RIGOROUS_TESTS)
    add_subdirectory("${AZOTH_RHI_TESTS_ROOT}/rigorous" "${CMAKE_CURRENT_BINARY_DIR}/rigorous")
endif ()

if (AZOTH_RHI_BUILD_RIGOROUS_TESTS)
    add_subdirectory("${AZOTH_RHI_TESTS_ROOT}/shader_abi" "${CMAKE_CURRENT_BINARY_DIR}/shader_abi")
endif ()

if (AZOTH_RHI_BUILD_RIGOROUS_TESTS)
    add_subdirectory("${AZOTH_RHI_TESTS_ROOT}/adoption" "${CMAKE_CURRENT_BINARY_DIR}/adoption")
endif ()
