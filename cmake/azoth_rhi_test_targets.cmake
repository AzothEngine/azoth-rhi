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

# IDE targets that run CTest by label from the build root.

include_guard(GLOBAL)

if(NOT AZOTH_RHI_BUILD_TESTS)
    return()
endif()

include(ProcessorCount)
ProcessorCount(_azoth_rhi_ctest_jobs)
if(_azoth_rhi_ctest_jobs EQUAL 0)
    set(_azoth_rhi_ctest_jobs 1)
endif()

function(_azoth_rhi_add_ctest_target target_name label)
    set(_args --output-on-failure -j ${_azoth_rhi_ctest_jobs})

    if(CMAKE_CONFIGURATION_TYPES)
        list(APPEND _args -C $<CONFIG>)
    endif()

    if(label)
        list(APPEND _args -L ${label})
        set(_comment "Running ctest label ${label}")
    else()
        set(_comment "Running every ctest test")
    endif()

    add_custom_target(${target_name}
            COMMAND ${CMAKE_CTEST_COMMAND} ${_args}
            WORKING_DIRECTORY ${CMAKE_BINARY_DIR}
            USES_TERMINAL
            COMMENT ${_comment}
    )
endfunction()

if(AZOTH_RHI_BUILD_UNIT_TESTS)
    _azoth_rhi_add_ctest_target(rhi_ctest_unit unit)
endif()

if(AZOTH_RHI_BUILD_RIGOROUS_TESTS)
    _azoth_rhi_add_ctest_target(rhi_ctest_conformance conformance)
    _azoth_rhi_add_ctest_target(rhi_ctest_rigorous rigorous)

    if(AZOTH_RHI_BUILD_STRESS_TESTS)
        _azoth_rhi_add_ctest_target(rhi_ctest_stress stress)
    endif()
endif()

_azoth_rhi_add_ctest_target(rhi_ctest_all "")
