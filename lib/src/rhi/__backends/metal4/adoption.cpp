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

#include "azoth/base/pp/discard.hpp"
#include "azoth/base/pp/noexcept.hpp"
#include "azoth/rhi/backend/dispatch.hpp"
#include "azoth/rhi/backend/support/__detail/resource_record.hpp"
#include "azoth/rhi/core/profiling.hpp"
#include "azoth/rhi/core/resource_handles.hpp"
#include "azoth/rhi/core/result.hpp"
#include "azoth/rhi/device/api_tags.hpp"
#include "azoth/rhi/native/metal_native.hpp"
#include "azoth/rhi/native/native_access.hpp"
#include "azoth/rhi/resources/pipeline.hpp"

#include "__backends/metal4/internal.hpp"
#include "__backends/metal_common/conversions.hpp"

#include <Foundation/NSSharedPtr.hpp>
#include <Metal/MTLBuffer.hpp>
#include <Metal/MTLEvent.hpp>
#include <Metal/MTLSampler.hpp>
#include <Metal/MTLTexture.hpp>

#include <utility>

namespace azo::rhi::metal4
{
	buffer_handle metal4_adopt_buffer(
		void * impl, graphics_api_id api, const void * nativeImport, [[maybe_unused]] const adopted_buffer_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.metal4.adoptBuffer");

		if (api != metal4_api::Id)
		{
			return fail_value<buffer_handle>(error, error_code::eUnsupportedApi, "import payload API does not match the device backend");
		}

		MTL::Buffer * external = static_cast<const native_buffer<metal4_api> *>(nativeImport)->buffer;
		if (external == nullptr)
		{
			return fail_value<buffer_handle>(error, error_code::eInvalidArgument, "import payload has a null Metal buffer");
		}

		auto * device					  = static_cast<metal4_device *>(impl);
		NS::SharedPtr<MTL::Buffer> buffer = NS::RetainPtr(external);

		const buffer_handle handle = device->buffers.store(metal4_buffer_slot{
			.buffer = std::move(buffer),
			.desc	= detail_rhi::recorded(desc.desc),
		});
		if (!handle.is_valid())
		{
			return fail_value<buffer_handle>(error, error_code::eOutOfHostMemory, "Metal imported buffer tracking failed");
		}

		return return_value(handle, error);
	}

	texture_handle metal4_adopt_texture([[maybe_unused]] void * impl, [[maybe_unused]] graphics_api_id api, [[maybe_unused]] const void * nativeImport,
		[[maybe_unused]] const adopted_texture_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		return fail_value<texture_handle>(error, error_code::eUnsupportedFeature, "Metal texture import is not implemented yet");
	}

	bool metal4_get_native_buffer(void * impl, graphics_api_id api, buffer_handle buffer, void * outNativeImport, rhi::error * error) AZO_NOEXCEPT
	{
		if (api != metal4_api::Id)
		{
			return fail(error, error_code::eUnsupportedApi, "export payload API does not match the device backend");
		}

		auto * device = static_cast<metal4_device *>(impl);

		const auto * tracked = device->buffers.resolve(buffer, HandleAlreadyChecked);
		if (tracked == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "export of a buffer this device never created");
		}

		static_cast<native_buffer<metal4_api> *>(outNativeImport)->buffer = tracked->buffer.get();

		return succeed(error);
	}

	bool metal4_get_native_texture([[maybe_unused]] void * impl, [[maybe_unused]] graphics_api_id api, [[maybe_unused]] texture_handle texture,
		[[maybe_unused]] void * outNativeImport, rhi::error * error) AZO_NOEXCEPT
	{
		return fail(error, error_code::eUnsupportedFeature, "Metal texture export is not implemented yet");
	}

	acceleration_structure_handle metal4_create_acceleration_structure(
		[[maybe_unused]] void * impl, [[maybe_unused]] const acceleration_structure_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		return fail_value<acceleration_structure_handle>(error, error_code::eUnsupportedFeature, "Metal RHI backend does not support ray tracing");
	}

	ray_tracing_pipeline_handle metal4_create_ray_tracing_pipeline(
		[[maybe_unused]] void * impl, [[maybe_unused]] const ray_tracing_pipeline_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		return fail_value<ray_tracing_pipeline_handle>(error, error_code::eUnsupportedFeature, "Metal RHI backend does not support ray tracing");
	}

	bool metal4_begin_native_mutation(void * impl, graphics_api_id api, [[maybe_unused]] const native_mutation_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		if (api != metal4_api::Id)
		{
			return fail(error, error_code::eUnsupportedApi, "native mutation API does not match the device backend");
		}

		if (!list_takes(list_of(static_cast<metal4_object *>(impl)), record_scope::eAnywhere, error))
		{
			return false;
		}

		return succeed(error);
	}

	bool metal4_end_native_mutation(void * impl, [[maybe_unused]] const native_mutation_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		if (!list_takes(list_of(static_cast<metal4_object *>(impl)), record_scope::eAnywhere, error))
		{
			return false;
		}

		return succeed(error);
	}

	texture_view_handle metal4_adopt_texture_view(
		void * impl, const graphics_api_id api, const void * nativeImport, const adopted_texture_view_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.metal4.adoptTextureView");
		if (api != metal4_api::Id)
		{
			return fail_value<texture_view_handle>(error, error_code::eUnsupportedApi, "adoption payload API does not match the device backend");
		}

		MTL::Texture * adopted = static_cast<const native_texture_view<metal4_api> *>(nativeImport)->texture;
		if (adopted == nullptr)
		{
			return fail_value<texture_view_handle>(error, error_code::eInvalidArgument, "adoption payload has a null MTLTexture");
		}

		auto * device = static_cast<metal4_device *>(impl);
		if (device->textures.resolve(desc.texture, HandleAlreadyChecked) == nullptr)
		{
			return fail_value<texture_view_handle>(error, error_code::eInvalidHandle, "an adopted texture view names a texture this device never handed out");
		}

		const texture_view_handle handle = device->textureViews.store(metal4_texture_view_slot{ .texture = NS::RetainPtr(adopted) });
		if (!handle.is_valid())
		{
			return fail_value<texture_view_handle>(error, error_code::eOutOfHostMemory, "Metal adopted texture view tracking failed");
		}

		set_metal_label(adopted, desc.debugName);

		return return_value(handle, error);
	}

	sampler_handle metal4_adopt_sampler(
		void * impl, const graphics_api_id api, const void * nativeImport, const adopted_sampler_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.metal4.adoptSampler");
		if (api != metal4_api::Id)
		{
			return fail_value<sampler_handle>(error, error_code::eUnsupportedApi, "adoption payload API does not match the device backend");
		}

		MTL::SamplerState * adopted = static_cast<const native_sampler<metal4_api> *>(nativeImport)->sampler;
		if (adopted == nullptr)
		{
			return fail_value<sampler_handle>(error, error_code::eInvalidArgument, "adoption payload has a null MTLSamplerState");
		}

		auto * device				= static_cast<metal4_device *>(impl);
		const sampler_handle handle = device->samplers.store(NS::RetainPtr(adopted));
		if (!handle.is_valid())
		{
			return fail_value<sampler_handle>(error, error_code::eOutOfHostMemory, "Metal adopted sampler tracking failed");
		}

		AZO_DISCARD(desc);

		return return_value(handle, error);
	}

	bool metal4_get_native_texture_view(
		void * impl, const graphics_api_id api, const texture_view_handle view, void * outNativeImport, rhi::error * error) AZO_NOEXCEPT
	{
		if (api != metal4_api::Id)
		{
			return fail(error, error_code::eUnsupportedApi, "native payload API does not match the device backend");
		}

		auto * device	  = static_cast<metal4_device *>(impl);
		const auto * slot = device->textureViews.resolve(view, HandleAlreadyChecked);
		if (slot == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "native read of an invalid texture view handle");
		}

		static_cast<native_texture_view<metal4_api> *>(outNativeImport)->texture = slot->texture.get();

		return succeed(error);
	}

	bool metal4_get_native_sampler(void * impl, const graphics_api_id api, const sampler_handle sampler, void * outNativeImport, rhi::error * error) AZO_NOEXCEPT
	{
		if (api != metal4_api::Id)
		{
			return fail(error, error_code::eUnsupportedApi, "native payload API does not match the device backend");
		}

		auto * device	  = static_cast<metal4_device *>(impl);
		const auto * slot = device->samplers.resolve(sampler, HandleAlreadyChecked);
		if (slot == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "native read of an invalid sampler handle");
		}

		static_cast<native_sampler<metal4_api> *>(outNativeImport)->sampler = slot->get();

		return succeed(error);
	}

	timeline_handle metal4_adopt_timeline(
		void * impl, const graphics_api_id api, const void * nativeImport, const adopted_timeline_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.metal4.adoptTimeline");
		if (api != metal4_api::Id)
		{
			return fail_value<timeline_handle>(error, error_code::eUnsupportedApi, "adoption payload API does not match the device backend");
		}

		MTL::SharedEvent * adopted = static_cast<const native_timeline<metal4_api> *>(nativeImport)->event;
		if (adopted == nullptr)
		{
			return fail_value<timeline_handle>(error, error_code::eInvalidArgument, "adoption payload has a null MTLSharedEvent");
		}

		auto * device				 = static_cast<metal4_device *>(impl);
		const timeline_handle handle = device->timelines.store(metal4_timeline{ .event = NS::RetainPtr(adopted) });
		if (!handle.is_valid())
		{
			return fail_value<timeline_handle>(error, error_code::eOutOfHostMemory, "Metal adopted timeline tracking failed");
		}

		AZO_DISCARD(desc);

		return return_value(handle, error);
	}

	binary_semaphore_handle metal4_adopt_binary_semaphore(
		void * impl, const graphics_api_id api, const void * nativeImport, const adopted_binary_semaphore_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.metal4.adoptBinarySemaphore");
		if (api != metal4_api::Id)
		{
			return fail_value<binary_semaphore_handle>(error, error_code::eUnsupportedApi, "adoption payload API does not match the device backend");
		}

		MTL::SharedEvent * adopted = static_cast<const native_binary_semaphore<metal4_api> *>(nativeImport)->event;
		if (adopted == nullptr)
		{
			return fail_value<binary_semaphore_handle>(error, error_code::eInvalidArgument, "adoption payload has a null MTLSharedEvent");
		}

		auto * device						 = static_cast<metal4_device *>(impl);
		const binary_semaphore_handle handle = device->binarySemaphores.store(metal4_binary_semaphore{
			.event = NS::RetainPtr(adopted),
			.value = 0,
		});
		if (!handle.is_valid())
		{
			return fail_value<binary_semaphore_handle>(error, error_code::eOutOfHostMemory, "Metal adopted binary semaphore tracking failed");
		}

		AZO_DISCARD(desc);

		return return_value(handle, error);
	}

	bool metal4_get_native_timeline(void * impl, const graphics_api_id api, const timeline_handle timeline, void * outNativeImport, rhi::error * error) AZO_NOEXCEPT
	{
		if (api != metal4_api::Id)
		{
			return fail(error, error_code::eUnsupportedApi, "native payload API does not match the device backend");
		}

		auto * device	  = static_cast<metal4_device *>(impl);
		const auto * slot = device->timelines.resolve(timeline, HandleAlreadyChecked);
		if (slot == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "native read of an invalid timeline handle");
		}

		static_cast<native_timeline<metal4_api> *>(outNativeImport)->event = slot->event.get();

		return succeed(error);
	}

	bool metal4_get_native_binary_semaphore(
		void * impl, const graphics_api_id api, const binary_semaphore_handle semaphore, void * outNativeImport, rhi::error * error) AZO_NOEXCEPT
	{
		if (api != metal4_api::Id)
		{
			return fail(error, error_code::eUnsupportedApi, "native payload API does not match the device backend");
		}

		auto * device	  = static_cast<metal4_device *>(impl);
		const auto * slot = device->binarySemaphores.resolve(semaphore, HandleAlreadyChecked);
		if (slot == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "native read of an invalid binary semaphore handle");
		}

		static_cast<native_binary_semaphore<metal4_api> *>(outNativeImport)->event = slot->event.get();

		return succeed(error);
	}

} // namespace azo::rhi::metal4
