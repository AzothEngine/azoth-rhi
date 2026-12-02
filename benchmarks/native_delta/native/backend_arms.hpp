// Copyright (c) 2026 Ian Pike.
// SPDX-License-Identifier: LicenseRef-Azoth-Public-1.0 OR LicenseRef-Azoth-Commercial
//
// Licensed under the Azoth Public License, Version 1.0 (the "License"). You may
// not use this file except in compliance with the License. You may obtain a copy
// of the License in LICENSES/LicenseRef-Azoth-Public-1.0.txt or in a LICENSE
// file at the root of the repository or package that contains this file.
//
// Unless a Commercial License covers it, copying, modifying, distributing,
// deploying, installing, or running this file, or Training an AI System on it,
// with notice of the License accepts the License as its Section 8 provides. The
// License allows noncommercial use only, requires everything built from this
// file, including trained models and their weights, to be shared under the
// License with its source, and forbids Military Use and License Washing. Text
// and data mining of this file is reserved under Section 11.5 of the License.
//
// This file is provided "AS IS", WITHOUT WARRANTY OF ANY KIND. See the License
// for the terms governing it.
//
// Commercial licensing: ianpike98cs@gmail.com.

#pragma once

#include "azoth/rhi/commands/command.hpp"
#include "azoth/rhi/device/device.hpp"
#include "azoth/rhi/resources/native_slot.hpp"

#include "shared/shapes.hpp"

#include <cstddef>
#include <cstdint> // NOLINT
#include <string_view>

namespace bench::native
{

#ifdef AZOTH_RHI_BENCH_VULKAN

	[[nodiscard]] bool prepare_vulkan(azo::rhi::device device, const workload & work);
	void release_vulkan();
	[[nodiscard]] std::string_view vulkan_gap(bench::kind kind);
	[[nodiscard]] bool record_vulkan(bench::kind kind, azo::rhi::command_list & list, const azo::rhi::native_mutation_desc & mutation, const workload & work,
		std::size_t commands, std::uint64_t & elapsed);

#endif

#ifdef AZOTH_RHI_BENCH_METAL

	[[nodiscard]] bool prepare_metal(azo::rhi::device device, const workload & work);
	void release_metal();
	[[nodiscard]] std::string_view metal_gap(bench::kind kind);
	[[nodiscard]] bool metal_records_nothing(bench::kind kind);
	[[nodiscard]] bool record_metal(bench::kind kind, azo::rhi::command_list & list, const azo::rhi::native_mutation_desc & mutation, const workload & work,
		std::size_t commands, std::uint64_t & elapsed);

#endif

#ifdef AZOTH_RHI_BENCH_D3D12

	[[nodiscard]] bool prepare_d3d12(azo::rhi::device device, const workload & work);
	[[nodiscard]] std::string_view d3d12_gap(bench::kind kind);
	[[nodiscard]] bool record_d3d12(bench::kind kind, azo::rhi::command_list & list, const azo::rhi::native_mutation_desc & mutation, const workload & work,
		std::size_t commands, std::uint64_t & elapsed);

#endif

} // namespace bench::native
