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

#include "__backends/d3d12/internal.hpp"

#include "azoth/base/pp/discard.hpp"
#include "azoth/base/pp/noexcept.hpp"

namespace azo::rhi::d3d12
{
	namespace
	{
		constexpr flags<external_handle_type> ResourceTypes =
			flags<external_handle_type>(external_handle_type::eOpaqueWin32) | external_handle_type::eD3D12Resource;
		constexpr flags<external_handle_type> HeapTypes	 = flags<external_handle_type>(external_handle_type::eOpaqueWin32) | external_handle_type::eD3D12Heap;
		constexpr flags<external_handle_type> FenceTypes = flags<external_handle_type>(external_handle_type::eOpaqueWin32) | external_handle_type::eD3D12Fence;

		constexpr const char * Undeclared = "export of a handle type this object was not created exportable to";

		[[nodiscard]] bool export_object(d3d12_device * device, ID3D12DeviceChild * object, const flags<external_handle_type> declared,
			const flags<external_handle_type> accepted, const external_handle_type type, external_handle * out, rhi::error * error) AZO_NOEXCEPT
		{
			AZO_RHI_PROFILE_ZONE("rhi.d3d12.exportObject");
			if (out == nullptr)
			{
				return fail(error, error_code::eInvalidArgument, "external export needs somewhere to write the handle");
			}

			*out = {};

			if (!declared.contains(type))
			{
				return fail(error, error_code::eInvalidArgument, Undeclared);
			}

			if (!accepted.contains(type))
			{
				return fail(error, error_code::eUnsupportedFeature, "Direct3D 12 does not name this kind of object under that handle type");
			}

			HANDLE handle	 = nullptr;
			const HRESULT hr = device->device->CreateSharedHandle(object, nullptr, GENERIC_ALL, nullptr, &handle);
			if (FAILED(hr))
			{
				return fail_native(error, hr, "ID3D12Device::CreateSharedHandle failed");
			}

			*out = external_handle{
				.type	= type,
				.handle = handle,
			};

			return succeed(error);
		}

		template <class Object>
		[[nodiscard]] bool open_shared(d3d12_device * device, const external_handle & handle, const flags<external_handle_type> accepted, ComPtr<Object> & out,
			rhi::error * error) AZO_NOEXCEPT
		{
			AZO_RHI_PROFILE_ZONE("rhi.d3d12.openShared");
			if (!accepted.contains(handle.type))
			{
				return fail(error, error_code::eUnsupportedFeature, "Direct3D 12 cannot open a handle of that type as this kind of object");
			}

			if (handle.handle == nullptr)
			{
				return fail(error, error_code::eInvalidArgument, "import of a handle carrying no Win32 handle");
			}

			const HRESULT hr = device->device->OpenSharedHandle(handle.handle, IID_PPV_ARGS(out.GetAddressOf()));
			if (FAILED(hr))
			{
				return fail_native(
					error, hr, "the handle names no payload this device can open, which is what a handle from another adapter or a corrupted one reports");
			}

			return succeed(error);
		}
	} // namespace

	bool d3d12_export_buffer(void * impl, const buffer_handle buffer, const external_handle_type type, external_handle * out, rhi::error * error) AZO_NOEXCEPT
	{
		auto * device			 = static_cast<d3d12_device *>(impl);
		const buffer_slot * slot = resolve_buffer(device, buffer);
		if (slot == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "export of an invalid buffer handle");
		}

		return export_object(device, slot->resource.Get(), slot->exportableHandleTypes, ResourceTypes, type, out, error);
	}

	bool d3d12_export_texture(void * impl, const texture_handle texture, const external_handle_type type, external_handle * out, rhi::error * error) AZO_NOEXCEPT
	{
		auto * device			  = static_cast<d3d12_device *>(impl);
		const texture_slot * slot = resolve_texture(device, texture);
		if (slot == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "export of an invalid texture handle");
		}

		return export_object(device, slot->resource.Get(), slot->exportableHandleTypes, ResourceTypes, type, out, error);
	}

	bool d3d12_export_heap(void * impl, const heap_handle heap, const external_handle_type type, external_handle * out, rhi::error * error) AZO_NOEXCEPT
	{
		auto * device		   = static_cast<d3d12_device *>(impl);
		const heap_slot * slot = resolve_heap(device, heap);
		if (slot == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "export of an invalid heap handle");
		}

		return export_object(device, slot->heap.Get(), slot->exportableHandleTypes, HeapTypes, type, out, error);
	}

	bool d3d12_export_timeline(void * impl, const timeline_handle timeline, const external_handle_type type, external_handle * out, rhi::error * error) AZO_NOEXCEPT
	{
		auto * device			   = static_cast<d3d12_device *>(impl);
		const timeline_slot * slot = resolve_timeline(device, timeline);
		if (slot == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "export of an invalid timeline handle");
		}

		return export_object(device, slot->fence.Get(), slot->exportableHandleTypes, FenceTypes, type, out, error);
	}

	bool d3d12_export_binary_semaphore(
		void * impl, const binary_semaphore_handle semaphore, const external_handle_type type, external_handle * out, rhi::error * error) AZO_NOEXCEPT
	{
		auto * device					   = static_cast<d3d12_device *>(impl);
		const binary_semaphore_slot * slot = resolve_binary_semaphore(device, semaphore);
		if (slot == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "export of an invalid binary semaphore handle");
		}

		return export_object(device, slot->fence.Get(), slot->exportableHandleTypes, FenceTypes, type, out, error);
	}

	buffer_handle d3d12_import_buffer(void * impl, const external_buffer_import_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.d3d12.importBuffer");
		auto * device = static_cast<d3d12_device *>(impl);

		ComPtr<ID3D12Resource> resource;
		if (!open_shared(device, desc.handle, ResourceTypes, resource, error))
		{
			return buffer_handle{};
		}

		name_d3d12_object(resource.Get(), desc.desc.debugName, device->debugNames);

		buffer_slot slot
		{
			.resource	 = std::move(resource),
			.size		 = desc.desc.size,
			.hostVisible = false,
			.desc		 = detail_rhi::recorded(desc.desc),
		};

		AZO_RHI_PROFILE_TRACK_ALLOCATION(slot.memory, slot.resource, slot.resource.Get(), slot.size, detail_rhi::GpuBufferPool);

		return return_value(device->bufferSlots.store(std::move(slot)), error);
	}

	texture_handle d3d12_import_texture(void * impl, const external_texture_import_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.d3d12.importTexture");
		auto * device			 = static_cast<d3d12_device *>(impl);
		const DXGI_FORMAT format = map_format(desc.desc.format);
		if (format == DXGI_FORMAT_UNKNOWN)
		{
			return fail_value<texture_handle>(error, error_code::eUnsupportedFormat, "imported texture format is undefined or unsupported");
		}

		ComPtr<ID3D12Resource> resource;
		if (!open_shared(device, desc.handle, ResourceTypes, resource, error))
		{
			return texture_handle{};
		}

		name_d3d12_object(resource.Get(), desc.desc.debugName, device->debugNames);

		texture_slot slot
		{
			.resource	   = std::move(resource),
			.format		   = format,
			.rhiFormat	   = desc.desc.format,
			.type		   = desc.desc.type,
			.mipLevels	   = desc.desc.mipLevels,
			.arrayLayers   = desc.desc.arrayLayers,
			.usage		   = desc.desc.usage,
			.mutableFormat = desc.desc.allowFormatViews,
			.desc		   = detail_rhi::recorded(desc.desc),
		};

#ifdef AZOTH_RHI_ENABLE_PROFILING
		const D3D12_RESOURCE_DESC opened = slot.resource->GetDesc();
		AZO_RHI_PROFILE_TRACK_ALLOCATION(
			slot.memory, slot.resource, slot.resource.Get(), device->device->GetResourceAllocationInfo(0, 1, &opened).SizeInBytes, detail_rhi::GpuTexturePool);
#endif

		return return_value(device->textureSlots.store(std::move(slot)), error);
	}

	heap_handle d3d12_import_heap(void * impl, const external_heap_import_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.d3d12.importHeap");
		auto * device = static_cast<d3d12_device *>(impl);

		ComPtr<ID3D12Heap> heap;
		if (!open_shared(device, desc.handle, HeapTypes, heap, error))
		{
			return heap_handle{};
		}

		const D3D12_HEAP_DESC opened = heap->GetDesc();

		heap_slot slot
		{
			.heap = std::move(heap),
			.type = opened.Properties.Type,
			.size = opened.SizeInBytes,
		};

		AZO_RHI_PROFILE_TRACK_ALLOCATION(slot.memory, slot.heap, slot.heap.Get(), slot.size, detail_rhi::GpuHeapPool);

		return return_value(device->heapSlots.store(std::move(slot)), error);
	}

	timeline_handle d3d12_import_timeline(void * impl, const external_timeline_import_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.d3d12.importTimeline");
		auto * device = static_cast<d3d12_device *>(impl);

		ComPtr<ID3D12Fence> fence;
		if (!open_shared(device, desc.handle, FenceTypes, fence, error))
		{
			return timeline_handle{};
		}

		return return_value(device->timelineSlots.store(timeline_slot{ .fence = std::move(fence) }), error);
	}

	binary_semaphore_handle d3d12_import_binary_semaphore(void * impl, const external_binary_semaphore_import_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.d3d12.importBinarySemaphore");
		auto * device = static_cast<d3d12_device *>(impl);

		ComPtr<ID3D12Fence> fence;
		if (!open_shared(device, desc.handle, FenceTypes, fence, error))
		{
			return binary_semaphore_handle{};
		}

		return return_value(device->binarySemaphoreSlots.store(binary_semaphore_slot{ .fence = std::move(fence) }), error);
	}

	bool d3d12_close_exported_handle([[maybe_unused]] void * impl, const external_handle & handle, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.d3d12.closeExportedHandle");
		switch (handle.type)
		{
		case external_handle_type::eOpaqueWin32:
		case external_handle_type::eD3D12Resource:
		case external_handle_type::eD3D12Heap:
		case external_handle_type::eD3D12Fence:
			if (handle.handle != nullptr)
			{
				AZO_DISCARD(CloseHandle(handle.handle));
			}

			return succeed(error);

		case external_handle_type::eOpaqueWin32Kmt: return succeed(error);

		case external_handle_type::eOpaqueFd:
		case external_handle_type::eDmaBuf:
		case external_handle_type::eMtlSharedEvent:
		case external_handle_type::eMtlSharedTexture: break;
		}

		return fail(error, error_code::eInvalidArgument, "this backend does not produce handles of that type, so it has nothing to release");
	}

	const external_sharing_api & external_sharing_block() AZO_NOEXCEPT
	{
		static const external_sharing_api block
		{
			.exportBuffer		   = &d3d12_export_buffer,
			.exportHeap			   = &d3d12_export_heap,
			.exportTexture		   = &d3d12_export_texture,
			.exportTimeline		   = &d3d12_export_timeline,
			.exportBinarySemaphore = &d3d12_export_binary_semaphore,
			.importBuffer		   = &d3d12_import_buffer,
			.importHeap			   = &d3d12_import_heap,
			.importTexture		   = &d3d12_import_texture,
			.importTimeline		   = &d3d12_import_timeline,
			.importBinarySemaphore = &d3d12_import_binary_semaphore,
			.closeExportedHandle   = &d3d12_close_exported_handle,
		};

		return block;
	}

} // namespace azo::rhi::d3d12
