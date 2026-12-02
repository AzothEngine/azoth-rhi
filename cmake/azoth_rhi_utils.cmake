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

# Embed build-time shaders without linking a compiler. Leave the resampler out if no shader compiler is available.

include_guard(GLOBAL)
include("${CMAKE_CURRENT_LIST_DIR}/azoth_rhi_shader_tools.cmake")

# Compiles and embeds the resample shader into the caller's target. out_var says whether any got built.
function(azoth_rhi_add_utils_shaders target out_var)
    set(${out_var} FALSE PARENT_SCOPE)

    azoth_rhi_provide_slang()
    if(NOT AZOTH_RHI_SLANGC)
        message(STATUS "AzothRHI: resampler skipped, Slang compiler missing")
        return()
    endif()

    # Containers are built here because metallib needs the macOS Metal toolchain.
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
        message(STATUS "AzothRHI: resampler skipped, no shader backend enabled")
        return()
    endif()

    set(_binaries "${CMAKE_CURRENT_BINARY_DIR}/${target}-shaders")
    set(_generated "${_binaries}/include/azoth/rhi/utils")
    file(MAKE_DIRECTORY ${_generated})

    set(_source ${AZOTH_RHI_SOURCE_DIR}/utils/__shaders/resample.slang)
    set(_headers "")

    foreach(_target IN LISTS _shader_targets)
        set(_binary ${_binaries}/resample.${_target})
        set(_header ${_generated}/resample_${_target}.hpp)

        # Only dxil needs an explicit profile.
        set(_profile "")
        if(_target STREQUAL "dxil")
            set(_profile -profile sm_6_0)
        endif()

        add_custom_command(OUTPUT ${_header}
                COMMAND ${AZOTH_RHI_SLANGC} ${_source} -target ${_target} ${_profile}
                -entry resampleMain -stage compute -o ${_binary}
                COMMAND ${CMAKE_COMMAND} -DIN=${_binary} -DOUT=${_header} -DSYMBOL=resample_${_target}
                -P ${AZOTH_RHI_CMAKE_DIR}/azoth_rhi_embed_shader.cmake
                DEPENDS ${_source} ${AZOTH_RHI_CMAKE_DIR}/azoth_rhi_embed_shader.cmake
                COMMENT "Compiling resample.slang to ${_target}"
                VERBATIM)

        list(APPEND _headers ${_header})
    endforeach()

    add_custom_target(${target}-shaders DEPENDS ${_headers})
    add_dependencies(${target} ${target}-shaders)

    target_sources(${target} PRIVATE ${_headers})
    target_include_directories(${target} PRIVATE "${_binaries}/include")
    target_compile_options(${target} PRIVATE $<IF:$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>,/GR-,-fno-rtti>)

    # Tells the resampler which containers exist so it rejects the rest before binding.
    foreach(_target IN LISTS _shader_targets)
        string(TOUPPER ${_target} _upper)
        target_compile_definitions(${target} PRIVATE AZOTH_RHI_UTILS_HAVE_${_upper})
    endforeach()
    set(${out_var} TRUE PARENT_SCOPE)
endfunction()
