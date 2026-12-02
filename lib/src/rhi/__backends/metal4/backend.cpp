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

	#include "__backends/metal4/internal.hpp"
	#include "__backends/registration.hpp"

	#include <string_view>

namespace azo::rhi
{

	rhi::result<void> register_metal4_backend(graphics_api_registry & registry) AZO_NOEXCEPT
	{
		backend_create_info info{};
		info.info.canonicalName				   = metal4_api::CanonicalName;
		info.info.displayName				   = metal4_api::DisplayName;
		info.info.apiVersionMajor			   = 4;
		info.info.supportsSurfaces			   = true;
		info.info.supportsDebugMarkers		   = true;
		info.info.supportsExternalNativeAccess = true;
		info.createInstance					   = &metal4::metal4_create_instance;

		return registry.Register<metal4_api>(info);
	}

	template <>
	rhi::result<unique_device> create_device<metal4_api>(const device_desc & desc)
	{
		if (const rhi::result<void> checked = detail_rhi::check_device_desc(desc); !checked)
		{
			return checked.get_error();
		}

		rhi::error refusal{};
		metal4::metal4_device * device = metal4::make_owned_device(nullptr, desc, refusal);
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
		metal4_command_list_view native_access<metal4_api>::make_command_list_view(void * commandListImpl) AZO_NOEXCEPT
		{
			metal4::cmd_list * list =
				metal4::list_of(static_cast<metal4::metal4_object *>(detail_rhi::native_impl_of(commandListImpl, metal4::render_command_block())));

			return metal4_command_list_view{ .commandBuffer = list != nullptr ? list->commandBuffer.get() : nullptr };
		}
	} // namespace native

	rhi::result<metal4_native_device> get_metal4_native_device(rhi::device device)
	{
		if (device.get_graphics_api_id() != metal4_api::Id)
		{
			return rhi::error{
				.code	 = error_code::eUnsupportedApi,
				.message = "get_metal4_native_device called on a device that is not backed by Metal 4",
			};
		}

		auto * impl =
			static_cast<metal4::metal4_device *>(detail_rhi::native_impl_of(detail_rhi::facade_builder::impl_of(device), metal4::core_device_block()));
		if (impl == nullptr)
		{
			return rhi::error{
				.code	 = error_code::eUnsupportedApi,
				.message = "get_metal4_native_device reached something other than a Metal 4 device behind the facade",
			};
		}

		return metal4_native_device{
			.device = impl->device.get(),
			.queue	= impl->command_queue_for(queue_type::eGraphics),
		};
	}

	rhi::result<native::metal4_queue_view> get_metal4_queue_view(rhi::queue queue)
	{
		const auto * object =
			static_cast<metal4::metal4_object *>(detail_rhi::native_impl_of(detail_rhi::facade_builder::impl_of(queue), metal4::queue_block()));
		if (object == nullptr)
		{
			return rhi::error{
				.code	 = error_code::eUnsupportedApi,
				.message = "get_metal4_queue_view called on a queue that is not a Metal 4 one",
			};
		}

		return native::metal4_queue_view{ .queue = object->owner->command_queue_for(object->queueType) };
	}

	namespace
	{
		[[nodiscard]] metal4::cmd_list * list_behind(command_list commandList) AZO_NOEXCEPT
		{
			auto * object = static_cast<metal4::metal4_object *>(
				detail_rhi::native_impl_of(detail_rhi::facade_builder::impl_of(commandList), metal4::render_command_block()));

			return metal4::list_of(object);
		}
	} // namespace

	MTL4::CommandBuffer * get_metal4_command_buffer(command_list commandList)
	{
		metal4::cmd_list * list = list_behind(commandList);

		return list != nullptr ? list->commandBuffer.get() : nullptr;
	}

	MTL4::RenderCommandEncoder * get_metal4_render_command_encoder(command_list commandList)
	{
		metal4::cmd_list * list = list_behind(commandList);

		return list != nullptr ? list->renderEncoder.get() : nullptr;
	}

	MTL4::ComputeCommandEncoder * get_metal4_compute_command_encoder(command_list commandList)
	{
		metal4::cmd_list * list = list_behind(commandList);

		return list != nullptr ? list->computeEncoder.get() : nullptr;
	}

	MTL4::ArgumentTable * get_metal4_argument_table(command_list commandList)
	{
		metal4::cmd_list * list = list_behind(commandList);

		return list != nullptr ? list->argumentTable.get() : nullptr;
	}

} // namespace azo::rhi

#endif
