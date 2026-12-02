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


include(azoth_rhi_test_modules)

foreach (_module IN LISTS AZOTH_RHI_UNIT_MODULE_ORDER)
    set(_exclude_var AZOTH_RHI_UNIT_MODULE_${_module}_EXCLUDE)
    set(_module_args "")
    if (DEFINED ${_exclude_var})
        list(APPEND _module_args EXCLUDE ${${_exclude_var}})
    endif ()

    azoth_rhi_add_unit_module(
            TARGET ${AZOTH_RHI_UNIT_MODULE_${_module}}
            MODULE ${_module}
            LABEL unit
            ${_module_args})
endforeach ()

# Only validation tests include src/ for decorator internals. Backend consumers use azoth::rhi-backend-sdk.
target_include_directories(${AZOTH_RHI_UNIT_MODULE_validation} PRIVATE ${AZOTH_RHI_SOURCE_DIR})

# harness/native_zones.hpp reads Metal zone state so its users need src/ and the bridge definitions.
add_library(rhi_test_native_zones INTERFACE)
target_include_directories(rhi_test_native_zones INTERFACE ${AZOTH_RHI_SOURCE_DIR})
azoth_rhi_tracy_metal_definitions(_azoth_rhi_tracy_metal_definitions)
target_compile_definitions(rhi_test_native_zones INTERFACE ${_azoth_rhi_tracy_metal_definitions})
foreach (_backend IN ITEMS METAL METAL4)
    if (AZOTH_RHI_BACKEND_${_backend})
        target_compile_definitions(rhi_test_native_zones INTERFACE AZOTH_RHI_BACKEND_${_backend})
    endif ()
endforeach ()

if (TARGET azoth::rhi-native-metal)
    target_link_libraries(rhi_test_native_zones INTERFACE azoth::rhi-native-metal)
endif ()
target_link_libraries(${AZOTH_RHI_UNIT_MODULE_profiler} PRIVATE rhi_test_native_zones)
target_link_libraries(${AZOTH_RHI_UNIT_MODULE_command} PRIVATE rhi_test_native_zones)

# Device tests link self-registering backends without naming them in their test code.
target_link_libraries(${AZOTH_RHI_UNIT_MODULE_device} PRIVATE rhi_test_object_backend rhi_test_static_backend)

# Build the loadable backend first and pass its location without linking it.
add_dependencies(${AZOTH_RHI_UNIT_MODULE_device} rhi_test_loadable_backend rhi_test_unversioned_module rhi_test_unstamped_module)
target_compile_definitions(${AZOTH_RHI_UNIT_MODULE_device} PRIVATE
        AZOTH_RHI_TEST_LOADABLE_MODULE_PATH="$<TARGET_FILE:rhi_test_loadable_backend>"
        AZOTH_RHI_TEST_UNVERSIONED_MODULE_PATH="$<TARGET_FILE:rhi_test_unversioned_module>"
        AZOTH_RHI_TEST_UNSTAMPED_MODULE_PATH="$<TARGET_FILE:rhi_test_unstamped_module>")
