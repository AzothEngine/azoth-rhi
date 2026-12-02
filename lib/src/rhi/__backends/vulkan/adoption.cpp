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
#include "azoth/rhi/backend/blocks/device.hpp"
#include "azoth/rhi/backend/dispatch.hpp"
#include "azoth/rhi/backend/support/__detail/resource_record.hpp"
#include "azoth/rhi/backend/support/slot_map.hpp"
#include "azoth/rhi/core/profiling.hpp"
#include "azoth/rhi/core/resource_handles.hpp"
#include "azoth/rhi/core/result.hpp"
#include "azoth/rhi/device/api_tags.hpp"
#include "azoth/rhi/native/native_access.hpp"
#include "azoth/rhi/native/vulkan_native.hpp"

#include "__backends/vulkan/internal.hpp"
#include "vulkan/vulkan.hpp"

#include <vulkan/vulkan_core.h>

#include <bit>
#include <cstdint>

namespace azo::rhi::vulkan
{
	namespace
	{
		[[nodiscard]] slot_lifetime lifetime_of(const adopted_lifetime lifetime) AZO_NOEXCEPT
		{
			return lifetime == adopted_lifetime::eRhiOwns ? slot_lifetime::eOwned : slot_lifetime::eAdopted;
		}
	} // namespace

	buffer_handle vulkan_adopt_buffer(
		void * impl, const graphics_api_id api, const void * nativeImport, const adopted_buffer_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.vulkan.adoptBuffer");
		if (api != vulkan_api::Id)
		{
			return fail_value<buffer_handle>(error, error_code::eUnsupportedApi, "adoption payload API does not match the device backend");
		}

		const vk::Buffer adopted = static_cast<const native_buffer<vulkan_api> *>(nativeImport)->buffer;
		if (!adopted)
		{
			return fail_value<buffer_handle>(error, error_code::eInvalidArgument, "adoption payload has a null VkBuffer");
		}

		auto * device = static_cast<vulkan_device *>(impl);

		const buffer_handle handle = device->bufferSlots.store(buffer_slot{
			.buffer	  = static_cast<VkBuffer>(adopted),
			.size	  = desc.desc.size,
			.lifetime = lifetime_of(desc.lifetime),
			.desc	  = detail_rhi::recorded(desc.desc),
		});
		if (!handle.is_valid())
		{
			return fail_value<buffer_handle>(error, error_code::eOutOfHostMemory, "Vulkan adopted buffer handle tracking failed");
		}

		name_vulkan_object(device, vk::ObjectType::eBuffer, std::bit_cast<std::uint64_t>(static_cast<VkBuffer>(adopted)), desc.debugName);

		return return_value(handle, error);
	}

	texture_handle vulkan_adopt_texture(
		void * impl, const graphics_api_id api, const void * nativeImport, const adopted_texture_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.vulkan.adoptTexture");
		if (api != vulkan_api::Id)
		{
			return fail_value<texture_handle>(error, error_code::eUnsupportedApi, "adoption payload API does not match the device backend");
		}

		const vk::Image adopted = static_cast<const native_texture<vulkan_api> *>(nativeImport)->image;
		if (!adopted)
		{
			return fail_value<texture_handle>(error, error_code::eInvalidArgument, "adoption payload has a null VkImage");
		}

		auto * device = static_cast<vulkan_device *>(impl);

		if (map_format(desc.desc.format) == vk::Format::eUndefined)
		{
			return fail_value<texture_handle>(error, error_code::eUnsupportedFormat, "adopted texture: undefined or unsupported format");
		}

		const texture_handle handle = device->textureSlots.store(texture_slot{
			.image		   = static_cast<VkImage>(adopted),
			.format		   = map_format(desc.desc.format),
			.samples	   = map_sample_count(desc.desc.samples),
			.mipLevels	   = desc.desc.mipLevels,
			.arrayLayers   = desc.desc.arrayLayers,
			.width		   = desc.desc.width,
			.height		   = desc.desc.height,
			.depth		   = desc.desc.depth,
			.rhiFormat	   = desc.desc.format,
			.usage		   = desc.desc.usage,
			.mutableFormat = desc.desc.allowFormatViews,
			.lifetime	   = lifetime_of(desc.lifetime),
			.desc		   = detail_rhi::recorded(desc.desc),
		});
		if (!handle.is_valid())
		{
			return fail_value<texture_handle>(error, error_code::eOutOfHostMemory, "Vulkan adopted texture handle tracking failed");
		}

		name_vulkan_object(device, vk::ObjectType::eImage, std::bit_cast<std::uint64_t>(static_cast<VkImage>(adopted)), desc.debugName);

		return return_value(handle, error);
	}

	bool vulkan_get_native_buffer(void * impl, const graphics_api_id api, const buffer_handle buffer, void * outNativeImport, rhi::error * error) AZO_NOEXCEPT
	{
		if (api != vulkan_api::Id)
		{
			return fail(error, error_code::eUnsupportedApi, "native payload API does not match the device backend");
		}

		auto * device			 = static_cast<vulkan_device *>(impl);
		const buffer_slot * slot = resolve_buffer(device, buffer);
		if (slot == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "native read of an invalid buffer handle");
		}

		static_cast<native_buffer<vulkan_api> *>(outNativeImport)->buffer = vk::Buffer(slot->buffer);

		return succeed(error);
	}

	bool vulkan_get_native_texture(void * impl, const graphics_api_id api, const texture_handle texture, void * outNativeImport, rhi::error * error) AZO_NOEXCEPT
	{
		if (api != vulkan_api::Id)
		{
			return fail(error, error_code::eUnsupportedApi, "native payload API does not match the device backend");
		}

		auto * device			  = static_cast<vulkan_device *>(impl);
		const texture_slot * slot = device->textureSlots.resolve(texture, HandleAlreadyChecked);
		if (slot == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "native read of an invalid texture handle");
		}

		static_cast<native_texture<vulkan_api> *>(outNativeImport)->image = vk::Image(slot->image);

		return succeed(error);
	}

	texture_view_handle vulkan_adopt_texture_view(
		void * impl, const graphics_api_id api, const void * nativeImport, const adopted_texture_view_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.vulkan.adoptTextureView");
		if (api != vulkan_api::Id)
		{
			return fail_value<texture_view_handle>(error, error_code::eUnsupportedApi, "adoption payload API does not match the device backend");
		}

		const vk::ImageView adopted = static_cast<const native_texture_view<vulkan_api> *>(nativeImport)->view;
		if (!adopted)
		{
			return fail_value<texture_view_handle>(error, error_code::eInvalidArgument, "adoption payload has a null VkImageView");
		}

		auto * device = static_cast<vulkan_device *>(impl);
		if (device->textureSlots.resolve(desc.texture, HandleAlreadyChecked) == nullptr)
		{
			return fail_value<texture_view_handle>(error, error_code::eInvalidHandle, "an adopted texture view names a texture this device never handed out");
		}

		const texture_view_handle handle = device->textureViewSlots.store(texture_view_slot{
			.view	  = adopted,
			.format	  = map_format(desc.format),
			.samples  = map_sample_count(desc.samples),
			.lifetime = lifetime_of(desc.lifetime),
		});
		if (!handle.is_valid())
		{
			return fail_value<texture_view_handle>(error, error_code::eOutOfHostMemory, "Vulkan adopted texture view handle tracking failed");
		}

		name_vulkan_object(device, vk::ObjectType::eImageView, std::bit_cast<std::uint64_t>(static_cast<VkImageView>(adopted)), desc.debugName);

		return return_value(handle, error);
	}

	sampler_handle vulkan_adopt_sampler(
		void * impl, const graphics_api_id api, const void * nativeImport, const adopted_sampler_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.vulkan.adoptSampler");
		if (api != vulkan_api::Id)
		{
			return fail_value<sampler_handle>(error, error_code::eUnsupportedApi, "adoption payload API does not match the device backend");
		}

		const vk::Sampler adopted = static_cast<const native_sampler<vulkan_api> *>(nativeImport)->sampler;
		if (!adopted)
		{
			return fail_value<sampler_handle>(error, error_code::eInvalidArgument, "adoption payload has a null VkSampler");
		}

		auto * device				= static_cast<vulkan_device *>(impl);
		const sampler_handle handle = device->samplerSlots.store(sampler_slot{
			.sampler  = adopted,
			.lifetime = lifetime_of(desc.lifetime),
		});
		if (!handle.is_valid())
		{
			return fail_value<sampler_handle>(error, error_code::eOutOfHostMemory, "Vulkan adopted sampler handle tracking failed");
		}

		name_vulkan_object(device, vk::ObjectType::eSampler, std::bit_cast<std::uint64_t>(static_cast<VkSampler>(adopted)), desc.debugName);

		return return_value(handle, error);
	}

	bool vulkan_get_native_texture_view(
		void * impl, const graphics_api_id api, const texture_view_handle view, void * outNativeImport, rhi::error * error) AZO_NOEXCEPT
	{
		if (api != vulkan_api::Id)
		{
			return fail(error, error_code::eUnsupportedApi, "native payload API does not match the device backend");
		}

		auto * device				   = static_cast<vulkan_device *>(impl);
		const texture_view_slot * slot = resolve_texture_view_slot(device, view);
		if (slot == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "native read of an invalid texture view handle");
		}

		static_cast<native_texture_view<vulkan_api> *>(outNativeImport)->view = slot->view;

		return succeed(error);
	}

	bool vulkan_get_native_sampler(void * impl, const graphics_api_id api, const sampler_handle sampler, void * outNativeImport, rhi::error * error) AZO_NOEXCEPT
	{
		if (api != vulkan_api::Id)
		{
			return fail(error, error_code::eUnsupportedApi, "native payload API does not match the device backend");
		}

		auto * device			  = static_cast<vulkan_device *>(impl);
		const vk::Sampler adopted = resolve_sampler(device, sampler);
		if (!adopted)
		{
			return fail(error, error_code::eInvalidHandle, "native read of an invalid sampler handle");
		}

		static_cast<native_sampler<vulkan_api> *>(outNativeImport)->sampler = adopted;

		return succeed(error);
	}

	timeline_handle vulkan_adopt_timeline(
		void * impl, const graphics_api_id api, const void * nativeImport, const adopted_timeline_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.vulkan.adoptTimeline");
		if (api != vulkan_api::Id)
		{
			return fail_value<timeline_handle>(error, error_code::eUnsupportedApi, "adoption payload API does not match the device backend");
		}

		const vk::Semaphore adopted = static_cast<const native_timeline<vulkan_api> *>(nativeImport)->semaphore;
		if (!adopted)
		{
			return fail_value<timeline_handle>(error, error_code::eInvalidArgument, "adoption payload has a null VkSemaphore");
		}

		auto * device				 = static_cast<vulkan_device *>(impl);
		const timeline_handle handle = device->timelineSlots.store(timeline_slot{
			.semaphore = adopted,
			.lifetime  = lifetime_of(desc.lifetime),
		});
		if (!handle.is_valid())
		{
			return fail_value<timeline_handle>(error, error_code::eOutOfHostMemory, "Vulkan adopted timeline handle tracking failed");
		}

		name_vulkan_object(device, vk::ObjectType::eSemaphore, std::bit_cast<std::uint64_t>(static_cast<VkSemaphore>(adopted)), desc.debugName);

		return return_value(handle, error);
	}

	binary_semaphore_handle vulkan_adopt_binary_semaphore(
		void * impl, const graphics_api_id api, const void * nativeImport, const adopted_binary_semaphore_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.vulkan.adoptBinarySemaphore");
		if (api != vulkan_api::Id)
		{
			return fail_value<binary_semaphore_handle>(error, error_code::eUnsupportedApi, "adoption payload API does not match the device backend");
		}

		const vk::Semaphore adopted = static_cast<const native_binary_semaphore<vulkan_api> *>(nativeImport)->semaphore;
		if (!adopted)
		{
			return fail_value<binary_semaphore_handle>(error, error_code::eInvalidArgument, "adoption payload has a null VkSemaphore");
		}

		auto * device				   = static_cast<vulkan_device *>(impl);
		binary_semaphore_handle handle = device->binarySemaphoreSlots.store(binary_semaphore_slot{
			.semaphore = adopted,
			.lifetime  = lifetime_of(desc.lifetime),
		});
		if (!handle.is_valid())
		{
			return fail_value<binary_semaphore_handle>(error, error_code::eOutOfHostMemory, "Vulkan adopted binary semaphore handle tracking failed");
		}

		name_vulkan_object(device, vk::ObjectType::eSemaphore, std::bit_cast<std::uint64_t>(static_cast<VkSemaphore>(adopted)), desc.debugName);
		handle.index |= DeviceBinarySemaphoreBit;

		return return_value(handle, error);
	}

	bool vulkan_get_native_timeline(void * impl, const graphics_api_id api, const timeline_handle timeline, void * outNativeImport, rhi::error * error) AZO_NOEXCEPT
	{
		if (api != vulkan_api::Id)
		{
			return fail(error, error_code::eUnsupportedApi, "native payload API does not match the device backend");
		}

		auto * device				= static_cast<vulkan_device *>(impl);
		const vk::Semaphore adopted = resolve_timeline(device, timeline);
		if (!adopted)
		{
			return fail(error, error_code::eInvalidHandle, "native read of an invalid timeline handle");
		}

		static_cast<native_timeline<vulkan_api> *>(outNativeImport)->semaphore = adopted;

		return succeed(error);
	}

	bool vulkan_get_native_binary_semaphore(
		void * impl, const graphics_api_id api, const binary_semaphore_handle semaphore, void * outNativeImport, rhi::error * error) AZO_NOEXCEPT
	{
		if (api != vulkan_api::Id)
		{
			return fail(error, error_code::eUnsupportedApi, "native payload API does not match the device backend");
		}

		auto * device				= static_cast<vulkan_device *>(impl);
		const vk::Semaphore adopted = resolve_binary_semaphore(device, semaphore);
		if (!adopted)
		{
			return fail(error, error_code::eInvalidHandle, "native read of an invalid binary semaphore handle");
		}

		static_cast<native_binary_semaphore<vulkan_api> *>(outNativeImport)->semaphore = adopted;

		return succeed(error);
	}

	const adoption_api & adoption_block() AZO_NOEXCEPT
	{
		static const adoption_api block
		{
			.adoptBuffer			  = &vulkan_adopt_buffer,
			.adoptTexture			  = &vulkan_adopt_texture,
			.getNativeBuffer		  = &vulkan_get_native_buffer,
			.getNativeTexture		  = &vulkan_get_native_texture,
			.adoptTextureView		  = &vulkan_adopt_texture_view,
			.adoptSampler			  = &vulkan_adopt_sampler,
			.getNativeTextureView	  = &vulkan_get_native_texture_view,
			.getNativeSampler		  = &vulkan_get_native_sampler,
			.adoptTimeline			  = &vulkan_adopt_timeline,
			.adoptBinarySemaphore	  = &vulkan_adopt_binary_semaphore,
			.getNativeTimeline		  = &vulkan_get_native_timeline,
			.getNativeBinarySemaphore = &vulkan_get_native_binary_semaphore,
		};

		return block;
	}

} // namespace azo::rhi::vulkan
