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

# Generates core/version_numbers.hpp from AZOTH_RHI_BUILD_VERSION.
function(azoth_rhi_generate_version_header out_dir)
    string(REPLACE "." ";" _parts "${AZOTH_RHI_BUILD_VERSION}")
    list(GET _parts 0 AZOTH_RHI_VERSION_MAJOR)
    list(GET _parts 1 AZOTH_RHI_VERSION_MINOR)
    list(GET _parts 2 AZOTH_RHI_VERSION_PATCH)

    configure_file(
            "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/in/version_numbers.hpp.in"
            "${out_dir}/azoth/rhi/core/version_numbers.hpp"
            @ONLY
    )

    message(STATUS "AzothRHI: version ${AZOTH_RHI_BUILD_VERSION}")
endfunction()
