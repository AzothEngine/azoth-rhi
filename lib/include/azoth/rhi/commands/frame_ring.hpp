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

#pragma once

#include "azoth/base/pp/noexcept.hpp"
#include "azoth/core/stl/array.hpp"
#include "azoth/rhi/commands/command.hpp"
#include "azoth/rhi/commands/sync.hpp"
#include "azoth/rhi/core/api.hpp"
#include "azoth/rhi/core/enums.hpp"
#include "azoth/rhi/core/resource_handles.hpp"
#include "azoth/rhi/core/result.hpp"
#include "azoth/rhi/device/device.hpp"
#include "azoth/rhi/ownership/unique.hpp"

#include <cstdint>

namespace azo::rhi
{

	inline constexpr std::uint32_t MaxFramesInFlight = 4;

	struct frame_ring_desc final
	{
		std::uint32_t framesInFlight = 2;
		queue_type queueType		 = queue_type::eGraphics;
		const char * debugName		 = nullptr;
	};

	class AZO_RHI_API frame_ring final
	{
	public:
		frame_ring() = default;

		frame_ring(const frame_ring &)				   = delete;
		frame_ring & operator=(const frame_ring &)	   = delete;
		frame_ring(frame_ring &&) AZO_NOEXCEPT			   = default;
		frame_ring & operator=(frame_ring &&) AZO_NOEXCEPT = default;
		~frame_ring()								   = default;

		[[nodiscard]] static frame_ring create(device dev, rhi::queue queue, const frame_ring_desc & desc, rhi::error & error) AZO_NOEXCEPT;

		[[nodiscard]] bool is_valid() const AZO_NOEXCEPT;

		[[nodiscard]] command_list begin(rhi::error & error) AZO_NOEXCEPT;

		[[nodiscard]] command_list begin(std::uint64_t timeoutNanoseconds, rhi::error & error) AZO_NOEXCEPT;

		[[nodiscard]] timeline_point signal() const AZO_NOEXCEPT;

		[[nodiscard]] retire_point retire() const AZO_NOEXCEPT;

		[[nodiscard]] timeline_handle timeline() const AZO_NOEXCEPT;

		[[nodiscard]] std::uint64_t frame_index() const AZO_NOEXCEPT;

		[[nodiscard]] std::uint32_t slot_index() const AZO_NOEXCEPT;

		[[nodiscard]] std::uint32_t frames_in_flight() const AZO_NOEXCEPT;

	private:
		queue m_queue;
		unique_timeline m_timeline;
		azo::array<command_pool, MaxFramesInFlight> m_pools{};
		std::uint64_t m_frame	 = 0;
		std::uint32_t m_depth	 = 0;
		const char * m_debugName = nullptr;
	};

} // namespace azo::rhi
