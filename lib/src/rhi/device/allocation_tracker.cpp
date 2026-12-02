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

#include "azoth/rhi/backend/allocation_tracker.hpp"

#include "azoth/base/pp/noexcept.hpp"
#include "azoth/rhi/backend/support/containers.hpp"
#include "azoth/rhi/core/handle.hpp"
#include "azoth/rhi/core/profiling.hpp"
#include "azoth/rhi/core/resource_handles.hpp"
#include "azoth/rhi/device/device.hpp"
#include "azoth/rhi/host/allocator.hpp"

#include <cstddef>
#include <cstdint>
#include <utility>

namespace azo::rhi::detail_rhi
{

	std::uint64_t allocation_tracker::keyOf(const resource_type type, const raw_handle handle) AZO_NOEXCEPT
	{
		return (static_cast<std::uint64_t>(std::to_underlying(type)) << 56u) ^ (static_cast<std::uint64_t>(handle.generation) << 32u) ^ handle.index;
	}

	bool allocation_tracker::record(const resource_type type, const raw_handle handle, const memory_span & span) AZO_NOEXCEPT
	{
		return try_insert_or_assign(azo::rhi::detail_rhi::at(m_records, static_cast<std::size_t>(std::to_underlying(type))).live, keyOf(type, handle), span);
	}

	bool allocation_tracker::retire(const resource_type type, const raw_handle handle, const destroy_desc & desc, memory_span & out) AZO_NOEXCEPT
	{
		device_records & records = azo::rhi::detail_rhi::at(m_records, static_cast<std::size_t>(std::to_underlying(type)));

		const auto tracked = records.live.find(keyOf(type, handle));
		if (tracked == records.live.end())
		{
			return false;
		}

		const memory_span span = tracked->second;

		if (desc.policy == destroy_policy::eRequireAlreadyIdle)
		{
			records.live.erase(tracked);
			out = span;
			return true;
		}

		if (!try_push_back(records.pending,
				pending{
					.span	   = span,
					.safeAfter = desc.safeAfter,
				}))
		{
			return false;
		}

		records.live.erase(tracked);

		return false;
	}

	void allocation_tracker::take_releasable(
		const resource_type type, const timeline_handle timeline, const std::uint64_t completedValue, azo::vector<memory_span> & out) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.allocationTracker.takeReleasable");
		device_records & records = azo::rhi::detail_rhi::at(m_records, static_cast<std::size_t>(std::to_underlying(type)));

		azo::vector<pending> kept;
		if (!try_reserve(kept, records.pending.size()))
		{
			return;
		}

		for (const pending & entry : records.pending)
		{
			const bool untimed	 = !entry.safeAfter.timeline.is_valid();
			const bool thisOne	 = entry.safeAfter.timeline == timeline;
			const bool completed = untimed || (thisOne && completedValue >= entry.safeAfter.value);

			if (completed && try_push_back(out, entry.span))
			{
				continue;
			}

			kept.push_back(entry);
		}

		records.pending = std::move(kept);
	}

	void allocation_tracker::take_all(const resource_type type, azo::vector<memory_span> & out) AZO_NOEXCEPT
	{
		AZO_RHI_PROFILE_ZONE("rhi.allocationTracker.takeAll");
		device_records & records = azo::rhi::detail_rhi::at(m_records, static_cast<std::size_t>(std::to_underlying(type)));

		std::size_t taken = 0;
		for (const pending & entry : records.pending)
		{
			if (!try_push_back(out, entry.span))
			{
				break;
			}

			++taken;
		}

		records.pending.erase(records.pending.begin(), records.pending.begin() + static_cast<std::ptrdiff_t>(taken));
	}

	void allocation_tracker::forget() AZO_NOEXCEPT
	{
		for (device_records & records : m_records)
		{
			records.live.clear();
			records.pending.clear();
		}
	}

	std::size_t allocation_tracker::live_count() const AZO_NOEXCEPT
	{
		std::size_t live = 0;
		for (const device_records & records : m_records)
		{
			live += records.live.size();
		}

		return live;
	}

} // namespace azo::rhi::detail_rhi
