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
	#include "azoth/core/stl/small_vector.hpp"

	#include "__backends/d3d12/internal.hpp"

namespace azo::rhi::d3d12
{
	// A missing fence or value counts as still running.
	bool submission_still_running(ID3D12Fence * fence, std::uint64_t value) AZO_NOEXCEPT
	{
		if (fence == nullptr || value == 0)
		{
			return true;
		}

		return fence->GetCompletedValue() < value;
	}

	bool list_still_running(const d3d12_command_list & record) AZO_NOEXCEPT
	{
		return record.lifecycle == list_lifecycle::eSubmitted && submission_still_running(record.submitFence, record.submitValue);
	}

	bool d3d12_queue_submit(void * impl, const submit_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.d3d12.submit");

		auto * queue		  = static_cast<d3d12_queue *>(impl);
		d3d12_device * device = queue->owner;

		if (const char * refusal = submit_refusal_for_lists(desc.commandLists,
				device->caps.supportsCommandListResubmit,
				[](const command_list & list)
				{
					return static_cast<const d3d12_command_list *>(detail_rhi::unwrapped_impl_of(list));
				},
				[](const d3d12_command_list & record)
				{
					return list_still_running(record);
				});

			refusal != nullptr)
		{
			return fail(error, error_code::eInvalidState, refusal);
		}

		for (const swapchain_sync & sync : desc.swapchains)
		{
			if (!sync.acquired.is_valid())
			{
				continue;
			}

			binary_semaphore_slot * slot = resolve_binary_semaphore(device, sync.acquired);
			if (slot == nullptr)
			{
				return fail(error, error_code::eInvalidHandle, "submit waits on an invalid acquire semaphore");
			}

			slot->waitValue += 1;
			const HRESULT hr = queue->queue->Wait(slot->fence.Get(), slot->waitValue);
			if (FAILED(hr))
			{
				return fail_native(error, hr, "ID3D12CommandQueue::Wait failed");
			}
		}

		for (const timeline_point & wait : desc.waits)
		{
			timeline_slot * slot = resolve_timeline(device, wait.timeline);
			if (slot == nullptr)
			{
				return fail(error, error_code::eInvalidHandle, "submit waits on an invalid timeline");
			}

			const HRESULT hr = queue->queue->Wait(slot->fence.Get(), wait.value);
			if (FAILED(hr))
			{
				return fail_native(error, hr, "ID3D12CommandQueue::Wait failed");
			}
		}

		azo::small_vector<ID3D12CommandList *, 4> lists;
		lists.reserve(desc.commandLists.size());
		for (const command_list * list : desc.commandLists)
		{
			if (list == nullptr)
			{
				continue;
			}

			auto * record = static_cast<d3d12_command_list *>(detail_rhi::unwrapped_impl_of(*list));
			lists.push_back(record->list.Get());
		}

		if (!lists.empty())
		{
			queue->queue->ExecuteCommandLists(static_cast<UINT>(lists.size()), lists.data());

			// Only a Signal that succeeded is recorded. A list with none reads as still running.
			ID3D12Fence * marked   = nullptr;
			std::uint64_t markedAt = 0;
			if (queue->idleFence)
			{
				const std::uint64_t next = queue->idleValue + 1;
				if (SUCCEEDED(queue->queue->Signal(queue->idleFence.Get(), next)))
				{
					queue->idleValue = next;
					marked			 = queue->idleFence.Get();
					markedAt		 = next;
				}
			}

			for (const command_list * list : desc.commandLists)
			{
				if (list == nullptr)
				{
					continue;
				}

				auto * record		= static_cast<d3d12_command_list *>(detail_rhi::unwrapped_impl_of(*list));
				record->lifecycle	= list_lifecycle::eSubmitted;
				record->submitFence = marked;
				record->submitValue = markedAt;
			}
		}

		for (const swapchain_sync & sync : desc.swapchains)
		{
			if (!sync.renderFinished.is_valid())
			{
				continue;
			}

			binary_semaphore_slot * slot = resolve_binary_semaphore(device, sync.renderFinished);
			if (slot == nullptr)
			{
				return fail(error, error_code::eInvalidHandle, "submit signals an invalid present semaphore");
			}

			slot->signalValue += 1;
			const HRESULT hr = queue->queue->Signal(slot->fence.Get(), slot->signalValue);
			if (FAILED(hr))
			{
				return fail_native(error, hr, "ID3D12CommandQueue::Signal failed");
			}
		}

		for (const timeline_point & signal : desc.signals)
		{
			timeline_slot * slot = resolve_timeline(device, signal.timeline);
			if (slot == nullptr)
			{
				return fail(error, error_code::eInvalidHandle, "submit signals an invalid timeline");
			}

			const HRESULT hr = queue->queue->Signal(slot->fence.Get(), signal.value);
			if (FAILED(hr))
			{
				return fail_native(error, hr, "ID3D12CommandQueue::Signal failed");
			}
		}

		return succeed(error);
	}

	bool bind_sparse_buffer(d3d12_device * device, d3d12_queue * queue, const sparse_buffer_bind & bind, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.d3d12.bindSparseBuffer");
		const bool unbind = !bind.page.heap.is_valid();

		if ((bind.resourceOffset % D3D12TileSizeBytes) != 0 || (bind.page.size % D3D12TileSizeBytes) != 0)
		{
			return fail(error, error_code::eValidationFailed, "sparse buffer bind offset and size must be multiples of the 64 KiB tile size");
		}

		if (!unbind && (bind.page.heapOffset % D3D12TileSizeBytes) != 0)
		{
			return fail(error, error_code::eValidationFailed, "sparse buffer bind heap offset must be a multiple of the 64 KiB tile size");
		}

		ComPtr<ID3D12Resource> resource;
		{
			buffer_slot * slot = resolve_buffer(device, bind.buffer);
			if (slot == nullptr)
			{
				return fail(error, error_code::eInvalidHandle, "sparse bind of an invalid buffer handle");
			}

			if (!slot->reserved)
			{
				return fail(error, error_code::eValidationFailed, "sparse bind targets a buffer not created with allowSparseBinding");
			}

			resource = slot->resource;
		}

		ComPtr<ID3D12Heap> heapRef;
		if (!unbind)
		{
			heap_slot * heapSlot = resolve_heap(device, bind.page.heap);
			if (heapSlot == nullptr)
			{
				return fail(error, error_code::eInvalidHandle, "sparse buffer bind references an invalid heap");
			}

			heapRef = heapSlot->heap;
		}

		const UINT numTiles = static_cast<UINT>(bind.page.size / D3D12TileSizeBytes);
		if (numTiles == 0)
		{
			return succeed(error);
		}

		const D3D12_TILED_RESOURCE_COORDINATE coord
		{
			.X			 = static_cast<UINT>(bind.resourceOffset / D3D12TileSizeBytes),
			.Y			 = 0,
			.Z			 = 0,
			.Subresource = 0,
		};

		D3D12_TILE_REGION_SIZE region{};
		region.NumTiles = numTiles;
		region.UseBox	= FALSE;

		const D3D12_TILE_RANGE_FLAGS rangeFlag = unbind ? D3D12_TILE_RANGE_FLAG_NULL : D3D12_TILE_RANGE_FLAG_NONE;
		const UINT heapTileOffset			   = unbind ? 0u : static_cast<UINT>(bind.page.heapOffset / D3D12TileSizeBytes);
		UINT rangeTileCount					   = numTiles;

		queue->queue->UpdateTileMappings(
			resource.Get(), 1, &coord, &region, heapRef.Get(), 1, &rangeFlag, &heapTileOffset, &rangeTileCount, D3D12_TILE_MAPPING_FLAG_NONE);

		return succeed(error);
	}

	bool bind_sparse_texture(d3d12_device * device, d3d12_queue * queue, const sparse_texture_bind & bind, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.d3d12.bindSparseTexture");
		const bool unbind = !bind.page.heap.is_valid();

		ComPtr<ID3D12Resource> resource;
		std::uint32_t mipLevels	  = 1;
		std::uint32_t arrayLayers = 1;
		{
			texture_slot * slot = resolve_texture(device, bind.texture);
			if (slot == nullptr)
			{
				return fail(error, error_code::eInvalidHandle, "sparse bind of an invalid texture handle");
			}

			if (!slot->reserved)
			{
				return fail(error, error_code::eValidationFailed, "sparse bind targets a texture not created with allowSparseBinding");
			}

			resource	= slot->resource;
			mipLevels	= slot->mipLevels;
			arrayLayers = slot->arrayLayers;
		}

		D3D12_PACKED_MIP_INFO packedMip{};
		D3D12_TILE_SHAPE tileShape{};
		UINT numSubresourceTilings = 0;
		device->device->GetResourceTiling(resource.Get(), nullptr, &packedMip, &tileShape, &numSubresourceTilings, 0, nullptr);

		if (bind.subresource.mip >= mipLevels)
		{
			return fail(error, error_code::eValidationFailed, "sparse texture bind names a mip past the texture mip count");
		}

		if (bind.subresource.layer >= arrayLayers)
		{
			return fail(error, error_code::eValidationFailed, "sparse texture bind names a layer past the texture array size");
		}

		if (bind.subresource.mip >= packedMip.NumStandardMips)
		{
			return fail(error, error_code::eValidationFailed, "sparse texture bind targets a packed mip, which cannot be tile-mapped individually");
		}

		if (bind.offset.x < 0 || bind.offset.y < 0 || bind.offset.z < 0)
		{
			return fail(error, error_code::eValidationFailed, "sparse texture bind offset must be non-negative");
		}

		if (tileShape.WidthInTexels != 0 && ((static_cast<std::uint32_t>(bind.offset.x) % tileShape.WidthInTexels) != 0 ||
												(static_cast<std::uint32_t>(bind.offset.y) % tileShape.HeightInTexels) != 0 ||
												(static_cast<std::uint32_t>(bind.offset.z) % tileShape.DepthInTexels) != 0))
		{
			return fail(error, error_code::eValidationFailed, "sparse texture bind offset must be tile aligned in texels");
		}

		if (tileShape.WidthInTexels == 0 || tileShape.HeightInTexels == 0 || tileShape.DepthInTexels == 0)
		{
			return fail(error, error_code::eNativeApiError, "GetResourceTiling returned no standard tile shape for a sparse texture");
		}

		ComPtr<ID3D12Heap> heapRef;
		if (!unbind)
		{
			heap_slot * heapSlot = resolve_heap(device, bind.page.heap);
			if (heapSlot == nullptr)
			{
				return fail(error, error_code::eInvalidHandle, "sparse texture bind references an invalid heap");
			}

			heapRef = heapSlot->heap;
		}

		const UINT subresource = static_cast<UINT>(bind.subresource.mip + bind.subresource.layer * mipLevels);

		const auto tilesFor = [](std::uint32_t texels, UINT tileTexels) AZO_NOEXCEPT -> UINT
		{
			return static_cast<UINT>((texels + tileTexels - 1) / tileTexels);
		};

		D3D12_TILE_REGION_SIZE region{};
		region.UseBox	= TRUE;
		region.Width	= tilesFor(bind.extent.width, tileShape.WidthInTexels);
		region.Height	= static_cast<UINT16>(tilesFor(bind.extent.height, tileShape.HeightInTexels));
		region.Depth	= static_cast<UINT16>(tilesFor(bind.extent.depth, tileShape.DepthInTexels));
		region.NumTiles = region.Width * region.Height * region.Depth;
		if (region.NumTiles == 0)
		{
			return succeed(error);
		}

		const D3D12_TILED_RESOURCE_COORDINATE coord
		{
			.X			 = static_cast<UINT>(bind.offset.x) / tileShape.WidthInTexels,
			.Y			 = static_cast<UINT>(bind.offset.y) / tileShape.HeightInTexels,
			.Z			 = static_cast<UINT>(bind.offset.z) / tileShape.DepthInTexels,
			.Subresource = subresource,
		};

		const D3D12_TILE_RANGE_FLAGS rangeFlag = unbind ? D3D12_TILE_RANGE_FLAG_NULL : D3D12_TILE_RANGE_FLAG_NONE;
		const UINT heapTileOffset			   = unbind ? 0u : static_cast<UINT>(bind.page.heapOffset / D3D12TileSizeBytes);
		UINT rangeTileCount					   = region.NumTiles;

		queue->queue->UpdateTileMappings(
			resource.Get(), 1, &coord, &region, heapRef.Get(), 1, &rangeFlag, &heapTileOffset, &rangeTileCount, D3D12_TILE_MAPPING_FLAG_NONE);

		return succeed(error);
	}

	bool d3d12_queue_bind_sparse(void * impl, const sparse_bind_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.d3d12.queueBindSparse");
		auto * queue		  = static_cast<d3d12_queue *>(impl);
		d3d12_device * device = queue->owner;

		for (const timeline_point & wait : desc.timelineWaits)
		{
			timeline_slot * slot = resolve_timeline(device, wait.timeline);
			if (slot == nullptr)
			{
				return fail(error, error_code::eInvalidHandle, "sparse bind waits on an invalid timeline");
			}

			const HRESULT hr = queue->queue->Wait(slot->fence.Get(), wait.value);
			if (FAILED(hr))
			{
				return fail_native(error, hr, "ID3D12CommandQueue::Wait failed for a sparse bind");
			}
		}

		for (const sparse_buffer_bind & bind : desc.buffers)
		{
			if (!bind_sparse_buffer(device, queue, bind, error))
			{
				return false;
			}
		}

		for (const sparse_texture_bind & bind : desc.textures)
		{
			if (!bind_sparse_texture(device, queue, bind, error))
			{
				return false;
			}
		}

		for (const timeline_point & signal : desc.timelineSignals)
		{
			timeline_slot * slot = resolve_timeline(device, signal.timeline);
			if (slot == nullptr)
			{
				return fail(error, error_code::eInvalidHandle, "sparse bind signals an invalid timeline");
			}

			const HRESULT hr = queue->queue->Signal(slot->fence.Get(), signal.value);
			if (FAILED(hr))
			{
				return fail_native(error, hr, "ID3D12CommandQueue::Signal failed for a sparse bind");
			}
		}

		return succeed(error);
	}

	// Bounded because a queue may wait on a signal that never arrives.
	bool d3d12_device::drain_queues() AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.d3d12.drainQueues");
		if (queuesDrained)
		{
			return true;
		}

		bool drained = true;
		for (const queue_type type : { queue_type::eGraphics, queue_type::eCompute, queue_type::eCopy })
		{
			for (d3d12_queue & queue : queues_for_type(type))
			{
				if (!queue.queue || !queue.idleFence)
				{
					continue;
				}

				const std::uint64_t next = queue.idleValue + 1;
				if (FAILED(queue.queue->Signal(queue.idleFence.Get(), next)))
				{
					continue;
				}

				queue.idleValue = next;
				if (wait_fence_host(queue.idleFence.Get(), next, TeardownDrainNanoseconds) != WAIT_OBJECT_0)
				{
					drained = false;
				}
			}
		}

		queuesDrained = drained;

		return drained;
	}

	bool d3d12_queue_wait_idle(void * impl, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.d3d12.waitIdle");

		auto * queue = static_cast<d3d12_queue *>(impl);
		if (!queue->idleFence)
		{
			return fail(error, error_code::eNativeApiError, "queue has no idle fence");
		}

		queue->idleValue += 1;
		const HRESULT hr = queue->queue->Signal(queue->idleFence.Get(), queue->idleValue);
		if (FAILED(hr))
		{
			return fail_native(error, hr, "ID3D12CommandQueue::Signal failed waiting for idle");
		}

		if (wait_fence_host(queue->idleFence.Get(), queue->idleValue, std::numeric_limits<std::uint64_t>::max()) != WAIT_OBJECT_0)
		{
			return fail(error, error_code::eNativeApiError, "waiting for the queue to idle failed");
		}

		return succeed(error);
	}

	bool d3d12_queue_get_completed_value(void * impl, timeline_handle timeline, std::uint64_t * out, rhi::error * error) AZO_NOEXCEPT
	{
		if (out == nullptr)
		{
			return fail(error, error_code::eInvalidArgument, "completed value output pointer is null");
		}

		*out				  = 0;
		d3d12_device * device = static_cast<d3d12_queue *>(impl)->owner;
		timeline_slot * slot  = resolve_timeline(device, timeline);
		if (slot == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "getCompletedValue on an invalid timeline");
		}

		*out = slot->fence->GetCompletedValue();

		return succeed(error);
	}

	bool d3d12_queue_wait(void * impl, timeline_handle timeline, std::uint64_t value, std::uint64_t timeoutNanoseconds, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.d3d12.queueWait");
		d3d12_device * device = static_cast<d3d12_queue *>(impl)->owner;
		timeline_slot * slot  = resolve_timeline(device, timeline);
		if (slot == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "wait on an invalid timeline");
		}

		const DWORD result = wait_fence_host(slot->fence.Get(), value, timeoutNanoseconds);
		if (result == WAIT_TIMEOUT)
		{
			return fail(error, error_code::eTimeout, "timeline wait timed out");
		}

		if (result != WAIT_OBJECT_0)
		{
			return fail(error, error_code::eNativeApiError, "waiting on a timeline failed");
		}

		return succeed(error);
	}

	bool d3d12_queue_signal(void * impl, timeline_handle timeline, std::uint64_t value, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.d3d12.queueSignal");
		d3d12_device * device = static_cast<d3d12_queue *>(impl)->owner;
		timeline_slot * slot  = resolve_timeline(device, timeline);
		if (slot == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "signal on an invalid timeline");
		}

		const HRESULT hr = slot->fence->Signal(value);
		if (FAILED(hr))
		{
			return fail_native(error, hr, "ID3D12Fence::Signal failed");
		}

		return succeed(error);
	}

} // namespace azo::rhi::d3d12

#endif
