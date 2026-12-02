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

set(AZOTH_RHI_FETCH_SLANG ON CACHE BOOL "Fetch a prebuilt Slang when the host has none")

# Use Slang's prebuilt release instead of building its compiler.
macro(azoth_rhi_provide_slang)
    # The pin lives beside the rhi sources. The engine reads the same file.
    azoth_library_pin(lib/src/rhi/slang.cmake _azoth_rhi_pin)
    include("${_azoth_rhi_pin}")
    azoth_library_pin(lib/pins/pinned_version.cmake _azoth_rhi_pin)
    include("${_azoth_rhi_pin}")
    set(AZOTH_RHI_SLANG_TAG "${AZOTH_SLANG_PIN}" CACHE STRING "Slang release fetched when the host has no Slang")
    mark_as_advanced(AZOTH_RHI_SLANG_TAG)

    azoth_pinned_find_args(_azoth_rhi_slang_pinned "${AZOTH_RHI_SLANG_TAG}")
    if(_azoth_rhi_slang_pinned)
        find_package(slang ${_azoth_rhi_slang_pinned} QUIET CONFIG)
    endif()

    if(NOT slang_FOUND AND AZOTH_RHI_FETCH_SLANG)
        # Use the compiler target so MSVC cross builds fetch Slang binaries that link.
        set(_slang_processor "${CMAKE_SYSTEM_PROCESSOR}")
        if(CMAKE_CXX_COMPILER_ARCHITECTURE_ID)
            set(_slang_processor "${CMAKE_CXX_COMPILER_ARCHITECTURE_ID}")
        endif()

        set(_slang_arch "")
        if(_slang_processor MATCHES "^(aarch64|arm64|ARM64)$")
            set(_slang_arch "aarch64")
        elseif(_slang_processor MATCHES "^(x86_64|AMD64|amd64|x64)$")
            set(_slang_arch "x86_64")
        endif()

        set(_slang_os "")
        if(WIN32)
            set(_slang_os "windows")
        elseif(APPLE)
            set(_slang_os "macos")
        elseif(UNIX)
            set(_slang_os "linux")
        endif()

        if(_slang_os STREQUAL "" OR _slang_arch STREQUAL "")
            message(STATUS "AzothRHI: no prebuilt Slang for ${CMAKE_SYSTEM_NAME} ${CMAKE_SYSTEM_PROCESSOR}")
        else()
            message(STATUS "AzothRHI: no Slang found, fetching ${AZOTH_RHI_SLANG_TAG} for ${_slang_os}-${_slang_arch}")
            include(FetchContent)

            set(_slang_hash "")
            if(_slang_os STREQUAL "macos" AND _slang_arch STREQUAL "aarch64" AND AZOTH_RHI_SLANG_TAG STREQUAL AZOTH_SLANG_PIN)
                set(_slang_hash URL_HASH SHA256=${AZOTH_SLANG_MACOS_AARCH64_SHA256})
            endif()
            FetchContent_Declare(slang_prebuilt
                    URL https://github.com/shader-slang/slang/releases/download/v${AZOTH_RHI_SLANG_TAG}/slang-${AZOTH_RHI_SLANG_TAG}-${_slang_os}-${_slang_arch}.${AZOTH_SLANG_ARCHIVE_EXTENSION}
                    ${_slang_hash}
            )
            FetchContent_MakeAvailable(slang_prebuilt)

            # Search only this archive so an installed SDK cannot mask a missing package config.
            find_package(slang QUIET CONFIG
                    # Explicit paths so an unexpected layout reaches the warning below.
                    PATHS
                    ${slang_prebuilt_SOURCE_DIR}/cmake
                    ${slang_prebuilt_SOURCE_DIR}/lib/cmake/slang
                    NO_DEFAULT_PATH)

            if(NOT slang_FOUND)
                message(FATAL_ERROR "AzothRHI: fetched Slang ${AZOTH_RHI_SLANG_TAG} but found no package config under "
                        "${slang_prebuilt_SOURCE_DIR}")
            endif()
        endif()

        unset(_slang_os)
        unset(_slang_arch)
        unset(_slang_hash)
    endif()

    # The headers and slangc come from the resolved package alone. What an older configure's own search cached must not win.
    unset(AZOTH_RHI_SLANG_INCLUDE_DIR CACHE)
    get_property(_azoth_rhi_slangc_help CACHE AZOTH_RHI_SLANGC PROPERTY HELPSTRING)
    string(FIND "${_azoth_rhi_slangc_help}" "The Slang ahead-of-time compiler used to build" _azoth_rhi_slangc_searched)
    if(_azoth_rhi_slangc_searched EQUAL 0)
        unset(AZOTH_RHI_SLANGC CACHE)
    endif()
    unset(AZOTH_RHI_SLANGC)
    # find_program skips its search while this holds any value but NOTFOUND. An empty string counts.
    unset(_azoth_rhi_slangc_found)
    if(slang_FOUND AND TARGET slang::slang)
        # Makes <slang.h> work for both the system slang/ and archive include/ layouts.
        get_target_property(_azoth_rhi_slang_includes slang::slang INTERFACE_INCLUDE_DIRECTORIES)
        foreach(_azoth_rhi_slang_include IN LISTS _azoth_rhi_slang_includes)
            if(NOT EXISTS "${_azoth_rhi_slang_include}/slang.h" AND EXISTS "${_azoth_rhi_slang_include}/slang/slang.h")
                target_include_directories(slang::slang INTERFACE "${_azoth_rhi_slang_include}/slang")
            endif()
        endforeach()

        if(TARGET slang::slangc)
            get_target_property(_azoth_rhi_slang_config slang::slangc IMPORTED_CONFIGURATIONS)
            list(GET _azoth_rhi_slang_config 0 _azoth_rhi_slang_config)
            get_target_property(_azoth_rhi_slangc_found slang::slangc IMPORTED_LOCATION_${_azoth_rhi_slang_config})
        else()
            get_target_property(_azoth_rhi_slang_config slang::slang IMPORTED_CONFIGURATIONS)
            list(GET _azoth_rhi_slang_config 0 _azoth_rhi_slang_config)
            get_target_property(_azoth_rhi_slang_library slang::slang IMPORTED_LOCATION_${_azoth_rhi_slang_config})
            get_filename_component(_azoth_rhi_slang_library_dir "${_azoth_rhi_slang_library}" DIRECTORY)
            find_program(_azoth_rhi_slangc_found NAMES slangc
                    PATHS "${_azoth_rhi_slang_library_dir}" "${_azoth_rhi_slang_library_dir}/../bin"
                    NO_DEFAULT_PATH NO_CACHE)
        endif()
        if(NOT AZOTH_RHI_SLANGC AND (NOT _azoth_rhi_slangc_found OR NOT EXISTS "${_azoth_rhi_slangc_found}"))
            message(FATAL_ERROR "AzothRHI: Slang ${slang_VERSION} from ${slang_DIR} has no slangc beside it")
        endif()
    endif()

    if(AZOTH_RHI_SLANGC)
        # A developer override. It skips the package's own slangc but says what it reports.
        get_property(_azoth_rhi_slangc_reported GLOBAL PROPERTY _AZOTH_RHI_SLANGC_REPORTED)
        if(NOT _azoth_rhi_slangc_reported)
            set_property(GLOBAL PROPERTY _AZOTH_RHI_SLANGC_REPORTED ON)
            execute_process(COMMAND "${AZOTH_RHI_SLANGC}" -v
                    OUTPUT_VARIABLE _azoth_rhi_slangc_version ERROR_VARIABLE _azoth_rhi_slangc_version)
            string(STRIP "${_azoth_rhi_slangc_version}" _azoth_rhi_slangc_version)
            message(STATUS "AzothRHI: slangc override ${AZOTH_RHI_SLANGC} (${_azoth_rhi_slangc_version}, pin ${AZOTH_RHI_SLANG_TAG})")
        endif()
    elseif(_azoth_rhi_slangc_found)
        set(AZOTH_RHI_SLANGC "${_azoth_rhi_slangc_found}")
    endif()
endmacro()
