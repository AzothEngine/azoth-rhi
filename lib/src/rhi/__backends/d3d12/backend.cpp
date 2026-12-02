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

#ifdef _WIN32

	#ifndef NOMINMAX
		#define NOMINMAX
	#endif
	#ifndef WIN32_LEAN_AND_MEAN
		#define WIN32_LEAN_AND_MEAN
	#endif

	#include "azoth/base/pp/noexcept.hpp"
	#include "azoth/rhi/backend/__detail/table_validation.hpp"
	#include "azoth/rhi/backend/dispatch.hpp"
	#include "azoth/rhi/backend/support/slot_map.hpp"
	#include "azoth/rhi/native/d3d12_native.hpp"
	#include "azoth/core/stl/vector.hpp"

	#include "__backends/d3d12/internal.hpp"
	#include "__backends/registration.hpp"
	#include "__detail/driver_version.hpp"

	#include <d3d12.h>
	#include <D3D12MemAlloc.h>
	#include <dxgi1_6.h>
	#include <wrl/client.h>

	#if defined(AZOTH_RHI_ENABLE_PIX)
		#include <pix3.h>
	#endif

	#include <algorithm>
	#include <array>
	#include <cstdint> // NOLINT
	#include <limits>
	#include <memory>
	#include <span>
	#include <string>
	#include <string_view>
	#include <thread>
	#include <tuple>
	#include <type_traits>
	#include <utility>
	#include <vector>

namespace azo::rhi
{

	rhi::result<d3d12_native_device> get_d3d12_native_device(rhi::device device)
	{
		if (device.get_graphics_api_id() != d3d12_api::Id)
		{
			return rhi::error{
				.code	 = error_code::eUnsupportedApi,
				.message = "get_d3d12_native_device called on a non-D3D12 device",
			};
		}

		auto * impl = static_cast<d3d12::d3d12_device *>(detail_rhi::native_impl_of(detail_rhi::facade_builder::impl_of(device), d3d12::core_device_block()));
		if (impl == nullptr)
		{
			return rhi::error{
				.code	 = error_code::eUnsupportedApi,
				.message = "get_d3d12_native_device reached something other than a D3D12 device behind the facade",
			};
		}

		const auto firstQueue = [](const azo::vector<d3d12::d3d12_queue> & pool) AZO_NOEXCEPT -> ID3D12CommandQueue *
		{
			return pool.empty() ? nullptr : pool.front().queue.Get();
		};

		return d3d12_native_device{
			.device		   = impl->device.Get(),
			.adapter	   = impl->adapter.Get(),
			.factory	   = impl->factory.Get(),
			.graphicsQueue = firstQueue(impl->graphicsQueues),
			.computeQueue  = firstQueue(impl->computeQueues),
			.copyQueue	   = firstQueue(impl->copyQueues),
			.allocator	   = impl->allocator.Get(),
		};
	}

	rhi::result<d3d12_native_swapchain> get_d3d12_native_swapchain(rhi::swapchain swapchain)
	{
		auto * impl =
			static_cast<d3d12::d3d12_swapchain *>(detail_rhi::native_impl_of(detail_rhi::facade_builder::impl_of(swapchain), d3d12::swapchain_block()));
		if (impl == nullptr)
		{
			return rhi::error{
				.code	 = error_code::eUnsupportedApi,
				.message = "get_d3d12_native_swapchain called on a swapchain that is not a D3D12 one",
			};
		}

		return d3d12_native_swapchain{
			.swapchain	= impl->swapchain.Get(),
			.format		= impl->format,
			.width		= impl->width,
			.height		= impl->height,
			.imageCount = impl->imageCount,
		};
	}

	rhi::result<native::d3d12_queue_view> get_d3d12_queue_view(rhi::queue queue)
	{
		const auto * impl = static_cast<d3d12::d3d12_queue *>(detail_rhi::native_impl_of(detail_rhi::facade_builder::impl_of(queue), d3d12::queue_block()));
		if (impl == nullptr)
		{
			return rhi::error{
				.code	 = error_code::eUnsupportedApi,
				.message = "get_d3d12_queue_view called on a queue that is not a D3D12 one",
			};
		}

		return native::d3d12_queue_view{ .queue = impl->queue.Get() };
	}

	ID3D12GraphicsCommandList * get_d3d12_command_list(command_list commandList)
	{
		const auto * impl = static_cast<d3d12::d3d12_command_list *>(
			detail_rhi::native_impl_of(detail_rhi::facade_builder::impl_of(commandList), d3d12::render_command_block()));

		return impl != nullptr ? impl->list.Get() : nullptr;
	}

	ID3D12CommandAllocator * get_d3d12_command_allocator(command_list commandList)
	{
		const auto * impl = static_cast<d3d12::d3d12_command_list *>(
			detail_rhi::native_impl_of(detail_rhi::facade_builder::impl_of(commandList), d3d12::render_command_block()));

		return impl != nullptr ? impl->allocator.Get() : nullptr;
	}

	rhi::result<void> register_d3d12_backend(graphics_api_registry & registry) AZO_NOEXCEPT
	{
		backend_create_info info{};
		info.info.canonicalName				   = d3d12_api::CanonicalName;
		info.info.displayName				   = d3d12_api::DisplayName;
		info.info.apiVersionMajor			   = 12;
		info.info.supportsSurfaces			   = true;
		info.info.supportsDebugMarkers		   = true;
		info.info.supportsExternalNativeAccess = true;
		info.createInstance					   = &d3d12::d3d12_create_instance;

		return registry.Register<d3d12_api>(info);
	}

	template <>
	rhi::result<unique_device> create_device<d3d12_api>(const device_desc & desc)
	{
		if (const rhi::result<void> checked = detail_rhi::check_device_desc(desc); !checked)
		{
			return checked.get_error();
		}

		rhi::error error{};
		auto instance = d3d12::build_instance(instance_desc_for_device(desc), &error);
		if (!instance)
		{
			return error;
		}

		d3d12::d3d12_instance * instanceRaw = instance.get();
		d3d12::d3d12_device * device		= d3d12::make_owned_device(instanceRaw, std::move(instance), desc, &error);
		if (device == nullptr)
		{
			return error;
		}

		void * deviceImpl		   = device;
		backend_block_set * blocks = detail_rhi::resolve_device_blocks(deviceImpl, desc, &error);
		if (blocks == nullptr)
		{
			detail_rhi::release_undrivable_device(deviceImpl);
			return error;
		}

		return detail_rhi::facade_builder::make_unique_device(deviceImpl, blocks);
	}

	namespace native
	{
		d3d12_command_list_view native_access<d3d12_api>::make_command_list_view(void * commandListImpl) AZO_NOEXCEPT
		{
			const auto * impl = static_cast<d3d12::d3d12_command_list *>(detail_rhi::native_impl_of(commandListImpl, d3d12::render_command_block()));

			return d3d12_command_list_view{ .commandList = impl != nullptr ? impl->list.Get() : nullptr };
		}
	} // namespace native

} // namespace azo::rhi

#endif
