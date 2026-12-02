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

#include "azoth/rhi/builders/sync_builders.hpp"

#include <cstdint>
#include <span>
#include <string_view>

namespace azo::rhi
{
	timeline_builder & timeline_builder::initial_value(std::uint64_t value) AZO_NOEXCEPT
	{
		m_desc.initialValue = value;

		return *this;
	}

	timeline_builder & timeline_builder::debug_name(std::string_view name)
	{
		m_debugName.assign(name.data(), name.size());

		return *this;
	}

	timeline_desc timeline_builder::build() const AZO_NOEXCEPT
	{
		timeline_desc desc = m_desc;
		desc.debugName	   = m_debugName.empty() ? nullptr : m_debugName.c_str();

		return desc;
	}

	binary_semaphore_builder & binary_semaphore_builder::debug_name(std::string_view name)
	{
		m_debugName.assign(name.data(), name.size());

		return *this;
	}

	binary_semaphore_desc binary_semaphore_builder::build() const AZO_NOEXCEPT
	{
		binary_semaphore_desc desc{};
		desc.debugName = m_debugName.empty() ? nullptr : m_debugName.c_str();

		return desc;
	}

	timeline_point_builder & timeline_point_builder::timeline(timeline_handle timeline) AZO_NOEXCEPT
	{
		m_desc.timeline = timeline;

		return *this;
	}

	timeline_point_builder & timeline_point_builder::value(std::uint64_t value) AZO_NOEXCEPT
	{
		m_desc.value = value;

		return *this;
	}

	timeline_point_builder & timeline_point_builder::wait_stages(flags<stage> stages) AZO_NOEXCEPT
	{
		m_desc.waitStages = stages;

		return *this;
	}

	swapchain_sync_builder & swapchain_sync_builder::acquired(binary_semaphore_handle semaphore) AZO_NOEXCEPT
	{
		m_desc.acquired = semaphore;

		return *this;
	}

	swapchain_sync_builder & swapchain_sync_builder::render_finished(binary_semaphore_handle semaphore) AZO_NOEXCEPT
	{
		m_desc.renderFinished = semaphore;

		return *this;
	}

	swapchain_sync_builder & swapchain_sync_builder::wait_stages(flags<stage> stages) AZO_NOEXCEPT
	{
		m_desc.waitStages = stages;

		return *this;
	}

	resource_state_builder & resource_state_builder::use(flags<resource_use> use) AZO_NOEXCEPT
	{
		m_desc.use = use;

		return *this;
	}

	resource_state_builder & resource_state_builder::stages(flags<stage> stages) AZO_NOEXCEPT
	{
		m_desc.stages = stages;

		return *this;
	}

	barrier_batch_builder & barrier_batch_builder::memory(memory_barrier barrier)
	{
		m_memory.push_back(barrier);

		return *this;
	}

	barrier_batch_builder & barrier_batch_builder::buffer(buffer_barrier barrier)
	{
		m_buffers.push_back(barrier);

		return *this;
	}

	barrier_batch_builder & barrier_batch_builder::texture(texture_barrier barrier)
	{
		m_textures.push_back(barrier);

		return *this;
	}

	barrier_batch_builder & barrier_batch_builder::clear() AZO_NOEXCEPT
	{
		m_memory.clear();
		m_buffers.clear();
		m_textures.clear();

		return *this;
	}

	barrier_batch barrier_batch_builder::build() const AZO_NOEXCEPT
	{
		return barrier_batch{
			.memory	  = std::span{ m_memory.data(), m_memory.size() },
			.buffers  = std::span{ m_buffers.data(), m_buffers.size() },
			.textures = std::span{ m_textures.data(), m_textures.size() },
		};
	}

	submit_builder & submit_builder::add_command_list(const command_list & commandList)
	{
		m_commandLists.push_back(&commandList);

		return *this;
	}

	submit_builder & submit_builder::command_lists(std::span<const command_list *> commandLists)
	{
		m_commandLists.assign(commandLists.begin(), commandLists.end());

		return *this;
	}

	submit_builder & submit_builder::add_wait(timeline_point wait)
	{
		m_waits.push_back(wait);

		return *this;
	}

	submit_builder & submit_builder::add_signal(timeline_point signal)
	{
		m_signals.push_back(signal);

		return *this;
	}

	submit_builder & submit_builder::add_swapchain(swapchain_sync sync)
	{
		m_swapchains.push_back(sync);

		return *this;
	}

	submit_builder & submit_builder::debug_name(std::string_view name)
	{
		m_debugName.assign(name.data(), name.size());

		return *this;
	}

	submit_desc submit_builder::build() AZO_NOEXCEPT
	{
		return submit_desc{
			.commandLists = std::span{ m_commandLists.data(), m_commandLists.size() },
			.waits		  = std::span<const timeline_point>{ m_waits.data(), m_waits.size() },
			.signals	  = std::span<const timeline_point>{ m_signals.data(), m_signals.size() },
			.swapchains	  = std::span<const swapchain_sync>{ m_swapchains.data(), m_swapchains.size() },
			.debugName	  = m_debugName.empty() ? nullptr : m_debugName.c_str(),
		};
	}
} // namespace azo::rhi
