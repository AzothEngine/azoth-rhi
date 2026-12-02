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

include(FetchContent)

azoth_library_pin(lib/pins/benchmark.cmake _azoth_rhi_pin)
include("${_azoth_rhi_pin}")
azoth_library_pin(lib/pins/pinned_version.cmake _azoth_rhi_pin)
include("${_azoth_rhi_pin}")
azoth_library_dependency(core AzothCore azoth::core)

set(AZOTH_RHI_BENCHMARK_TAG "${AZOTH_BENCHMARK_TAG}" CACHE STRING "Google Benchmark version")
mark_as_advanced(AZOTH_RHI_BENCHMARK_TAG)

# Its suite needs GoogleTest. Its install rules would reach this project's export set.
set(BENCHMARK_ENABLE_TESTING OFF CACHE BOOL "" FORCE)
set(BENCHMARK_ENABLE_INSTALL OFF CACHE BOOL "" FORCE)

# A new warning in code this project does not own must not fail the build.
set(BENCHMARK_ENABLE_WERROR OFF CACHE BOOL "" FORCE)

azoth_pinned_find_args(_azoth_rhi_benchmark_pinned "${AZOTH_RHI_BENCHMARK_TAG}")
set(_azoth_rhi_benchmark_find "")
if(_azoth_rhi_benchmark_pinned)
    set(_azoth_rhi_benchmark_find FIND_PACKAGE_ARGS ${_azoth_rhi_benchmark_pinned} NAMES benchmark)
endif()
FetchContent_Declare(googlebenchmark
        GIT_REPOSITORY ${AZOTH_BENCHMARK_REPOSITORY}
        GIT_TAG ${AZOTH_RHI_BENCHMARK_TAG}
        GIT_SHALLOW TRUE
        ${_azoth_rhi_benchmark_find}
)
FetchContent_MakeAvailable(googlebenchmark)

add_library(rhi_bench_support STATIC
        shared/options.cpp
        shared/options.hpp
        shared/pass_plan.cpp
        shared/pass_plan.hpp
        shared/shapes.hpp
        shared/spread_gate.cpp
        shared/spread_gate.hpp)
add_library(azoth::rhi-bench-support ALIAS rhi_bench_support)

# Each benchmark owns its main. Do not link benchmark_main.
target_link_libraries(rhi_bench_support PUBLIC azoth::rhi benchmark::benchmark)
target_include_directories(rhi_bench_support PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_features(rhi_bench_support PUBLIC cxx_std_23)
set_target_properties(rhi_bench_support PROPERTIES FOLDER benchmarks)

# Stage the Windows runtime for every benchmark.
function(azoth_rhi_add_benchmark target)
    add_executable(${target} ${ARGN})
    azoth_rhi_use_tracy_lifetime(${target})
    target_link_libraries(${target} PRIVATE azoth::rhi-bench-support azoth::core)
    set_target_properties(${target} PROPERTIES
            FOLDER benchmarks
            RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
    azoth_rhi_stage_test_runtime(${target})
endfunction()

azoth_rhi_add_benchmark(rhi_bench_recording recording/main.cpp)

# indirect.cpp is separate so the optimiser sees no more of it than of the RHI.
azoth_rhi_add_benchmark(rhi_bench_dispatch dispatch/main.cpp dispatch/indirect.cpp dispatch/indirect.hpp)

set(_native_delta_sources native_delta/main.cpp native_delta/native/arms.cpp
        native_delta/native/arms.hpp native_delta/native/backend_arms.hpp)

if (AZOTH_RHI_BACKEND_VULKAN)
    list(APPEND _native_delta_sources native_delta/native/vulkan_arm.cpp)
endif ()

if (AZOTH_RHI_BACKEND_METAL OR AZOTH_RHI_BACKEND_METAL4)
    list(APPEND _native_delta_sources native_delta/native/metal_arm.cpp)
endif ()

if (AZOTH_RHI_BACKEND_D3D12)
    list(APPEND _native_delta_sources native_delta/native/d3d12_arm.cpp)
endif ()

azoth_rhi_add_benchmark(rhi_bench_native_delta ${_native_delta_sources})

if (AZOTH_RHI_BACKEND_VULKAN)
    target_link_libraries(rhi_bench_native_delta PRIVATE azoth::rhi-native-vulkan)
    target_compile_definitions(rhi_bench_native_delta PRIVATE AZOTH_RHI_BENCH_VULKAN)
endif ()

if (AZOTH_RHI_BACKEND_METAL OR AZOTH_RHI_BACKEND_METAL4)
    target_link_libraries(rhi_bench_native_delta PRIVATE metal_cpp)
    target_compile_definitions(rhi_bench_native_delta PRIVATE AZOTH_RHI_BENCH_METAL)

    if (AZOTH_RHI_BACKEND_METAL)
        target_compile_definitions(rhi_bench_native_delta PRIVATE AZOTH_RHI_BENCH_METAL3)
    endif ()

    if (AZOTH_RHI_BACKEND_METAL4)
        target_compile_definitions(rhi_bench_native_delta PRIVATE AZOTH_RHI_BENCH_METAL4)
    endif ()
endif ()

if (AZOTH_RHI_BACKEND_D3D12)
    target_link_libraries(rhi_bench_native_delta PRIVATE d3d12)
    target_compile_definitions(rhi_bench_native_delta PRIVATE AZOTH_RHI_BENCH_D3D12)
endif ()

if (AZOTH_RHI_BUILD_TESTS)
    add_test(NAME benchmark_recording_smoke
            COMMAND rhi_bench_recording null --commands 5000 --warmup 0 --benchmark_dry_run)
    set_tests_properties(benchmark_recording_smoke PROPERTIES LABELS benchmark)

    # The native arm has no Null backend. This only checks that the harness runs and skips.
    add_test(NAME benchmark_native_delta_smoke
            COMMAND rhi_bench_native_delta null --commands 5000 --warmup 0 --benchmark_dry_run)
    set_tests_properties(benchmark_native_delta_smoke PROPERTIES LABELS benchmark)

    add_test(NAME benchmark_dispatch_smoke
            COMMAND rhi_bench_dispatch --commands 5000 --warmup 0 --validation off --benchmark_dry_run)
    set_tests_properties(benchmark_dispatch_smoke PROPERTIES LABELS benchmark)
endif ()
