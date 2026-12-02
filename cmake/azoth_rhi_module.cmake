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

# MODULE libraries are loaded at run time and need no Windows import library or version symlinks.
function(azoth_rhi_add_backend_module target)
    cmake_parse_arguments(ARG "" "OUTPUT_NAME" "SOURCES;LINK_LIBRARIES;ENGINE_TARGETS" ${ARGN})

    if(NOT ARG_SOURCES)
        message(FATAL_ERROR "azoth_rhi_add_backend_module(${target}): SOURCES is required.")
    endif()

    add_library(${target} MODULE ${ARG_SOURCES})
    target_link_libraries(${target} PRIVATE azoth::rhi-module-sdk ${ARG_LINK_LIBRARIES})
    target_compile_features(${target} PRIVATE cxx_std_23)

    if(ARG_OUTPUT_NAME)
        set_target_properties(${target} PROPERTIES OUTPUT_NAME "${ARG_OUTPUT_NAME}")
    endif()

    # No lib prefix so hosts can build the file path from the backend name.
    set_target_properties(${target} PROPERTIES PREFIX "")

    # Exports only the AZO_RHI_DEFINE_MODULE entry point so modules cannot bind to each other.
    set_target_properties(${target} PROPERTIES
            CXX_VISIBILITY_PRESET hidden
            VISIBILITY_INLINES_HIDDEN ON)

    azoth_rhi_module_engine_targets(${target} ${ARG_ENGINE_TARGETS})

    if(UNIX AND NOT APPLE AND NOT CYGWIN)
        _azoth_rhi_seal_elf_module(${target})
        return()
    endif()

    azoth_rhi_module_check_tools(_reason)
    if(NOT _reason STREQUAL "")
        message(STATUS "azoth_rhi_add_backend_module(${target}): link check skipped, ${_reason}")
        return()
    endif()

    set(_map "${CMAKE_CURRENT_BINARY_DIR}/${target}.map")
    target_link_options(${target} PRIVATE "LINKER:-map,${_map}")
    add_custom_command(TARGET ${target} POST_BUILD
            COMMAND ${CMAKE_COMMAND}
            "-DAZOTH_RHI_MODULE_FILE=$<TARGET_FILE:${target}>"
            "-DAZOTH_RHI_MODULE_MAP=${_map}"
            "-DAZOTH_RHI_MODULE_TARGET=${target}"
            "-DAZOTH_RHI_ENGINE_TARGETS=$<JOIN:$<TARGET_PROPERTY:${target},AZOTH_RHI_ENGINE_TARGETS>,|>"
            "-DAZOTH_RHI_ENGINE_TARGETS_RESOLVED=$<BOOL:$<TARGET_PROPERTY:${target},AZOTH_RHI_ENGINE_TARGETS_RESOLVED>>"
            "-DAZOTH_NM_EXECUTABLE=${CMAKE_NM}"
            "-DAZOTH_OTOOL_EXECUTABLE=${AZOTH_RHI_OTOOL}"
            -P "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/azoth_rhi_module_check.cmake"
            VERBATIM)
endfunction()

# Gives target the engine target list its check reads. The list is resolved once every directory has configured.
function(azoth_rhi_module_engine_targets target)
    set_property(GLOBAL APPEND PROPERTY AZOTH_RHI_ENGINE_TARGET_USERS ${target})
    set_property(TARGET ${target} PROPERTY AZOTH_RHI_ENGINE_TARGETS_NAMED ${ARGN})
    # A module declared from a later deferred call missed the pass. It resolves here instead.
    get_property(_resolved GLOBAL PROPERTY AZOTH_RHI_ENGINE_TARGETS_RESOLVED)
    if(_resolved)
        _azoth_rhi_derived_engine_targets(_derived)
        _azoth_rhi_resolve_module_engine_targets(${target} "${_derived}")
        return()
    endif()

    get_property(_armed GLOBAL PROPERTY AZOTH_RHI_ENGINE_TARGETS_ARMED)
    if(NOT _armed)
        set_property(GLOBAL PROPERTY AZOTH_RHI_ENGINE_TARGETS_ARMED ON)
        cmake_language(DEFER DIRECTORY "${CMAKE_SOURCE_DIR}" CALL _azoth_rhi_resolve_engine_targets)
    endif()
endfunction()

# Engine code is every azoth module with its no-exceptions copy and an AzothRHI built here with the azoth packages it links.
function(_azoth_rhi_derived_engine_targets out_var)
    get_property(_modules GLOBAL PROPERTY AZOTH_DECLARED_MODULES)
    set(_found "")
    foreach(_module IN LISTS _modules)
        list(APPEND _found ${_module})
        if(TARGET ${_module}-noexcept)
            list(APPEND _found ${_module}-noexcept)
        endif()
    endforeach()

    set(_pending "")
    if(TARGET AzothRHI)
        get_target_property(_imported AzothRHI IMPORTED)
        if(NOT _imported)
            set(_pending AzothRHI)
        endif()
    endif()

    while(_pending)
        list(POP_FRONT _pending _target)
        if(_target IN_LIST _found)
            continue()
        endif()

        list(APPEND _found ${_target})
        foreach(_property LINK_LIBRARIES INTERFACE_LINK_LIBRARIES)
            get_target_property(_links ${_target} ${_property})
            if(NOT _links)
                continue()
            endif()

            foreach(_link IN LISTS _links)
                string(FIND "${_link}" "azoth::" _azoth)
                if(NOT _azoth EQUAL 0 OR NOT TARGET ${_link})
                    continue()
                endif()

                get_target_property(_real ${_link} ALIASED_TARGET)
                if(NOT _real)
                    set(_real ${_link})
                endif()
                get_target_property(_imported ${_real} IMPORTED)
                if(NOT _imported)
                    list(APPEND _pending ${_real})
                endif()
            endforeach()
        endforeach()
    endwhile()
    set(${out_var} "${_found}" PARENT_SCOPE)
endfunction()

function(_azoth_rhi_resolve_engine_targets)
    _azoth_rhi_derived_engine_targets(_derived)
    get_property(_users GLOBAL PROPERTY AZOTH_RHI_ENGINE_TARGET_USERS)
    foreach(_user IN LISTS _users)
        _azoth_rhi_resolve_module_engine_targets(${_user} "${_derived}")
    endforeach()
    set_property(GLOBAL PROPERTY AZOTH_RHI_ENGINE_TARGETS_RESOLVED ON)
endfunction()

# The check cannot read an LTO link. A name that is not a target would leave its objects unchecked.
function(_azoth_rhi_resolve_module_engine_targets user derived)
    set(_targets ${derived})
    get_target_property(_named ${user} AZOTH_RHI_ENGINE_TARGETS_NAMED)
    if(NOT _named)
        set(_named "")
    endif()

    foreach(_name IN LISTS _targets _named)
        if(NOT TARGET "${_name}")
            message(FATAL_ERROR
                    "azoth_rhi_add_backend_module(${user}): engine target '${_name}' missing")
        endif()
    endforeach()

    foreach(_name IN LISTS _named)
        get_target_property(_real ${_name} ALIASED_TARGET)
        if(NOT _real)
            set(_real ${_name})
        endif()
        list(APPEND _targets ${_real})
    endforeach()
    list(REMOVE_DUPLICATES _targets)
    set_property(TARGET ${user} PROPERTY AZOTH_RHI_ENGINE_TARGETS ${_targets})
    set_property(TARGET ${user} PROPERTY AZOTH_RHI_ENGINE_TARGETS_RESOLVED ON)

    set(_lto OFF)
    set(_configs ${CMAKE_CONFIGURATION_TYPES} ${CMAKE_BUILD_TYPE})
    foreach(_property IN ITEMS INTERPROCEDURAL_OPTIMIZATION LISTS _configs)
        if(NOT _property STREQUAL "INTERPROCEDURAL_OPTIMIZATION")
            string(TOUPPER "INTERPROCEDURAL_OPTIMIZATION_${_property}" _property)
        endif()
        get_target_property(_value ${user} ${_property})
        if(_value)
            set(_lto ON)
            set_property(TARGET ${user} PROPERTY ${_property} OFF)
        endif()
    endforeach()
    if(_lto)
        message(STATUS "azoth_rhi_add_backend_module(${user}): LTO off for link check")
    endif()
endfunction()

# azoth::rhi-module-sdk seals the link. The check reads what the linker made of it.
function(_azoth_rhi_seal_elf_module target)
    if(NOT CMAKE_NM OR NOT EXISTS "${CMAKE_NM}" OR NOT CMAKE_READELF OR NOT EXISTS "${CMAKE_READELF}")
        message(FATAL_ERROR
                "azoth_rhi_module_check[no-tools]: nm ('${CMAKE_NM}') or readelf ('${CMAKE_READELF}') missing. Install binutils.")
    endif()

    set(_map "${CMAKE_CURRENT_BINARY_DIR}/${target}.map")
    target_link_options(${target} PRIVATE "LINKER:-Map=${_map}")
    add_custom_command(TARGET ${target} POST_BUILD
            COMMAND ${CMAKE_COMMAND}
            "-DAZOTH_RHI_MODULE_FORMAT=ELF"
            "-DAZOTH_RHI_MODULE_FILE=$<TARGET_FILE:${target}>"
            "-DAZOTH_RHI_MODULE_MAP=${_map}"
            "-DAZOTH_RHI_MODULE_TARGET=${target}"
            "-DAZOTH_RHI_ENGINE_TARGETS=$<JOIN:$<TARGET_PROPERTY:${target},AZOTH_RHI_ENGINE_TARGETS>,|>"
            "-DAZOTH_RHI_ENGINE_TARGETS_RESOLVED=$<BOOL:$<TARGET_PROPERTY:${target},AZOTH_RHI_ENGINE_TARGETS_RESOLVED>>"
            "-DAZOTH_NM_EXECUTABLE=${CMAKE_NM}"
            "-DAZOTH_READELF_EXECUTABLE=${CMAKE_READELF}"
            -P "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/azoth_rhi_module_check.cmake"
            VERBATIM)
endfunction()

# Sets the reason the module check cannot run here. Empty means it can.
function(azoth_rhi_module_check_tools out_reason)
    if(UNIX AND NOT APPLE AND NOT CYGWIN)
        if(NOT CMAKE_NM OR NOT EXISTS "${CMAKE_NM}" OR NOT CMAKE_READELF OR NOT EXISTS "${CMAKE_READELF}")
            message(FATAL_ERROR
                    "azoth_rhi_module_check[no-tools]: nm ('${CMAKE_NM}') or readelf ('${CMAKE_READELF}') missing. Install binutils.")
        endif()
        set(${out_reason} "" PARENT_SCOPE)
        return()
    endif()

    if(NOT APPLE)
        set(${out_reason} "it reads Mach-O and ELF images and this build makes neither" PARENT_SCOPE)
        return()
    endif()

    find_program(AZOTH_RHI_OTOOL otool)
    # Missing tools on Apple stop configure rather than skip the check quietly.
    if(NOT CMAKE_NM OR NOT EXISTS "${CMAKE_NM}" OR NOT AZOTH_RHI_OTOOL OR NOT EXISTS "${AZOTH_RHI_OTOOL}")
        message(FATAL_ERROR
                "azoth_rhi_module_check[no-tools]: nm ('${CMAKE_NM}') or otool ('${AZOTH_RHI_OTOOL}') missing. Install Xcode tools.")
    endif()

    set(${out_reason} "" PARENT_SCOPE)
endfunction()
