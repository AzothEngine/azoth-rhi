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
include(FetchContent)

include("${CMAKE_CURRENT_LIST_DIR}/azoth_rhi_backends.cmake")
include("${CMAKE_CURRENT_LIST_DIR}/azoth_rhi_profiling.cmake")
include("${CMAKE_CURRENT_LIST_DIR}/azoth_rhi_version.cmake")
include("${CMAKE_CURRENT_LIST_DIR}/azoth_rhi_tracy_metal.cmake")

function(azoth_rhi_layout package_root)
    get_filename_component(package_root "${package_root}" ABSOLUTE)
    set(_include_root "${AZOTH_LIBRARY_SOURCE_ROOT}/lib/include")
    set(_source_dir "${AZOTH_LIBRARY_SOURCE_ROOT}/lib/src/rhi")
    set(_tests "${package_root}/tests")
    set(_benchmarks "${package_root}/benchmarks")
    if(NOT AZOTH_LIBRARY_SOURCE_ROOT STREQUAL package_root)
        set(_tests "${AZOTH_RHI_TESTS_DIR}")
        set(_benchmarks "${AZOTH_RHI_BENCHMARKS_DIR}")
    endif()
    set(AZOTH_RHI_CMAKE_DIR "${package_root}/cmake" PARENT_SCOPE)
    set(AZOTH_RHI_INCLUDE_ROOT "${_include_root}" PARENT_SCOPE)
    set(AZOTH_RHI_INCLUDE_DIR "${_include_root}/azoth/rhi" PARENT_SCOPE)
    set(AZOTH_RHI_SOURCE_DIR "${_source_dir}" PARENT_SCOPE)
    set(AZOTH_RHI_TESTS_DIR "${_tests}" PARENT_SCOPE)
    set(AZOTH_RHI_BENCHMARKS_DIR "${_benchmarks}" PARENT_SCOPE)
endfunction()

# A macro because the caller's directory reads its options and backend switches.
macro(azoth_rhi_declare_options)
    azoth_rhi_compute_platform_support()
    azoth_rhi_declare_backend(VULKAN "Vulkan" AZOTH_RHI_VULKAN_SUPPORTED ON)
    azoth_rhi_declare_backend(D3D12 "Direct3D 12" AZOTH_RHI_D3D12_SUPPORTED ON)
    azoth_rhi_declare_backend(METAL "Metal 3" AZOTH_RHI_METAL_SUPPORTED ON)
    azoth_rhi_declare_backend(METAL4 "Metal 4" AZOTH_RHI_METAL4_SUPPORTED ON)

    option(AZOTH_RHI_DETECT_PLATFORM_APIS "Check at configure time that each enabled backend's SDK is installed" ON)
    azoth_rhi_detect_platform_apis()

    azoth_rhi_report_backends()

    option(AZOTH_RHI_ENABLE_PROFILING "Compile in the profiler instrumentation points" ON)

    # A container that fails to allocate aborts in this mode. Explicit checks can still report eOutOfHostMemory.
    option(AZOTH_RHI_NO_EXCEPTIONS "Build a library that neither throws nor requires exceptions, for hosts compiled with -fno-exceptions" OFF)

    azoth_rhi_declare_profiling()
    azoth_rhi_report_profiling()

    # ImGui is optional. cmake/azoth_rhi_imgui.cmake supplies it.
    option(AZOTH_RHI_BUILD_IMGUI "Build azoth::rhi-imgui, the Dear ImGui renderer" OFF)

    # Native APIs first. Apple tries Metal 4 if built and falls back to Metal 3 on unsupported hardware.
    if(APPLE AND AZOTH_RHI_BACKEND_METAL4)
        set(_azoth_rhi_default_backend "metal4")
    elseif(APPLE)
        set(_azoth_rhi_default_backend "metal")
    elseif(WIN32)
        set(_azoth_rhi_default_backend "d3d12")
    else()
        set(_azoth_rhi_default_backend "vulkan")
    endif()

    # The AZOTH_RHI_BACKEND environment variable still wins at runtime in a development core (AZOTH_CORE_DEV_BUILD).
    set(AZOTH_RHI_DEFAULT_BACKEND "${_azoth_rhi_default_backend}" CACHE STRING "Backend chosen when nothing overrides it at runtime")

    set_property(CACHE AZOTH_RHI_DEFAULT_BACKEND PROPERTY STRINGS vulkan d3d12 metal metal4 null)

    if(NOT AZOTH_RHI_BACKEND_VULKAN AND NOT AZOTH_RHI_BACKEND_D3D12
            AND NOT AZOTH_RHI_BACKEND_METAL AND NOT AZOTH_RHI_BACKEND_METAL4)
        message(STATUS "AzothRHI: no hardware backend is enabled.")
    endif()
endmacro()

# Headers of a target the package does not export are not installed.
function(azoth_rhi_unexported_headers target)
    set(AZOTH_LIBRARIES_INSTALL OFF)
    azoth_library_headers(${target} ${ARGN})
endfunction()

function(azoth_rhi_configure_library target)
    target_compile_features(${target} PUBLIC cxx_std_23)
    target_include_directories(${target} PRIVATE "${AZOTH_RHI_SOURCE_DIR}")

    # Backend macros stay private. Query available_backends at runtime.
    foreach(backend VULKAN D3D12 METAL METAL4)
        if(AZOTH_RHI_BACKEND_${backend})
            target_compile_definitions(${target} PRIVATE AZOTH_RHI_BACKEND_${backend})
        endif()
    endforeach()

    target_compile_definitions(${target} PRIVATE AZOTH_RHI_BACKEND_DEFAULT="${AZOTH_RHI_DEFAULT_BACKEND}")

    if(AZOTH_RHI_ENABLE_PROFILING)
        target_compile_definitions(${target} PUBLIC AZOTH_RHI_ENABLE_PROFILING)
    endif()

    if(AZOTH_RHI_NO_EXCEPTIONS)
        # PUBLIC so consumers match the inline container helpers and the module ABI stamp.
        target_compile_definitions(${target} PUBLIC AZOTH_RHI_NO_EXCEPTIONS)

        # PRIVATE so library sources reject throws but tests can still use exceptions.
        target_compile_options(${target} PRIVATE
                $<$<CXX_COMPILER_ID:GNU,Clang,AppleClang>:-fno-exceptions>
                $<$<CXX_COMPILER_ID:MSVC>:/EHs-c->)
    endif()

    # PRIVATE because no public class has an out of line key function. A consumer with RTTI still links.
    target_compile_options(${target} PRIVATE $<IF:$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>,/GR-,-fno-rtti>)

    if(AZOTH_RHI_BACKEND_VULKAN)
        # PRIVATE keeps Vulkan off a consumer's include path. Link requirements still forward.
        target_link_libraries(${target} PRIVATE vk::dynamic_hpp_dispatch)
        target_compile_definitions(${target} PRIVATE VULKAN_HPP_NO_TO_STRING=1)

        # Callers check .result so nothing aborts or throws. The void cast avoids -Wunused-value.
        target_compile_definitions(${target} PRIVATE VULKAN_HPP_NO_EXCEPTIONS "VULKAN_HPP_ASSERT_ON_RESULT=static_cast<void>")

        # Every call passes a dispatcher. Devices with different layer chains cannot share one default.
        target_compile_definitions(${target} PRIVATE VULKAN_HPP_NO_DEFAULT_DISPATCHER)

        # Platform entries change the DispatchLoaderDynamic layout so native consumers must match.
        if(WIN32)
            target_compile_definitions(${target} PRIVATE VK_USE_PLATFORM_WIN32_KHR NOMINMAX WIN32_LEAN_AND_MEAN)
        endif()

        if(TARGET GPUOpen::VulkanMemoryAllocator)
            target_link_libraries(${target} PRIVATE GPUOpen::VulkanMemoryAllocator)
        elseif(TARGET VulkanMemoryAllocator)
            target_link_libraries(${target} PRIVATE VulkanMemoryAllocator)
        else()
            message(FATAL_ERROR "AzothRHI: VulkanMemoryAllocator target missing")
        endif()
    endif()

    if(AZOTH_RHI_BACKEND_D3D12)
        target_link_libraries(${target} PRIVATE d3d12 dxgi dxguid)

        if(TARGET D3D12MemoryAllocator)
            target_link_libraries(${target} PRIVATE D3D12MemoryAllocator)
        elseif(TARGET GPUOpen::D3D12MemoryAllocator)
            target_link_libraries(${target} PRIVATE GPUOpen::D3D12MemoryAllocator)
        else()
            message(FATAL_ERROR "AzothRHI: D3D12MemoryAllocator target missing")
        endif()
    endif()

    if(AZOTH_RHI_BACKEND_METAL OR AZOTH_RHI_BACKEND_METAL4)
        target_link_libraries(${target} PRIVATE metal_cpp)
        # Not in unity batches: metal-cpp emits symbols only where its headers are first included.
        set_source_files_properties("${AZOTH_RHI_SOURCE_DIR}/__backends/metal_common/metal_cpp_impl.cpp"
                TARGET_DIRECTORY ${target} PROPERTIES SKIP_UNITY_BUILD_INCLUSION ON)
    endif()

    # The tag only names an SDK so check for the MTL4 headers and refuse if missing.
    if(AZOTH_RHI_BACKEND_METAL4)
        FetchContent_GetProperties(metal_cpp)
        if(NOT EXISTS "${metal_cpp_SOURCE_DIR}/Metal/MTL4Counters.hpp")
            message(FATAL_ERROR
                    "AzothRHI: MTL4 headers missing in ${metal_cpp_SOURCE_DIR}. Update AZOTH_RHI_METAL_CPP_TAG or set AZOTH_RHI_BACKEND_METAL4=OFF.")
        endif()
    endif()

    if(AZOTH_RHI_PIX)
        target_link_libraries(${target} PUBLIC ${AZOTH_RHI_PIX_TARGET})
        target_compile_definitions(${target} PUBLIC AZOTH_RHI_ENABLE_PIX)
        # Optimized events need USE_PIX. Runtime-only PIX targets may omit it.
        target_compile_definitions(${target} PRIVATE USE_PIX)
    endif()

    # Inherit TRACY_ENABLE from the client's public interface.
    if(AZOTH_RHI_TRACY_ENABLED)
        target_link_libraries(${target} PUBLIC ${AZOTH_RHI_TRACY_TARGET})
    endif()
    azoth_rhi_configure_tracy_metal(${target})
endfunction()

# Every ELF module that links the SDK exports only its entry and fails to link on an engine symbol it does not define.
function(azoth_rhi_seal_module_sdk sdk)
    if(NOT UNIX OR APPLE OR CYGWIN)
        return()
    endif()

    # Makes libstdc++'s default-visible std typeinfo local too. The unversioned entry stays visible to its refusal.
    set(_script azoth-rhi-module.exports)
    set(_built "${PROJECT_BINARY_DIR}/generated/${_script}")
    set(_installed "${CMAKE_INSTALL_LIBDIR}/cmake/AzothRHI/${_script}")
    if(NOT IS_ABSOLUTE "${CMAKE_INSTALL_LIBDIR}")
        set(_installed "$<INSTALL_PREFIX>/${_installed}")
    endif()
    file(CONFIGURE OUTPUT "${_built}" CONTENT "{\n  global: azoRhiDescribeModule*;\n  local: *;\n};\n")
    target_link_options(${sdk} INTERFACE
            "$<BUILD_INTERFACE:LINKER:--version-script=${_built}>"
            "$<INSTALL_INTERFACE:LINKER:--version-script=${_installed}>")
    set_property(TARGET ${sdk} APPEND PROPERTY INTERFACE_LINK_DEPENDS
            "$<BUILD_INTERFACE:${_built}>" "$<INSTALL_INTERFACE:${_installed}>")
    if(AZOTH_RHI_INSTALL)
        install(FILES "${_built}" DESTINATION "${CMAKE_INSTALL_LIBDIR}/cmake/AzothRHI")
    endif()

    # Clang leaves sanitizer runtimes out of a shared object. A module follows its host's sanitizer setting.
    string(TOUPPER "${AZOTH_RHI_SANITIZER}" _rhi_sanitizer)
    if((_rhi_sanitizer STREQUAL "" OR _rhi_sanitizer STREQUAL "OFF") AND (NOT DEFINED AZOTH_SANITIZE OR AZOTH_SANITIZE STREQUAL "none"))
        target_link_options(${sdk} INTERFACE "LINKER:-z,defs")
    endif()
endfunction()

function(azoth_rhi_add_sdk_targets target)
    # External backends link this installed header-only SDK surface.
    add_library(AzothRHI-backend-sdk INTERFACE)
    add_library(azoth::rhi-backend-sdk ALIAS AzothRHI-backend-sdk)
    target_link_libraries(AzothRHI-backend-sdk INTERFACE ${target})
    set_target_properties(AzothRHI-backend-sdk PROPERTIES EXPORT_NAME rhi-backend-sdk)

    # Headers only: a module stamps ABI in its own TU and calls the host through module_host.
    add_library(AzothRHI-module-sdk INTERFACE)
    add_library(azoth::rhi-module-sdk ALIAS AzothRHI-module-sdk)
    target_link_libraries(AzothRHI-module-sdk INTERFACE $<COMPILE_ONLY:AzothRHI-backend-sdk>)
    target_compile_definitions(AzothRHI-module-sdk INTERFACE AZOTH_RHI_MODULE_SDK AZOTH_CONFIG_ASSERT_HOST_HANDLER=1)
    set_target_properties(AzothRHI-module-sdk PROPERTIES EXPORT_NAME rhi-module-sdk)
    azoth_rhi_seal_module_sdk(AzothRHI-module-sdk)

    if(AZOTH_RHI_BACKEND_VULKAN)
        add_library(AzothRHI-native-vulkan INTERFACE)
        add_library(azoth::rhi-native-vulkan ALIAS AzothRHI-native-vulkan)
        target_link_libraries(AzothRHI-native-vulkan INTERFACE ${target} vk::dynamic_hpp_dispatch)
        target_compile_definitions(AzothRHI-native-vulkan INTERFACE VULKAN_HPP_NO_TO_STRING=1)

        # Match the library's Win32 dispatch-table layout for vulkan_native_device::dispatch.
        if(WIN32)
            target_compile_definitions(AzothRHI-native-vulkan INTERFACE VK_USE_PLATFORM_WIN32_KHR)
        endif()
        set_target_properties(AzothRHI-native-vulkan PROPERTIES EXPORT_NAME rhi-native-vulkan)
    endif()

    # metal_native.hpp only forward-declares MTL/MTL4. Device access needs metal-cpp.
    if(AZOTH_RHI_BACKEND_METAL OR AZOTH_RHI_BACKEND_METAL4)
        add_library(AzothRHI-native-metal INTERFACE)
        add_library(azoth::rhi-native-metal ALIAS AzothRHI-native-metal)
        target_link_libraries(AzothRHI-native-metal INTERFACE ${target} metal_cpp)
        set_target_properties(AzothRHI-native-metal PROPERTIES EXPORT_NAME rhi-native-metal)
    endif()
endfunction()
