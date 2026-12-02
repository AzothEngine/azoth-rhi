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

#include "azoth/base/pp/noexcept.hpp"
#include "azoth/rhi/backend/support/slot_map.hpp"
#include "azoth/rhi/core/enums.hpp"
#include "azoth/rhi/core/profiling.hpp"
#include "azoth/rhi/core/resource_handles.hpp"
#include "azoth/rhi/core/result.hpp"
#include "azoth/rhi/device/device.hpp"
#include "azoth/rhi/resources/resources.hpp"

#include "__backends/metal4/internal.hpp"
#include "__backends/metal_common/conversions.hpp"

#include <Metal/MTLResource.hpp>

#include <cstdint>

namespace azo::rhi::metal4
{
	bool metal4_get_texture_info(void * impl, const texture_handle texture, texture_info * out, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.metal4.getTextureInfo");
		auto * device = static_cast<metal4_device *>(impl);

		if (out == nullptr)
		{
			return fail(error, error_code::eInvalidArgument, "getTextureInfo output pointer is null");
		}

		const metal4_texture_slot * const slot = device->textures.resolve(texture, false);
		if (slot == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "getTextureInfo names a texture this device did not create");
		}

		if (slot->lifetime == slot_lifetime::eSwapchainBorrowed)
		{
			return fail(error, error_code::eUnsupportedFeature, "a swapchain back buffer has no texture description; ask the swapchain instead");
		}

		const std::uint64_t allocated = slot->texture.get() != nullptr ? slot->texture->allocatedSize() : 0;

		*out = texture_info{
			.desc			= slot->desc,
			.allocationSize = allocated,
		};

		return true;
	}

	bool metal4_get_buffer_info(void * impl, const buffer_handle buffer, buffer_info * out, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.metal4.getBufferInfo");
		auto * device = static_cast<metal4_device *>(impl);

		if (out == nullptr)
		{
			return fail(error, error_code::eInvalidArgument, "getBufferInfo output pointer is null");
		}

		const metal4_buffer_slot * const slot = device->buffers.resolve(buffer, false);
		if (slot == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "getBufferInfo names a buffer this device did not create");
		}

		std::uint64_t allocated = 0;
		memory_access access	= memory_access::eGpuOnly;
		if (slot->buffer.get() != nullptr)
		{
			allocated = slot->buffer->allocatedSize();

			access = slot->buffer->storageMode() == MTL::StorageModePrivate ? memory_access::eGpuOnly : memory_access::eCpuVisibleCoherent;
		}

		*out = buffer_info{
			.desc			= slot->desc,
			.allocationSize = allocated,
			.memoryAccess	= access,
		};

		return true;
	}

	format_support metal4_device_format_support(void * impl, rhi::format format) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.metal4.formatSupport");
		auto * device = static_cast<metal4_device *>(impl);

		return metal_common::metal_format_support(device->device.get(), format);
	}

} // namespace azo::rhi::metal4
