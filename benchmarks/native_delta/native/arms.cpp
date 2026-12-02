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

#include "native_delta/native/arms.hpp"

#include "azoth/rhi/commands/command.hpp"
#include "azoth/rhi/commands/sync.hpp"
#include "azoth/rhi/device/api_tags.hpp"
#include "azoth/rhi/device/device.hpp"
#include "azoth/rhi/native/native_access.hpp"
#include "azoth/core/stl/array.hpp"

#include "native_delta/native/backend_arms.hpp"
#include "shared/shapes.hpp"

#include <cstddef>
#include <cstdint> // NOLINT
#include <string_view>

namespace rhi = azo::rhi;

namespace bench::native
{

	namespace
	{

		rhi::graphics_api_id g_Api{};

		bool g_Ready = false;

	} // namespace

	bool prepare([[maybe_unused]] rhi::device device, [[maybe_unused]] const workload & work)
	{
		g_Api = device.get_graphics_api_id();

#ifdef AZOTH_RHI_BENCH_VULKAN
		if (g_Api == rhi::vulkan_api::Id)
		{
			g_Ready = prepare_vulkan(device, work);
			return g_Ready;
		}
#endif

#ifdef AZOTH_RHI_BENCH_METAL
		if (rhi::is_metal_family(g_Api))
		{
			g_Ready = prepare_metal(device, work);
			return g_Ready;
		}
#endif

#ifdef AZOTH_RHI_BENCH_D3D12
		if (g_Api == rhi::d3d12_api::Id)
		{
			g_Ready = prepare_d3d12(device, work);
			return g_Ready;
		}
#endif

		return false;
	}

	void release()
	{
		if (!g_Ready)
		{
			return;
		}

#ifdef AZOTH_RHI_BENCH_VULKAN
		if (g_Api == rhi::vulkan_api::Id)
		{
			release_vulkan();
		}
#endif

#ifdef AZOTH_RHI_BENCH_METAL
		if (rhi::is_metal_family(g_Api))
		{
			release_metal();
		}
#endif

		g_Ready = false;
	}

	std::string_view gap([[maybe_unused]] const bench::kind kind)
	{
#ifdef AZOTH_RHI_BENCH_VULKAN
		if (g_Api == rhi::vulkan_api::Id)
		{
			return vulkan_gap(kind);
		}
#endif

#ifdef AZOTH_RHI_BENCH_METAL
		if (rhi::is_metal_family(g_Api))
		{
			return metal_gap(kind);
		}
#endif

#ifdef AZOTH_RHI_BENCH_D3D12
		if (g_Api == rhi::d3d12_api::Id)
		{
			return d3d12_gap(kind);
		}
#endif

		return "no native arm for this backend";
	}

	bool records_nothing([[maybe_unused]] const bench::kind kind)
	{
#ifdef AZOTH_RHI_BENCH_METAL
		if (rhi::is_metal_family(g_Api))
		{
			return metal_records_nothing(kind);
		}
#endif

		return false;
	}

	bool record([[maybe_unused]] const bench::kind kind, [[maybe_unused]] rhi::command_list & list, [[maybe_unused]] const workload & work,
		[[maybe_unused]] const std::size_t commands, std::uint64_t & elapsed)
	{
		elapsed = 0;

		const azo::array touched
		{
			rhi::native_touched_texture{
				.texture	= work.target,
				.access		= rhi::native_mutation_access::eReadWrite,
				.range		= {},
				.finalState = {
					.use	= rhi::resource_use::eColorTarget,
					.stages = rhi::stage::eColorOutput,
				},
			},
		};
		const rhi::native_mutation_desc mutation
		{
			.textures  = touched,
			.debugName = "bench.native",
		};

#ifdef AZOTH_RHI_BENCH_VULKAN
		if (g_Api == rhi::vulkan_api::Id)
		{
			return record_vulkan(kind, list, mutation, work, commands, elapsed);
		}
#endif

#ifdef AZOTH_RHI_BENCH_METAL
		if (rhi::is_metal_family(g_Api))
		{
			return record_metal(kind, list, mutation, work, commands, elapsed);
		}
#endif

#ifdef AZOTH_RHI_BENCH_D3D12
		if (g_Api == rhi::d3d12_api::Id)
		{
			return record_d3d12(kind, list, mutation, work, commands, elapsed);
		}
#endif

		return false;
	}

} // namespace bench::native
