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

cmake_minimum_required(VERSION 4.3)

include(cmake/Sources.cmake)

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../../cmake/__harness/InTree.cmake")
    include("${CMAKE_CURRENT_SOURCE_DIR}/../../cmake/__harness/InTree.cmake")
    azoth_package_sources(rhi)
else()
    include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/AzothPublicSources.cmake")
    azoth_public_sources(rhi)
endif()

project(AzothRHI
        VERSION ${AZOTH_RHI_BUILD_VERSION}
        DESCRIPTION "A C++23 render hardware interface with Vulkan, Direct3D 12 and Metal backends"
        HOMEPAGE_URL "https://github.com/AzothEngine/azoth-rhi"
        LANGUAGES CXX
)
if(APPLE)
    enable_language(OBJCXX)
endif()

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(AZOTH_RHI_IS_TOP_LEVEL ${PROJECT_IS_TOP_LEVEL})

# The system prefix demotion at the end reads every imported target from the top directory.
if(AZOTH_RHI_IS_TOP_LEVEL)
    set(CMAKE_FIND_PACKAGE_TARGETS_GLOBAL TRUE)
endif()

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")

option(AZOTH_RHI_INSTALL "Generate the install and export rules" ${AZOTH_RHI_IS_TOP_LEVEL})
set(AZOTH_LIBRARIES_INSTALL ${AZOTH_RHI_INSTALL})

include(AzothLibrary)
include(azoth_rhi_library)
azoth_library_layout("${CMAKE_CURRENT_SOURCE_DIR}")
azoth_rhi_layout("${CMAKE_CURRENT_SOURCE_DIR}")

azoth_library_dependency(base AzothBase azoth::base)
azoth_library_dependency(core AzothCore azoth::core)

include(azoth_rhi_compiler_cache)
azoth_rhi_apply_compiler_cache()

include(azoth_rhi_sanitizers)
azoth_rhi_apply_sanitizer()

include(azoth_rhi_diagnostics)
azoth_rhi_apply_diagnostics()

include(azoth_rhi_test_sinks)
azoth_rhi_fetch_test_sinks()

azoth_rhi_declare_options()

option(AZOTH_RHI_BUILD_TESTS "Build the test suite" ${AZOTH_RHI_IS_TOP_LEVEL})
option(AZOTH_RHI_BUILD_UNIT_TESTS "Build the per-module unit suites (ctest label unit)" ON)
option(AZOTH_RHI_BUILD_RIGOROUS_TESTS "Build the conformance and cross-backend suites (ctest labels conformance and rigorous)" ON)
option(AZOTH_RHI_BUILD_STRESS_TESTS "Build the long-running stress suites (ctest label stress)" OFF)
option(AZOTH_RHI_BUILD_BENCHMARKS "Build the benchmarks" ${AZOTH_RHI_IS_TOP_LEVEL})

if(AZOTH_RHI_IS_TOP_LEVEL)
    set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
endif()

include(GNUInstallDirs)

include(azoth_rhi_dependencies)
azoth_rhi_fetch_dependencies()
azoth_rhi_validate_profiling_targets()

azoth_rhi_generate_version_header("${PROJECT_BINARY_DIR}/generated")

add_library(AzothRHI)
add_library(azoth::rhi ALIAS AzothRHI)

list(TRANSFORM AZOTH_RHI_HEADER_NAMES PREPEND "azoth/rhi/" OUTPUT_VARIABLE _azoth_rhi_headers)
azoth_library_headers(AzothRHI "${AZOTH_LIBRARY_SOURCE_ROOT}" ${_azoth_rhi_headers})

azoth_rhi_selected_sources(_azoth_rhi_sources)
list(TRANSFORM _azoth_rhi_sources PREPEND "${AZOTH_RHI_SOURCE_DIR}/")
target_sources(AzothRHI PRIVATE ${_azoth_rhi_sources} "${PROJECT_BINARY_DIR}/generated/azoth/rhi/core/version_numbers.hpp")

target_link_libraries(AzothRHI PUBLIC azoth::base azoth::core)

# core/version_numbers.hpp is generated here and installed beside the other public headers.
target_include_directories(AzothRHI PUBLIC $<BUILD_INTERFACE:${PROJECT_BINARY_DIR}/generated>)

azoth_rhi_configure_library(AzothRHI)

# AZOTH_RHI_BUILDING makes AZO_RHI_API export here and import in consumers.
target_compile_definitions(AzothRHI PRIVATE AZOTH_RHI_BUILDING)

# Read the real target type and not BUILD_SHARED_LIBS.
get_target_property(_azoth_rhi_library_type AzothRHI TYPE)
if(_azoth_rhi_library_type STREQUAL "SHARED_LIBRARY")
    target_compile_definitions(AzothRHI PUBLIC AZOTH_RHI_SHARED)
endif()

# Hidden visibility catches a missing AZO_RHI_API off Windows too.
set_target_properties(AzothRHI PROPERTIES
        VERSION ${PROJECT_VERSION}
        SOVERSION ${PROJECT_VERSION_MAJOR}
        EXPORT_NAME rhi
        POSITION_INDEPENDENT_CODE ON
        CXX_VISIBILITY_PRESET hidden
        OBJCXX_VISIBILITY_PRESET hidden
        VISIBILITY_INLINES_HIDDEN ON
)

azoth_rhi_add_sdk_targets(AzothRHI)

include(azoth_rhi_utils)
azoth_rhi_add_utils_shaders(AzothRHI _azoth_rhi_have_utils)
if(_azoth_rhi_have_utils)
    list(TRANSFORM AZOTH_RHI_UTILS_SOURCES PREPEND "${AZOTH_RHI_SOURCE_DIR}/" OUTPUT_VARIABLE _azoth_rhi_utils_sources)
    list(TRANSFORM AZOTH_RHI_UTILS_HEADER_NAMES PREPEND "azoth/rhi/" OUTPUT_VARIABLE _azoth_rhi_utils_headers)
    target_sources(AzothRHI PRIVATE ${_azoth_rhi_utils_sources})
    azoth_library_headers(AzothRHI "${AZOTH_LIBRARY_SOURCE_ROOT}" ${_azoth_rhi_utils_headers})
endif()
set_target_properties(AzothRHI PROPERTIES
        AZOTH_RHI_HAS_RESAMPLER ${_azoth_rhi_have_utils}
        EXPORT_PROPERTIES AZOTH_RHI_HAS_RESAMPLER
)

if(AZOTH_RHI_BUILD_IMGUI)
    include(azoth_rhi_imgui)
    azoth_rhi_provide_imgui()
    list(TRANSFORM AZOTH_RHI_IMGUI_SOURCES PREPEND "${AZOTH_RHI_SOURCE_DIR}/" OUTPUT_VARIABLE _azoth_rhi_imgui_sources)
    list(TRANSFORM AZOTH_RHI_IMGUI_HEADER_NAMES PREPEND "azoth/rhi/" OUTPUT_VARIABLE _azoth_rhi_imgui_headers)
    add_library(AzothRHI-imgui STATIC ${_azoth_rhi_imgui_sources})
    target_link_libraries(AzothRHI-imgui PUBLIC azoth::base azoth::rhi azoth::core)
    azoth_rhi_add_imgui_shaders(AzothRHI-imgui _azoth_rhi_have_imgui)
    if(_azoth_rhi_have_imgui)
        azoth_library_headers(AzothRHI-imgui "${AZOTH_LIBRARY_SOURCE_ROOT}" ${_azoth_rhi_imgui_headers})
        set_target_properties(AzothRHI-imgui PROPERTIES EXPORT_NAME rhi-imgui POSITION_INDEPENDENT_CODE ON)
        add_library(azoth::rhi-imgui ALIAS AzothRHI-imgui)
    else()
        azoth_rhi_unexported_headers(AzothRHI-imgui "${AZOTH_LIBRARY_SOURCE_ROOT}" ${_azoth_rhi_imgui_headers})
        set_target_properties(AzothRHI-imgui PROPERTIES EXCLUDE_FROM_ALL ON)
    endif()
endif()

if(AZOTH_RHI_BUILD_TESTS)
    enable_testing()
endif()

include(azoth_rhi_source_gates)

azoth_rhi_add_source_gate(boundary gate_api_boundary
        "Checking the AzothRHI API boundary")
azoth_rhi_add_source_gate(impl_casts gate_impl_cast_contract
        "Checking that no facade impl pointer is cast without resolving what is in front of it")
azoth_rhi_add_source_gate(backend_locks gate_backend_lock_contract
        "Checking that no bundled backend synchronizes itself")
azoth_rhi_add_source_gate(public_headers gate_public_header_contract
        "Checking that no AzothRHI public header branches on which backends this build has")
azoth_rhi_add_source_gate(key_functions gate_key_function_contract
        "Checking that the key function probe names every polymorphic class in the AzothRHI public headers")

if(AZOTH_RHI_BUILD_TESTS)
    string(TOUPPER "${AZOTH_RHI_SANITIZER}" _azoth_rhi_sanitizer_mode)
    if(_azoth_rhi_sanitizer_mode STREQUAL "")
        set(_azoth_rhi_sanitizer_mode "OFF")
    endif()

    if(AZOTH_RHI_INSTALL AND _azoth_rhi_sanitizer_mode STREQUAL "OFF")
        set(_azoth_rhi_tracy_consumer "")
        if(AZOTH_RHI_TRACY_ENABLED)
            set(_azoth_rhi_tracy_consumer "${CMAKE_CURRENT_SOURCE_DIR}/tests/tracy_consumer_fixture")
        endif()

        add_test(NAME gate_OutOfTreeBackend
                COMMAND ${CMAKE_COMMAND}
                -DAZOTH_RHI_TESTS_DIR=${AZOTH_RHI_TESTS_DIR}
                -DAZOTH_RHI_BUILD_ROOT=${CMAKE_CURRENT_BINARY_DIR}
                -DAZOTH_RHI_CMAKE=${CMAKE_COMMAND}
                -DAZOTH_RHI_CONFIG=$<CONFIG>
                -DAZOTH_APPLE_LINK_CMAKE=${AZOTH_APPLE_LINK_CMAKE}
                -DAZOTH_RHI_TRACY_CONSUMER=${_azoth_rhi_tracy_consumer}
                -P ${AZOTH_RHI_CMAKE_DIR}/azoth_rhi_consumer_check.cmake
        )
        set_tests_properties(gate_OutOfTreeBackend PROPERTIES LABELS conformance TIMEOUT 900 RUN_SERIAL ON)
    endif()

    add_subdirectory(tests "${PROJECT_BINARY_DIR}/tests")

    include(azoth_rhi_test_targets)
endif()

if(AZOTH_RHI_BUILD_BENCHMARKS)
    add_subdirectory("${AZOTH_RHI_BENCHMARKS_DIR}" "${PROJECT_BINARY_DIR}/benchmarks")
endif()

# Runs after every subdirectory that fetches something.
azoth_rhi_quiet_fetched_targets("${CMAKE_CURRENT_SOURCE_DIR}")
if(AZOTH_RHI_IS_TOP_LEVEL)
    azoth_rhi_demote_system_prefix_includes("${CMAKE_CURRENT_SOURCE_DIR}")
endif()

if(AZOTH_RHI_INSTALL)
    include(CMakePackageConfigHelpers)

    azoth_rhi_install_dependencies()

    if(AZOTH_RHI_TRACY_ENABLED)
        azoth_rhi_tracy_install_version(AZOTH_RHI_TRACY_VERSION)
    endif()

    set(AZOTH_RHI_INSTALL_TARGETS AzothRHI AzothRHI-backend-sdk AzothRHI-module-sdk)
    if(TARGET AzothRHI-native-vulkan)
        list(APPEND AZOTH_RHI_INSTALL_TARGETS AzothRHI-native-vulkan)
    endif()

    if(TARGET AzothRHI-native-metal)
        list(APPEND AZOTH_RHI_INSTALL_TARGETS AzothRHI-native-metal)
    endif()

    set(AZOTH_RHI_IMGUI_DEPENDENCY "")
    if(TARGET azoth::rhi-imgui AND AZOTH_RHI_IMGUI_ORIGIN STREQUAL "host")
        message(STATUS "AzothRHI: not installing azoth::rhi-imgui. It links ${AZOTH_RHI_IMGUI_TARGET}, which this build "
                "defines and no installed package provides.")
    elseif(TARGET azoth::rhi-imgui)
        list(APPEND AZOTH_RHI_INSTALL_TARGETS AzothRHI-imgui)
        if(AZOTH_RHI_IMGUI_ORIGIN STREQUAL "package")
            set(AZOTH_RHI_IMGUI_DEPENDENCY "find_dependency(imgui ${imgui_VERSION} EXACT CONFIG)")
            if(NOT imgui_VERSION)
                set(AZOTH_RHI_IMGUI_DEPENDENCY "find_dependency(imgui CONFIG)")
            endif()
        endif()
    endif()

    if(TARGET azoth_rhi_imgui_vendored)
        list(APPEND AZOTH_RHI_INSTALL_TARGETS azoth_rhi_imgui_vendored)
        install(FILES "${AZOTH_RHI_IMGUI_SOURCE_DIR}/imgui.h" "${AZOTH_RHI_IMGUI_SOURCE_DIR}/imconfig.h"
                DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/imgui)
    endif()

    install(TARGETS ${AZOTH_RHI_INSTALL_TARGETS}
            EXPORT AzothRHITargets
            ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
            LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
            RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    )

    install(FILES "${PROJECT_BINARY_DIR}/generated/azoth/rhi/core/version_numbers.hpp"
            DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/azoth/rhi/core
    )

    install(EXPORT AzothRHITargets
            FILE AzothRHITargets.cmake
            NAMESPACE azoth::
            DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/AzothRHI
    )

    configure_package_config_file(
            cmake/AzothRHIConfig.cmake.in
            "${CMAKE_CURRENT_BINARY_DIR}/AzothRHIConfig.cmake"
            INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/AzothRHI
    )

    write_basic_package_version_file(
            "${CMAKE_CURRENT_BINARY_DIR}/AzothRHIConfigVersion.cmake"
            VERSION ${PROJECT_VERSION}
            COMPATIBILITY SameMinorVersion
    )

    install(FILES
            "${CMAKE_CURRENT_BINARY_DIR}/AzothRHIConfig.cmake"
            "${CMAKE_CURRENT_BINARY_DIR}/AzothRHIConfigVersion.cmake"
            cmake/azoth_rhi_module.cmake
            cmake/azoth_rhi_module_check.cmake
            DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/AzothRHI
    )

    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/LICENSE")
        set(_license "${CMAKE_CURRENT_SOURCE_DIR}/LICENSE")
    else()
        set(_license "${AZOTH_LIBRARY_LICENSES_DIR}/LicenseRef-Azoth-Public-1.0.txt")
    endif()
    install(FILES "${_license}"
            DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/licenses/AzothRHI
            RENAME LICENSE
    )

    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/NOTICE")
        install(FILES NOTICE
                DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/licenses/AzothRHI
        )
    endif()
endif()
