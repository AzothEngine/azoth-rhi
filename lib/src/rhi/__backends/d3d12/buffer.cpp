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

	#include "azoth/base/pp/discard.hpp"
	#include "azoth/base/pp/noexcept.hpp"

	#include "__backends/d3d12/internal.hpp"

namespace azo::rhi::d3d12
{
	[[nodiscard]] buffer_slot * resolve_buffer(d3d12_device * device, buffer_handle handle) AZO_NOEXCEPT
	{
		buffer_slot * slot = device->bufferSlots.resolve(handle, HandleAlreadyChecked);

		return slot != nullptr && slot->resource != nullptr ? slot : nullptr;
	}

	[[nodiscard]] D3D12_HEAP_TYPE map_heap_type(memory_usage memory, bool & hostVisible) AZO_NOEXCEPT
	{
		switch (memory)
		{
		case memory_usage::eCpuUpload:
		case memory_usage::eCpuToGpu:	 hostVisible = true; return D3D12_HEAP_TYPE_UPLOAD;
		case memory_usage::eCpuReadback:
		case memory_usage::eGpuToCpu:	 hostVisible = true; return D3D12_HEAP_TYPE_READBACK;
		default:						 hostVisible = false; return D3D12_HEAP_TYPE_DEFAULT;
		}
	}

	[[nodiscard]] D3D12_RESOURCE_STATES initial_buffer_state(D3D12_HEAP_TYPE heap, rhi::flags<buffer_usage> usage) AZO_NOEXCEPT
	{
		if (usage.contains(buffer_usage::eAccelerationStructureStorage))
		{
			return D3D12_RESOURCE_STATE_RAYTRACING_ACCELERATION_STRUCTURE;
		}

		switch (heap)
		{
		case D3D12_HEAP_TYPE_UPLOAD:   return D3D12_RESOURCE_STATE_GENERIC_READ;
		case D3D12_HEAP_TYPE_READBACK: return D3D12_RESOURCE_STATE_COPY_DEST;
		default:					   return D3D12_RESOURCE_STATE_COMMON;
		}
	}

	[[nodiscard]] D3D12_RESOURCE_FLAGS map_buffer_resource_flags(rhi::flags<buffer_usage> usage) AZO_NOEXCEPT
	{
		D3D12_RESOURCE_FLAGS flags = D3D12_RESOURCE_FLAG_NONE;
		if (usage.contains(buffer_usage::eStorage) || usage.contains(buffer_usage::eAccelerationStructureStorage))
		{
			flags |= D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
		}

		return flags;
	}

	[[nodiscard]] bool bound_buffer_range(std::uint64_t bufferSize, std::uint64_t offset, std::uint64_t & size) AZO_NOEXCEPT
	{
		if (offset > bufferSize)
		{
			return false;
		}

		if (size == std::numeric_limits<std::uint64_t>::max())
		{
			size = bufferSize - offset;
			return true;
		}

		return size <= bufferSize - offset;
	}

	buffer_handle d3d12_create_buffer(void * impl, const buffer_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		if (!d3d12_refuse_unexportable(desc.exportableHandleTypes,
				flags<external_handle_type>(external_handle_type::eOpaqueWin32) | external_handle_type::eD3D12Resource,
				"buffer creation asked for an external handle type Direct3D 12 cannot export",
				error))
		{
			return buffer_handle{};
		}

		AZO_RHI_PROFILE_ZONE("rhi.d3d12.createBuffer");

		auto * device = static_cast<d3d12_device *>(impl);

		if (desc.size == 0)
		{
			return fail_value<buffer_handle>(error, error_code::eInvalidArgument, "buffer size must be greater than zero");
		}

		bool hostVisible			   = false;
		const D3D12_HEAP_TYPE heapType = map_heap_type(desc.memory, hostVisible);

		if (desc.usage.contains(buffer_usage::eAccelerationStructureStorage) && heapType != D3D12_HEAP_TYPE_DEFAULT)
		{
			return fail_value<buffer_handle>(error,
				error_code::eInvalidArgument,
				"an acceleration structure buffer must be device local, since Direct3D 12 places one only in the default heap");
		}

		D3D12_RESOURCE_DESC resourceDesc{};
		resourceDesc.Dimension		  = D3D12_RESOURCE_DIMENSION_BUFFER;
		resourceDesc.Width			  = desc.size;
		resourceDesc.Height			  = 1;
		resourceDesc.DepthOrArraySize = 1;
		resourceDesc.MipLevels		  = 1;
		resourceDesc.Format			  = DXGI_FORMAT_UNKNOWN;
		resourceDesc.SampleDesc.Count = 1;
		resourceDesc.Layout			  = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
		resourceDesc.Flags			  = map_buffer_resource_flags(desc.usage);

		if (hostVisible)
		{
			resourceDesc.Flags &= ~D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
		}

		if (desc.usage.contains(buffer_usage::eUniform))
		{
			resourceDesc.Width = (desc.size + 255) & ~static_cast<std::uint64_t>(255);
		}

		if (desc.allowSparseBinding)
		{
			if (!desc.exportableHandleTypes.empty())
			{
				return fail_value<buffer_handle>(error,
					error_code::eUnsupportedFeature,
					"Direct3D 12 shares memory through a heap and a reserved resource has none, so a sparse buffer cannot also be exportable");
			}

			ComPtr<ID3D12Resource> reserved;
			if (FAILED(device->device->CreateReservedResource(
					&resourceDesc, initial_buffer_state(D3D12_HEAP_TYPE_DEFAULT, desc.usage), nullptr, IID_PPV_ARGS(reserved.GetAddressOf()))))
			{
				return fail_value<buffer_handle>(error, error_code::eOutOfDeviceMemory, "CreateReservedResource failed for a sparse buffer");
			}

			name_d3d12_object(reserved.Get(), desc.debugName, device->debugNames);

			return return_value(device->bufferSlots.store(buffer_slot{
									.resource	 = std::move(reserved),
									.size		 = desc.size,
									.hostVisible = false,
									.reserved	 = true,
									.desc		 = detail_rhi::recorded(desc),
								}),
				error);
		}

		D3D12MA::ALLOCATION_DESC allocationDesc{};
		allocationDesc.HeapType = heapType;

		if (!desc.exportableHandleTypes.empty())
		{
			if (heapType != D3D12_HEAP_TYPE_DEFAULT)
			{
				return fail_value<buffer_handle>(
					error, error_code::eUnsupportedFeature, "Direct3D 12 cannot share upload or readback memory, so an exportable buffer must be device local");
			}

			allocationDesc.ExtraHeapFlags |= D3D12_HEAP_FLAG_SHARED;
			allocationDesc.Flags |= D3D12MA::ALLOCATION_FLAG_COMMITTED;
		}

		ComPtr<D3D12MA::Allocation> allocation;
		ComPtr<ID3D12Resource> resource;
		const HRESULT hr = device->allocator->CreateResource(&allocationDesc,
			&resourceDesc,
			initial_buffer_state(heapType, desc.usage),
			nullptr,
			allocation.GetAddressOf(),
			IID_PPV_ARGS(resource.GetAddressOf()));
		if (FAILED(hr))
		{
			return fail_value<buffer_handle>(error, error_code::eOutOfDeviceMemory, "D3D12MA::CreateResource failed for a buffer");
		}

		name_d3d12_object(resource.Get(), desc.debugName, device->debugNames);

		buffer_slot slot
		{
			.allocation			   = std::move(allocation),
			.resource			   = std::move(resource),
			.size				   = desc.size,
			.hostVisible		   = hostVisible,
			.heapType			   = heapType,
			.exportableHandleTypes = desc.exportableHandleTypes,
			.desc				   = detail_rhi::recorded(desc),
		};

		AZO_RHI_PROFILE_TRACK_ALLOCATION(slot.memory, slot.resource, slot.resource.Get(), slot.allocation->GetSize(), detail_rhi::GpuBufferPool);

		return return_value(device->bufferSlots.store(std::move(slot)), error);
	}

	mapped_memory d3d12_map(void * impl, buffer_handle handle, const map_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.d3d12.map");

		auto * device	   = static_cast<d3d12_device *>(impl);
		buffer_slot * slot = resolve_buffer(device, handle);
		if (slot == nullptr)
		{
			return fail_value<mapped_memory>(error, error_code::eInvalidHandle, "map of an invalid buffer handle");
		}

		if (!slot->hostVisible)
		{
			return fail_value<mapped_memory>(error, error_code::eInvalidArgument, "map of a buffer whose memory is not host visible");
		}

		std::uint64_t mapSize = desc.size;
		if (!bound_buffer_range(slot->size, desc.offset, mapSize))
		{
			return fail_value<mapped_memory>(error, error_code::eInvalidArgument, "map range is outside the buffer");
		}

		if (!slot->mapCount.try_acquire())
		{
			return fail_value<mapped_memory>(error, error_code::eInvalidState, MapCountWouldOverflow);
		}

		const D3D12_RANGE readRange = desc.mode == map_mode::eWrite ? D3D12_RANGE{
			.Begin = 0,
			.End   = 0,
		}
																	: D3D12_RANGE{
																		  .Begin = static_cast<SIZE_T>(desc.offset),
																		  .End	 = static_cast<SIZE_T>(desc.offset + mapSize),
																	  };

		void * mapped	 = nullptr;
		const HRESULT hr = slot->resource->Map(0, &readRange, &mapped);
		if (FAILED(hr))
		{
			AZO_DISCARD(slot->mapCount.try_release());
			return fail_value_native<mapped_memory>(error, hr, "ID3D12Resource::Map failed");
		}

		return return_value(
			mapped_memory{
				.data	  = static_cast<std::uint8_t *>(mapped) + desc.offset,
				.size	  = mapSize,
				.coherent = host_reads_are_coherent(slot->heapType),
			},
			error);
	}

	bool d3d12_unmap(void * impl, buffer_handle handle, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.d3d12.unmap");
		auto * device	   = static_cast<d3d12_device *>(impl);
		buffer_slot * slot = resolve_buffer(device, handle);
		if (slot == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "unmap of an invalid buffer handle");
		}

		if (!slot->mapCount.try_release())
		{
			return fail(error, error_code::eInvalidState, "unmap of a buffer with no map outstanding");
		}

		slot->resource->Unmap(0, nullptr);

		return succeed(error);
	}

	bool d3d12_flush_mapped_range(
		void * impl, buffer_handle handle, [[maybe_unused]] std::uint64_t offset, [[maybe_unused]] std::uint64_t size, rhi::error * error) AZO_NOEXCEPT
	{
		auto * device = static_cast<d3d12_device *>(impl);

		return resolve_buffer(device, handle) != nullptr ? succeed(error) : fail(error, error_code::eInvalidHandle, "flush of an invalid buffer handle");
	}

	bool d3d12_invalidate_mapped_range(void * impl, buffer_handle handle, std::uint64_t offset, std::uint64_t size, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.d3d12.invalidateMappedRange");
		auto * device	   = static_cast<d3d12_device *>(impl);
		buffer_slot * slot = resolve_buffer(device, handle);
		if (slot == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "invalidate of an invalid buffer handle");
		}

		std::uint64_t bounded = size;
		if (!bound_buffer_range(slot->size, offset, bounded))
		{
			return fail(error, error_code::eInvalidArgument, "invalidate range is outside the buffer");
		}

		if (!slot->hostVisible || host_reads_are_coherent(slot->heapType))
		{
			return succeed(error);
		}

		const D3D12_RANGE readRange
		{
			.Begin = static_cast<SIZE_T>(offset),
			.End   = static_cast<SIZE_T>(offset + bounded),
		};

		void * mapped	 = nullptr;
		const HRESULT hr = slot->resource->Map(0, &readRange, &mapped);
		if (FAILED(hr))
		{
			return fail_native(error, hr, "ID3D12Resource::Map failed while invalidating a mapped range");
		}

		const D3D12_RANGE nothingWritten
		{
			.Begin = 0,
			.End   = 0,
		};

		slot->resource->Unmap(0, &nothingWritten);

		return succeed(error);
	}

	bool d3d12_get_buffer_memory_info(void * impl, const buffer_desc & desc, memory_info * out, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.d3d12.getBufferMemoryInfo");

		auto * device = static_cast<d3d12_device *>(impl);

		if (out == nullptr)
		{
			return fail(error, error_code::eInvalidArgument, "memory info output is null");
		}

		D3D12_RESOURCE_DESC resourceDesc{};
		resourceDesc.Dimension		  = D3D12_RESOURCE_DIMENSION_BUFFER;
		resourceDesc.Width			  = desc.size;
		resourceDesc.Height			  = 1;
		resourceDesc.DepthOrArraySize = 1;
		resourceDesc.MipLevels		  = 1;
		resourceDesc.Format			  = DXGI_FORMAT_UNKNOWN;
		resourceDesc.SampleDesc.Count = 1;
		resourceDesc.Layout			  = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
		resourceDesc.Flags			  = map_buffer_resource_flags(desc.usage);

		const D3D12_RESOURCE_ALLOCATION_INFO info = device->device->GetResourceAllocationInfo(0, 1, &resourceDesc);
		*out									  = memory_info{
			.size	   = info.SizeInBytes,
			.alignment = info.Alignment,
		};

		return succeed(error);
	}

	bool d3d12_destroy_buffer(d3d12_device * device, raw_handle handle, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.d3d12.destroyBuffer");
		const buffer_handle slotHandle
		{
			.index		= handle.index,
			.generation = handle.generation,
		};

		buffer_slot * slot = device->bufferSlots.resolve(slotHandle, true);
		if (slot == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "destroy of an invalid buffer handle");
		}

		if (slot->lifetime == slot_lifetime::eAdopted)
		{
			slot->resource.Reset();
			AZO_DISCARD(device->bufferSlots.retire(slotHandle, true));
			return succeed(error);
		}

		AZO_RHI_PROFILE_RELEASE_ALLOCATION(slot->memory);
		slot->resource.Reset();
		slot->allocation.Reset();
		AZO_DISCARD(device->bufferSlots.retire(slotHandle, true));

		return succeed(error);
	}

} // namespace azo::rhi::d3d12

#endif
