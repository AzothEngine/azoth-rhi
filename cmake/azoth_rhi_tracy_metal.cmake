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

# The bridge definitions this build carries. Code reading the bridge's header compiles with the same list.
function(azoth_rhi_tracy_metal_definitions out_var)
    set(_definitions "")
    if(AZOTH_RHI_TRACY_ENABLED)
        foreach(backend METAL METAL4)
            if(AZOTH_RHI_BACKEND_${backend})
                list(APPEND _definitions AZOTH_RHI_TRACY_${backend})
            endif()
        endforeach()
    endif()
    set(${out_var} ${_definitions} PARENT_SCOPE)
endfunction()

# Tracy's Metal headers need ARC and stay out of unity batches.
function(azoth_rhi_configure_tracy_metal target)
    azoth_rhi_tracy_metal_definitions(_definitions)
    foreach(_definition IN LISTS _definitions)
        string(REPLACE "AZOTH_RHI_TRACY_" "" _stem "${_definition}")
        string(TOLOWER "${_stem}" _stem)
        target_compile_definitions(${target} PRIVATE ${_definition})
        set_source_files_properties("${AZOTH_RHI_SOURCE_DIR}/host/tracy_${_stem}.mm"
                TARGET_DIRECTORY ${target} PROPERTIES COMPILE_OPTIONS "-fobjc-arc" SKIP_UNITY_BUILD_INCLUSION ON)
    endforeach()
endfunction()
