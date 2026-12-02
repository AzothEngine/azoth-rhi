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

	#include "azoth/base/pp/noexcept.hpp"

	#include "__backends/d3d12/internal.hpp"

namespace azo::rhi::d3d12
{
	namespace
	{
		[[nodiscard]] slot_lifetime lifetime_of(const adopted_lifetime lifetime) AZO_NOEXCEPT
		{
			return lifetime == adopted_lifetime::eRhiOwns ? slot_lifetime::eOwned : slot_lifetime::eAdopted;
		}
	} // namespace

	buffer_handle d3d12_adopt_buffer(void * impl, graphics_api_id api, const void * nativeImport, const adopted_buffer_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.d3d12.adoptBuffer");

		if (api != d3d12_api::Id)
		{
			return fail_value<buffer_handle>(error, error_code::eUnsupportedApi, "import payload API does not match the device backend");
		}

		ID3D12Resource * external = static_cast<const native_buffer<d3d12_api> *>(nativeImport)->resource;
		if (external == nullptr)
		{
			return fail_value<buffer_handle>(error, error_code::eInvalidArgument, "import payload has a null ID3D12Resource");
		}

		auto * device = static_cast<d3d12_device *>(impl);

		return return_value(device->bufferSlots.store(buffer_slot{
								.resource = external,
								.size	  = desc.desc.size,
								.lifetime = lifetime_of(desc.lifetime),
								.desc	  = detail_rhi::recorded(desc.desc),
							}),
			error);
	}

	texture_handle d3d12_adopt_texture(
		void * impl, graphics_api_id api, const void * nativeImport, const adopted_texture_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.d3d12.adoptTexture");

		if (api != d3d12_api::Id)
		{
			return fail_value<texture_handle>(error, error_code::eUnsupportedApi, "import payload API does not match the device backend");
		}

		ID3D12Resource * external = static_cast<const native_texture<d3d12_api> *>(nativeImport)->resource;
		if (external == nullptr)
		{
			return fail_value<texture_handle>(error, error_code::eInvalidArgument, "import payload has a null ID3D12Resource");
		}

		auto * device = static_cast<d3d12_device *>(impl);

		return return_value(device->textureSlots.store(texture_slot{
								.resource	   = external,
								.format		   = map_format(desc.desc.format),
								.rhiFormat	   = desc.desc.format,
								.type		   = desc.desc.type,
								.mipLevels	   = desc.desc.mipLevels,
								.arrayLayers   = desc.desc.arrayLayers,
								.usage		   = desc.desc.usage,
								.mutableFormat = desc.desc.allowFormatViews,
								.lifetime	   = lifetime_of(desc.lifetime),
								.desc		   = detail_rhi::recorded(desc.desc),
							}),
			error);
	}

	bool d3d12_get_native_buffer(void * impl, graphics_api_id api, buffer_handle buffer, void * outNativeImport, rhi::error * error) AZO_NOEXCEPT
	{
		if (api != d3d12_api::Id)
		{
			return fail(error, error_code::eUnsupportedApi, "export payload API does not match the device backend");
		}

		auto * device			 = static_cast<d3d12_device *>(impl);
		const buffer_slot * slot = device->bufferSlots.resolve(buffer, true);
		if (slot == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "export of a buffer this device never created");
		}

		static_cast<native_buffer<d3d12_api> *>(outNativeImport)->resource = slot->resource.Get();

		return succeed(error);
	}

	bool d3d12_get_native_texture(void * impl, graphics_api_id api, texture_handle texture, void * outNativeImport, rhi::error * error) AZO_NOEXCEPT
	{
		if (api != d3d12_api::Id)
		{
			return fail(error, error_code::eUnsupportedApi, "export payload API does not match the device backend");
		}

		auto * device			  = static_cast<d3d12_device *>(impl);
		const texture_slot * slot = device->textureSlots.resolve(texture, true);
		if (slot == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "export of a texture this device never created");
		}

		static_cast<native_texture<d3d12_api> *>(outNativeImport)->resource = slot->resource.Get();

		return succeed(error);
	}

	texture_view_handle d3d12_adopt_texture_view([[maybe_unused]] void * impl, [[maybe_unused]] graphics_api_id api, [[maybe_unused]] const void * nativeImport,
		[[maybe_unused]] const adopted_texture_view_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		return fail_value<texture_view_handle>(
			error, error_code::eUnsupportedFeature, "Direct3D 12 builds views as descriptors and not objects, so there is none to adopt");
	}

	sampler_handle d3d12_adopt_sampler([[maybe_unused]] void * impl, [[maybe_unused]] graphics_api_id api, [[maybe_unused]] const void * nativeImport,
		[[maybe_unused]] const adopted_sampler_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		return fail_value<sampler_handle>(
			error, error_code::eUnsupportedFeature, "Direct3D 12 builds samplers as descriptors and not objects, so there is none to adopt");
	}

	bool d3d12_get_native_texture_view([[maybe_unused]] void * impl, [[maybe_unused]] graphics_api_id api, [[maybe_unused]] texture_view_handle view,
		[[maybe_unused]] void * outNativeImport, rhi::error * error) AZO_NOEXCEPT
	{
		return fail(error, error_code::eUnsupportedFeature, "Direct3D 12 has no view object to hand back");
	}

	bool d3d12_get_native_sampler([[maybe_unused]] void * impl, [[maybe_unused]] graphics_api_id api, [[maybe_unused]] sampler_handle sampler,
		[[maybe_unused]] void * outNativeImport, rhi::error * error) AZO_NOEXCEPT
	{
		return fail(error, error_code::eUnsupportedFeature, "Direct3D 12 has no sampler object to hand back");
	}

	timeline_handle d3d12_adopt_timeline(
		void * impl, graphics_api_id api, const void * nativeImport, const adopted_timeline_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.d3d12.adoptTimeline");
		if (api != d3d12_api::Id)
		{
			return fail_value<timeline_handle>(error, error_code::eUnsupportedApi, "adoption payload API does not match the device backend");
		}

		ID3D12Fence * adopted = static_cast<const native_timeline<d3d12_api> *>(nativeImport)->fence;
		if (adopted == nullptr)
		{
			return fail_value<timeline_handle>(error, error_code::eInvalidArgument, "adoption payload has a null ID3D12Fence");
		}

		auto * device = static_cast<d3d12_device *>(impl);

		return return_value(device->timelineSlots.store(timeline_slot{
								.fence	  = adopted,
								.lifetime = lifetime_of(desc.lifetime),
							}),
			error);
	}

	binary_semaphore_handle d3d12_adopt_binary_semaphore([[maybe_unused]] void * impl, [[maybe_unused]] graphics_api_id api,
		[[maybe_unused]] const void * nativeImport, [[maybe_unused]] const adopted_binary_semaphore_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		return fail_value<binary_semaphore_handle>(error,
			error_code::eUnsupportedFeature,
			"Direct3D 12 models a binary semaphore as a fence plus counters this device advances, which cannot be recovered from an adopted fence");
	}

	bool d3d12_get_native_timeline(void * impl, graphics_api_id api, timeline_handle timeline, void * outNativeImport, rhi::error * error) AZO_NOEXCEPT
	{
		if (api != d3d12_api::Id)
		{
			return fail(error, error_code::eUnsupportedApi, "native payload API does not match the device backend");
		}

		auto * device			   = static_cast<d3d12_device *>(impl);
		const timeline_slot * slot = resolve_timeline(device, timeline);
		if (slot == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "native read of an invalid timeline handle");
		}

		static_cast<native_timeline<d3d12_api> *>(outNativeImport)->fence = slot->fence.Get();

		return succeed(error);
	}

	bool d3d12_get_native_binary_semaphore(
		void * impl, graphics_api_id api, binary_semaphore_handle semaphore, void * outNativeImport, rhi::error * error) AZO_NOEXCEPT
	{
		if (api != d3d12_api::Id)
		{
			return fail(error, error_code::eUnsupportedApi, "native payload API does not match the device backend");
		}

		auto * device					   = static_cast<d3d12_device *>(impl);
		const binary_semaphore_slot * slot = resolve_binary_semaphore(device, semaphore);
		if (slot == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "native read of an invalid binary semaphore handle");
		}

		static_cast<native_binary_semaphore<d3d12_api> *>(outNativeImport)->fence = slot->fence.Get();

		return succeed(error);
	}

} // namespace azo::rhi::d3d12

#endif
