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

# The host stages the PIX runtime. Its Tracy client is used when its interface sets TRACY_ENABLE.

# Resolve aliases before reading Tracy switches from the client's interface definitions.
function(_azoth_rhi_target_defines target definition out)
    set(${out} FALSE PARENT_SCOPE)

    if(NOT TARGET ${target})
        return()
    endif()

    get_target_property(_aliased ${target} ALIASED_TARGET)
    if(_aliased)
        set(target ${_aliased})
    endif()

    get_target_property(_definitions ${target} INTERFACE_COMPILE_DEFINITIONS)
    if(_definitions MATCHES "(^|;)${definition}(=[^;]*)?(;|$)")
        set(${out} TRUE PARENT_SCOPE)
    endif()
endfunction()

macro(azoth_rhi_declare_profiling)
    option(AZOTH_RHI_PIX "Compile the PIX event sink, linking the WinPixEventRuntime you supply" OFF)

    # Tracy has a canonical target name. Hosts may override our winpix default.
    set(AZOTH_RHI_TRACY_TARGET "Tracy::TracyClient" CACHE STRING "Target providing the Tracy client, if this build has one")
    set(AZOTH_RHI_PIX_TARGET "winpix" CACHE STRING "Target providing WinPixEventRuntime and pix3.h when PIX is on")

    # The host must add its Tracy client before the RHI detects it.
    _azoth_rhi_target_defines(${AZOTH_RHI_TRACY_TARGET} TRACY_ENABLE AZOTH_RHI_TRACY_ENABLED)

    if(AZOTH_RHI_PIX AND NOT AZOTH_RHI_BACKEND_D3D12)
        message(FATAL_ERROR "AzothRHI: PIX requires a built D3D12 backend")
    endif()
endmacro()

# Check PIX after fetches so a missing target is diagnosed before linking.
function(azoth_rhi_validate_profiling_targets)
    if(AZOTH_RHI_PIX AND NOT TARGET ${AZOTH_RHI_PIX_TARGET})
        message(FATAL_ERROR
                "AzothRHI: missing PIX target ${AZOTH_RHI_PIX_TARGET}. Set AZOTH_RHI_PIX_TARGET to a target with pix3.h and WinPixEventRuntime.")
    endif()
endfunction()

# The installed config finds Tracy again. Only a client that find_package(Tracy) can supply may be installed.
function(azoth_rhi_tracy_install_version out)
    get_target_property(_client ${AZOTH_RHI_TRACY_TARGET} ALIASED_TARGET)
    if(NOT _client)
        set(_client ${AZOTH_RHI_TRACY_TARGET})
    endif()

    get_target_property(_imported ${_client} IMPORTED)
    if(_imported AND _client STREQUAL "Tracy::TracyClient")
        set(_version "${Tracy_VERSION}")
    elseif(NOT _imported AND _client STREQUAL "TracyClient")
        get_target_property(_version TracyClient VERSION)
    else()
        message(FATAL_ERROR
                "AzothRHI: installed package cannot import ${AZOTH_RHI_TRACY_TARGET}. Use Tracy::TracyClient or set AZOTH_RHI_INSTALL=OFF.")
    endif()

    if(NOT _version)
        set(_version "")
    endif()
    set(${out} "${_version}" PARENT_SCOPE)
endfunction()

function(azoth_rhi_report_profiling)
    message(STATUS "AzothRHI profiling:")
    if(AZOTH_RHI_ENABLE_PROFILING)
        message(STATUS "  profiling: on")
    else()
        message(STATUS "  profiling: off")
    endif()

    # Without client fiber support a zone across a cooperative wait follows the worker.
    if(AZOTH_RHI_TRACY_ENABLED)
        _azoth_rhi_target_defines(${AZOTH_RHI_TRACY_TARGET} TRACY_FIBERS _fibers)
        if(_fibers)
            message(STATUS "  TRACY: linking ${AZOTH_RHI_TRACY_TARGET}, fibers on")
        else()
            message(STATUS "  TRACY: linking ${AZOTH_RHI_TRACY_TARGET}, fibers off")
        endif()
    elseif(TARGET ${AZOTH_RHI_TRACY_TARGET})
        message(STATUS "  TRACY: off, ${AZOTH_RHI_TRACY_TARGET} was built without TRACY_ENABLE")
    else()
        message(STATUS "  TRACY: off")
    endif()

    if(AZOTH_RHI_PIX)
        message(STATUS "  PIX: linking ${AZOTH_RHI_PIX_TARGET}")
    else()
        message(STATUS "  PIX: off")
    endif()
endfunction()
