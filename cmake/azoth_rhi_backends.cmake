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

# A disabled backend loses its code and available_backends entry. Its API tag and typed entry point stay.

# Replace a bundled backend by disabling it and registering the same tag. Null always builds.
function(azoth_rhi_compute_platform_support)
    set(AZOTH_RHI_VULKAN_SUPPORTED TRUE PARENT_SCOPE)

    if(WIN32)
        set(AZOTH_RHI_D3D12_SUPPORTED TRUE PARENT_SCOPE)
    else()
        set(AZOTH_RHI_D3D12_SUPPORTED FALSE PARENT_SCOPE)
    endif()

    if(APPLE)
        set(AZOTH_RHI_METAL_SUPPORTED TRUE PARENT_SCOPE)

        # Metal 4 has its own switch. azoth_rhi_library.cmake checks the metal-cpp headers.
        set(AZOTH_RHI_METAL4_SUPPORTED TRUE PARENT_SCOPE)
    else()
        set(AZOTH_RHI_METAL_SUPPORTED FALSE PARENT_SCOPE)
        set(AZOTH_RHI_METAL4_SUPPORTED FALSE PARENT_SCOPE)
    endif()
endfunction()

macro(azoth_rhi_declare_backend name display supported default)
    if(${supported})
        option(AZOTH_RHI_BACKEND_${name} "Compile the ${display} backend into the library" ${default})
    else()
        if(AZOTH_RHI_BACKEND_${name})
            message(FATAL_ERROR
                    "AzothRHI: the ${display} backend cannot be built on this platform "
                    "(requested AZOTH_RHI_BACKEND_${name}=${AZOTH_RHI_BACKEND_${name}}).")
        endif()

        set(AZOTH_RHI_BACKEND_${name} OFF)
    endif()
endmacro()

# Vulkan only warns. The headers are fetched and the loader is needed at runtime.
function(azoth_rhi_detect_platform_apis)
    if(NOT AZOTH_RHI_DETECT_PLATFORM_APIS)
        message(STATUS "AzothRHI: platform SDK detection off, enabled backends are taken on trust")
        return()
    endif()

    if(AZOTH_RHI_BACKEND_VULKAN)
        find_package(Vulkan QUIET)
        if(Vulkan_FOUND)
            message(STATUS "AzothRHI: Vulkan loader found (${Vulkan_LIBRARY})")
        else()
            message(WARNING
                    "AzothRHI: Vulkan loader missing. Device creation needs a driver or SDK. "
                    "Set AZOTH_RHI_BACKEND_VULKAN=OFF to disable the backend.")
        endif()
    endif()

    if(AZOTH_RHI_BACKEND_D3D12)
        include(CheckIncludeFileCXX)
        check_include_file_cxx(d3d12.h AZOTH_RHI_HAVE_D3D12_H)
        if(NOT AZOTH_RHI_HAVE_D3D12_H)
            message(FATAL_ERROR
                    "AzothRHI: d3d12.h missing. Install Windows SDK or set AZOTH_RHI_BACKEND_D3D12=OFF.")
        endif()

        message(STATUS "AzothRHI: Direct3D 12 headers found")
    endif()

    if(AZOTH_RHI_BACKEND_METAL OR AZOTH_RHI_BACKEND_METAL4)
        find_library(AZOTH_RHI_METAL_FRAMEWORK Metal)
        find_library(AZOTH_RHI_QUARTZCORE_FRAMEWORK QuartzCore)
        if(NOT AZOTH_RHI_METAL_FRAMEWORK OR NOT AZOTH_RHI_QUARTZCORE_FRAMEWORK)
            message(FATAL_ERROR
                    "AzothRHI: Metal or QuartzCore missing. Install Xcode tools or disable Metal backends.")
        endif()

        message(STATUS "AzothRHI: Metal frameworks found")
    endif()
endfunction()

function(azoth_rhi_report_backends)
    message(STATUS "AzothRHI backends:")
    foreach(name IN ITEMS VULKAN D3D12 METAL METAL4)
        if(NOT AZOTH_RHI_${name}_SUPPORTED)
            message(STATUS "  ${name}: unavailable")
        elseif(AZOTH_RHI_BACKEND_${name})
            message(STATUS "  ${name}: on")
        else()
            message(STATUS "  ${name}: off")
        endif()
    endforeach()
endfunction()
