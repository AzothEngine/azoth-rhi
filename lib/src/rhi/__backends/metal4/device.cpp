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

#include "azoth/rhi/device/device.hpp"

#include "azoth/base/pp/noexcept.hpp"
#include "azoth/rhi/backend/dispatch.hpp"
#include "azoth/rhi/backend/support/bounded_count.hpp"
#include "azoth/rhi/backend/support/slot_map.hpp"
#include "azoth/rhi/commands/sync.hpp"
#include "azoth/rhi/core/handle.hpp"
#include "azoth/rhi/core/profiling.hpp"
#include "azoth/rhi/core/resource_handles.hpp"
#include "azoth/rhi/core/result.hpp"
#include "azoth/rhi/resources/resources.hpp"

#include "__backends/metal4/internal.hpp"
#include "__backends/metal_common/conversions.hpp"
#include "__backends/metal_common/retire.hpp"

#include <Metal/MTLAllocation.hpp>
#include <Metal/MTLBuffer.hpp>
#include <Metal/MTLResource.hpp>

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>

namespace azo::rhi::metal4
{
	mapped_memory metal4_map(void * impl, buffer_handle buffer, const map_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.metal4.map");

		auto * device = static_cast<metal4_device *>(impl);

		auto * tracked = device->buffers.resolve(buffer, HandleAlreadyChecked);
		if (tracked == nullptr)
		{
			fail(error, error_code::eInvalidHandle, "map of a buffer this device never created");
			return {};
		}

		MTL::Buffer * raw = tracked->buffer.get();

		if (raw->storageMode() == MTL::StorageModePrivate && !device->allowDeviceLocalMapping)
		{
			fail(error, error_code::eInvalidArgument, "map of a buffer whose memory is not host visible, without device_desc::allowDeviceLocalMapping");
			return {};
		}

		void * contents = raw->contents();
		if (contents == nullptr)
		{
			fail(error, error_code::eUnsupportedFeature, "map of a buffer without CPU-visible storage");
			return {};
		}

		const auto length = static_cast<std::uint64_t>(raw->length());
		if (desc.offset > length)
		{
			fail(error, error_code::eInvalidArgument, "map offset is beyond the buffer length");
			return {};
		}

		const std::uint64_t size = (desc.size == std::numeric_limits<std::uint64_t>::max()) ? (length - desc.offset) : desc.size;
		if (size > length - desc.offset)
		{
			fail(error, error_code::eInvalidArgument, "map range extends beyond the buffer length");
			return {};
		}

		if (!tracked->mapCount.try_acquire())
		{
			fail(error, error_code::eInvalidState, MapCountWouldOverflow);
			return {};
		}

		succeed(error);

		return mapped_memory{
			.data	  = std::span(static_cast<char *>(contents), length).subspan(desc.offset, size).data(),
			.size	  = size,
			.coherent = true,
		};
	}

	bool metal4_unmap(void * impl, buffer_handle buffer, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.metal4.unmap");
		auto * tracked = static_cast<metal4_device *>(impl)->buffers.resolve(buffer, HandleAlreadyChecked);
		if (tracked == nullptr)
		{
			return fail(error, error_code::eInvalidHandle, "unmap of a buffer this device never created");
		}

		if (!tracked->mapCount.try_release())
		{
			return fail(error, error_code::eInvalidState, "unmap of a buffer with no map outstanding");
		}

		return succeed(error);
	}

	bool metal4_query_memory_budget(void * impl, heap_type heap, memory_budget_info * out, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.metal4.queryMemoryBudget");
		if (out == nullptr)
		{
			return fail(error, error_code::eInvalidArgument, "memory budget output pointer is null");
		}

		auto * device			   = static_cast<metal4_device *>(impl);
		const std::uint64_t budget = device->device->recommendedMaxWorkingSetSize();
		const std::uint64_t usage  = device->device->currentAllocatedSize();

		*out = memory_budget_info{
			.heap						  = heap,
			.budgetBytes				  = budget,
			.usageBytes					  = usage,
			.availableForReservationBytes = (budget > usage) ? (budget - usage) : 0,
			.budgetIsPrecise			  = false,
		};

		return succeed(error);
	}

	namespace
	{
		void note_released(metal4_device * device, const std::size_t released) AZO_NOEXCEPT
		{
			if (released == 0)
			{
				return;
			}

			[[maybe_unused]] const std::uint64_t pending = device->pendingRetire.fetch_sub(released, std::memory_order_relaxed) - released;
			AZO_RHI_PROFILE_PLOT("rhi.metal4.pendingRetire", static_cast<std::int64_t>(pending));
			AZO_RHI_PROFILE_PLOT("rhi.metal4.allocatedBytes", device->device->currentAllocatedSize());
		}
	} // namespace

	void metal4_drain_retired(metal4_device * device, const resource_type type) AZO_NOEXCEPT
	{
		residency_ledger & ledger = device->ledger_for(type);
		if (ledger.pending() == 0)
		{
			return;
		}

		AZO_RHI_PROFILE_ZONE("rhi.metal4.drainRetired");
		note_released(device, ledger.release_if(completed_before(device->retireClock.completed())));
	}

	bool metal4_has_pending_releases(void * impl) AZO_NOEXCEPT
	{
		return static_cast<metal4_device *>(impl)->pendingRetire.load(std::memory_order_relaxed) != 0;
	}

	void metal4_release_completed(void * impl, const resource_type type) AZO_NOEXCEPT
	{
		metal4_drain_retired(static_cast<metal4_device *>(impl), type);
	}

	bool metal4_destroy(void * impl, resource_type type, raw_handle handle, const destroy_desc & desc, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.metal4.destroy");

		auto * device = static_cast<metal4_device *>(impl);
		const auto retireSlot = [&](auto & slots) AZO_NOEXCEPT
		{
			AZO_RHI_PROFILE_ZONE("rhi.metal4.retire");
			return device->ledger_for(type).retire(slots, handle, desc, device->retireClock, device->pendingRetire);
		};

		if (!retire_resource(*device, type, handle, retireSlot, error))
		{
			return false;
		}

		metal4_drain_retired(device, type);

		AZO_RHI_PROFILE_PLOT("rhi.metal4.pendingRetire", static_cast<std::int64_t>(device->pendingRetire.load(std::memory_order_relaxed)));
		AZO_RHI_PROFILE_PLOT("rhi.metal4.allocatedBytes", device->device->currentAllocatedSize());

		return succeed(error);
	}

	bool metal4_collect_garbage(void * impl, resource_type type, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.metal4.collectGarbage");

		auto * device = static_cast<metal4_device *>(impl);

		note_released(device,
			device->ledger_for(type).release_if(
				[](const retire_point &, const commit_stamp &) AZO_NOEXCEPT
				{
					return true;
				}));

		return succeed(error);
	}

	bool metal4_collect_garbage_timeline(void * impl, resource_type type, timeline_handle timeline, std::uint64_t completedValue, rhi::error * error) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.metal4.collectGarbage");

		auto * device = static_cast<metal4_device *>(impl);

		residency_ledger & ledger = device->ledger_for(type);
		if (ledger.pending() != 0)
		{
			note_released(device, ledger.release_if(reached_on(timeline, completedValue, device->retireClock.completed())));
		}

		return succeed(error);
	}

} // namespace azo::rhi::metal4
