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

include(FetchContent)

# SDK headers install in a subfolder so only azoth::rhi-native-vulkan exposes them.
set(AZOTH_RHI_NATIVE_INCLUDE_SUBDIR "azoth-rhi-native")

function(azoth_rhi_mark_system target)
    if(NOT TARGET ${target})
        return()
    endif()

    get_target_property(_aliased ${target} ALIASED_TARGET)
    if(_aliased)
        set(target ${_aliased})
    endif()
    get_target_property(_dirs ${target} INTERFACE_INCLUDE_DIRECTORIES)
    if(_dirs)
        set_target_properties(${target} PROPERTIES INTERFACE_SYSTEM_INCLUDE_DIRECTORIES "${_dirs}")
    endif()
endfunction()

# Silences warnings in everything under the fetch directory.
function(azoth_rhi_quiet_fetched_targets dir)
    get_property(_subdirs DIRECTORY "${dir}" PROPERTY SUBDIRECTORIES)
    foreach(_subdir IN LISTS _subdirs)
        azoth_rhi_quiet_fetched_targets("${_subdir}")
    endforeach()

    get_property(_binary DIRECTORY "${dir}" PROPERTY BINARY_DIR)
    cmake_path(IS_PREFIX FETCHCONTENT_BASE_DIR "${_binary}" NORMALIZE _fetched)
    if(NOT _fetched)
        return()
    endif()

    set(_compiled STATIC_LIBRARY SHARED_LIBRARY MODULE_LIBRARY OBJECT_LIBRARY EXECUTABLE)
    get_property(_targets DIRECTORY "${dir}" PROPERTY BUILDSYSTEM_TARGETS)
    foreach(_target IN LISTS _targets)
        azoth_rhi_mark_system(${_target})
        get_target_property(_type ${_target} TYPE)
        if(_type IN_LIST _compiled)
            # Not on MSVC: /w beside a dependency's own /W4 is a D9025 warning.
            target_compile_options(${_target} PRIVATE $<$<NOT:$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>>:-w>)
        endif()
    endforeach()
endfunction()

set(AZOTH_RHI_SYSTEM_PREFIXES /opt/homebrew /usr/local /opt/local CACHE STRING "Shared prefixes whose include folders are searched last")
mark_as_advanced(AZOTH_RHI_SYSTEM_PREFIXES)

function(_azoth_rhi_path_under_any path roots out_var)
    foreach(_root IN LISTS roots)
        cmake_path(IS_PREFIX _root "${path}" NORMALIZE _inside)
        if(_inside)
            set(${out_var} TRUE PARENT_SCOPE)
            return()
        endif()
    endforeach()
    set(${out_var} FALSE PARENT_SCOPE)
endfunction()

function(_azoth_rhi_demote_prefix_includes_of target includes_property options_property shared exempt)
    get_target_property(_includes ${target} ${includes_property})
    if(NOT _includes)
        return()
    endif()

    set(_kept "")
    set(_demoted "")
    foreach(_include IN LISTS _includes)
        _azoth_rhi_path_under_any("${_include}" "${shared}" _inside)
        if(_inside)
            _azoth_rhi_path_under_any("${_include}" "${exempt}" _exempt)
            if(_exempt)
                set(_inside FALSE)
            endif()
        endif()

        if(_inside)
            list(APPEND _demoted "${_include}")
        else()
            list(APPEND _kept "${_include}")
        endif()
    endforeach()

    if(_demoted)
        set_property(TARGET ${target} PROPERTY ${includes_property} "${_kept}")
        foreach(_include IN LISTS _demoted)
            set_property(TARGET ${target} APPEND PROPERTY ${options_property} "SHELL:-idirafter ${_include}")
        endforeach()
    endif()
endfunction()

function(_azoth_rhi_demote_prefix_includes_in dir shared exempt)
    get_property(_imported DIRECTORY "${dir}" PROPERTY IMPORTED_TARGETS)
    foreach(_target IN LISTS _imported)
        _azoth_rhi_demote_prefix_includes_of(${_target} INTERFACE_INCLUDE_DIRECTORIES INTERFACE_COMPILE_OPTIONS "${shared}" "${exempt}")
    endforeach()

    get_property(_built DIRECTORY "${dir}" PROPERTY BUILDSYSTEM_TARGETS)
    foreach(_target IN LISTS _built)
        _azoth_rhi_demote_prefix_includes_of(${_target} INCLUDE_DIRECTORIES COMPILE_OPTIONS "${shared}" "${exempt}")
        _azoth_rhi_demote_prefix_includes_of(${_target} INTERFACE_INCLUDE_DIRECTORIES INTERFACE_COMPILE_OPTIONS "${shared}" "${exempt}")
    endforeach()

    get_property(_children DIRECTORY "${dir}" PROPERTY SUBDIRECTORIES)
    foreach(_child IN LISTS _children)
        _azoth_rhi_demote_prefix_includes_in("${_child}" "${shared}" "${exempt}")
    endforeach()
endfunction()

function(_azoth_rhi_project_dirs_in dir out_var)
    get_property(_source DIRECTORY "${dir}" PROPERTY SOURCE_DIR)
    get_property(_binary DIRECTORY "${dir}" PROPERTY BINARY_DIR)
    set(_dirs "${_source}" "${_binary}")
    get_property(_children DIRECTORY "${dir}" PROPERTY SUBDIRECTORIES)
    foreach(_child IN LISTS _children)
        _azoth_rhi_project_dirs_in("${_child}" _child_dirs)
        list(APPEND _dirs ${_child_dirs})
    endforeach()
    set(${out_var} "${_dirs}" PARENT_SCOPE)
endfunction()

# A shared prefix exposes every package in it so a top-level build searches it last.
function(azoth_rhi_demote_system_prefix_includes dir)
    if(MSVC OR CMAKE_CXX_COMPILER_FRONTEND_VARIANT STREQUAL "MSVC")
        return()
    endif()

    set(_shared "")
    set(_exempt "")
    foreach(_prefix IN LISTS AZOTH_RHI_SYSTEM_PREFIXES)
        if(NOT IS_DIRECTORY "${_prefix}")
            continue()
        endif()

        file(REAL_PATH "${_prefix}" _real)
        list(APPEND _shared "${_prefix}" "${_real}")
        # A Homebrew keg holds one formula. It cannot shadow another package.
        list(APPEND _exempt "${_prefix}/opt" "${_prefix}/Cellar" "${_real}/opt" "${_real}/Cellar")
    endforeach()
    list(REMOVE_DUPLICATES _shared)
    _azoth_rhi_project_dirs_in("${dir}" _project)
    foreach(_root IN LISTS _project ITEMS "${CMAKE_BINARY_DIR}" "${FETCHCONTENT_BASE_DIR}" "${AZOTH_LIBRARY_SOURCE_ROOT}"
            "${AZOTH_RHI_INCLUDE_ROOT}" "${AZOTH_RHI_SOURCE_DIR}")
        if(_root STREQUAL "")
            continue()
        endif()

        list(APPEND _exempt "${_root}")
        if(EXISTS "${_root}")
            file(REAL_PATH "${_root}" _real)
            list(APPEND _exempt "${_real}")
        endif()
    endforeach()
    list(REMOVE_DUPLICATES _exempt)
    _azoth_rhi_demote_prefix_includes_in("${dir}" "${_shared}" "${_exempt}")
endfunction()

# Same target names the library tries (aliases resolved) so linked dependencies are exported.
function(azoth_rhi_bundle_target out_var include_dir)
    foreach(_candidate IN LISTS ARGN)
        if(NOT TARGET ${_candidate})
            continue()
        endif()

        azoth_rhi_isolate_includes(${_candidate} "${include_dir}")

        get_target_property(_aliased ${_candidate} ALIASED_TARGET)
        if(_aliased)
            set(_candidate ${_aliased})
        endif()

        set(${out_var} ${${out_var}} ${_candidate} PARENT_SCOPE)
        return()
    endforeach()
endfunction()

function(azoth_rhi_isolate_includes target build_dir)
    if(NOT TARGET ${target})
        return()
    endif()

    get_target_property(_aliased ${target} ALIASED_TARGET)
    if(_aliased)
        set(target ${_aliased})
    endif()
    set(_dirs
            "$<BUILD_INTERFACE:${build_dir}>"
            "$<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}/${AZOTH_RHI_NATIVE_INCLUDE_SUBDIR}>"
    )
    set_target_properties(${target} PROPERTIES
            INTERFACE_INCLUDE_DIRECTORIES "${_dirs}"
            INTERFACE_SYSTEM_INCLUDE_DIRECTORIES "${_dirs}"
    )
endfunction()

# Keep FetchContent source directories in the caller's scope for installation.
macro(azoth_rhi_fetch_dependencies)
    set(AZOTH_RHI_BUNDLED_TARGETS "")
    set(AZOTH_RHI_BUNDLED_INCLUDE_DIRS "")

    # The pins live beside the rhi sources. The engine reads the same files.
    azoth_library_pin(lib/src/rhi/__backends/vulkan/vk_dynamic.cmake _azoth_rhi_pin)
    include("${_azoth_rhi_pin}")
    azoth_library_pin(lib/src/rhi/__backends/vulkan/vma.cmake _azoth_rhi_pin)
    include("${_azoth_rhi_pin}")
    azoth_library_pin(lib/src/rhi/__backends/d3d12/d3d12ma.cmake _azoth_rhi_pin)
    include("${_azoth_rhi_pin}")
    azoth_library_pin(lib/src/rhi/__backends/metal_common/metal_cpp.cmake _azoth_rhi_pin)
    include("${_azoth_rhi_pin}")
    set(AZOTH_RHI_VK_DYNAMIC_TAG "${AZOTH_VK_DYNAMIC_TAG}" CACHE STRING "vk-dynamic version (Vulkan-Hpp plus dispatcher storage)")
    set(AZOTH_RHI_VMA_TAG "${AZOTH_VMA_TAG}" CACHE STRING "VulkanMemoryAllocator version")
    set(AZOTH_RHI_D3D12MA_TAG "${AZOTH_D3D12MA_TAG}" CACHE STRING "D3D12MemoryAllocator version")
    set(AZOTH_RHI_METAL_CPP_TAG "${AZOTH_METAL_CPP_TAG}" CACHE STRING "metal-cpp release, which is tagged by the SDK it targets")
    mark_as_advanced(AZOTH_RHI_VK_DYNAMIC_TAG AZOTH_RHI_VMA_TAG AZOTH_RHI_D3D12MA_TAG AZOTH_RHI_METAL_CPP_TAG)

    if(AZOTH_RHI_BACKEND_VULKAN)
        FetchContent_Declare(vk-dynamic
                GIT_REPOSITORY ${AZOTH_VK_DYNAMIC_REPOSITORY}
                GIT_TAG ${AZOTH_RHI_VK_DYNAMIC_TAG}
                GIT_SHALLOW TRUE
        )
        FetchContent_MakeAvailable(vk-dynamic)
        list(APPEND AZOTH_RHI_BUNDLED_TARGETS vk-dynamic vk-dynamic-hpp-dispatch)
        list(APPEND AZOTH_RHI_BUNDLED_INCLUDE_DIRS "${vk-dynamic_SOURCE_DIR}/include/")
        azoth_rhi_isolate_includes(vk-dynamic "${vk-dynamic_SOURCE_DIR}/include")
        azoth_rhi_isolate_includes(vk-dynamic-hpp-dispatch "${vk-dynamic_SOURCE_DIR}/include")

    endif()

    if(AZOTH_RHI_BACKEND_VULKAN)
        FetchContent_Declare(VulkanMemoryAllocator
                GIT_REPOSITORY ${AZOTH_VMA_REPOSITORY}
                GIT_TAG ${AZOTH_RHI_VMA_TAG}
                GIT_SHALLOW TRUE
        )
        FetchContent_MakeAvailable(VulkanMemoryAllocator)
        azoth_rhi_bundle_target(AZOTH_RHI_BUNDLED_TARGETS "${vulkanmemoryallocator_SOURCE_DIR}/include"
                VulkanMemoryAllocator GPUOpen::VulkanMemoryAllocator)
        list(APPEND AZOTH_RHI_BUNDLED_INCLUDE_DIRS "${vulkanmemoryallocator_SOURCE_DIR}/include/")
    endif()

    if(AZOTH_RHI_BACKEND_D3D12)
        FetchContent_Declare(D3D12MemoryAllocator
                GIT_REPOSITORY ${AZOTH_D3D12MA_REPOSITORY}
                GIT_TAG ${AZOTH_RHI_D3D12MA_TAG}
                GIT_SHALLOW TRUE
        )
        FetchContent_MakeAvailable(D3D12MemoryAllocator)
        azoth_rhi_bundle_target(AZOTH_RHI_BUNDLED_TARGETS "${d3d12memoryallocator_SOURCE_DIR}/include"
                D3D12MemoryAllocator GPUOpen::D3D12MemoryAllocator)
        list(APPEND AZOTH_RHI_BUNDLED_INCLUDE_DIRS "${d3d12memoryallocator_SOURCE_DIR}/include/")
    endif()

    if(AZOTH_RHI_BACKEND_METAL OR AZOTH_RHI_BACKEND_METAL4)
        FetchContent_Declare(metal_cpp
                GIT_REPOSITORY ${AZOTH_METAL_CPP_REPOSITORY}
                GIT_TAG ${AZOTH_RHI_METAL_CPP_TAG}
        )
        FetchContent_MakeAvailable(metal_cpp)

        if(NOT TARGET metal_cpp)
            add_library(metal_cpp INTERFACE)
            target_link_libraries(metal_cpp INTERFACE
                    "-framework Foundation"
                    "-framework Metal"
                    "-framework QuartzCore"
            )
        endif()
        list(APPEND AZOTH_RHI_BUNDLED_TARGETS metal_cpp)
        list(APPEND AZOTH_RHI_BUNDLED_INCLUDE_DIRS "${metal_cpp_SOURCE_DIR}/")
        azoth_rhi_isolate_includes(metal_cpp "${metal_cpp_SOURCE_DIR}")
    endif()
endmacro()

function(azoth_rhi_install_dependencies)
    if(AZOTH_RHI_BUNDLED_TARGETS)
        install(TARGETS ${AZOTH_RHI_BUNDLED_TARGETS}
                EXPORT AzothRHITargets
                ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
                LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
                RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
        )
    endif()

    foreach(dir IN LISTS AZOTH_RHI_BUNDLED_INCLUDE_DIRS)
        if(EXISTS "${dir}")
            install(DIRECTORY "${dir}"
                    DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}/${AZOTH_RHI_NATIVE_INCLUDE_SUBDIR}"
                    FILES_MATCHING
                    PATTERN "*.h"
                    PATTERN "*.hpp"
                    PATTERN "*.inl"
                    PATTERN ".git" EXCLUDE
                    PATTERN ".github" EXCLUDE
                    PATTERN "CMakeFiles" EXCLUDE
            )
        endif()
    endforeach()
endfunction()
