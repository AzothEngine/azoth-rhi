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
#include "azoth/rhi/backend/dispatch.hpp"
#include "azoth/rhi/backend/support/__detail/resource_record.hpp"
#include "azoth/rhi/core/profiling.hpp"
#include "azoth/rhi/core/resource_handles.hpp"
#include "azoth/rhi/core/result.hpp"
#include "azoth/rhi/resources/resources.hpp"

#include "__backends/metal/internal.hpp"
#include "__backends/metal_common/conversions.hpp"

#include <Foundation/NSAutoreleasePool.hpp>
#include <Foundation/NSSharedPtr.hpp>
#include <Foundation/NSString.hpp>
#include <Foundation/NSTypes.hpp>
#include <Metal/MTLBuffer.hpp>
#include <Metal/MTLHeap.hpp>
#include <Metal/MTLResource.hpp>
#include <Metal/MTLTexture.hpp>

#include <utility>

namespace azo::rhi::metal
{
	[[nodiscard]] MTL::Heap * resolve_heap(metal_device * device, heap_handle handle) AZO_NOEXCEPT
	{
		const auto * tracked = device->heaps.resolve(handle, HandleAlreadyChecked);

		return tracked != nullptr ? tracked->heap.get() : nullptr;
	}

	heap_handle metal_create_heap(void * impl, const heap_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		if (!metal_refuse_unexportable(desc.exportableHandleTypes, {}, "Metal exports no heaps, so a heap cannot be created exportable", error))
		{
			return heap_handle{};
		}

		AZO_RHI_PROFILE_ZONE("rhi.metal.createHeap");

		if (desc.size == 0)
		{
			return fail_value<heap_handle>(error, error_code::eInvalidArgument, "heap size must be non-zero");
		}

		auto * device = static_cast<metal_device *>(impl);

		NS::SharedPtr<MTL::HeapDescriptor> descriptor = NS::TransferPtr(MTL::HeapDescriptor::alloc()->init());
		descriptor->setType(MTL::HeapTypePlacement);
		descriptor->setStorageMode(metal_heap_storage(desc.type));
		descriptor->setHazardTrackingMode(MTL::HazardTrackingModeTracked);
		descriptor->setSize(desc.size);

		MTL::Heap * raw = device->device->newHeap(descriptor.get());
		if (raw == nullptr)
		{
			return fail_value<heap_handle>(error, error_code::eOutOfDeviceMemory, "Metal heap allocation failed");
		}

		if (desc.debugName != nullptr)
		{
			const NS::SharedPtr<NS::AutoreleasePool> labelPool = NS::TransferPtr(NS::AutoreleasePool::alloc()->init());
			raw->setLabel(NS::String::string(desc.debugName, NS::UTF8StringEncoding));
		}

		NS::SharedPtr<MTL::Heap> heap = NS::TransferPtr(raw);

		AZO_RHI_PROFILE_PLOT("rhi.metal.allocatedBytes", device->device->currentAllocatedSize());

		metal_heap_slot slot
		{
			.heap = std::move(heap),
		};

		AZO_RHI_PROFILE_TRACK_ALLOCATION(slot.memory, slot.heap, slot.heap.get(), slot.heap->size(), detail_rhi::GpuHeapPool);

		const heap_handle handle = device->ledger_for(resource_type::eHeap).store_admitted(device->heaps, std::move(slot), raw);
		if (!handle.is_valid())
		{
			return fail_value<heap_handle>(error, error_code::eOutOfHostMemory, "Metal heap handle tracking failed");
		}

		return return_value(handle, error);
	}

	buffer_handle metal_create_placed_buffer(void * impl, const placed_buffer_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.metal.createPlacedBuffer");

		if (desc.buffer.size == 0)
		{
			return fail_value<buffer_handle>(error, error_code::eInvalidArgument, "placed buffer size must be non-zero");
		}

		auto * device = static_cast<metal_device *>(impl);

		MTL::Heap * heap = resolve_heap(device, desc.heap);
		if (heap == nullptr)
		{
			return fail_value<buffer_handle>(error, error_code::eInvalidHandle, "placed buffer names a heap this device never created");
		}

		MTL::Buffer * raw = heap->newBuffer(static_cast<NS::UInteger>(desc.buffer.size), metal_resource_options(heap->storageMode()), desc.offset);
		if (raw == nullptr)
		{
			return fail_value<buffer_handle>(error, error_code::eOutOfDeviceMemory, "Metal placed buffer allocation failed");
		}

		set_metal_label(raw, desc.buffer.debugName);
		NS::SharedPtr<MTL::Buffer> buffer = NS::TransferPtr(raw);

		const buffer_handle handle = device->buffers.store(metal_buffer_slot{
			.buffer = std::move(buffer),
			.desc	= detail_rhi::recorded(desc.buffer),
		});

		if (!handle.is_valid())
		{
			return fail_value<buffer_handle>(error, error_code::eOutOfHostMemory, "Metal placed buffer handle tracking failed");
		}

		return return_value(handle, error);
	}

	texture_handle metal_create_placed_texture(void * impl, const placed_texture_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.metal.createPlacedTexture");

		auto * device = static_cast<metal_device *>(impl);

		NS::SharedPtr<MTL::TextureDescriptor> descriptor = build_texture_descriptor(desc.texture, error);
		if (descriptor.get() == nullptr)
		{
			return {};
		}

		MTL::Heap * heap = resolve_heap(device, desc.heap);
		if (heap == nullptr)
		{
			return fail_value<texture_handle>(error, error_code::eInvalidHandle, "placed texture names a heap this device never created");
		}

		descriptor->setStorageMode(heap->storageMode());

		MTL::Texture * raw = heap->newTexture(descriptor.get(), desc.offset);
		if (raw == nullptr)
		{
			return fail_value<texture_handle>(error, error_code::eOutOfDeviceMemory, "Metal placed texture allocation failed");
		}

		set_metal_label(raw, desc.texture.debugName);
		NS::SharedPtr<MTL::Texture> texture = NS::TransferPtr(raw);

		const texture_handle handle = device->textures.store(metal_texture_slot{
			.texture	   = std::move(texture),
			.format		   = desc.texture.format,
			.usage		   = desc.texture.usage,
			.mutableFormat = desc.texture.allowFormatViews,
			.desc		   = detail_rhi::recorded(desc.texture),
		});

		if (!handle.is_valid())
		{
			return fail_value<texture_handle>(error, error_code::eOutOfHostMemory, "Metal placed texture handle tracking failed");
		}

		return return_value(handle, error);
	}

} // namespace azo::rhi::metal
