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

# Public headers must not test private backend macros. Query rhi::available_backends at runtime.

cmake_minimum_required(VERSION 4.3)

if(NOT DEFINED AZOTH_RHI_INCLUDE_DIR)
    message(FATAL_ERROR "azoth_rhi_public_headers: pass -DAZOTH_RHI_INCLUDE_DIR=<include/azoth/rhi>.")
endif()

get_filename_component(AZOTH_RHI_INCLUDE_DIR "${AZOTH_RHI_INCLUDE_DIR}" ABSOLUTE)

file(GLOB_RECURSE _headers "${AZOTH_RHI_INCLUDE_DIR}/*.hpp")
file(GLOB_RECURSE _extensions "${AZOTH_RHI_INCLUDE_DIR}/imgui/*.hpp")
if(_extensions)
    list(REMOVE_ITEM _headers ${_extensions})
endif()

# A root that matches nothing is a moved or misspelled path.
if(NOT _headers)
    message(FATAL_ERROR "AzothRHI public header contract: ${AZOTH_RHI_INCLUDE_DIR} matched no headers, so it is not being checked.")
endif()

# Match conditional compilation only. Documentation may name the AZOTH_RHI_BACKEND environment variable.
set(_forbidden "^[ \t]*#[ \t]*(if|ifdef|ifndef|elif)[^\n]*AZOTH_RHI_BACKEND")

set(_violations)
foreach(_header IN LISTS _headers)
    file(STRINGS "${_header}" _lines REGEX "${_forbidden}")
    foreach(_line IN LISTS _lines)
        string(STRIP "${_line}" _trimmed)
        list(APPEND _violations "  ${_header}\n      ${_trimmed}")
    endforeach()
endforeach()

list(LENGTH _headers _scanned)
if(_violations)
    list(JOIN _violations "\n" _report)
    message(FATAL_ERROR
            "AzothRHI: backend build macros in public headers. Use rhi::available_backends or rhi::find_available_backend:\n${_report}")
endif()

message(STATUS "AzothRHI: ${_scanned} public headers, backend macros clear")
