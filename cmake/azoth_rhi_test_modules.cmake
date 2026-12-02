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

# List each tests/unit directory here and in the order list. Wire suites with their own flags by hand.

set(AZOTH_RHI_UNIT_MODULE_core rhi_unit_core)
set(AZOTH_RHI_UNIT_MODULE_detail rhi_unit_detail)
set(AZOTH_RHI_UNIT_MODULE_api rhi_unit_api)
set(AZOTH_RHI_UNIT_MODULE_builders rhi_unit_builders)
set(AZOTH_RHI_UNIT_MODULE_device rhi_unit_device)
set(AZOTH_RHI_UNIT_MODULE_resources rhi_unit_resources)
set(AZOTH_RHI_UNIT_MODULE_descriptors rhi_unit_descriptors)
set(AZOTH_RHI_UNIT_MODULE_pipeline rhi_unit_pipeline)
set(AZOTH_RHI_UNIT_MODULE_sync rhi_unit_sync)
set(AZOTH_RHI_UNIT_MODULE_command rhi_unit_command)
set(AZOTH_RHI_UNIT_MODULE_swapchain rhi_unit_swapchain)
set(AZOTH_RHI_UNIT_MODULE_allocator rhi_unit_allocator)
set(AZOTH_RHI_UNIT_MODULE_profiler rhi_unit_profiler)
set(AZOTH_RHI_UNIT_MODULE_unique rhi_unit_unique)
set(AZOTH_RHI_UNIT_MODULE_validation rhi_unit_validation)

set(AZOTH_RHI_UNIT_MODULE_ORDER
        core
        detail
        api
        builders
        device
        resources
        descriptors
        pipeline
        sync
        command
        swapchain
        allocator
        profiler
        unique
        validation
)
