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

include_guard(GLOBAL)
include("${CMAKE_CURRENT_LIST_DIR}/azoth_rhi_shader_tools.cmake")

set(AZOTH_RHI_IMGUI_TARGET "imgui::imgui" CACHE STRING "The Dear ImGui target azoth::rhi-imgui links")
set(AZOTH_RHI_FETCH_IMGUI OFF CACHE BOOL "Fetch Dear ImGui when the host provides none, without looking for an installed one. Off so a consumer never ends up with two")
mark_as_advanced(AZOTH_RHI_IMGUI_TARGET)

set(AZOTH_RHI_IMGUI_SHADER_LANGUAGE "slang" CACHE STRING
        "What the imgui shader is compiled from: slang, or native for each backend's own language")
set_property(CACHE AZOTH_RHI_IMGUI_SHADER_LANGUAGE PROPERTY STRINGS slang native)

# A macro because FetchContent sets imgui_SOURCE_DIR in the calling scope. AZOTH_RHI_IMGUI_ORIGIN is fetched, package or host.
macro(azoth_rhi_provide_imgui)
    # The pin lives beside the rhi sources. The engine reads the same file.
    azoth_library_pin(lib/src/rhi/imgui/imgui.cmake _azoth_rhi_pin)
    include("${_azoth_rhi_pin}")
    azoth_library_pin(lib/pins/pinned_version.cmake _azoth_rhi_pin)
    include("${_azoth_rhi_pin}")
    set(AZOTH_RHI_IMGUI_TAG "${AZOTH_IMGUI_TAG}" CACHE STRING "Dear ImGui tag fetched when AZOTH_RHI_FETCH_IMGUI is on")
    mark_as_advanced(AZOTH_RHI_IMGUI_TAG)

    azoth_pinned_find_args(_azoth_rhi_imgui_pinned "${AZOTH_RHI_IMGUI_TAG}")
    set(AZOTH_RHI_IMGUI_ORIGIN "")
    set(AZOTH_RHI_IMGUI_SOURCE_DIR "")
    if(TARGET ${AZOTH_RHI_IMGUI_TARGET})
        get_target_property(_azoth_rhi_imgui_imported ${AZOTH_RHI_IMGUI_TARGET} IMPORTED)
        if(_azoth_rhi_imgui_imported AND imgui_FOUND)
            set(AZOTH_RHI_IMGUI_ORIGIN package)
        else()
            set(AZOTH_RHI_IMGUI_ORIGIN host)
        endif()
    elseif(NOT AZOTH_RHI_FETCH_IMGUI AND _azoth_rhi_imgui_pinned)
        find_package(imgui ${_azoth_rhi_imgui_pinned} QUIET CONFIG)
        if(TARGET ${AZOTH_RHI_IMGUI_TARGET})
            set(AZOTH_RHI_IMGUI_ORIGIN package)
        endif()
    endif()

    if(NOT TARGET ${AZOTH_RHI_IMGUI_TARGET} AND AZOTH_RHI_FETCH_IMGUI)
        message(STATUS "AzothRHI: no Dear ImGui found, fetching ${AZOTH_RHI_IMGUI_TAG}")
        include(FetchContent)

        FetchContent_Declare(imgui
                GIT_REPOSITORY ${AZOTH_IMGUI_REPOSITORY}
                GIT_TAG ${AZOTH_RHI_IMGUI_TAG}
                GIT_SHALLOW TRUE
        )
        FetchContent_MakeAvailable(imgui)

        # Shared so one image holds the ImGui context every consumer reads.
        add_library(azoth_rhi_imgui_vendored SHARED
                ${imgui_SOURCE_DIR}/imgui.cpp
                ${imgui_SOURCE_DIR}/imgui_draw.cpp
                ${imgui_SOURCE_DIR}/imgui_tables.cpp
                ${imgui_SOURCE_DIR}/imgui_widgets.cpp)

        target_include_directories(azoth_rhi_imgui_vendored SYSTEM PUBLIC
                $<BUILD_INTERFACE:${imgui_SOURCE_DIR}>
                $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}/imgui>)
        set_target_properties(azoth_rhi_imgui_vendored PROPERTIES
                EXPORT_NAME imgui
                CXX_VISIBILITY_PRESET default
                VISIBILITY_INLINES_HIDDEN OFF)
        if(WIN32)
            target_compile_definitions(azoth_rhi_imgui_vendored
                    PRIVATE "IMGUI_API=__declspec(dllexport)"
                    INTERFACE "IMGUI_API=__declspec(dllimport)")
        endif()
        add_library(imgui::imgui ALIAS azoth_rhi_imgui_vendored)

        set(AZOTH_RHI_IMGUI_ORIGIN fetched)
        set(AZOTH_RHI_IMGUI_SOURCE_DIR "${imgui_SOURCE_DIR}")
    endif()
endmacro()

function(_azoth_rhi_imgui_shader target stage entry comment)
    set(_binary ${_binaries}/imgui_${stage}.${target})
    set(_header ${_generated}/imgui_${stage}_${target}.hpp)

    add_custom_command(OUTPUT ${_header}
            COMMAND ${ARGN}
            COMMAND ${CMAKE_COMMAND} -DIN=${_binary} -DOUT=${_header} -DSYMBOL=imgui_${stage}_${target} -DNAMESPACE=azo::rhi::imgui::shaders
            -P ${AZOTH_RHI_CMAKE_DIR}/azoth_rhi_embed_shader.cmake
            DEPENDS ${_source} ${AZOTH_RHI_CMAKE_DIR}/azoth_rhi_embed_shader.cmake
            COMMENT ${comment}
            VERBATIM)

    string(TOUPPER ${target} _upper)
    string(TOUPPER ${stage} _upper_stage)

    set(_headers ${_headers} ${_header} PARENT_SCOPE)
    set(_entry_definitions ${_entry_definitions} AZOTH_RHI_IMGUI_${_upper}_${_upper_stage}_ENTRY="${entry}" PARENT_SCOPE)
endfunction()

# Compiles and embeds the imgui shader into the caller's target. out_var says whether any got built.
function(azoth_rhi_add_imgui_shaders target out_var)
    set(${out_var} FALSE PARENT_SCOPE)

    if(NOT TARGET ${AZOTH_RHI_IMGUI_TARGET})
        message(STATUS "AzothRHI: rhi-imgui skipped, target ${AZOTH_RHI_IMGUI_TARGET} missing")
        return()
    endif()

    if(NOT AZOTH_RHI_IMGUI_SHADER_LANGUAGE STREQUAL "slang" AND NOT AZOTH_RHI_IMGUI_SHADER_LANGUAGE STREQUAL "native")
        message(FATAL_ERROR "AzothRHI: AZOTH_RHI_IMGUI_SHADER_LANGUAGE is '${AZOTH_RHI_IMGUI_SHADER_LANGUAGE}', expected slang or native")
    endif()

    set(_shader_targets "")
    if(AZOTH_RHI_BACKEND_VULKAN)
        list(APPEND _shader_targets "spirv")
    endif()

    if(AZOTH_RHI_BACKEND_D3D12)
        list(APPEND _shader_targets "dxil")
    endif()

    if(AZOTH_RHI_BACKEND_METAL OR AZOTH_RHI_BACKEND_METAL4)
        list(APPEND _shader_targets "metallib")
    endif()

    if(NOT _shader_targets)
        message(STATUS "AzothRHI: rhi-imgui skipped, no shader backend enabled")
        return()
    endif()

    if(AZOTH_RHI_IMGUI_SHADER_LANGUAGE STREQUAL "slang")
        azoth_rhi_provide_slang()
        if(NOT AZOTH_RHI_SLANGC)
            message(STATUS "AzothRHI: rhi-imgui skipped, Slang compiler missing")
            return()
        endif()
    else()
        find_program(AZOTH_RHI_GLSLC NAMES glslc
                HINTS $ENV{VULKAN_SDK}/Bin $ENV{VULKAN_SDK}/bin
                DOC "The Shaderc GLSL compiler, used when the imgui shader is built from GLSL")
        find_program(AZOTH_RHI_DXC NAMES dxc
                HINTS $ENV{VULKAN_SDK}/Bin $ENV{VULKAN_SDK}/bin
                DOC "The DirectX shader compiler, used when the imgui shader is built from HLSL")
        find_program(AZOTH_RHI_XCRUN NAMES xcrun DOC "Used to reach Apple's metal compiler")
        mark_as_advanced(AZOTH_RHI_GLSLC AZOTH_RHI_DXC AZOTH_RHI_XCRUN)

        set(_available "")
        foreach(_target IN LISTS _shader_targets)
            set(_tool "")
            if(_target STREQUAL "spirv")
                set(_tool ${AZOTH_RHI_GLSLC})
                set(_language GLSL)
            elseif(_target STREQUAL "dxil")
                set(_tool ${AZOTH_RHI_DXC})
                set(_language HLSL)
            elseif(_target STREQUAL "metallib")
                set(_tool ${AZOTH_RHI_XCRUN})
                set(_language MSL)
            endif()

            if(_tool)
                list(APPEND _available ${_target})
            else()
                message(STATUS "AzothRHI: rhi-imgui ${_target} skipped, ${_language} compiler missing")
            endif()
        endforeach()

        set(_shader_targets ${_available})

        if(NOT _shader_targets)
            message(STATUS "AzothRHI: rhi-imgui skipped, native shader compilers missing")
            return()
        endif()
    endif()

    set(_shaders "${AZOTH_RHI_SOURCE_DIR}/imgui/__shaders")
    set(_binaries "${CMAKE_CURRENT_BINARY_DIR}/${target}-shaders")
    set(_generated "${_binaries}/include/azoth/rhi/imgui")
    file(MAKE_DIRECTORY ${_generated})

    set(_headers "")
    set(_entry_definitions "")

    foreach(_target IN LISTS _shader_targets)
        foreach(_stage IN ITEMS vertex fragment)
            set(_binary ${_binaries}/imgui_${_stage}.${_target})

            if(AZOTH_RHI_IMGUI_SHADER_LANGUAGE STREQUAL "slang")
                set(_source ${_shaders}/imgui.slang)

                set(_profile "")
                if(_target STREQUAL "dxil")
                    set(_profile -profile sm_6_0)
                endif()

                set(_entry main)
                if(_target STREQUAL "metallib")
                    set(_entry ${_stage}Main)
                endif()

                _azoth_rhi_imgui_shader(${_target} ${_stage} ${_entry} "Compiling imgui.slang ${_stage} to ${_target}"
                        ${AZOTH_RHI_SLANGC} ${_source} -target ${_target} ${_profile}
                        -entry ${_stage}Main -stage ${_stage} -o ${_binary})

            elseif(_target STREQUAL "spirv")
                set(_source ${_shaders}/imgui.glsl)

                set(_define "")
                if(_stage STREQUAL "vertex")
                    set(_define -DAZOTH_RHI_IMGUI_VERTEX_STAGE)
                endif()

                _azoth_rhi_imgui_shader(${_target} ${_stage} main "Compiling imgui.glsl ${_stage} to spirv"
                        ${AZOTH_RHI_GLSLC} -fshader-stage=${_stage} --target-env=vulkan1.2 ${_define} -o ${_binary} ${_source})

            elseif(_target STREQUAL "dxil")
                set(_source ${_shaders}/imgui.hlsl)

                set(_profile vs_6_0)
                if(_stage STREQUAL "fragment")
                    set(_profile ps_6_0)
                endif()


                _azoth_rhi_imgui_shader(${_target} ${_stage} ${_stage}Main "Compiling imgui.hlsl ${_stage} to dxil"
                        ${AZOTH_RHI_DXC} -T ${_profile} -E ${_stage}Main -Wno-ignored-attributes -Fo ${_binary} ${_source})

            elseif(_target STREQUAL "metallib")
                set(_source ${_shaders}/imgui.metal)


                _azoth_rhi_imgui_shader(${_target} ${_stage} ${_stage}Main "Compiling imgui.metal ${_stage} to metallib"
                        ${AZOTH_RHI_XCRUN} -sdk macosx metal -std=metal3.0 -o ${_binary} ${_source})
            endif()
        endforeach()
    endforeach()

    add_custom_target(${target}-shaders DEPENDS ${_headers})
    add_dependencies(${target} ${target}-shaders)

    target_sources(${target} PRIVATE ${_headers})
    target_include_directories(${target} PRIVATE "${_binaries}/include")
    target_link_libraries(${target} PUBLIC ${AZOTH_RHI_IMGUI_TARGET})
    target_compile_options(${target} PRIVATE $<IF:$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>,/GR-,-fno-rtti>)

    foreach(_target IN LISTS _shader_targets)
        string(TOUPPER ${_target} _upper)
        target_compile_definitions(${target} PRIVATE AZOTH_RHI_IMGUI_HAVE_${_upper})
    endforeach()

    target_compile_definitions(${target} PRIVATE ${_entry_definitions})
    set(${out_var} TRUE PARENT_SCOPE)
endfunction()
