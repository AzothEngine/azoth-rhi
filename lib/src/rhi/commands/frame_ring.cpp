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

#include "azoth/rhi/commands/frame_ring.hpp"

#include <cstdint>
#include <limits>

namespace azo::rhi
{
	frame_ring frame_ring::create(device dev, rhi::queue queue, const frame_ring_desc & desc, rhi::error & error) AZO_NOEXCEPT
	{
		error = {};

		if (desc.framesInFlight == 0 || desc.framesInFlight > MaxFramesInFlight)
		{
			error = rhi::error{
				.code	 = error_code::eInvalidArgument,
				.message = "framesInFlight must be between one and MaxFramesInFlight",
			};

			return {};
		}

		frame_ring ring;
		ring.m_queue	 = queue;
		ring.m_depth	 = desc.framesInFlight;
		ring.m_debugName = desc.debugName;
		ring.m_timeline	 = unique_timeline{ dev, dev.create_timeline(timeline_desc{ .debugName = desc.debugName }, error) };
		if (!ring.m_timeline.is_valid())
		{
			return {};
		}

		// NOLINTBEGIN(*-pro-bounds-avoid-unchecked-container-access,*-pro-bounds-constant-array-index)
		for (std::uint32_t slot = 0; slot < desc.framesInFlight; ++slot)
		{
			ring.m_pools[slot] = dev.create_command_pool(
				command_pool_desc{
					.queueType = desc.queueType,
					.debugName = desc.debugName,
				},
				error);
			if (!ring.m_pools[slot].is_valid())
			{
				return {};
			}
		}

		// NOLINTEND(*-pro-bounds-avoid-unchecked-container-access,*-pro-bounds-constant-array-index)

		return ring;
	}

	bool frame_ring::is_valid() const AZO_NOEXCEPT
	{
		return m_timeline.is_valid() && m_depth != 0;
	}

	command_list frame_ring::begin(rhi::error & error) AZO_NOEXCEPT
	{
		return begin((std::numeric_limits<std::uint64_t>::max)(), error);
	}

	command_list frame_ring::begin(const std::uint64_t timeoutNanoseconds, rhi::error & error) AZO_NOEXCEPT
	{
		error = {};

		if (!is_valid())
		{
			error = rhi::error{
				.code	 = error_code::eInvalidState,
				.message = "begin on a frame ring that was never created or was moved from",
			};

			return {};
		}

		const std::uint64_t next	 = m_frame + 1;
		const std::uint64_t retiring = next > m_depth ? next - m_depth : 0;

		if (retiring != 0 && !m_queue.wait(m_timeline.get(), retiring, timeoutNanoseconds, error))
		{
			return {};
		}

		// NOLINTBEGIN(*-pro-bounds-avoid-unchecked-container-access,*-pro-bounds-constant-array-index)
		command_pool & pool = m_pools[next % m_depth];
		// NOLINTEND(*-pro-bounds-avoid-unchecked-container-access,*-pro-bounds-constant-array-index)
		if (!pool.reset(
				retire_point{
					.timeline = m_timeline.get(),
					.value	  = retiring,
				},
				error))
		{
			return {};
		}

		command_list list = pool.allocate(m_debugName, error);
		if (!list.is_valid())
		{
			return {};
		}

		m_frame = next;

		return list;
	}

	timeline_point frame_ring::signal() const AZO_NOEXCEPT
	{
		return timeline_point{
			.timeline = m_timeline.get(),
			.value	  = m_frame,
		};
	}

	retire_point frame_ring::retire() const AZO_NOEXCEPT
	{
		return retire_point{
			.timeline = m_timeline.get(),
			.value	  = m_frame,
		};
	}

	timeline_handle frame_ring::timeline() const AZO_NOEXCEPT
	{
		return m_timeline.get();
	}

	std::uint64_t frame_ring::frame_index() const AZO_NOEXCEPT
	{
		return m_frame;
	}

	std::uint32_t frame_ring::slot_index() const AZO_NOEXCEPT
	{
		return m_depth != 0 ? static_cast<std::uint32_t>(m_frame % m_depth) : 0;
	}

	std::uint32_t frame_ring::frames_in_flight() const AZO_NOEXCEPT
	{
		return m_depth;
	}
} // namespace azo::rhi
