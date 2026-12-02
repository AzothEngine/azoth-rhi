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
	#include "azoth/core/stl/vector.hpp"

	#include "__backends/d3d12/internal.hpp"

namespace azo::rhi::d3d12
{
	bool d3d12_calibrate_timestamp(void * impl, queue_type queueType, timestamp_calibration * out, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.d3d12.calibrateTimestamp");
		if (out == nullptr)
		{
			return fail(error, error_code::eInvalidArgument, "timestamp calibration output is null");
		}

		auto * device					= static_cast<d3d12_device *>(impl);
		azo::vector<d3d12_queue> & pool = device->queues_for_type(queueType);
		if (pool.empty() || !pool.front().queue)
		{
			return fail(error, error_code::eInvalidArgument, "requested queue type is not available");
		}

		d3d12_queue * queue = &pool.front();

		UINT64 gpu		 = 0;
		UINT64 cpu		 = 0;
		const HRESULT hr = queue->queue->GetClockCalibration(&gpu, &cpu);
		if (FAILED(hr))
		{
			return fail_native(error, hr, "ID3D12CommandQueue::GetClockCalibration failed");
		}

		LARGE_INTEGER frequency{};
		QueryPerformanceFrequency(&frequency);
		out->queueType	  = queueType;
		out->gpuTimestamp = gpu;
		out->cpuTimestampNanoseconds =
			frequency.QuadPart != 0 ? static_cast<std::uint64_t>(static_cast<double>(cpu) / static_cast<double>(frequency.QuadPart) * 1.0e9) : 0;
		UINT64 gpuFrequency		  = 0;
		out->gpuPeriodNanoseconds = (SUCCEEDED(queue->queue->GetTimestampFrequency(&gpuFrequency)) && gpuFrequency != 0)
										? 1.0e9f / static_cast<float>(gpuFrequency)
										: device->caps.timestampPeriodNanoseconds;
		out->calibrated			  = true;

		return succeed(error);
	}

	bool d3d12_query_memory_budget(void * impl, heap_type heap, memory_budget_info * out, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.d3d12.queryMemoryBudget");
		if (out == nullptr)
		{
			return fail(error, error_code::eInvalidArgument, "memory budget output is null");
		}

		auto * device = static_cast<d3d12_device *>(impl);

		const DXGI_MEMORY_SEGMENT_GROUP group =
			(heap == heap_type::eGpuLocal || heap == heap_type::eTransient) ? DXGI_MEMORY_SEGMENT_GROUP_LOCAL : DXGI_MEMORY_SEGMENT_GROUP_NON_LOCAL;
		DXGI_QUERY_VIDEO_MEMORY_INFO info{};
		const HRESULT hr = device->adapter->QueryVideoMemoryInfo(0, group, &info);
		if (FAILED(hr))
		{
			return fail_native(error, hr, "IDXGIAdapter3::QueryVideoMemoryInfo failed");
		}

		out->heap						  = heap;
		out->budgetBytes				  = info.Budget;
		out->usageBytes					  = info.CurrentUsage;
		out->availableForReservationBytes = info.AvailableForReservation;
		out->budgetIsPrecise			  = true;

		return succeed(error);
	}

	[[nodiscard]] D3D12_RESIDENCY_PRIORITY map_residency_priority(residency_priority priority) AZO_NOEXCEPT
	{
		switch (priority)
		{
		case residency_priority::eMinimum:	return D3D12_RESIDENCY_PRIORITY_MINIMUM;
		case residency_priority::eLow:		return D3D12_RESIDENCY_PRIORITY_LOW;
		case residency_priority::eNormal:	return D3D12_RESIDENCY_PRIORITY_NORMAL;
		case residency_priority::eHigh:		return D3D12_RESIDENCY_PRIORITY_HIGH;
		case residency_priority::eCritical: return D3D12_RESIDENCY_PRIORITY_MAXIMUM;
		}

		return D3D12_RESIDENCY_PRIORITY_NORMAL;
	}

	bool d3d12_set_residency_priority(void * impl, std::span<const residency_priority_desc> priorities, rhi::error * error) AZO_NOEXCEPT
	{
		auto * device = static_cast<d3d12_device *>(impl);
		ComPtr<ID3D12Device1> device1;
		if (FAILED(device->device.As(&device1)))
		{
			return fail(error, error_code::eUnsupportedFeature, "setResidencyPriority requires ID3D12Device1");
		}

		azo::vector<ID3D12Pageable *> objects;
		azo::vector<D3D12_RESIDENCY_PRIORITY> values;
		objects.reserve(priorities.size());
		values.reserve(priorities.size());
		for (const residency_priority_desc & desc : priorities)
		{
			ID3D12Resource * resource = nullptr;
			if (desc.buffer.is_valid())
			{
				buffer_slot * slot = resolve_buffer(device, desc.buffer);
				if (slot == nullptr)
				{
					return fail(error, error_code::eInvalidHandle, "setResidencyPriority with an invalid buffer handle");
				}

				resource = slot->resource.Get();
			}
			else if (desc.texture.is_valid())
			{
				texture_slot * slot = resolve_texture(device, desc.texture);
				if (slot == nullptr)
				{
					return fail(error, error_code::eInvalidHandle, "setResidencyPriority with an invalid texture handle");
				}

				resource = slot->resource.Get();
			}

			if (resource != nullptr)
			{
				objects.push_back(resource);
				values.push_back(map_residency_priority(desc.priority));
			}
		}

		if (!objects.empty())
		{
			const HRESULT hr = device1->SetResidencyPriority(static_cast<UINT>(objects.size()), objects.data(), values.data());
			if (FAILED(hr))
			{
				return fail_native(error, hr, "ID3D12Device1::SetResidencyPriority failed");
			}
		}

		return succeed(error);
	}

	bool d3d12_collect_garbage(void * impl, resource_type type, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.d3d12.collectGarbage");

		if (type == resource_type::eBuffer)
		{
			static_cast<d3d12_device *>(impl)->pendingRetire.store(0, std::memory_order_relaxed);
			AZO_RHI_PROFILE_PLOT("rhi.d3d12.pendingRetire", static_cast<std::int64_t>(0));
		}

		return succeed(error);
	}

	bool d3d12_collect_garbage_timeline(
		void * impl, resource_type type, [[maybe_unused]] timeline_handle timeline, [[maybe_unused]] std::uint64_t completedValue, rhi::error * error) AZO_NOEXCEPT
	{
		return d3d12_collect_garbage(impl, type, error);
	}

} // namespace azo::rhi::d3d12

#endif
