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

#include "azoth/core/platform/tsc_clock.hpp"
#include "azoth/rhi/core/result.hpp"
#include "azoth/rhi/native/d3d12_native.hpp"
#include "azoth/rhi/resources/native_slot.hpp"

#include "native_delta/native/backend_arms.hpp"
#include "shared/options.hpp"

#include <d3d12.h>

#include <cstddef>
#include <cstdint> // NOLINT
#include <print>
#include <string_view>

namespace rhi = azo::rhi;

namespace bench::native
{

	namespace
	{

		constexpr UINT AllSubresources = 0xffffffffu;

		struct arm final
		{
			ID3D12Resource * resource = nullptr;
		};

		arm g_Arm;

		[[nodiscard]] bool prepare_arm(rhi::device device, const workload & work)
		{
			rhi::native_texture<rhi::d3d12_api> texture{};
			rhi::error error{};
			if (!device.get_native_texture<rhi::d3d12_api>(work.target, texture, error))
			{
				report_error("failed to reach the ID3D12Resource behind the target", error);
				return false;
			}

			g_Arm.resource = texture.resource;

			return g_Arm.resource != nullptr;
		}

		[[nodiscard]] bool record_shape(
			const bench::kind kind, ID3D12GraphicsCommandList * commandList, const workload & work, const std::size_t commands, std::uint64_t & elapsed)
		{
			const D3D12_VIEWPORT viewport
			{
				.TopLeftX = work.viewport.x,
				.TopLeftY = work.viewport.y,
				.Width	  = work.viewport.width,
				.Height	  = work.viewport.height,
				.MinDepth = work.viewport.minDepth,
				.MaxDepth = work.viewport.maxDepth,
			};

			const D3D12_RECT scissor
			{
				.left	= work.scissor.x,
				.top	= work.scissor.y,
				.right	= work.scissor.x + static_cast<LONG>(work.scissor.width),
				.bottom = work.scissor.y + static_cast<LONG>(work.scissor.height),
			};

			const D3D12_TEXTURE_BARRIER barrier
			{
				.SyncBefore	  = D3D12_BARRIER_SYNC_RENDER_TARGET,
				.SyncAfter	  = D3D12_BARRIER_SYNC_RENDER_TARGET,
				.AccessBefore = D3D12_BARRIER_ACCESS_RENDER_TARGET,
				.AccessAfter  = D3D12_BARRIER_ACCESS_RENDER_TARGET,
				.LayoutBefore = D3D12_BARRIER_LAYOUT_RENDER_TARGET,
				.LayoutAfter  = D3D12_BARRIER_LAYOUT_RENDER_TARGET,
				.pResource	  = g_Arm.resource,
				.Subresources = D3D12_BARRIER_SUBRESOURCE_RANGE{ .IndexOrFirstMipLevel = AllSubresources },
				.Flags		  = D3D12_TEXTURE_BARRIER_FLAG_NONE,
			};

			D3D12_BARRIER_GROUP group{};
			group.Type			   = D3D12_BARRIER_TYPE_TEXTURE;
			group.NumBarriers	   = 1;
			group.pTextureBarriers = &barrier;

			ID3D12GraphicsCommandList7 * list7 = nullptr;
			if (kind == bench::kind::eBarrier && FAILED(commandList->QueryInterface(IID_PPV_ARGS(&list7))))
			{
				return false;
			}

			const auto started = azo::read_high_performance_tsc();

			switch (kind)
			{
			case bench::kind::eSetViewport:
				for (std::size_t index = 0; index < commands; ++index)
				{
					commandList->RSSetViewports(1, &viewport);
				}

				break;

			case bench::kind::eSetScissor:
				for (std::size_t index = 0; index < commands; ++index)
				{
					commandList->RSSetScissorRects(1, &scissor);
				}

				break;

			case bench::kind::eDraw:
				for (std::size_t index = 0; index < commands; ++index)
				{
					commandList->DrawInstanced(3, 1, 0, 0);
				}

				break;

			case bench::kind::eDrawIndexed:
				for (std::size_t index = 0; index < commands; ++index)
				{
					commandList->DrawIndexedInstanced(3, 1, 0, 0, 0);
				}

				break;

			case bench::kind::eBarrier:
				for (std::size_t index = 0; index < commands; ++index)
				{
					list7->Barrier(1, &group);
				}

				break;

			case bench::kind::ePushConstants:
			case bench::kind::eBindDescriptorSet:
			case bench::kind::eSetGraphicsPipeline: break;
			}

			const auto finished = azo::read_high_performance_tsc();

			if (list7 != nullptr)
			{
				list7->Release();
			}

			elapsed = static_cast<std::uint64_t>(azo::elapsed_high_performance_tsc(started, finished).count());

			return true;
		}

	} // namespace

	bool prepare_d3d12(rhi::device device, const workload & work)
	{
		return prepare_arm(device, work);
	}

	std::string_view d3d12_gap(const bench::kind kind)
	{
		if (needs_pipeline(kind))
		{
			return "no pipeline: this device takes compiled binaries and the only shader here is Metal source";
		}

		if (kind == bench::kind::ePushConstants || kind == bench::kind::eBindDescriptorSet)
		{
			return "the root parameter index the RHI's layout chose is not on the native surface";
		}

		return {};
	}

	bool record_d3d12(const bench::kind kind, rhi::command_list & list, const rhi::native_mutation_desc & mutation, const workload & work,
		const std::size_t commands, std::uint64_t & elapsed)
	{
		rhi::error error{};
		bool shaped			= false;
		const bool recorded = list.modify_native<rhi::d3d12_api>(mutation,
			[&](const rhi::native::d3d12_command_list_view & view)
			{
				shaped = record_shape(kind, view.commandList, work, commands, elapsed);
			},
			error);
		if (!recorded)
		{
			report_error("the native mutation scope was refused", error);
			return false;
		}

		if (!shaped)
		{
			std::println("this command list does not expose ID3D12GraphicsCommandList7, which is the interface the RHI arm records its barriers through");
		}

		return shaped;
	}

} // namespace bench::native
