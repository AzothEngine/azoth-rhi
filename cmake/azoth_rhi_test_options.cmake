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

# AZOTH_RHI_TEST_VALIDATION_MODE rebuilds the same suites in another validation mode.

include_guard(GLOBAL)

set(AZOTH_RHI_TEST_VALIDATION_MODES eOff eReleaseLight eDeveloper eCapture)

# eDeveloper matches the fixture default. Suites may override this build-wide mode.
set(AZOTH_RHI_TEST_VALIDATION_MODE "eDeveloper" CACHE STRING "validation_mode every test suite is built for unless it asks for its own")
set_property(CACHE AZOTH_RHI_TEST_VALIDATION_MODE PROPERTY STRINGS ${AZOTH_RHI_TEST_VALIDATION_MODES})

function(azoth_rhi_apply_validation_mode target mode)
    if(NOT TARGET ${target})
        message(FATAL_ERROR "azoth_rhi_apply_validation_mode: no such target: ${target}")
    endif()

    if(NOT mode IN_LIST AZOTH_RHI_TEST_VALIDATION_MODES)
        message(FATAL_ERROR "azoth_rhi_apply_validation_mode(${target}): ${mode} is not a validation_mode enumerator.")
    endif()

    # The last call wins. It removes earlier mode definitions.
    get_target_property(_existing ${target} COMPILE_DEFINITIONS)
    if(_existing)
        list(FILTER _existing EXCLUDE REGEX "^AZOTH_RHI_TEST_(VALIDATION_MODE|CONFIGURATION_NAME)=")
        set_target_properties(${target} PROPERTIES COMPILE_DEFINITIONS "${_existing}")
    endif()

    target_compile_definitions(${target} PRIVATE
            AZOTH_RHI_TEST_VALIDATION_MODE=${mode}
            AZOTH_RHI_TEST_CONFIGURATION_NAME="validation-${mode}"
    )
endfunction()
