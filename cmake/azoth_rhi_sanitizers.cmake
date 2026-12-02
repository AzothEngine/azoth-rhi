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

# Apply sanitizer flags to library and tests so concurrency checks cover both.

set(AZOTH_RHI_SANITIZER "OFF" CACHE STRING "Sanitizer to build with: OFF, THREAD, ADDRESS, or UNDEFINED")
set_property(CACHE AZOTH_RHI_SANITIZER PROPERTY STRINGS OFF THREAD ADDRESS UNDEFINED)

# Optional use-after-return instrumentation requires ADDRESS.
option(AZOTH_RHI_SANITIZER_USE_AFTER_RETURN "Detect use of stack memory after the frame holding it returned, with AZOTH_RHI_SANITIZER=ADDRESS" OFF)

function(azoth_rhi_apply_sanitizer)
    string(TOUPPER "${AZOTH_RHI_SANITIZER}" _mode)

# Reject an incompatible request. Never skip instrumentation silently.
    if(AZOTH_RHI_SANITIZER_USE_AFTER_RETURN AND NOT _mode STREQUAL "ADDRESS")
        message(FATAL_ERROR
                "AzothRHI: AZOTH_RHI_SANITIZER_USE_AFTER_RETURN requires AZOTH_RHI_SANITIZER=ADDRESS")
    endif()

    if(_mode STREQUAL "OFF" OR _mode STREQUAL "")
        return()
    endif()

    if(NOT _mode MATCHES "^(THREAD|ADDRESS|UNDEFINED)$")
        message(FATAL_ERROR
                "AzothRHI: invalid AZOTH_RHI_SANITIZER=${AZOTH_RHI_SANITIZER}. Use OFF, THREAD, ADDRESS, or UNDEFINED.")
    endif()

    if(MSVC AND NOT _mode STREQUAL "ADDRESS")
        message(FATAL_ERROR "AzothRHI: MSVC supports only AZOTH_RHI_SANITIZER=ADDRESS")
    endif()

    if(MSVC AND AZOTH_RHI_SANITIZER_USE_AFTER_RETURN)
        message(FATAL_ERROR "AzothRHI: MSVC does not support AZOTH_RHI_SANITIZER_USE_AFTER_RETURN")
    endif()

    if(MSVC)
        # MSVC ASan conflicts with the Debug runtime checks CMake enables by default.
        set(CMAKE_MSVC_RUNTIME_CHECKS "" PARENT_SCOPE)

        add_compile_options(/fsanitize=address /Zi)
        add_link_options(/DEBUG /INCREMENTAL:NO)
    else()
        if(_mode STREQUAL "THREAD")
            set(_flags "-fsanitize=thread")
        elseif(_mode STREQUAL "ADDRESS")
            set(_flags "-fsanitize=address" "-fno-omit-frame-pointer")

            # always enables instrumentation without depending on ASAN_OPTIONS.
            if(AZOTH_RHI_SANITIZER_USE_AFTER_RETURN)
                list(APPEND _flags "-fsanitize-address-use-after-return=always")
            endif()
        else()
            set(_flags "-fsanitize=undefined" "-fno-omit-frame-pointer")
        endif()

        add_compile_options(${_flags} -g)
        add_link_options(${_flags})
    endif()

    message(STATUS "AzothRHI: ${_mode} sanitizer")

endfunction()
