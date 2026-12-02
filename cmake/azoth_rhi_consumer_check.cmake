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

# Builds a consumer against a fresh install to catch missing headers and broken exports.

cmake_minimum_required(VERSION 4.3)

foreach(_required AZOTH_RHI_TESTS_DIR AZOTH_RHI_BUILD_ROOT)
    if(NOT DEFINED ${_required})
        message(FATAL_ERROR "azoth_rhi_consumer_check: pass -D${_required}=<path>.")
    endif()
endforeach()

if(NOT DEFINED AZOTH_RHI_CMAKE)
    set(AZOTH_RHI_CMAKE "${CMAKE_COMMAND}")
endif()
# Keep an empty build type. Release would ask for imports that were never built.
set(_configArgs)
set(_consumerConfigArgs)
if(DEFINED AZOTH_RHI_CONFIG AND NOT AZOTH_RHI_CONFIG STREQUAL "")
    set(_configArgs --config "${AZOTH_RHI_CONFIG}")
    set(_consumerConfigArgs "-DCMAKE_BUILD_TYPE=${AZOTH_RHI_CONFIG}")
endif()
# The consumer is its own top level project. It links an executable so it needs the Apple main flag too.
if(DEFINED AZOTH_APPLE_LINK_CMAKE AND NOT AZOTH_APPLE_LINK_CMAKE STREQUAL "")
    list(APPEND _consumerConfigArgs "-DCMAKE_PROJECT_INCLUDE=${AZOTH_APPLE_LINK_CMAKE}")
endif()

load_cache("${AZOTH_RHI_BUILD_ROOT}" READ_WITH_PREFIX _parent_
        CMAKE_GENERATOR CMAKE_GENERATOR_PLATFORM CMAKE_GENERATOR_TOOLSET)
set(_generatorArgs -G "${_parent_CMAKE_GENERATOR}")
if(NOT "${_parent_CMAKE_GENERATOR_PLATFORM}" STREQUAL "")
    list(APPEND _generatorArgs -A "${_parent_CMAKE_GENERATOR_PLATFORM}")
endif()

if(NOT "${_parent_CMAKE_GENERATOR_TOOLSET}" STREQUAL "")
    list(APPEND _generatorArgs -T "${_parent_CMAKE_GENERATOR_TOOLSET}")
endif()

set(_work "${AZOTH_RHI_BUILD_ROOT}/consumer-check")
set(_prefix "${_work}/prefix")
set(_build "${_work}/build")

# A fresh prefix so removed headers cannot pass the check.
file(REMOVE_RECURSE "${_work}")
file(MAKE_DIRECTORY "${_prefix}")

# Prints the nested output on failure.
function(_azoth_run_step description)
    execute_process(COMMAND ${ARGN}
            RESULT_VARIABLE _status
            OUTPUT_VARIABLE _out
            ERROR_VARIABLE _err)

    if(NOT _status EQUAL 0)
        message(FATAL_ERROR
                "AzothRHI consumer check: ${description} failed (${_status}).\nstdout:\n${_out}\nstderr:\n${_err}")
    endif()
endfunction()

_azoth_run_step("installing the build"
        "${AZOTH_RHI_CMAKE}" --install "${AZOTH_RHI_BUILD_ROOT}" --prefix "${_prefix}" ${_configArgs})

_azoth_run_step("configuring a consumer against the installed prefix"
        "${AZOTH_RHI_CMAKE}" -S "${AZOTH_RHI_TESTS_DIR}/consumer" -B "${_build}"
        ${_generatorArgs} ${_consumerConfigArgs}
        -DCMAKE_PREFIX_PATH=${_prefix})

# A host that defines Tracy::TracyClient itself gets no second find_package(Tracy). Only the baked Tracy version is accepted.
if(DEFINED AZOTH_RHI_TRACY_CONSUMER AND NOT AZOTH_RHI_TRACY_CONSUMER STREQUAL "")
    _azoth_run_step("configuring a consumer that finds Tracy before AzothRHI"
            "${AZOTH_RHI_CMAKE}" -S "${AZOTH_RHI_TRACY_CONSUMER}" -B "${_work}/tracy-package"
            ${_generatorArgs} ${_consumerConfigArgs}
            -DAZOTH_FIXTURE_TRACY=package -DCMAKE_PREFIX_PATH=${_prefix})

    execute_process(COMMAND "${AZOTH_RHI_CMAKE}" -S "${AZOTH_RHI_TRACY_CONSUMER}" -B "${_work}/tracy-mismatch"
            ${_generatorArgs} ${_consumerConfigArgs}
            -DAZOTH_FIXTURE_TRACY=0.0.1 -DCMAKE_PREFIX_PATH=${_prefix}
            RESULT_VARIABLE _status
            OUTPUT_VARIABLE _out
            ERROR_VARIABLE _err)

    # CMake wraps long messages. Fold line breaks and indents to single spaces before comparing.
    string(REPLACE "\n" " " _flat "${_err}")
    string(LENGTH "${_flat}" _before)
    set(_after -1)
    while(NOT _before EQUAL _after)
        set(_before ${_after})
        string(REPLACE "  " " " _flat "${_flat}")
        string(LENGTH "${_flat}" _after)
    endwhile()

    string(FIND "${_flat}" "this project defines Tracy::TracyClient from Tracy 0.0.1" _refused)
    if(_status EQUAL 0 OR _refused EQUAL -1)
        message(FATAL_ERROR
                "AzothRHI consumer check: Tracy 0.0.1 was not refused (${_status}).\nstdout:\n${_out}\nstderr:\n${_err}")
    endif()
endif()

_azoth_run_step("building the consumer"
        "${AZOTH_RHI_CMAKE}" --build "${_build}" ${_configArgs})

# Multi-config generators place executables one directory deeper.
file(GLOB_RECURSE _programs "${_build}/consumer_backend" "${_build}/consumer_backend.exe")
list(LENGTH _programs _found)
if(NOT _found EQUAL 1)
    message(FATAL_ERROR "AzothRHI consumer check: expected one consumer_backend under ${_build}, found ${_found}.")
endif()

list(GET _programs 0 _program)
_azoth_run_step("running the out of tree backend" "${_program}")

# Checks that an external module builds and links no engine code with the installed check. The in-tree suite covers loading.
file(GLOB_RECURSE _installed_check "${_prefix}/azoth_rhi_module_check.cmake")
list(LENGTH _installed_check _installed_count)
if(NOT _installed_count EQUAL 1)
    message(FATAL_ERROR "AzothRHI consumer check: expected one installed azoth_rhi_module_check.cmake under ${_prefix}, "
            "found ${_installed_count}.")
endif()

file(GLOB_RECURSE _modules "${_build}/consumer_module.*")
list(LENGTH _modules _moduleCount)
if(_moduleCount EQUAL 0)
    message(FATAL_ERROR "AzothRHI consumer check: the module SDK produced no loadable module outside the tree.")
endif()

if(CMAKE_HOST_APPLE)
    find_program(_nm nm)
    find_program(_otool otool)
    if(_nm AND _otool)
        file(GLOB_RECURSE _module_images "${_build}/consumer_module.so" "${_build}/consumer_module.dylib")
        list(LENGTH _module_images _imageCount)
        if(NOT _imageCount EQUAL 1)
            message(FATAL_ERROR "AzothRHI consumer check: expected one consumer_module image under ${_build}, found ${_imageCount}.")
        endif()

        list(GET _module_images 0 _module)
        _azoth_run_step("checking that the installed module SDK links no engine code into the module"
                "${AZOTH_RHI_CMAKE}" "-DAZOTH_RHI_MODULE_FILE=${_module}" "-DAZOTH_RHI_MODULE_MAP=${_build}/consumer_module.map"
                "-DAZOTH_RHI_MODULE_TARGET=consumer_module" "-DAZOTH_RHI_ENGINE_TARGETS_RESOLVED=ON" "-DAZOTH_NM_EXECUTABLE=${_nm}"
                "-DAZOTH_OTOOL_EXECUTABLE=${_otool}" -P "${_installed_check}")
    else()
        message(FATAL_ERROR
                "AzothRHI consumer check[no-tools]: nm or otool missing. Install Xcode tools.")
    endif()
elseif(CMAKE_HOST_UNIX)
    find_program(_nm nm)
    find_program(_readelf readelf)
    if(NOT _nm OR NOT _readelf)
        message(FATAL_ERROR
                "AzothRHI consumer check[no-tools]: nm or readelf missing. Install binutils.")
    endif()

    file(GLOB_RECURSE _module_images "${_build}/consumer_module.so")
    list(LENGTH _module_images _imageCount)
    if(NOT _imageCount EQUAL 1)
        message(FATAL_ERROR "AzothRHI consumer check: expected one consumer_module image under ${_build}, found ${_imageCount}.")
    endif()

    # A plain MODULE that links the installed SDK takes its seal. So this also proves the installed version script.
    list(GET _module_images 0 _module)
    _azoth_run_step("checking that the installed module SDK seals a module and links no engine code into it"
            "${AZOTH_RHI_CMAKE}" "-DAZOTH_RHI_MODULE_FORMAT=ELF" "-DAZOTH_RHI_MODULE_FILE=${_module}"
            "-DAZOTH_RHI_MODULE_MAP=${_build}/consumer_module.map" "-DAZOTH_RHI_MODULE_TARGET=consumer_module" "-DAZOTH_RHI_ENGINE_TARGETS_RESOLVED=ON"
            "-DAZOTH_NM_EXECUTABLE=${_nm}" "-DAZOTH_READELF_EXECUTABLE=${_readelf}" -P "${_installed_check}")
else()
    # A DLL exports only what it marks dllexport and an engine import fails the link without an import library.
    message(STATUS "AzothRHI consumer check: module link check unavailable on Windows")
endif()

message(STATUS "AzothRHI: installed consumer check passed")
