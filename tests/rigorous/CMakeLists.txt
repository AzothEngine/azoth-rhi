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


azoth_rhi_add_header_self_containment_library(rhi_header_self_containment)

azoth_rhi_add_conformance_suite(rhi_conformance
        EXTRA_SOURCES ../conformance/shaders/sampler_lod_bias_shaders.hpp
        LABEL conformance)
target_link_libraries(rhi_conformance PRIVATE rhi_header_self_containment)

# The resampler needs slangc to compile its shaders.
get_target_property(_azoth_rhi_has_resampler azoth::rhi AZOTH_RHI_HAS_RESAMPLER)
if (_azoth_rhi_has_resampler)
    azoth_rhi_collect_test_sources(utils _utils_sources)
    azoth_rhi_prefix_test_sources("../" "${_utils_sources}" _utils_prefixed)

    azoth_rhi_add_gtest_suite(rhi_utils
            SOURCES ${_utils_prefixed}
            LABEL conformance
            LINK_LIBRARIES azoth::rhi)
endif ()

# Every bundled backend runs the same portable contract with Null as a reference.
azoth_rhi_add_rigorous_suite(rhi_rigorous_contract
        MODULE campaign
        LABEL rigorous
        TIMEOUT 600)

# eDeveloper adds resource state and handle liveness and descriptor epoch checks to eReleaseLight.
include(azoth_rhi_test_options)

azoth_rhi_collect_test_sources(rigorous/validation _validation_sources)
azoth_rhi_prefix_test_sources("../" "${_validation_sources}" _validation_prefixed)

foreach (_mode eDeveloper eReleaseLight eOff)
    string(TOLOWER "${_mode}" _mode_suffix)
    set(_target rhi_rigorous_validation_${_mode_suffix})

    azoth_rhi_add_rigorous_suite(${_target}
            SOURCES ${_validation_prefixed}
            LABEL rigorous
            TIMEOUT 300)
    azoth_rhi_apply_validation_mode(${_target} ${_mode})
endforeach ()

if (AZOTH_RHI_BUILD_STRESS_TESTS)
    azoth_rhi_add_rigorous_suite(rhi_rigorous_stress
            MODULE stress
            LABEL stress
            TIMEOUT 1800)
endif ()
