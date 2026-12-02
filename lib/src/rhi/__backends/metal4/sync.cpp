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

#include "azoth/rhi/commands/sync.hpp"

#include "azoth/base/pp/noexcept.hpp"
#include "azoth/rhi/backend/dispatch.hpp"
#include "azoth/rhi/core/enums.hpp"
#include "azoth/rhi/core/external.hpp"
#include "azoth/rhi/core/profiling.hpp"
#include "azoth/rhi/core/resource_handles.hpp"
#include "azoth/rhi/core/result.hpp"

#include "__backends/metal4/internal.hpp"
#include "__backends/metal_common/conversions.hpp"

#include <Foundation/NSSharedPtr.hpp>
#include <Metal/MTLBuffer.hpp>
#include <Metal/MTLEvent.hpp>
#include <Metal/MTLTexture.hpp>

#include <utility>

namespace azo::rhi::metal4
{
	timeline_handle metal4_create_timeline(void * impl, const timeline_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		if (!metal4_refuse_unexportable(desc.exportableHandleTypes,
				external_handle_type::eMtlSharedEvent,
				"Metal exports a timeline only through MTLSharedEventHandle, and this asked for another handle type",
				error))
		{
			return timeline_handle{};
		}

		AZO_RHI_PROFILE_ZONE("rhi.metal4.createTimeline");

		auto * device = static_cast<metal4_device *>(impl);

		MTL::SharedEvent * raw = device->device->newSharedEvent();
		if (raw == nullptr)
		{
			return fail_value<timeline_handle>(error, error_code::eNativeApiError, "Metal shared event creation failed");
		}

		NS::SharedPtr<MTL::SharedEvent> event = NS::TransferPtr(raw);
		event->setSignaledValue(desc.initialValue);

		const timeline_handle handle = device->timelines.store(metal4_timeline{
			.event				   = std::move(event),
			.exportableHandleTypes = desc.exportableHandleTypes,
		});
		if (!handle.is_valid())
		{
			return fail_value<timeline_handle>(error, error_code::eOutOfHostMemory, "Metal timeline tracking failed");
		}

		return return_value(handle, error);
	}

	[[nodiscard]] MTL::Buffer * resolve_buffer(metal4_device * device, buffer_handle handle) AZO_NOEXCEPT
	{
		const auto * tracked = device->buffers.resolve(handle, HandleAlreadyChecked);

		return tracked != nullptr ? tracked->buffer.get() : nullptr;
	}

	[[nodiscard]] MTL::Texture * resolve_texture(metal4_device * device, texture_handle handle) AZO_NOEXCEPT
	{
		const auto * tracked = device->textures.resolve(handle, HandleAlreadyChecked);

		return tracked != nullptr ? tracked->texture.get() : nullptr;
	}

	[[nodiscard]] rhi::format resolve_texture_format(metal4_device * device, texture_handle handle) AZO_NOEXCEPT
	{
		auto * const tracked = device->textures.resolve(handle, HandleAlreadyChecked);

		return tracked != nullptr ? tracked->format : format::eRGBA8UNorm;
	}

	binary_semaphore_handle metal4_create_binary_semaphore(void * impl, const binary_semaphore_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		if (!metal4_refuse_unexportable(desc.exportableHandleTypes,
				external_handle_type::eMtlSharedEvent,
				"Metal exports a binary semaphore only through MTLSharedEventHandle, and this asked for another handle type",
				error))
		{
			return binary_semaphore_handle{};
		}

		AZO_RHI_PROFILE_ZONE("rhi.metal4.createBinarySemaphore");

		auto * device		   = static_cast<metal4_device *>(impl);
		MTL::SharedEvent * raw = device->device->newSharedEvent();
		if (raw == nullptr)
		{
			return fail_value<binary_semaphore_handle>(error, error_code::eNativeApiError, "Metal shared event creation failed");
		}

		NS::SharedPtr<MTL::SharedEvent> event = NS::TransferPtr(raw);
		event->setSignaledValue(0);

		const binary_semaphore_handle handle = device->binarySemaphores.store(metal4_binary_semaphore{
			.event				   = std::move(event),
			.value				   = 0,
			.exportableHandleTypes = desc.exportableHandleTypes,
		});
		if (!handle.is_valid())
		{
			return fail_value<binary_semaphore_handle>(error, error_code::eOutOfHostMemory, "Metal binary semaphore tracking failed");
		}

		return return_value(handle, error);
	}

} // namespace azo::rhi::metal4
