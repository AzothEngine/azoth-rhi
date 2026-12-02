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

# Source scans run when inputs change (by stamp) and as CTest cases.

set(_azoth_rhi_gate_dirs
        AZOTH_RHI_CMAKE_DIR
        AZOTH_RHI_INCLUDE_DIR
        AZOTH_RHI_SOURCE_DIR
        AZOTH_RHI_TESTS_DIR
        AZOTH_RHI_BENCHMARKS_DIR
)
foreach(_dir IN LISTS _azoth_rhi_gate_dirs)
    if(NOT DEFINED ${_dir})
        message(FATAL_ERROR "azoth_rhi_source_gates: ${_dir} is not set, call azoth_rhi_layout before including this module.")
    endif()
endforeach()

set(_azoth_rhi_gate_globs)
foreach(_root IN ITEMS "${AZOTH_RHI_INCLUDE_DIR}" "${AZOTH_RHI_SOURCE_DIR}" "${AZOTH_RHI_TESTS_DIR}" "${AZOTH_RHI_BENCHMARKS_DIR}")
    foreach(_ext hpp h hh cpp cc cxx mm inl ipp)
        list(APPEND _azoth_rhi_gate_globs "${_root}/*.${_ext}")
    endforeach()
endforeach()

# Every gate depends on all scan roots so widening a scan cannot leave a stale stamp.
file(GLOB_RECURSE AZOTH_RHI_GATE_INPUTS CONFIGURE_DEPENDS ${_azoth_rhi_gate_globs})

set(AZOTH_RHI_GATE_ARGS
        "-DAZOTH_RHI_INCLUDE_DIR=${AZOTH_RHI_INCLUDE_DIR}"
        "-DAZOTH_RHI_SOURCE_DIR=${AZOTH_RHI_SOURCE_DIR}"
        "-DAZOTH_RHI_TESTS_DIR=${AZOTH_RHI_TESTS_DIR}"
        "-DAZOTH_RHI_BENCHMARKS_DIR=${AZOTH_RHI_BENCHMARKS_DIR}"
)

function(azoth_rhi_add_source_gate stem test_name comment)
    set(_script "${AZOTH_RHI_CMAKE_DIR}/azoth_rhi_${stem}.cmake")
    set(_stamp "${CMAKE_CURRENT_BINARY_DIR}/gates/${stem}.stamp")

    if(NOT EXISTS "${_script}")
        message(FATAL_ERROR "azoth_rhi_add_source_gate(${stem}): no such script: ${_script}")
    endif()

    file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/gates")

    add_custom_command(OUTPUT "${_stamp}"
            COMMAND ${CMAKE_COMMAND} ${AZOTH_RHI_GATE_ARGS} -P "${_script}"
            COMMAND ${CMAKE_COMMAND} -E touch "${_stamp}"
            DEPENDS ${AZOTH_RHI_GATE_INPUTS} "${_script}"
            COMMENT "${comment}"
            VERBATIM
    )

    add_custom_target(azoth_rhi_${stem} ALL DEPENDS "${_stamp}")

    # Run the script itself so CTest reports the violations.
    if(AZOTH_RHI_BUILD_TESTS)
        add_test(NAME ${test_name}
                COMMAND ${CMAKE_COMMAND} ${AZOTH_RHI_GATE_ARGS} -P "${_script}"
        )
        set_tests_properties(${test_name} PROPERTIES LABELS conformance)
    endif()
endfunction()
