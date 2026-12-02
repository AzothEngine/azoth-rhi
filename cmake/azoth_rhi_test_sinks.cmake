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

# Fetch profiler clients only for sink tests. Consumers provide their own clients.

include_guard(GLOBAL)

include(FetchContent)

option(AZOTH_RHI_TESTS_FETCH_TRACY "Fetch a Tracy client for this build to link, standing in for one a host supplies" OFF)
option(AZOTH_RHI_TESTS_FETCH_PIX "Fetch WinPixEventRuntime for this build to link, standing in for one a host supplies" OFF)

# Run before profiling detection. The caller's scope needs the FetchContent source paths.
macro(azoth_rhi_fetch_test_sinks)
    # The pins live beside the rhi sources. The engine reads the same files.
    azoth_library_pin(lib/src/rhi/host/tracy.cmake _azoth_rhi_pin)
    include("${_azoth_rhi_pin}")
    azoth_library_pin(lib/src/rhi/host/winpix.cmake _azoth_rhi_pin)
    include("${_azoth_rhi_pin}")
    set(AZOTH_RHI_TRACY_TAG "${AZOTH_TRACY_TAG}" CACHE STRING "Tracy commit AZOTH_RHI_TESTS_FETCH_TRACY brings in")
    mark_as_advanced(AZOTH_RHI_TRACY_TAG)

    set(AZOTH_RHI_FETCHED_TRACY_MANUAL_LIFETIME OFF)
    if(AZOTH_RHI_TESTS_FETCH_TRACY AND NOT TARGET Tracy::TracyClient AND NOT TARGET "${AZOTH_RHI_TRACY_TARGET}")
        # On-demand mode avoids retaining unconnected zones. Fibers keep the fiber sink path covered.
        set(TRACY_ENABLE ON CACHE BOOL "" FORCE)
        set(TRACY_ON_DEMAND ON CACHE BOOL "" FORCE)
        set(TRACY_FIBERS ON CACHE BOOL "" FORCE)

        # The pin is a commit on a branch. Only a full clone reaches it.
        FetchContent_Declare(tracy
                GIT_REPOSITORY ${AZOTH_TRACY_REPOSITORY}
                GIT_TAG ${AZOTH_RHI_TRACY_TAG}
                GIT_SHALLOW FALSE
        )
        FetchContent_MakeAvailable(tracy)
        get_target_property(_azoth_rhi_tracy_type TracyClient TYPE)
        if(APPLE AND _azoth_rhi_tracy_type STREQUAL "SHARED_LIBRARY")
            # macOS shared clients must start their workers after dyld has finished loading.
            target_compile_definitions(TracyClient PUBLIC TRACY_DELAYED_INIT TRACY_MANUAL_LIFETIME)
            set(AZOTH_RHI_FETCHED_TRACY_MANUAL_LIFETIME ON)
        endif()
    endif()

    if(AZOTH_RHI_TESTS_FETCH_PIX)
        if(NOT WIN32)
            message(FATAL_ERROR
                    "AzothRHI: AZOTH_RHI_TESTS_FETCH_PIX requires Windows")
        endif()

        # AZOTH_RHI_PIX is declared later so this reads the cache. A fetched sink must not go untested.
        if(NOT AZOTH_RHI_PIX)
            message(FATAL_ERROR
                    "AzothRHI: AZOTH_RHI_TESTS_FETCH_PIX requires AZOTH_RHI_PIX=ON")
        endif()

        FetchContent_Declare(winpix
                URL ${AZOTH_WINPIX_URL}
                URL_HASH SHA256=${AZOTH_WINPIX_SHA256}
                DOWNLOAD_NO_PROGRESS TRUE
        )
        FetchContent_MakeAvailable(winpix)

        if(CMAKE_CXX_COMPILER_ARCHITECTURE_ID)
            string(TOLOWER "${CMAKE_CXX_COMPILER_ARCHITECTURE_ID}" _winpix_proc)
        else()
            string(TOLOWER "${CMAKE_SYSTEM_PROCESSOR}" _winpix_proc)
        endif()

        if(_winpix_proc MATCHES "arm64|aarch64")
            set(_winpix_arch ARM64)
        else()
            set(_winpix_arch x64)
        endif()

        # Matches the AZOTH_RHI_PIX_TARGET default.
        add_library(winpix SHARED IMPORTED GLOBAL)
        set_target_properties(winpix PROPERTIES
                IMPORTED_IMPLIB "${winpix_SOURCE_DIR}/bin/${_winpix_arch}/WinPixEventRuntime.lib"
                IMPORTED_LOCATION "${winpix_SOURCE_DIR}/bin/${_winpix_arch}/WinPixEventRuntime.dll"
        )
        target_include_directories(winpix SYSTEM INTERFACE "${winpix_SOURCE_DIR}/Include/WinPixEventRuntime")
    endif()
endmacro()

function(azoth_rhi_use_tracy_lifetime target)
    target_sources(${target} PRIVATE "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/support/tracy_lifetime.hpp")
    target_include_directories(${target} PRIVATE "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/support")
endfunction()

# PRE_TEST discovery runs the executables so stage Windows DLLs beside them.
function(azoth_rhi_stage_test_runtime target)
    if(NOT WIN32)
        return()
    endif()

    add_custom_command(TARGET ${target} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E
            $<IF:$<BOOL:$<TARGET_RUNTIME_DLLS:${target}>>,copy_if_different,true>
            "$<TARGET_RUNTIME_DLLS:${target}>" "$<TARGET_FILE_DIR:${target}>"
            COMMAND_EXPAND_LISTS
            VERBATIM
    )
endfunction()
