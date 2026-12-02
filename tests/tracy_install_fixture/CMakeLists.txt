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

cmake_minimum_required(VERSION 4.3)
project(azoth_rhi_tracy_install_fixture NONE)

include("${AZOTH_RHI_CMAKE_DIR}/azoth_rhi_profiling.cmake")

set(AZOTH_RHI_TRACY_TARGET Tracy::TracyClient)
if(AZOTH_FIXTURE_CASE STREQUAL "host")
    add_library(host_tracy INTERFACE)
    set(AZOTH_RHI_TRACY_TARGET host_tracy)
elseif(AZOTH_FIXTURE_CASE STREQUAL "package")
    add_library(Tracy::TracyClient INTERFACE IMPORTED)
    set(Tracy_VERSION 0.15.0)
elseif(AZOTH_FIXTURE_CASE STREQUAL "package_versionless")
    add_library(Tracy::TracyClient INTERFACE IMPORTED)
elseif(AZOTH_FIXTURE_CASE STREQUAL "source_tree")
    add_library(TracyClient INTERFACE)
    add_library(Tracy::TracyClient ALIAS TracyClient)
    set_target_properties(TracyClient PROPERTIES VERSION 0.15.0)
elseif(AZOTH_FIXTURE_CASE STREQUAL "source_tree_versionless")
    add_library(TracyClient INTERFACE)
    add_library(Tracy::TracyClient ALIAS TracyClient)
else()
    message(FATAL_ERROR "tracy_install_fixture: unknown AZOTH_FIXTURE_CASE '${AZOTH_FIXTURE_CASE}'.")
endif()

azoth_rhi_tracy_install_version(_version)
if(NOT "${_version}" STREQUAL "${AZOTH_FIXTURE_EXPECT}")
    message(FATAL_ERROR "tracy_install_fixture ${AZOTH_FIXTURE_CASE}: got version '${_version}', wanted '${AZOTH_FIXTURE_EXPECT}'.")
endif()
