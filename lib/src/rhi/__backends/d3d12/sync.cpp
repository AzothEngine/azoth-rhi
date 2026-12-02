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
	#include "azoth/core/stl/scope_exit.hpp"

	#include "__backends/d3d12/internal.hpp"

	#include <memory>

namespace azo::rhi::d3d12
{
	[[nodiscard]] D3D12_COMMAND_LIST_TYPE map_command_list_type(queue_type type) AZO_NOEXCEPT
	{
		switch (type)
		{
		case queue_type::eCompute:	return D3D12_COMMAND_LIST_TYPE_COMPUTE;
		case queue_type::eCopy:		return D3D12_COMMAND_LIST_TYPE_COPY;
		case queue_type::eGraphics: return D3D12_COMMAND_LIST_TYPE_DIRECT;
		}

		return D3D12_COMMAND_LIST_TYPE_DIRECT;
	}

	[[nodiscard]] DWORD wait_fence_host(ID3D12Fence * fence, std::uint64_t value, std::uint64_t timeoutNanoseconds) AZO_NOEXCEPT
	{
AZO_RHI_PROFILE_ZONE("rhi.d3d12.waitFenceHost");
		if (fence->GetCompletedValue() >= value)
		{
			return WAIT_OBJECT_0;
		}

		const HANDLE event = CreateEventW(nullptr, FALSE, FALSE, nullptr);
		if (event == nullptr)
		{
			return WAIT_FAILED;
		}

		const auto closeEvent = make_scope_exit(
			[event]() AZO_NOEXCEPT
			{
				CloseHandle(event);
			});

		if (FAILED(fence->SetEventOnCompletion(value, event)))
		{
			return WAIT_FAILED;
		}

		const DWORD timeoutMs = timeoutNanoseconds == std::numeric_limits<std::uint64_t>::max()
									? INFINITE
									: static_cast<DWORD>(std::min<std::uint64_t>(timeoutNanoseconds / 1'000'000ULL, INFINITE - 1));

		return WaitForSingleObject(event, timeoutMs);
	}

	[[nodiscard]] timeline_slot * resolve_timeline(d3d12_device * device, timeline_handle handle) AZO_NOEXCEPT
	{
		return device->timelineSlots.resolve(handle, HandleAlreadyChecked);
	}

	[[nodiscard]] binary_semaphore_slot * resolve_binary_semaphore(d3d12_device * device, binary_semaphore_handle handle) AZO_NOEXCEPT
	{
		return device->binarySemaphoreSlots.resolve(handle, HandleAlreadyChecked);
	}

	timeline_handle d3d12_create_timeline(void * impl, const timeline_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		if (!d3d12_refuse_unexportable(desc.exportableHandleTypes,
				rhi::flags<external_handle_type>(external_handle_type::eOpaqueWin32) | external_handle_type::eD3D12Fence,
				"timeline creation asked for an external handle type Direct3D 12 cannot export",
				error))
		{
			return timeline_handle{};
		}

		AZO_RHI_PROFILE_ZONE("rhi.d3d12.createTimeline");

		auto * device = static_cast<d3d12_device *>(impl);

		const D3D12_FENCE_FLAGS flags = desc.exportableHandleTypes.empty() ? D3D12_FENCE_FLAG_NONE : D3D12_FENCE_FLAG_SHARED;

		ComPtr<ID3D12Fence> fence;
		const HRESULT hr = device->device->CreateFence(desc.initialValue, flags, IID_PPV_ARGS(fence.GetAddressOf()));
		if (FAILED(hr))
		{
			return fail_value_native<timeline_handle>(error, hr, "ID3D12Device::CreateFence failed for a timeline");
		}

		return return_value(device->timelineSlots.store(timeline_slot{
								.fence				   = std::move(fence),
								.exportableHandleTypes = desc.exportableHandleTypes,
							}),
			error);
	}

	bool d3d12_destroy_timeline(d3d12_device * device, raw_handle handle, rhi::error * error) AZO_NOEXCEPT
	{
AZO_RHI_PROFILE_ZONE("rhi.d3d12.destroyTimeline");
		const timeline_handle slotHandle
		{
			.index		= handle.index,
			.generation = handle.generation,
		};
		timeline_slot * slot = device->timelineSlots.resolve(slotHandle, true);
		if (slot == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "destroy of an invalid timeline handle");
		}

		slot->fence.Reset();
		AZO_DISCARD(device->timelineSlots.retire(slotHandle, true));

		return succeed(error);
	}

	binary_semaphore_handle d3d12_create_binary_semaphore(void * impl, const binary_semaphore_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		if (!d3d12_refuse_unexportable(desc.exportableHandleTypes,
				rhi::flags<external_handle_type>(external_handle_type::eOpaqueWin32) | external_handle_type::eD3D12Fence,
				"binary semaphore creation asked for an external handle type Direct3D 12 cannot export",
				error))
		{
			return binary_semaphore_handle{};
		}

		AZO_RHI_PROFILE_ZONE("rhi.d3d12.createBinarySemaphore");

		auto * device				  = static_cast<d3d12_device *>(impl);
		const D3D12_FENCE_FLAGS flags = desc.exportableHandleTypes.empty() ? D3D12_FENCE_FLAG_NONE : D3D12_FENCE_FLAG_SHARED;

		ComPtr<ID3D12Fence> fence;
		const HRESULT hr = device->device->CreateFence(0, flags, IID_PPV_ARGS(fence.GetAddressOf()));
		if (FAILED(hr))
		{
			return fail_value_native<binary_semaphore_handle>(error, hr, "ID3D12Device::CreateFence failed for a binary semaphore");
		}

		return return_value(device->binarySemaphoreSlots.store(binary_semaphore_slot{
								.fence				   = std::move(fence),
								.exportableHandleTypes = desc.exportableHandleTypes,
							}),
			error);
	}

	bool d3d12_destroy_binary_semaphore(d3d12_device * device, raw_handle handle, rhi::error * error) AZO_NOEXCEPT
	{
AZO_RHI_PROFILE_ZONE("rhi.d3d12.destroyBinarySemaphore");
		const binary_semaphore_handle slotHandle
		{
			.index		= handle.index,
			.generation = handle.generation,
		};

		binary_semaphore_slot * slot = device->binarySemaphoreSlots.resolve(slotHandle, true);
		if (slot == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "destroy of an invalid binary semaphore handle");
		}

		slot->fence.Reset();
		AZO_DISCARD(device->binarySemaphoreSlots.retire(slotHandle, true));

		return succeed(error);
	}

	namespace
	{
		[[nodiscard]] bool create_recording(d3d12_device * device, D3D12_COMMAND_LIST_TYPE type, ComPtr<ID3D12CommandAllocator> & allocator,
			ComPtr<ID3D12GraphicsCommandList> & list, ComPtr<ID3D12GraphicsCommandList7> & list7, rhi::error * error) AZO_NOEXCEPT
		{
AZO_RHI_PROFILE_ZONE("rhi.d3d12.createRecording");
			const HRESULT allocated = device->device->CreateCommandAllocator(type, IID_PPV_ARGS(allocator.GetAddressOf()));
			if (FAILED(allocated))
			{
				return fail_native(error, allocated, "ID3D12Device::CreateCommandAllocator failed");
			}

			const HRESULT hr = device->device->CreateCommandList(0, type, allocator.Get(), nullptr, IID_PPV_ARGS(list.GetAddressOf()));
			if (FAILED(hr))
			{
				return fail_native(error, hr, "ID3D12Device::CreateCommandList failed");
			}

			list->Close();

			if (FAILED(list.As(&list7)))
			{
				return fail(error, error_code::eUnsupportedFeature, "recording barriers requires ID3D12GraphicsCommandList7");
			}

			return true;
		}

		void sweep_retired_recordings(d3d12_command_pool * pool) AZO_NOEXCEPT
		{
AZO_RHI_PROFILE_ZONE("rhi.d3d12.sweepRetiredRecordings");
			std::size_t kept = 0;
			for (std::size_t at = 0; at < pool->retired.size(); ++at)
			{
				if (!submission_still_running(pool->retired[at].submitFence, pool->retired[at].submitValue))
				{
					continue;
				}

				if (kept != at)
				{
					pool->retired[kept] = std::move(pool->retired[at]);
				}

				++kept;
			}

			pool->retired.resize(kept);
		}

		[[nodiscard]] bool retire_running_recording(d3d12_command_list * list, rhi::error * error) AZO_NOEXCEPT
		{
AZO_RHI_PROFILE_ZONE("rhi.d3d12.retireRunningRecording");
			ComPtr<ID3D12CommandAllocator> allocator;
			ComPtr<ID3D12GraphicsCommandList> fresh;
			ComPtr<ID3D12GraphicsCommandList7> fresh7;
			if (!create_recording(list->owner, list->type, allocator, fresh, fresh7, error))
			{
				return false;
			}

			if (!detail_rhi::try_push_back(list->pool->retired,
					retired_command_recording{
						.allocator		  = list->allocator,
						.list			  = list->list,
						.clearGpuHeap	  = list->clearGpuHeap,
						.clearStagingHeap = list->clearStagingHeap,
						.submitFence	  = list->submitFence,
						.submitValue	  = list->submitValue,
					}))
			{
				return fail(error, error_code::eOutOfHostMemory, "could not park a command list that is still executing");
			}

			retired_command_recording & parked = list->pool->retired.back();
			parked.clearHeaps.swap(list->retiredClearHeaps);
			parked.copyScratch.swap(list->retiredCopyScratch);
			parked.copyAllocs.swap(list->retiredCopyAllocs);

			list->allocator = std::move(allocator);
			list->list		= std::move(fresh);
			list->list7		= std::move(fresh7);
			list->clearGpuHeap.Reset();
			list->clearStagingHeap.Reset();

			return true;
		}
	} // namespace

	void * d3d12_create_command_pool(void * impl, const command_pool_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.d3d12.createCommandPool");

		auto * device = static_cast<d3d12_device *>(impl);

		auto pool					= std::make_unique<d3d12_command_pool>();
		pool->object				= publishing_object<published<command_pool_api, &command_pool_block>>();
		pool->owner					= device;
		pool->type					= map_command_list_type(desc.queueType);
		pool->queueType				= desc.queueType;
		pool->resetsIndividualLists = desc.reuse == list_reuse::ePerListReset;

		d3d12_command_pool * raw = pool.get();
		device->commandPools.push_back(std::move(pool));
		succeed(error);

		return raw;
	}

	void * d3d12_command_pool_allocate(void * impl, c_string debugName, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.d3d12.commandPool.allocate");

		auto * pool			  = static_cast<d3d12_command_pool *>(impl);
		d3d12_device * device = pool->owner;

		if (pool->handedOut < pool->lists.size())
		{
			d3d12_command_list * recycled = pool->lists[pool->handedOut];
			++pool->handedOut;
			name_d3d12_object(recycled->list.Get(), debugName, device->debugNames);
			succeed(error);
			return recycled;
		}

		ComPtr<ID3D12CommandAllocator> allocator;
		ComPtr<ID3D12GraphicsCommandList> list;
		ComPtr<ID3D12GraphicsCommandList7> list7;
		if (!create_recording(device, pool->type, allocator, list, list7, error))
		{
			return nullptr;
		}

		auto cmd	   = std::make_unique<d3d12_command_list>();
		cmd->object	   = publishing_object<published<render_command_api, &render_command_block>,
			published<aliasing_command_api, &aliasing_command_block>,
			published<query_command_api, &query_command_block>,
			published<pass_timestamp_api, &pass_timestamp_block>,
			published<indirect_api, &indirect_block>,
			published<indirect_count_api, &indirect_count_block>,
			published<native_escape_api, &native_escape_block>>();
		cmd->owner	   = device;
		cmd->list	   = std::move(list);
		cmd->list7	   = std::move(list7);
		cmd->allocator = std::move(allocator);
		cmd->pool	   = pool;
		cmd->type	   = pool->type;
		cmd->queueType = pool->queueType;

		name_d3d12_object(cmd->list.Get(), debugName, device->debugNames);

		d3d12_command_list * raw = cmd.get();
		device->commandLists.push_back(std::move(cmd));

		if (!detail_rhi::try_push_back(pool->lists, raw))
		{
			return fail_value<void *>(error, error_code::eOutOfHostMemory, "D3D12 command list allocation failed");
		}

		++pool->handedOut;

		succeed(error);

		return raw;
	}

	bool d3d12_command_pool_reset(void * impl, [[maybe_unused]] retire_point safeAfter, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.d3d12.commandPool.reset");

		auto * pool = static_cast<d3d12_command_pool *>(impl);

		sweep_retired_recordings(pool);
		if (!pool->retired.empty())
		{
			return fail(error, error_code::eInvalidState, ResetOfPoolWithRunningList);
		}

		// ID3D12CommandAllocator::Reset forbids resetting an allocator while its lists execute.
		// https://learn.microsoft.com/en-us/windows/win32/api/d3d12/nf-d3d12-id3d12commandallocator-reset#remarks
		for (const d3d12_command_list * list : pool->lists)
		{
			if (list_still_running(*list))
			{
				return fail(error, error_code::eInvalidState, ResetOfPoolWithRunningList);
			}
		}

		// ID3D12CommandAllocator::Reset fails while a list on that allocator is still recording.
		// https://learn.microsoft.com/en-us/windows/win32/api/d3d12/nf-d3d12-id3d12commandallocator-reset#return-value
		for (d3d12_command_list * list : pool->lists)
		{
			if (list->lifecycle == list_lifecycle::eRecording)
			{
				AZO_DISCARD(list->list->Close());
			}
		}

		// Mark first. A failed reset must not leave the list submittable.
		for (d3d12_command_list * list : pool->lists)
		{
			list->lifecycle = list_lifecycle::eFresh;
		}

		for (d3d12_command_list * list : pool->lists)
		{
			const HRESULT hr = list->allocator->Reset();
			if (FAILED(hr))
			{
				return fail_native(error, hr, "ID3D12CommandAllocator::Reset failed");
			}
		}

		pool->handedOut = 0;

		return succeed(error);
	}

	bool d3d12_command_list_begin(void * impl, rhi::error * error) AZO_NOEXCEPT
	{
AZO_RHI_PROFILE_ZONE("rhi.d3d12.commandListBegin");
		auto * list = static_cast<d3d12_command_list *>(impl);

		sweep_retired_recordings(list->pool);

		// Resubmitting a list still in flight drops the submission and removes the device.
		// https://learn.microsoft.com/en-us/windows/win32/api/d3d12/nf-d3d12-id3d12commandqueue-executecommandlists#runtime-validation
		if (list_still_running(*list))
		{
			if (!retire_running_recording(list, error))
			{
				return false;
			}
		}
		else
		{
			// ID3D12GraphicsCommandList::Reset requires a closed list.
			// https://learn.microsoft.com/en-us/windows/win32/api/d3d12/nf-d3d12-id3d12graphicscommandlist-reset#return-value
			if (list->lifecycle == list_lifecycle::eRecording)
			{
				AZO_DISCARD(list->list->Close());
			}

			if (list->pool->resetsIndividualLists)
			{
				const HRESULT reset = list->allocator->Reset();
				if (FAILED(reset))
				{
					return fail_native(error, reset, "ID3D12CommandAllocator::Reset failed");
				}
			}
		}

		const HRESULT hr = list->list->Reset(list->allocator.Get(), nullptr);
		if (FAILED(hr))
		{
			return fail_native(error, hr, "ID3D12GraphicsCommandList::Reset failed");
		}

		if (!list->transientRtvs.empty() || !list->transientDsvs.empty())
		{
			d3d12_device * device = list->owner;
			for (const std::uint32_t index : list->transientRtvs)
			{
				device->rtvHeap.free(index);
			}

			for (const std::uint32_t index : list->transientDsvs)
			{
				device->dsvHeap.free(index);
			}

			list->transientRtvs.clear();
			list->transientDsvs.clear();
		}

		list->clearHeapNext = 0;
		list->retiredClearHeaps.clear();
		list->retiredCopyScratch.clear();
		list->retiredCopyAllocs.clear();

		list->boundResourceHeap	   = nullptr;
		list->boundSamplerHeap	   = nullptr;
		list->computePipelineBound = false;
		list->pendingSets		   = {};

		list->lifecycle = list_lifecycle::eRecording;
		list->rendering = false;
		list->passScope = {};

		return succeed(error);
	}

	bool d3d12_command_list_end(void * impl, rhi::error * error) AZO_NOEXCEPT
	{
AZO_RHI_PROFILE_ZONE("rhi.d3d12.commandListEnd");
		auto * list		 = static_cast<d3d12_command_list *>(impl);
		const HRESULT hr = list->list->Close();
		if (FAILED(hr))
		{
			return fail_native(error, hr, "ID3D12GraphicsCommandList::Close failed");
		}

		list->lifecycle = list_lifecycle::eEnded;
		list->rendering = false;

		return succeed(error);
	}

	bool d3d12_cmd_copy_buffer(
		void * impl, buffer_handle dst, std::uint64_t dstOffset, buffer_handle src, std::uint64_t srcOffset, std::uint64_t size, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.d3d12.copyBuffer");

		auto * list			  = static_cast<d3d12_command_list *>(impl);
		d3d12_device * device = list->owner;

		buffer_slot * srcSlot = resolve_buffer(device, src);
		buffer_slot * dstSlot = resolve_buffer(device, dst);
		if (srcSlot == nullptr || dstSlot == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "copyBuffer with an invalid buffer handle");
		}

		if (!list_takes(list, record_scope::eOutsideRendering, error))
		{
			return false;
		}

		if (size == 0)
		{
			return succeed(error);
		}

		list->list->CopyBufferRegion(dstSlot->resource.Get(), dstOffset, srcSlot->resource.Get(), srcOffset, size);

		return succeed(error);
	}

} // namespace azo::rhi::d3d12

#endif
