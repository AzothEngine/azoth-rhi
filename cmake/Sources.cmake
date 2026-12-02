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

set(AZOTH_RHI_BUILD_VERSION 1.0.0)

set(AZOTH_RHI_IMGUI_SHADERS
        imgui/__shaders/imgui.glsl
        imgui/__shaders/imgui.hlsl
        imgui/__shaders/imgui.metal
        imgui/__shaders/imgui.slang
)

set(AZOTH_RHI_UTILS_SHADERS utils/__shaders/resample.slang)

set(AZOTH_RHI_PINS
        __backends/d3d12/d3d12ma.cmake
        __backends/metal_common/metal_cpp.cmake
        __backends/vulkan/vk_dynamic.cmake
        __backends/vulkan/vma.cmake
        host/tracy.cmake
        host/winpix.cmake
        imgui/imgui.cmake
        slang.cmake
)

set(_azoth_rhi_data ${AZOTH_RHI_IMGUI_SHADERS} ${AZOTH_RHI_UTILS_SHADERS} ${AZOTH_RHI_PINS})
list(TRANSFORM _azoth_rhi_data PREPEND "rhi/" OUTPUT_VARIABLE AZOTH_RHI_DATA)

# Headers the package build writes. An exported file may include them.
set(AZOTH_RHI_GENERATED azoth/rhi/core/version_numbers.hpp)
foreach(_azoth_rhi_target IN ITEMS dxil metallib spirv)
    list(APPEND AZOTH_RHI_GENERATED azoth/rhi/imgui/imgui_vertex_${_azoth_rhi_target}.hpp
            azoth/rhi/imgui/imgui_fragment_${_azoth_rhi_target}.hpp azoth/rhi/utils/resample_${_azoth_rhi_target}.hpp)
endforeach()

set(AZOTH_RHI_ROOTS include/azoth/rhi src/rhi)

function(azoth_rhi_selected_sources out_var)
    set(_selected ${AZOTH_RHI_COMMON_SOURCES} ${AZOTH_RHI_NULL_SOURCES})

    if(AZOTH_RHI_BACKEND_VULKAN)
        list(APPEND _selected ${AZOTH_RHI_VULKAN_SOURCES})
    endif()

    if(AZOTH_RHI_BACKEND_D3D12)
        list(APPEND _selected ${AZOTH_RHI_D3D12_SOURCES})
    endif()

    if(AZOTH_RHI_BACKEND_METAL OR AZOTH_RHI_BACKEND_METAL4)
        list(APPEND _selected ${AZOTH_RHI_METAL_COMMON_SOURCES})
    endif()

    if(AZOTH_RHI_BACKEND_METAL)
        list(APPEND _selected ${AZOTH_RHI_METAL_SOURCES})
    endif()

    if(AZOTH_RHI_BACKEND_METAL4)
        list(APPEND _selected ${AZOTH_RHI_METAL4_SOURCES})
    endif()

    if(AZOTH_RHI_TRACY_ENABLED)
        list(APPEND _selected ${AZOTH_RHI_TRACY_SOURCES})
        if(AZOTH_RHI_BACKEND_METAL)
            list(APPEND _selected ${AZOTH_RHI_TRACY_METAL_SOURCES})
        endif()

        if(AZOTH_RHI_BACKEND_METAL4)
            list(APPEND _selected ${AZOTH_RHI_TRACY_METAL4_SOURCES})
        endif()
    endif()

    set(${out_var} "${_selected}" PARENT_SCOPE)
endfunction()
