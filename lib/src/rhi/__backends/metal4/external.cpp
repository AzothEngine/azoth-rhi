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

#include "azoth/rhi/core/external.hpp"

#include "azoth/base/pp/noexcept.hpp"
#include "azoth/rhi/backend/blocks/device.hpp"
#include "azoth/rhi/backend/dispatch.hpp"
#include "azoth/rhi/backend/support/__detail/resource_record.hpp"
#include "azoth/rhi/commands/sync.hpp"
#include "azoth/rhi/core/flags.hpp"
#include "azoth/rhi/core/profiling.hpp"
#include "azoth/rhi/core/resource_handles.hpp"
#include "azoth/rhi/core/result.hpp"
#include "azoth/rhi/resources/resources.hpp"

#include "__backends/metal4/internal.hpp"
#include "__backends/metal_common/conversions.hpp"

#include <Foundation/NSObject.hpp>
#include <Foundation/NSSharedPtr.hpp>
#include <Metal/MTLEvent.hpp>
#include <Metal/MTLTexture.hpp>

#include <utility>

namespace azo::rhi::metal4
{
	namespace
	{
		constexpr const char * Undeclared = "export of a handle type this object was not created exportable to";
		constexpr const char * NoBuffers  = "Metal has no shared buffer, so nothing here can be exported or imported as one";
		constexpr const char * NoHeaps	  = "Metal has no shared heap, so nothing here can be exported or imported as one";

		[[nodiscard]] bool return_object(NS::Object * object, const external_handle_type type, external_handle * out, rhi::error * error) AZO_NOEXCEPT
		{
			if (object == nullptr)
			{
				return fail(error, error_code::eNativeApiError, "Metal produced no handle for an object created shared");
			}

			*out = external_handle{
				.type	= type,
				.handle = object,
			};

			return succeed(error);
		}

		[[nodiscard]] bool check_export(
			const flags<external_handle_type> declared, const external_handle_type wanted, const external_handle_type only, rhi::error * error) AZO_NOEXCEPT
		{
			if (wanted != only)
			{
				return fail(error, error_code::eUnsupportedFeature, "Metal names this kind of object under one handle type only, and it is not that one");
			}

			return declared.contains(wanted) ? true : fail(error, error_code::eInvalidArgument, Undeclared);
		}
	} // namespace

	bool metal4_export_buffer([[maybe_unused]] void * impl, [[maybe_unused]] const buffer_handle buffer, [[maybe_unused]] const external_handle_type type,
		external_handle * out, rhi::error * error) AZO_NOEXCEPT
	{
		if (out != nullptr)
		{
			*out = {};
		}

		return fail(error, error_code::eUnsupportedFeature, NoBuffers);
	}

	bool metal4_export_heap([[maybe_unused]] void * impl, [[maybe_unused]] const heap_handle heap, [[maybe_unused]] const external_handle_type type,
		external_handle * out, rhi::error * error) AZO_NOEXCEPT
	{
		if (out != nullptr)
		{
			*out = {};
		}

		return fail(error, error_code::eUnsupportedFeature, NoHeaps);
	}

	bool metal4_export_texture(void * impl, const texture_handle texture, const external_handle_type type, external_handle * out, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.metal4.exportTexture");
		if (out == nullptr)
		{
			return fail(error, error_code::eInvalidArgument, "external export needs somewhere to write the handle");
		}

		*out		  = {};
		auto * device = static_cast<metal4_device *>(impl);

		const metal4_texture_slot * slot = device->textures.resolve(texture, HandleAlreadyChecked);
		if (slot == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "export of an invalid texture handle");
		}

		if (!slot->shared)
		{
			return fail(error, error_code::eInvalidArgument, Undeclared);
		}

		if (type != external_handle_type::eMtlSharedTexture)
		{
			return fail(error, error_code::eUnsupportedFeature, "Metal names a texture under MTLSharedTextureHandle and nothing else");
		}

		return return_object(slot->texture->newSharedTextureHandle(), type, out, error);
	}

	bool metal4_export_timeline(
		void * impl, const timeline_handle timeline, const external_handle_type type, external_handle * out, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.metal4.exportTimeline");
		if (out == nullptr)
		{
			return fail(error, error_code::eInvalidArgument, "external export needs somewhere to write the handle");
		}

		*out		  = {};
		auto * device = static_cast<metal4_device *>(impl);

		const metal4_timeline * slot = device->timelines.resolve(timeline, HandleAlreadyChecked);
		if (slot == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "export of an invalid timeline handle");
		}

		if (!check_export(slot->exportableHandleTypes, type, external_handle_type::eMtlSharedEvent, error))
		{
			return false;
		}

		return return_object(slot->event->newSharedEventHandle(), type, out, error);
	}

	bool metal4_export_binary_semaphore(
		void * impl, const binary_semaphore_handle semaphore, const external_handle_type type, external_handle * out, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.metal4.exportBinarySemaphore");
		if (out == nullptr)
		{
			return fail(error, error_code::eInvalidArgument, "external export needs somewhere to write the handle");
		}

		*out		  = {};
		auto * device = static_cast<metal4_device *>(impl);

		const metal4_binary_semaphore * slot = device->binarySemaphores.resolve(semaphore, HandleAlreadyChecked);
		if (slot == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "export of an invalid binary semaphore handle");
		}

		if (!check_export(slot->exportableHandleTypes, type, external_handle_type::eMtlSharedEvent, error))
		{
			return false;
		}

		return return_object(slot->event->newSharedEventHandle(), type, out, error);
	}

	buffer_handle metal4_import_buffer([[maybe_unused]] void * impl, [[maybe_unused]] const external_buffer_import_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		return fail_value<buffer_handle>(error, error_code::eUnsupportedFeature, NoBuffers);
	}

	heap_handle metal4_import_heap([[maybe_unused]] void * impl, [[maybe_unused]] const external_heap_import_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		return fail_value<heap_handle>(error, error_code::eUnsupportedFeature, NoHeaps);
	}

	texture_handle metal4_import_texture(void * impl, const external_texture_import_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.metal4.importTexture");
		auto * device = static_cast<metal4_device *>(impl);

		if (desc.handle.type != external_handle_type::eMtlSharedTexture)
		{
			return fail_value<texture_handle>(error, error_code::eUnsupportedFeature, "Metal opens a texture from an MTLSharedTextureHandle and nothing else");
		}

		if (desc.handle.handle == nullptr)
		{
			return fail_value<texture_handle>(error, error_code::eInvalidArgument, "import of a handle carrying no Metal object");
		}

		if (build_texture_descriptor(desc.desc, error).get() == nullptr)
		{
			return texture_handle{};
		}

		MTL::Texture * raw = device->device->newSharedTexture(static_cast<const MTL::SharedTextureHandle *>(desc.handle.handle));
		if (raw == nullptr)
		{
			return fail_value<texture_handle>(
				error, error_code::eNativeApiError, "the handle names no texture this device can open, which is what a handle from another device reports");
		}

		set_metal_label(raw, desc.desc.debugName);
		NS::SharedPtr<MTL::Texture> texture = NS::TransferPtr(raw);

		metal4_texture_slot slot
		{
			.texture	   = std::move(texture),
			.format		   = desc.desc.format,
			.usage		   = desc.desc.usage,
			.mutableFormat = desc.desc.allowFormatViews,
			.shared		   = false,
			.desc		   = detail_rhi::recorded(desc.desc),
		};
		AZO_RHI_PROFILE_TRACK_ALLOCATION(slot.memory, slot.texture, slot.texture.get(), slot.texture->allocatedSize(), detail_rhi::GpuTexturePool);

		const texture_handle handle = device->textures.store(std::move(slot));
		if (!handle.is_valid())
		{
			return fail_value<texture_handle>(error, error_code::eOutOfHostMemory, "Metal imported texture handle tracking failed");
		}

		return return_value(handle, error);
	}

	timeline_handle metal4_import_timeline(void * impl, const external_timeline_import_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.metal4.importTimeline");
		auto * device = static_cast<metal4_device *>(impl);

		if (desc.handle.type != external_handle_type::eMtlSharedEvent)
		{
			return fail_value<timeline_handle>(error, error_code::eUnsupportedFeature, "Metal opens a timeline from an MTLSharedEventHandle and nothing else");
		}

		if (desc.handle.handle == nullptr)
		{
			return fail_value<timeline_handle>(error, error_code::eInvalidArgument, "import of a handle carrying no Metal object");
		}

		MTL::SharedEvent * raw = device->device->newSharedEvent(static_cast<const MTL::SharedEventHandle *>(desc.handle.handle));
		if (raw == nullptr)
		{
			return fail_value<timeline_handle>(
				error, error_code::eNativeApiError, "the handle names no event this device can open, which is what a handle from another device reports");
		}

		const timeline_handle handle = device->timelines.store(metal4_timeline{ .event = NS::TransferPtr(raw) });
		if (!handle.is_valid())
		{
			return fail_value<timeline_handle>(error, error_code::eOutOfHostMemory, "Metal imported timeline handle tracking failed");
		}

		return return_value(handle, error);
	}

	binary_semaphore_handle metal4_import_binary_semaphore(void * impl, const external_binary_semaphore_import_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.metal4.importBinarySemaphore");
		auto * device = static_cast<metal4_device *>(impl);

		if (desc.handle.type != external_handle_type::eMtlSharedEvent)
		{
			return fail_value<binary_semaphore_handle>(
				error, error_code::eUnsupportedFeature, "Metal opens a binary semaphore from an MTLSharedEventHandle and nothing else");
		}

		if (desc.handle.handle == nullptr)
		{
			return fail_value<binary_semaphore_handle>(error, error_code::eInvalidArgument, "import of a handle carrying no Metal object");
		}

		MTL::SharedEvent * raw = device->device->newSharedEvent(static_cast<const MTL::SharedEventHandle *>(desc.handle.handle));
		if (raw == nullptr)
		{
			return fail_value<binary_semaphore_handle>(
				error, error_code::eNativeApiError, "the handle names no event this device can open, which is what a handle from another device reports");
		}

		const binary_semaphore_handle handle = device->binarySemaphores.store(metal4_binary_semaphore{ .event = NS::TransferPtr(raw) });
		if (!handle.is_valid())
		{
			return fail_value<binary_semaphore_handle>(error, error_code::eOutOfHostMemory, "Metal imported binary semaphore handle tracking failed");
		}

		return return_value(handle, error);
	}

	bool metal4_close_exported_handle([[maybe_unused]] void * impl, const external_handle & handle, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.metal4.closeExportedHandle");
		switch (handle.type)
		{
		case external_handle_type::eMtlSharedEvent:
		case external_handle_type::eMtlSharedTexture:
			if (handle.handle != nullptr)
			{
				static_cast<NS::Object *>(handle.handle)->release();
			}

			return succeed(error);

		case external_handle_type::eOpaqueFd:
		case external_handle_type::eOpaqueWin32:
		case external_handle_type::eOpaqueWin32Kmt:
		case external_handle_type::eD3D12Resource:
		case external_handle_type::eD3D12Heap:
		case external_handle_type::eD3D12Fence:
		case external_handle_type::eDmaBuf:			break;
		}

		return fail(error, error_code::eInvalidArgument, "this backend does not produce handles of that type, so it has nothing to release");
	}

	const external_sharing_api & external_sharing_block() AZO_NOEXCEPT
	{
		static const external_sharing_api block
		{
			.exportBuffer		   = &metal4_export_buffer,
			.exportHeap			   = &metal4_export_heap,
			.exportTexture		   = &metal4_export_texture,
			.exportTimeline		   = &metal4_export_timeline,
			.exportBinarySemaphore = &metal4_export_binary_semaphore,
			.importBuffer		   = &metal4_import_buffer,
			.importHeap			   = &metal4_import_heap,
			.importTexture		   = &metal4_import_texture,
			.importTimeline		   = &metal4_import_timeline,
			.importBinarySemaphore = &metal4_import_binary_semaphore,
			.closeExportedHandle   = &metal4_close_exported_handle,
		};

		return block;
	}

} // namespace azo::rhi::metal4
