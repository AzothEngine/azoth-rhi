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

add_executable(rhi_adoption
        ../standalone_main.cpp
        native/adoption_test.cpp
        native/export_surface_test.cpp)

target_link_libraries(rhi_adoption PRIVATE azoth::rhi azoth::rhi-test GTest::gtest)
azoth_rhi_use_tracy_lifetime(rhi_adoption)
set_target_properties(rhi_adoption PROPERTIES FOLDER tests)

# This target does not use azoth_rhi_add_gtest_suite and stages its runtime itself.
azoth_rhi_stage_test_runtime(rhi_adoption)

# Public headers do not say which backends compiled.
if (TARGET azoth::rhi-native-vulkan)
    target_link_libraries(rhi_adoption PRIVATE azoth::rhi-native-vulkan)
    target_include_directories(rhi_adoption PRIVATE ${AZOTH_RHI_SOURCE_DIR})

    # Matches the backend. Calls return a ResultValue instead of throwing.
    target_compile_definitions(rhi_adoption PRIVATE AZOTH_RHI_TEST_ADOPTION_VULKAN VULKAN_HPP_NO_EXCEPTIONS)
endif ()

if (AZOTH_RHI_BACKEND_METAL OR AZOTH_RHI_BACKEND_METAL4)
    target_link_libraries(rhi_adoption PRIVATE azoth::rhi-native-metal)
    target_compile_definitions(rhi_adoption PRIVATE AZOTH_RHI_TEST_ADOPTION_METAL)

    if (AZOTH_RHI_BACKEND_METAL)
        target_compile_definitions(rhi_adoption PRIVATE AZOTH_RHI_TEST_ADOPTION_METAL3)
    endif ()

    if (AZOTH_RHI_BACKEND_METAL4)
        target_compile_definitions(rhi_adoption PRIVATE AZOTH_RHI_TEST_ADOPTION_METAL4)
    endif ()
endif ()

if (AZOTH_RHI_BACKEND_D3D12)
    target_compile_definitions(rhi_adoption PRIVATE AZOTH_RHI_TEST_ADOPTION_D3D12)
endif ()

# Discover per case so a backend with no driver skips only its own cases.
azoth_rhi_discover_tests(rhi_adoption
        DISCOVERY_MODE PRE_TEST
        PROPERTIES LABELS conformance
)
