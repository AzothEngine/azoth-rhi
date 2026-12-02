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
#include "azoth/rhi/backend/__detail/table_validation.hpp"
#include "azoth/rhi/backend/dispatch.hpp"
#include "azoth/rhi/backend/support/__detail/resource_record.hpp"
#include "azoth/rhi/core/enums.hpp"
#include "azoth/rhi/core/external.hpp"
#include "azoth/rhi/core/flags.hpp"
#include "azoth/rhi/core/profiling.hpp"
#include "azoth/rhi/core/resource_handles.hpp"
#include "azoth/rhi/core/result.hpp"
#include "azoth/rhi/resources/resources.hpp"
#include "azoth/rhi/resources/texture_view.hpp"

#include "__backends/metal4/internal.hpp"
#include "__backends/metal_common/conversions.hpp"

#include <Foundation/NSRange.hpp>
#include <Foundation/NSSharedPtr.hpp>
#include <Foundation/NSTypes.hpp>
#include <Metal/MTLBuffer.hpp>
#include <Metal/MTLDevice.hpp>
#include <Metal/MTLPixelFormat.hpp>
#include <Metal/MTLSampler.hpp>
#include <Metal/MTLTexture.hpp>

#include <utility>

namespace azo::rhi::metal4
{
	buffer_handle metal4_create_buffer(void * impl, const buffer_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		if (!metal4_refuse_unexportable(desc.exportableHandleTypes, {}, "Metal exports no buffers, so a buffer cannot be created exportable", error))
		{
			return buffer_handle{};
		}

		AZO_RHI_PROFILE_ZONE("rhi.metal4.createBuffer");

		if (desc.size == 0)
		{
			return fail_value<buffer_handle>(error, error_code::eInvalidArgument, "buffer size must be non-zero");
		}

		auto * device = static_cast<metal4_device *>(impl);

		if (desc.allowSparseBinding)
		{
			return fail_value<buffer_handle>(error, error_code::eUnsupportedFeature, "the Metal 4 backend does not bind sparse memory to a buffer");
		}

		MTL::Buffer * raw = device->device->newBuffer(static_cast<NS::UInteger>(desc.size), metal_buffer_storage(desc.memory));
		if (raw == nullptr)
		{
			return fail_value<buffer_handle>(error, error_code::eOutOfDeviceMemory, "Metal buffer allocation failed");
		}

		set_metal_label(raw, desc.debugName);

		NS::SharedPtr<MTL::Buffer> buffer = NS::TransferPtr(raw);

		AZO_RHI_PROFILE_PLOT("rhi.metal4.allocatedBytes", device->device->currentAllocatedSize());

		metal4_buffer_slot slot
		{
			.buffer = std::move(buffer),
			.desc	= detail_rhi::recorded(desc),
		};

		AZO_RHI_PROFILE_TRACK_ALLOCATION(slot.memory, slot.buffer, slot.buffer.get(), slot.buffer->allocatedSize(), detail_rhi::GpuBufferPool);

		const buffer_handle handle = device->ledger_for(resource_type::eBuffer).store_admitted(device->buffers, std::move(slot), raw);
		if (!handle.is_valid())
		{
			return fail_value<buffer_handle>(error, error_code::eOutOfHostMemory, "Metal buffer handle tracking failed");
		}

		return return_value(handle, error);
	}

	texture_handle metal4_create_texture(void * impl, const texture_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		if (!metal4_refuse_unexportable(desc.exportableHandleTypes,
				external_handle_type::eMtlSharedTexture,
				"Metal exports a texture only through MTLSharedTextureHandle, and this asked for another handle type",
				error))
		{
			return texture_handle{};
		}

		AZO_RHI_PROFILE_ZONE("rhi.metal4.createTexture");

		auto * device = static_cast<metal4_device *>(impl);

		if (desc.allowSparseBinding)
		{
			return fail_value<texture_handle>(error, error_code::eUnsupportedFeature, "the Metal 4 backend does not bind sparse memory to a texture");
		}

		NS::SharedPtr<MTL::TextureDescriptor> descriptor = build_texture_descriptor(desc, error);
		if (descriptor.get() == nullptr)
		{
			return {};
		}

		const bool shared  = !desc.exportableHandleTypes.empty();
		MTL::Texture * raw = shared ? device->device->newSharedTexture(descriptor.get()) : device->device->newTexture(descriptor.get());
		if (raw == nullptr)
		{
			return fail_value<texture_handle>(error, error_code::eOutOfDeviceMemory, "Metal texture allocation failed");
		}

		set_metal_label(raw, desc.debugName);
		NS::SharedPtr<MTL::Texture> texture = NS::TransferPtr(raw);

		AZO_RHI_PROFILE_PLOT("rhi.metal4.allocatedBytes", device->device->currentAllocatedSize());

		metal4_texture_slot slot
		{
			.texture	   = std::move(texture),
			.format		   = desc.format,
			.usage		   = desc.usage,
			.mutableFormat = desc.allowFormatViews,
			.shared		   = shared,
			.desc		   = detail_rhi::recorded(desc),
		};

		AZO_RHI_PROFILE_TRACK_ALLOCATION(slot.memory, slot.texture, slot.texture.get(), slot.texture->allocatedSize(), detail_rhi::GpuTexturePool);

		const texture_handle handle = device->ledger_for(resource_type::eTexture).store_admitted(device->textures, std::move(slot), raw);
		if (!handle.is_valid())
		{
			return fail_value<texture_handle>(error, error_code::eOutOfHostMemory, "Metal texture handle tracking failed");
		}

		return return_value(handle, error);
	}

	texture_view_handle metal4_create_texture_view(void * impl, texture_handle texture, const texture_view_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.metal4.createTextureView");

		auto * device = static_cast<metal4_device *>(impl);

		MTL::Texture * source = nullptr;
		bool mutableFormat	  = false;
		flags<texture_usage> texUsage;
		{
			const auto * tracked = device->textures.resolve(texture, HandleAlreadyChecked);
			if (tracked == nullptr)
			{
				return fail_value<texture_view_handle>(error, error_code::eInvalidHandle, "texture view of a texture this device never created");
			}

			source		  = tracked->texture.get();
			mutableFormat = tracked->mutableFormat;
			texUsage	  = tracked->usage;
		}

		if (!desc.swizzle.is_identity() && usage_forbids_swizzle(resolve_view_usage(desc.usage, texUsage)))
		{
			return fail_value<texture_view_handle>(
				error, error_code::eInvalidArgument, "a swizzled texture view must be sampled only, so narrow texture_view_desc::usage to eSampled");
		}

		const MTL::PixelFormat viewFormat = (desc.format == format::eUndefined) ? source->pixelFormat() : metal_pixel_format(desc.format);
		if (viewFormat == MTL::PixelFormatInvalid)
		{
			return fail_value<texture_view_handle>(error, error_code::eUnsupportedFormat, "texture view format is not supported by Metal");
		}

		if (viewFormat != source->pixelFormat() && !mutableFormat)
		{
			return fail_value<texture_view_handle>(
				error, error_code::eInvalidArgument, "texture view names a format the source texture was not created with allowFormatViews for");
		}

		if (!view_range_fits_texture(source, desc, error))
		{
			return texture_view_handle{};
		}

		const NS::Range levels = NS::Range::Make(desc.range.baseMip, desc.range.mipCount);
		const NS::Range slices = NS::Range::Make(desc.range.baseLayer, desc.range.layerCount);

		MTL::Texture * raw = desc.swizzle.is_identity()
								 ? source->newTextureView(viewFormat, metal_view_type(desc.type), levels, slices)
								 : source->newTextureView(viewFormat, metal_view_type(desc.type), levels, slices, metal_swizzle_channels(desc.swizzle));
		if (raw == nullptr)
		{
			return fail_value<texture_view_handle>(error, error_code::eNativeApiError, "Metal texture view creation failed");
		}

		set_metal_label(raw, desc.debugName);
		NS::SharedPtr<MTL::Texture> view = NS::TransferPtr(raw);

		const texture_view_handle handle = device->textureViews.store(metal4_texture_view_slot{ .texture = std::move(view) });
		if (!handle.is_valid())
		{
			return fail_value<texture_view_handle>(error, error_code::eOutOfHostMemory, "Metal texture view handle tracking failed");
		}

		return return_value(handle, error);
	}

	sampler_handle metal4_create_sampler(void * impl, const sampler_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.metal4.createSampler");

		if (desc.ycbcrConversion != nullptr)
		{
			return fail_value<sampler_handle>(
				error, error_code::eUnsupportedFeature, "Metal has no sampler Y'CbCr conversion, so convert in the shader over per-plane textures");
		}

		auto * device = static_cast<metal4_device *>(impl);

		if (const rhi::result<void> checked = detail_rhi::check_sampler_desc(desc, device->caps); !checked)
		{
			return fail_value<sampler_handle>(error, checked.get_error().code, checked.get_error().message);
		}

		const NS::SharedPtr<MTL::SamplerDescriptor> descriptor = build_sampler_descriptor(desc);

		MTL::SamplerState * raw = device->device->newSamplerState(descriptor.get());
		if (raw == nullptr)
		{
			return fail_value<sampler_handle>(error, error_code::eNativeApiError, "Metal sampler creation failed");
		}

		NS::SharedPtr<MTL::SamplerState> sampler = NS::TransferPtr(raw);

		const sampler_handle handle = device->samplers.store(std::move(sampler));
		if (!handle.is_valid())
		{
			return fail_value<sampler_handle>(error, error_code::eOutOfHostMemory, "Metal sampler handle tracking failed");
		}

		return return_value(handle, error);
	}

	bool metal4_get_texture_memory_info(void * impl, const texture_desc & desc, memory_info * out, rhi::error * error) AZO_NOEXCEPT
	{
		if (out == nullptr)
		{
			return fail(error, error_code::eInvalidArgument, "texture memory info output pointer is null");
		}

		*out		  = {};
		auto * device = static_cast<metal4_device *>(impl);

		NS::SharedPtr<MTL::TextureDescriptor> descriptor = build_texture_descriptor(desc, error);
		if (descriptor.get() == nullptr)
		{
			return false;
		}

		const MTL::SizeAndAlign sizeAndAlign = device->device->heapTextureSizeAndAlign(descriptor.get());
		*out								 = memory_info{
			.size	   = sizeAndAlign.size,
			.alignment = sizeAndAlign.align,
		};

		return succeed(error);
	}

	bool metal4_get_buffer_memory_info(void * impl, const buffer_desc & desc, memory_info * out, rhi::error * error) AZO_NOEXCEPT
	{
		if (out == nullptr)
		{
			return fail(error, error_code::eInvalidArgument, "buffer memory info output pointer is null");
		}

		if (desc.size == 0)
		{
			return fail(error, error_code::eInvalidArgument, "buffer size must be greater than zero");
		}

		auto * device						 = static_cast<metal4_device *>(impl);
		const MTL::SizeAndAlign sizeAndAlign = device->device->heapBufferSizeAndAlign(static_cast<NS::UInteger>(desc.size), metal_buffer_storage(desc.memory));
		*out								 = memory_info{
			.size	   = sizeAndAlign.size,
			.alignment = sizeAndAlign.align,
		};

		return succeed(error);
	}

} // namespace azo::rhi::metal4
