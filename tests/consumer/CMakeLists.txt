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

# Builds against the installed SDK to catch missing headers and link dependencies.
cmake_minimum_required(VERSION 4.3)
project(AzothRHIConsumer LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(AzothRHI REQUIRED)

# Links only the backend SDK to catch headers it would otherwise get from azoth::rhi.
add_executable(consumer_backend out_of_tree_backend.cpp)
target_link_libraries(consumer_backend PRIVATE azoth::rhi-backend-sdk)
if(WIN32)
    add_custom_command(TARGET consumer_backend POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E
            $<IF:$<BOOL:$<TARGET_RUNTIME_DLLS:consumer_backend>>,copy_if_different,true>
            "$<TARGET_RUNTIME_DLLS:consumer_backend>" "$<TARGET_FILE_DIR:consumer_backend>"
            COMMAND_EXPAND_LISTS
            VERBATIM
    )
endif()

add_library(consumer_module MODULE out_of_tree_module.cpp)
target_link_libraries(consumer_module PRIVATE azoth::rhi-module-sdk)
set_target_properties(consumer_module PROPERTIES PREFIX "" CXX_VISIBILITY_PRESET hidden)
# The engine link check reads this map to tell where the module's writable data came from.
if(APPLE)
    target_link_options(consumer_module PRIVATE "LINKER:-map,${CMAKE_CURRENT_BINARY_DIR}/consumer_module.map")
elseif(UNIX AND NOT CYGWIN)
    target_link_options(consumer_module PRIVATE "LINKER:-Map=${CMAKE_CURRENT_BINARY_DIR}/consumer_module.map")
endif()

# The installed helper runs the installed check after its link.
azoth_rhi_add_backend_module(consumer_helper_module SOURCES out_of_tree_module.cpp)
