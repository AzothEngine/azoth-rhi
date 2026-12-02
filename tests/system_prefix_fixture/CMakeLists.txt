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
project(azoth_rhi_system_prefix_fixture NONE)

set(_prefix "${AZOTH_RHI_SYSTEM_PREFIXES}")
# The fetch folder and library roots sit under the shared prefix like a checkout in /usr/local.
set(FETCHCONTENT_BASE_DIR "${_prefix}/azoth/deps")
set(AZOTH_LIBRARY_SOURCE_ROOT "${_prefix}/azoth/library")
set(AZOTH_RHI_INCLUDE_ROOT "${_prefix}/azoth/rhi_include")
set(AZOTH_RHI_SOURCE_DIR "${_prefix}/azoth/rhi_source")
if(AZOTH_FIXTURE_FRONT_END STREQUAL "cl")
    set(MSVC 1)
elseif(AZOTH_FIXTURE_FRONT_END STREQUAL "clang-cl")
    set(CMAKE_CXX_COMPILER_FRONTEND_VARIANT MSVC)
endif()
include("${CMAKE_CURRENT_SOURCE_DIR}/../../cmake/azoth_rhi_dependencies.cmake")

set(_shared "${_prefix}/include")
set(_sub "${_shared}/sub")
set(_keg "${_prefix}/opt/keg_package/include")
set(_cellar "${_prefix}/Cellar/keg_package/1.0/include")
set(_fetched "${FETCHCONTENT_BASE_DIR}/package-src/include")
set(_library "${AZOTH_LIBRARY_SOURCE_ROOT}/lib/include")
set(_rhi_include "${AZOTH_RHI_INCLUDE_ROOT}")
set(_rhi_source "${AZOTH_RHI_SOURCE_DIR}/__backends")
file(MAKE_DIRECTORY "${_sub}" "${_keg}" "${_cellar}" "${_fetched}" "${_library}" "${_rhi_include}" "${_rhi_source}")
set(_own "${CMAKE_CURRENT_SOURCE_DIR}/own")
set(_generated "${CMAKE_CURRENT_BINARY_DIR}/generated")
# The project's own folders are under a shared prefix here too.
set(AZOTH_RHI_SYSTEM_PREFIXES "${_prefix}" "${CMAKE_CURRENT_BINARY_DIR}/absent_prefix" "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}")

add_library(top_package INTERFACE IMPORTED)
set_target_properties(top_package PROPERTIES INTERFACE_INCLUDE_DIRECTORIES "${_shared};${_sub};${_own};${_generated}")
add_library(keg_package INTERFACE IMPORTED)
set_target_properties(keg_package PROPERTIES INTERFACE_INCLUDE_DIRECTORIES "${_keg};${_shared}")
add_library(cellar_package INTERFACE IMPORTED)
set_target_properties(cellar_package PROPERTIES INTERFACE_INCLUDE_DIRECTORIES "${_cellar};${_shared}")
add_library(fetched_package INTERFACE IMPORTED)
set_target_properties(fetched_package PROPERTIES INTERFACE_INCLUDE_DIRECTORIES "${_fetched};${_sub}")
add_library(library_package INTERFACE)
set_target_properties(library_package PROPERTIES
        INCLUDE_DIRECTORIES "${_library};${_rhi_include};${_rhi_source};${_sub}"
        INTERFACE_INCLUDE_DIRECTORIES "${_library};${_rhi_include};${_rhi_source};${_sub}")
add_subdirectory(child)

function(check_property target includes_property options_property demoted)
    get_target_property(_includes ${target} ${includes_property})
    get_target_property(_options ${target} ${options_property})
    get_target_property(_all ${target} AZOTH_FIXTURE_INCLUDES)
    set(_want_includes "${_all}")
    set(_want_options "")
    if(NOT AZOTH_FIXTURE_FRONT_END)
        foreach(_folder IN LISTS demoted)
            list(REMOVE_ITEM _want_includes "${_folder}")
            list(APPEND _want_options "SHELL:-idirafter ${_folder}")
        endforeach()
    endif()
    if(NOT _want_options)
        set(_want_options "_options-NOTFOUND")
    endif()
    if(NOT "${_includes}" STREQUAL "${_want_includes}" OR NOT "${_options}" STREQUAL "${_want_options}")
        message(FATAL_ERROR "${target} ${includes_property} under front end '${AZOTH_FIXTURE_FRONT_END}': includes '${_includes}' options '${_options}'. "
                "Wanted includes '${_want_includes}' options '${_want_options}'.")
    endif()
endfunction()

foreach(_target IN ITEMS top_package keg_package cellar_package fetched_package library_package child_package child_built_package)
    get_target_property(_includes ${_target} INTERFACE_INCLUDE_DIRECTORIES)
    set_property(TARGET ${_target} PROPERTY AZOTH_FIXTURE_INCLUDES "${_includes}")
endforeach()

function(check_packages)
    azoth_rhi_demote_system_prefix_includes("${CMAKE_SOURCE_DIR}")
    check_property(top_package INTERFACE_INCLUDE_DIRECTORIES INTERFACE_COMPILE_OPTIONS "${_shared};${_sub}")
    check_property(keg_package INTERFACE_INCLUDE_DIRECTORIES INTERFACE_COMPILE_OPTIONS "${_shared}")
    check_property(cellar_package INTERFACE_INCLUDE_DIRECTORIES INTERFACE_COMPILE_OPTIONS "${_shared}")
    check_property(fetched_package INTERFACE_INCLUDE_DIRECTORIES INTERFACE_COMPILE_OPTIONS "${_sub}")
    check_property(library_package INCLUDE_DIRECTORIES COMPILE_OPTIONS "${_sub}")
    check_property(library_package INTERFACE_INCLUDE_DIRECTORIES INTERFACE_COMPILE_OPTIONS "${_sub}")
    check_property(child_package INTERFACE_INCLUDE_DIRECTORIES INTERFACE_COMPILE_OPTIONS "${_shared}")
    check_property(child_built_package INCLUDE_DIRECTORIES COMPILE_OPTIONS "${_sub}")
    check_property(child_built_package INTERFACE_INCLUDE_DIRECTORIES INTERFACE_COMPILE_OPTIONS "${_sub}")
endfunction()
cmake_language(DEFER DIRECTORY "${CMAKE_SOURCE_DIR}" CALL check_packages)
