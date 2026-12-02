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

#ifdef __APPLE__

	#include "azoth/base/pp/noexcept.hpp"
	#include "azoth/rhi/backend/__detail/table_validation.hpp"
	#include "azoth/rhi/backend/dispatch.hpp"
	#include "azoth/rhi/native/metal_native.hpp"

	#include "__backends/metal/internal.hpp"
	#include "__backends/registration.hpp"

	#include <string_view>

namespace azo::rhi
{

	rhi::result<void> register_metal_backend(graphics_api_registry & registry) AZO_NOEXCEPT
	{
		backend_create_info info{};
		info.info.canonicalName				   = metal_api::CanonicalName;
		info.info.displayName				   = metal_api::DisplayName;
		info.info.apiVersionMajor			   = 3;
		info.info.supportsSurfaces			   = true;
		info.info.supportsDebugMarkers		   = true;
		info.info.supportsExternalNativeAccess = true;
		info.createInstance					   = &metal::metal_create_instance;

		return registry.Register<metal_api>(info);
	}

	template <>
	rhi::result<unique_device> create_device<metal_api>(const device_desc & desc)
	{
		if (const rhi::result<void> checked = detail_rhi::check_device_desc(desc); !checked)
		{
			return checked.get_error();
		}

		rhi::error refusal{};
		metal::metal_device * device = metal::make_owned_device(nullptr, desc, refusal);
		if (device == nullptr)
		{
			return refusal.code != error_code::eOk ? refusal
												   : rhi::error{
														 .code	  = error_code::eNativeApiError,
														 .message = "no Metal device available",
													 };
		}

		rhi::error error{};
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
		metal_command_list_view native_access<metal_api>::make_command_list_view(void * commandListImpl) AZO_NOEXCEPT
		{
			auto * object = static_cast<metal::metal_object *>(detail_rhi::native_impl_of(commandListImpl, metal::render_command_block()));

			return metal_command_list_view{ .commandBuffer = object != nullptr ? cmd_buffer_of(object) : nullptr };
		}
	} // namespace native

	rhi::result<metal_native_device> get_metal_native_device(rhi::device device)
	{
		if (device.get_graphics_api_id() != metal_api::Id)
		{
			return rhi::error{
				.code	 = error_code::eUnsupportedApi,
				.message = "get_metal_native_device called on a non-Metal device",
			};
		}

		auto * impl = static_cast<metal::metal_device *>(detail_rhi::native_impl_of(detail_rhi::facade_builder::impl_of(device), metal::core_device_block()));
		if (impl == nullptr)
		{
			return rhi::error{
				.code	 = error_code::eUnsupportedApi,
				.message = "get_metal_native_device reached something other than a Metal device behind the facade",
			};
		}

		return metal_native_device{
			.device = impl->device.get(),
			.queue	= impl->command_queue_for(queue_type::eGraphics),
		};
	}

	rhi::result<native::metal_queue_view> get_metal_queue_view(rhi::queue queue)
	{
		const auto * object = static_cast<metal::metal_object *>(detail_rhi::native_impl_of(detail_rhi::facade_builder::impl_of(queue), metal::queue_block()));
		if (object == nullptr)
		{
			return rhi::error{
				.code	 = error_code::eUnsupportedApi,
				.message = "get_metal_queue_view called on a queue that is not a Metal 3 one",
			};
		}

		return native::metal_queue_view{ .queue = object->owner->command_queue_for(object->queueType) };
	}

	MTL::CommandBuffer * get_metal_command_buffer(command_list commandList)
	{
		auto * object =
			static_cast<metal::metal_object *>(detail_rhi::native_impl_of(detail_rhi::facade_builder::impl_of(commandList), metal::render_command_block()));

		return object != nullptr && object->list != nullptr ? object->list->commandBuffer.get() : nullptr;
	}

	MTL::RenderCommandEncoder * get_metal_render_command_encoder(command_list commandList)
	{
		auto * object =
			static_cast<metal::metal_object *>(detail_rhi::native_impl_of(detail_rhi::facade_builder::impl_of(commandList), metal::render_command_block()));

		return object != nullptr && object->list != nullptr ? object->list->renderEncoder.get() : nullptr;
	}

} // namespace azo::rhi

#endif
