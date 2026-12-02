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

# Apple runtime diagnostics for CTest and Xcode schemes and the launcher. Needs no recompile.

include_guard(GLOBAL)

option(AZOTH_RHI_DIAGNOSTIC_MAIN_THREAD_CHECKER "Load the Main Thread Checker, which reports AppKit and UIKit calls made off the main thread" OFF)

# Use Guard Malloc alone. It replaces the allocator the scribble and edge flags configure.
option(AZOTH_RHI_DIAGNOSTIC_GUARD_MALLOC "Replace the allocator with libgmalloc, which faults on the access that overruns instead of later" OFF)
option(AZOTH_RHI_DIAGNOSTIC_MALLOC_SCRIBBLE "Fill freshly allocated and freed memory, so reading either reads garbage and not the last value" OFF)
option(AZOTH_RHI_DIAGNOSTIC_MALLOC_GUARD_EDGES "Add a guard page before and after each large block" OFF)
option(AZOTH_RHI_DIAGNOSTIC_ZOMBIE_OBJECTS "Turn released Objective-C objects into zombies that name themselves when messaged" OFF)
option(AZOTH_RHI_DIAGNOSTIC_MALLOC_STACK_LOGGING "Record an allocation stack per live block, which is what the leaks and heap tools read" OFF)

# Start with Metal API validation when checking backend API use.
option(AZOTH_RHI_DIAGNOSTIC_METAL_API_VALIDATION "Enable the Metal validation layer" OFF)
option(AZOTH_RHI_DIAGNOSTIC_METAL_SHADER_VALIDATION "Instrument shader memory access and report out of bounds reads and writes" OFF)
option(AZOTH_RHI_DIAGNOSTIC_METAL_HUD "Show the Metal performance HUD" OFF)

set(AZOTH_RHI_DIAGNOSTIC_OPTIONS
        AZOTH_RHI_DIAGNOSTIC_MAIN_THREAD_CHECKER
        AZOTH_RHI_DIAGNOSTIC_GUARD_MALLOC
        AZOTH_RHI_DIAGNOSTIC_MALLOC_SCRIBBLE
        AZOTH_RHI_DIAGNOSTIC_MALLOC_GUARD_EDGES
        AZOTH_RHI_DIAGNOSTIC_ZOMBIE_OBJECTS
        AZOTH_RHI_DIAGNOSTIC_MALLOC_STACK_LOGGING
        AZOTH_RHI_DIAGNOSTIC_METAL_API_VALIDATION
        AZOTH_RHI_DIAGNOSTIC_METAL_SHADER_VALIDATION
        AZOTH_RHI_DIAGNOSTIC_METAL_HUD)

# Main Thread Checker needs Xcode. Command Line Tools are not enough.
function(_azoth_rhi_diagnostic_insert_library option path out_var)
    if(NOT EXISTS "${path}")
        message(FATAL_ERROR
                "AzothRHI: ${option} needs Xcode Main Thread Checker at ${path}")
    endif()

    set(${out_var} "${path}" PARENT_SCOPE)
endfunction()

# Returns NAME=VALUE entries or an empty list.
function(azoth_rhi_diagnostic_environment out_var)
    get_property(_environment GLOBAL PROPERTY AZOTH_RHI_DIAGNOSTIC_ENVIRONMENT)
    set(${out_var} "${_environment}" PARENT_SCOPE)
endfunction()

# Call once from the top level. Diagnostics cover the whole build tree.
function(azoth_rhi_apply_diagnostics)
    set(_enabled)
    foreach(_option IN LISTS AZOTH_RHI_DIAGNOSTIC_OPTIONS)
        if(${_option})
            list(APPEND _enabled ${_option})
        endif()
    endforeach()

    if(_enabled AND NOT APPLE)
        string(REPLACE ";" ", " _names "${_enabled}")
        message(FATAL_ERROR
                "AzothRHI: macOS diagnostics unavailable here: ${_names}")
    endif()

    set(_environment)
    set(_inserted)

    if(AZOTH_RHI_DIAGNOSTIC_MAIN_THREAD_CHECKER)
        execute_process(COMMAND xcode-select -p
                OUTPUT_VARIABLE _developer_dir
                OUTPUT_STRIP_TRAILING_WHITESPACE
                ERROR_QUIET)
        _azoth_rhi_diagnostic_insert_library(AZOTH_RHI_DIAGNOSTIC_MAIN_THREAD_CHECKER
                "${_developer_dir}/usr/lib/libMainThreadChecker.dylib" _checker)
        list(APPEND _inserted "${_checker}")

        # Keeps the checker injected through the launcher shell.
        list(APPEND _environment "MTC_RESET_INSERT_LIBRARIES=0")
    endif()

    if(AZOTH_RHI_DIAGNOSTIC_GUARD_MALLOC)
        _azoth_rhi_diagnostic_insert_library(AZOTH_RHI_DIAGNOSTIC_GUARD_MALLOC "/usr/lib/libgmalloc.dylib" _gmalloc)
        list(APPEND _inserted "${_gmalloc}")

        if(AZOTH_RHI_DIAGNOSTIC_MALLOC_SCRIBBLE OR AZOTH_RHI_DIAGNOSTIC_MALLOC_GUARD_EDGES)
            message(WARNING
                    "AzothRHI: AZOTH_RHI_DIAGNOSTIC_GUARD_MALLOC replaces the allocator that MallocScribble and "
                    "MallocGuardEdges configure, so those two do nothing while it is on.")
        endif()
    endif()

    if(AZOTH_RHI_DIAGNOSTIC_MALLOC_SCRIBBLE)
        list(APPEND _environment "MallocScribble=1")
    endif()

    if(AZOTH_RHI_DIAGNOSTIC_MALLOC_GUARD_EDGES)
        list(APPEND _environment "MallocGuardEdges=1")
    endif()

    if(AZOTH_RHI_DIAGNOSTIC_ZOMBIE_OBJECTS)
        list(APPEND _environment "NSZombieEnabled=YES")
    endif()

    if(AZOTH_RHI_DIAGNOSTIC_MALLOC_STACK_LOGGING)
        list(APPEND _environment "MallocStackLogging=1")
    endif()

    if(AZOTH_RHI_DIAGNOSTIC_METAL_API_VALIDATION)
        # Stop at the first error before per-frame repetitions bury it.
        list(APPEND _environment "MTL_DEBUG_LAYER=1" "MTL_DEBUG_LAYER_ERROR_MODE=assert")
    endif()

    if(AZOTH_RHI_DIAGNOSTIC_METAL_SHADER_VALIDATION)
        list(APPEND _environment "MTL_SHADER_VALIDATION=1")
    endif()

    if(AZOTH_RHI_DIAGNOSTIC_METAL_HUD)
        list(APPEND _environment "MTL_HUD_ENABLED=1")
    endif()

    # Join injected libraries with colons so both checkers can load.
    if(_inserted)
        string(JOIN ":" _libraries ${_inserted})
        list(APPEND _environment "DYLD_INSERT_LIBRARIES=${_libraries}")
    endif()

    set_property(GLOBAL PROPERTY AZOTH_RHI_DIAGNOSTIC_ENVIRONMENT "${_environment}")

    if(_enabled)
        string(REPLACE ";" ", " _names "${_enabled}")
        string(REPLACE "AZOTH_RHI_DIAGNOSTIC_" "" _names "${_names}")
        message(STATUS "AzothRHI: diagnostics on: ${_names}")
    endif()

    _azoth_rhi_write_diagnostic_launcher("${_environment}")
endfunction()

# Always generated. Without diagnostics it only execs the command.
function(_azoth_rhi_write_diagnostic_launcher environment)
    if(WIN32)
        return()
    endif()

    set(_path "${CMAKE_BINARY_DIR}/azoth-diagnostics")
    set(_body "#!/bin/sh\n")
    string(APPEND _body "# Generated by CMake from the AZOTH_RHI_DIAGNOSTIC_* options. Reconfigure to change it.\n")
    string(APPEND _body "#\n")
    string(APPEND _body "# usage: azoth-diagnostics <command> [args...]\n\n")
    string(APPEND _body "if [ $# -eq 0 ]; then\n")
    string(APPEND _body "    echo \"usage: $0 <command> [args...]\" >&2\n")

    if(environment)
        string(APPEND _body "    echo \"applies:\" >&2\n")
        foreach(_pair IN LISTS environment)
            string(APPEND _body "    echo \"    ${_pair}\" >&2\n")
        endforeach()
    else()
        string(APPEND _body "    echo \"no diagnostic is on in this build tree, so this only runs the command\" >&2\n")
    endif()

    string(APPEND _body "    exit 2\n")
    string(APPEND _body "fi\n\n")

    # Split on the first = only. A value may contain one.
    foreach(_pair IN LISTS environment)
        string(REGEX MATCH "^([^=]+)=(.*)$" _matched "${_pair}")
        string(APPEND _body "export ${CMAKE_MATCH_1}=\"${CMAKE_MATCH_2}\"\n")
    endforeach()

    string(APPEND _body "\nexec \"$@\"\n")

    file(WRITE "${_path}" "${_body}")
    file(CHMOD "${_path}" PERMISSIONS
            OWNER_READ OWNER_WRITE OWNER_EXECUTE
            GROUP_READ GROUP_EXECUTE
            WORLD_READ WORLD_EXECUTE)
endfunction()

# Set on every target for Xcode schemes. Other generators ignore these properties.
function(azoth_rhi_apply_diagnostic_scheme target)
    # Resolve here: scheme properties do not evaluate generator expressions.
    string(TOUPPER "${AZOTH_RHI_SANITIZER}" _sanitizer)

    # Scheme sanitizer rows only report compile flags. They cannot instrument a build.
    set(_address OFF)
    set(_thread OFF)
    set(_undefined OFF)
    if(_sanitizer STREQUAL "ADDRESS")
        set(_address ON)
    elseif(_sanitizer STREQUAL "THREAD")
        set(_thread ON)
    elseif(_sanitizer STREQUAL "UNDEFINED")
        set(_undefined ON)
    endif()

    # Xcode enables this by default and the setting is inverted. Always write it.
    set(_disable_main_thread_checker ON)
    if(AZOTH_RHI_DIAGNOSTIC_MAIN_THREAD_CHECKER)
        set(_disable_main_thread_checker OFF)
    endif()

    set_target_properties(${target} PROPERTIES
            XCODE_SCHEME_ADDRESS_SANITIZER ${_address}
            XCODE_SCHEME_ADDRESS_SANITIZER_USE_AFTER_RETURN ${AZOTH_RHI_SANITIZER_USE_AFTER_RETURN}
            XCODE_SCHEME_THREAD_SANITIZER ${_thread}
            XCODE_SCHEME_UNDEFINED_BEHAVIOUR_SANITIZER ${_undefined}
            XCODE_SCHEME_DISABLE_MAIN_THREAD_CHECKER ${_disable_main_thread_checker}
            XCODE_SCHEME_GUARD_MALLOC ${AZOTH_RHI_DIAGNOSTIC_GUARD_MALLOC}
            XCODE_SCHEME_MALLOC_SCRIBBLE ${AZOTH_RHI_DIAGNOSTIC_MALLOC_SCRIBBLE}
            XCODE_SCHEME_MALLOC_GUARD_EDGES ${AZOTH_RHI_DIAGNOSTIC_MALLOC_GUARD_EDGES}
            XCODE_SCHEME_MALLOC_STACK ${AZOTH_RHI_DIAGNOSTIC_MALLOC_STACK_LOGGING}
            XCODE_SCHEME_ZOMBIE_OBJECTS ${AZOTH_RHI_DIAGNOSTIC_ZOMBIE_OBJECTS}
            XCODE_SCHEME_ENABLE_GPU_API_VALIDATION ${AZOTH_RHI_DIAGNOSTIC_METAL_API_VALIDATION}
            XCODE_SCHEME_ENABLE_GPU_SHADER_VALIDATION ${AZOTH_RHI_DIAGNOSTIC_METAL_SHADER_VALIDATION})

    # The HUD has no checkbox so it goes in the scheme environment.
    if(AZOTH_RHI_DIAGNOSTIC_METAL_HUD)
        set_target_properties(${target} PROPERTIES XCODE_SCHEME_ENVIRONMENT "MTL_HUD_ENABLED=1")
    endif()
endfunction()
