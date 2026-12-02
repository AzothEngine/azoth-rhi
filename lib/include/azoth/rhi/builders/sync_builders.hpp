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
#include "azoth/core/stl/small_vector.hpp"
#include "azoth/core/stl/string.hpp"
#include "azoth/rhi/commands/sync.hpp"
#include "azoth/rhi/core/api.hpp"
#include "azoth/rhi/core/flags.hpp"
#include "azoth/rhi/core/resource_handles.hpp"

#include <cstdint>
#include <span>
#include <string_view>

namespace azo::rhi
{
	class AZO_RHI_API timeline_builder final
	{
	public:
		timeline_builder & initial_value(std::uint64_t value) AZO_NOEXCEPT;

		timeline_builder & debug_name(std::string_view name);

		[[nodiscard]] timeline_desc build() const AZO_NOEXCEPT;

	private:
		timeline_desc m_desc{};
		azo::string m_debugName;
	};

	class AZO_RHI_API binary_semaphore_builder final
	{
	public:
		binary_semaphore_builder & debug_name(std::string_view name);

		[[nodiscard]] binary_semaphore_desc build() const AZO_NOEXCEPT;

	private:
		azo::string m_debugName;
	};

	class AZO_RHI_API timeline_point_builder final
	{
	public:
		timeline_point_builder & timeline(timeline_handle timeline) AZO_NOEXCEPT;

		timeline_point_builder & value(std::uint64_t value) AZO_NOEXCEPT;

		timeline_point_builder & wait_stages(flags<stage> stages) AZO_NOEXCEPT;

		[[nodiscard]] constexpr timeline_point build() const AZO_NOEXCEPT
		{
			return m_desc;
		}

	private:
		timeline_point m_desc{};
	};

	class AZO_RHI_API swapchain_sync_builder final
	{
	public:
		swapchain_sync_builder & acquired(binary_semaphore_handle semaphore) AZO_NOEXCEPT;

		swapchain_sync_builder & render_finished(binary_semaphore_handle semaphore) AZO_NOEXCEPT;

		swapchain_sync_builder & wait_stages(flags<stage> stages) AZO_NOEXCEPT;

		[[nodiscard]] constexpr swapchain_sync build() const AZO_NOEXCEPT
		{
			return m_desc;
		}

	private:
		swapchain_sync m_desc{};
	};

	class AZO_RHI_API resource_state_builder final
	{
	public:
		resource_state_builder & use(flags<resource_use> use) AZO_NOEXCEPT;

		resource_state_builder & stages(flags<stage> stages) AZO_NOEXCEPT;

		[[nodiscard]] constexpr resource_state build() const AZO_NOEXCEPT
		{
			return m_desc;
		}

	private:
		resource_state m_desc{};
	};

	class AZO_RHI_API barrier_batch_builder final
	{
	public:
		barrier_batch_builder & memory(memory_barrier barrier);

		barrier_batch_builder & buffer(buffer_barrier barrier);

		barrier_batch_builder & texture(texture_barrier barrier);

		barrier_batch_builder & clear() AZO_NOEXCEPT;

		[[nodiscard]] barrier_batch build() const AZO_NOEXCEPT;

	private:
		azo::small_vector<memory_barrier, 4> m_memory;
		azo::small_vector<buffer_barrier, 8> m_buffers;
		azo::small_vector<texture_barrier, 8> m_textures;
	};

	class AZO_RHI_API submit_builder final
	{
	public:
		submit_builder & add_command_list(const command_list & commandList);

		submit_builder & command_lists(std::span<const command_list *> commandLists);

		submit_builder & add_wait(timeline_point wait);

		submit_builder & add_signal(timeline_point signal);

		submit_builder & add_swapchain(swapchain_sync sync);

		submit_builder & debug_name(std::string_view name);

		[[nodiscard]] submit_desc build() AZO_NOEXCEPT;

	private:
		azo::small_vector<const command_list *, 4> m_commandLists;
		azo::small_vector<timeline_point, 4> m_waits;
		azo::small_vector<timeline_point, 4> m_signals;
		azo::small_vector<swapchain_sync, 2> m_swapchains;
		azo::string m_debugName;
	};
} // namespace azo::rhi
