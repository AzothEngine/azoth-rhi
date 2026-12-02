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

# Only native/ may include native graphics headers. Scans the public headers (imgui/ and utils/ included).

cmake_minimum_required(VERSION 4.3)

if(NOT DEFINED AZOTH_RHI_INCLUDE_DIR)
    message(FATAL_ERROR "azoth_rhi_boundary: pass -DAZOTH_RHI_INCLUDE_DIR=<include/azoth/rhi>.")
endif()

get_filename_component(AZOTH_RHI_INCLUDE_DIR "${AZOTH_RHI_INCLUDE_DIR}" ABSOLUTE)

set(_scan_roots "${AZOTH_RHI_INCLUDE_DIR}")

set(_files)
foreach(_root IN LISTS _scan_roots)
    set(_globs)
    foreach(_ext hpp h hh cpp cc cxx mm inl ipp)
        list(APPEND _globs "${_root}/*.${_ext}")
    endforeach()

    file(GLOB_RECURSE _found ${_globs})

    # A root that matches nothing is a moved or misspelled path.
    if(NOT _found)
        message(FATAL_ERROR "AzothRHI API boundary: the scan root ${_root} matched no files, so it is not being checked.")
    endif()

    list(APPEND _files ${_found})
endforeach()

set(_forbidden "(^vulkan/|^vk_mem_alloc\\.h|^volk\\.h|^d3d12\\.h|^d3dx12|^dxgi|^D3D12MemAlloc\\.h|^Metal/|^MetalKit/|^QuartzCore/|^Foundation/|^MoltenVK/|^wrl/|^pix3\\.h|^tracy/TracyVulkan\\.hpp)")

# Catches SDK types from window headers. The prefixes skip our vulkan_api and vulkan_surface_payload.
set(_forbidden_symbols "(Vk[A-Z]|PFN_vk|VK_[A-Z]|vk::|MTL::|CA::|CAMetalLayer|NSWindow|HWND|ID3D12|IDXGI|D3D12_)")

set(_violations)
foreach(_file IN LISTS _files)
    if(_file MATCHES "/native/")
        continue()
    endif()

    file(STRINGS "${_file}" _includes REGEX "^[ \t]*#[ \t]*(include|import)[ \t]*[<\"]")
    foreach(_line IN LISTS _includes)
        if(_line MATCHES "[<\"]([^>\"]+)[>\"]")
            set(_hdr "${CMAKE_MATCH_1}")
            if(_hdr MATCHES "${_forbidden}")
                string(STRIP "${_line}" _trimmed)
                list(APPEND _violations "  ${_file}\n      ${_trimmed}")
            endif()
        endif()
    endforeach()

    file(STRINGS "${_file}" _named REGEX "${_forbidden_symbols}")
    foreach(_line IN LISTS _named)
        # Comments may name forbidden symbols.
        if(_line MATCHES "^[ \t]*(//|\\*|/\\*)")
            continue()
        endif()

        # Make an exception for Slang's usage of vk::*
        string(REGEX REPLACE "\\[\\[vk::[^]]*\\]\\]" "" _code "${_line}")
        string(REGEX REPLACE "//.*$" "" _code "${_code}")
        if(NOT _code MATCHES "${_forbidden_symbols}")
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
            "AzothRHI: graphics API outside native/:\n${_report}"
    )
endif()

message(STATUS "AzothRHI: ${_scanned} files, API boundary clear")
