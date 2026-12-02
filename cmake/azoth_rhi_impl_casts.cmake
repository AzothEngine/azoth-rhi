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

# A raw impl cast misreads a validation wrapper. Use native_impl_of (or unwrapped_impl_of when there is no wrapper).

cmake_minimum_required(VERSION 4.3)

foreach(_required AZOTH_RHI_INCLUDE_DIR AZOTH_RHI_SOURCE_DIR AZOTH_RHI_TESTS_DIR AZOTH_RHI_BENCHMARKS_DIR)
    if(NOT DEFINED ${_required})
        message(FATAL_ERROR "azoth_rhi_impl_casts: pass -D${_required}=<path>.")
    endif()

    get_filename_component(${_required} "${${_required}}" ABSOLUTE)
endforeach()

set(_library_roots "${AZOTH_RHI_INCLUDE_DIR}" "${AZOTH_RHI_SOURCE_DIR}")

set(_files)
foreach(_root IN LISTS _library_roots ITEMS "${AZOTH_RHI_TESTS_DIR}" "${AZOTH_RHI_BENCHMARKS_DIR}")
    set(_globs)
    set(_extension_globs)
    foreach(_ext hpp h cpp cc cxx mm inl ipp)
        list(APPEND _globs "${_root}/*.${_ext}")
        list(APPEND _extension_globs "${_root}/imgui/*.${_ext}")
    endforeach()

    file(GLOB_RECURSE _found ${_globs})

    if(_root IN_LIST _library_roots)
        file(GLOB_RECURSE _extensions ${_extension_globs})
        if(_extensions)
            list(REMOVE_ITEM _found ${_extensions})
        endif()
    endif()

    # A root that matches nothing is a moved or misspelled path.
    if(NOT _found)
        message(FATAL_ERROR "AzothRHI impl cast contract: the scan root ${_root} matched no files, so it is not being checked.")
    endif()

    list(APPEND _files ${_found})
endforeach()

set(_violations)
foreach(_file IN LISTS _files)
    # Only validation may cast its wrappers. Anchor the exemption to the configured source root.
    string(FIND "${_file}" "${AZOTH_RHI_SOURCE_DIR}/validation/" _at)
    if(_at EQUAL 0)
        continue()
    endif()

    file(STRINGS "${_file}" _lines REGEX "static_cast[ \t]*<")
    foreach(_line IN LISTS _lines)
        # modify_native passes commandListImpl without an impl_of call so match both.
        if(NOT _line MATCHES "facade_builder::impl_of|commandListImpl")
            continue()
        endif()

        # Casts through a named resolver are allowed.
        if(_line MATCHES "native_impl_of|unwrapped_impl_of")
            continue()
        endif()

        string(STRIP "${_line}" _trimmed)
        list(APPEND _violations "  ${_file}\n      ${_trimmed}")
    endforeach()
endforeach()

list(LENGTH _files _scanned)
if(_violations)
    list(JOIN _violations "\n" _report)
    message(FATAL_ERROR
            "AzothRHI: direct impl cast. Use detail_rhi::native_impl_of or detail_rhi::unwrapped_impl_of:\n${_report}")
endif()

message(STATUS "AzothRHI: ${_scanned} files, impl casts clear")
