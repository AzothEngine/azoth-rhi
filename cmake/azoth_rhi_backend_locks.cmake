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

# Bundled backends take no locks. The RHI locks resources per resource_type and instances and devices process-wide.

cmake_minimum_required(VERSION 4.3)

if(NOT DEFINED AZOTH_RHI_SOURCE_DIR)
    message(FATAL_ERROR "azoth_rhi_backend_locks: pass -DAZOTH_RHI_SOURCE_DIR=<src/rhi>.")
endif()

get_filename_component(AZOTH_RHI_SOURCE_DIR "${AZOTH_RHI_SOURCE_DIR}" ABSOLUTE)

set(_globs)
foreach(_ext hpp h cpp cc cxx mm inl ipp)
    list(APPEND _globs "${AZOTH_RHI_SOURCE_DIR}/__backends/*.${_ext}")
endforeach()

file(GLOB_RECURSE _files ${_globs})

# A root that matches nothing is a moved or misspelled path.
if(NOT _files)
    message(FATAL_ERROR "AzothRHI: no backend files in ${AZOTH_RHI_SOURCE_DIR}/__backends")
endif()

# Atomics are allowed. Vulkan and D3D12 debug callbacks update counters outside the RHI locks.
set(_patterns
        "std::mutex"
        "std::shared_mutex"
        "std::recursive_mutex"
        "std::timed_mutex"
        "std::scoped_lock"
        "std::lock_guard"
        "std::unique_lock"
        "std::shared_lock"
        "std::condition_variable"
        "std::call_once"
        "std::once_flag"
        "spin_lock"
        "pthread_mutex"
        "InitializeCriticalSection"
        "EnterCriticalSection"
)
list(JOIN _patterns "|" _joined)

set(_violations)
foreach(_file IN LISTS _files)
    file(STRINGS "${_file}" _lines REGEX "${_joined}")
    foreach(_line IN LISTS _lines)
        string(STRIP "${_line}" _trimmed)

        # Comments are not violations.
        if(_trimmed MATCHES "^(//|\\*|/\\*)")
            continue()
        endif()

        list(APPEND _violations "  ${_file}\n      ${_trimmed}")
    endforeach()
endforeach()

list(LENGTH _files _scanned)
if(_violations)
    list(JOIN _violations "\n" _report)
    message(FATAL_ERROR
            "AzothRHI: bundled backend locks found:\n${_report}")
endif()

message(STATUS "AzothRHI: ${_scanned} backend files, no locks")
