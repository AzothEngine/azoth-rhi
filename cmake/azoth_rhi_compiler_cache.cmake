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

# Caches compiles when a launcher is found. A launcher the caller set wins.

option(AZOTH_RHI_COMPILER_CACHE "Route compiles through ccache or sccache when one is installed" ON)

function(azoth_rhi_apply_compiler_cache)
    if(NOT AZOTH_RHI_COMPILER_CACHE)
        return()
    endif()

    # Skip MSVC: a cached object does not restore /Zi's shared PDB.
    if(MSVC)
        return()
    endif()

    find_program(AZOTH_RHI_COMPILER_CACHE_PROGRAM NAMES ccache sccache)

    # Keep a caller's launcher. On reconfigure ours is already set.
    if(CMAKE_CXX_COMPILER_LAUNCHER AND NOT CMAKE_CXX_COMPILER_LAUNCHER STREQUAL "${AZOTH_RHI_COMPILER_CACHE_PROGRAM}")
        message(STATUS "AzothRHI: using CMAKE_CXX_COMPILER_LAUNCHER=${CMAKE_CXX_COMPILER_LAUNCHER}")
        return()
    endif()

    if(NOT AZOTH_RHI_COMPILER_CACHE_PROGRAM)
        return()
    endif()

    set(CMAKE_CXX_COMPILER_LAUNCHER "${AZOTH_RHI_COMPILER_CACHE_PROGRAM}" CACHE STRING "Program compiles are routed through" FORCE)
    message(STATUS "AzothRHI: compiler cache ${AZOTH_RHI_COMPILER_CACHE_PROGRAM}")
endfunction()
