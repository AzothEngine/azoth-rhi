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

#include "azoth/rhi/ownership/raii.hpp"

#include <cstdint>
#include <span>
#include <utility>

namespace azo::rhi::raii
{
	device::device(unique_device owner) AZO_NOEXCEPT : m_owner(std::move(owner)) {}

	bool device::is_valid() const AZO_NOEXCEPT
	{
		return m_owner.is_valid();
	}

	rhi::device device::get() const AZO_NOEXCEPT
	{
		return m_owner.get();
	}

	rhi::result<buffer> device::create_buffer(const buffer_desc & desc) AZO_NOEXCEPT
	{
		return own<buffer>(m_owner.get().create_buffer_with_result(desc));
	}

	rhi::result<buffer> device::create_placed_buffer(const placed_buffer_desc & desc) AZO_NOEXCEPT
	{
		return own<buffer>(m_owner.get().create_placed_buffer_with_result(desc));
	}

	rhi::result<texture> device::create_texture(const texture_desc & desc) AZO_NOEXCEPT
	{
		return own<texture>(m_owner.get().create_texture_with_result(desc));
	}

	rhi::result<texture> device::create_placed_texture(const placed_texture_desc & desc) AZO_NOEXCEPT
	{
		return own<texture>(m_owner.get().create_placed_texture_with_result(desc));
	}

	rhi::result<texture_view> device::create_texture_view(const texture_handle texture, const texture_view_desc & desc) AZO_NOEXCEPT
	{
		return own<texture_view>(m_owner.get().create_texture_view_with_result(texture, desc));
	}

	rhi::result<sampler> device::create_sampler(const sampler_desc & desc) AZO_NOEXCEPT
	{
		return own<sampler>(m_owner.get().create_sampler_with_result(desc));
	}

	rhi::result<heap> device::create_heap(const heap_desc & desc) AZO_NOEXCEPT
	{
		return own<heap>(m_owner.get().create_heap_with_result(desc));
	}

	rhi::result<descriptor_set_layout> device::create_descriptor_set_layout(const descriptor_set_layout_desc & desc) AZO_NOEXCEPT
	{
		return own<descriptor_set_layout>(m_owner.get().create_descriptor_set_layout_with_result(desc));
	}

	rhi::result<pipeline_layout> device::create_pipeline_layout(const pipeline_layout_desc & desc) AZO_NOEXCEPT
	{
		return own<pipeline_layout>(m_owner.get().create_pipeline_layout_with_result(desc));
	}

	rhi::result<graphics_pipeline> device::create_graphics_pipeline(const graphics_pipeline_desc & desc) AZO_NOEXCEPT
	{
		return own<graphics_pipeline>(m_owner.get().create_graphics_pipeline_with_result(desc));
	}

	rhi::result<compute_pipeline> device::create_compute_pipeline(const compute_pipeline_desc & desc) AZO_NOEXCEPT
	{
		return own<compute_pipeline>(m_owner.get().create_compute_pipeline_with_result(desc));
	}

	rhi::result<ray_tracing_pipeline> device::create_ray_tracing_pipeline(const ray_tracing_pipeline_desc & desc) AZO_NOEXCEPT
	{
		return own<ray_tracing_pipeline>(m_owner.get().create_ray_tracing_pipeline_with_result(desc));
	}

	rhi::result<pipeline_cache> device::create_pipeline_cache(const pipeline_cache_desc & desc) AZO_NOEXCEPT
	{
		return own<pipeline_cache>(m_owner.get().create_pipeline_cache_with_result(desc));
	}

	rhi::result<acceleration_structure> device::create_acceleration_structure(const acceleration_structure_desc & desc) AZO_NOEXCEPT
	{
		return own<acceleration_structure>(m_owner.get().create_acceleration_structure_with_result(desc));
	}

	rhi::result<query_pool> device::create_query_pool(const query_pool_desc & desc) AZO_NOEXCEPT
	{
		return own<query_pool>(m_owner.get().create_query_pool_with_result(desc));
	}

	rhi::result<timeline> device::create_timeline(const timeline_desc & desc) AZO_NOEXCEPT
	{
		return own<timeline>(m_owner.get().create_timeline_with_result(desc));
	}

	rhi::result<binary_semaphore> device::create_binary_semaphore(const binary_semaphore_desc & desc) AZO_NOEXCEPT
	{
		return own<binary_semaphore>(m_owner.get().create_binary_semaphore_with_result(desc));
	}

	rhi::result<command_pool> device::create_command_pool(const command_pool_desc & desc) AZO_NOEXCEPT
	{
		return m_owner.get().create_command_pool_with_result(desc);
	}

	rhi::result<descriptor_arena> device::create_descriptor_arena(const descriptor_arena_desc & desc) AZO_NOEXCEPT
	{
		return m_owner.get().create_descriptor_arena_with_result(desc);
	}

	rhi::result<swapchain> device::create_swapchain(const swapchain_desc & desc) AZO_NOEXCEPT
	{
		return m_owner.get().create_swapchain_with_result(desc);
	}

	instance::instance(unique_instance owner) AZO_NOEXCEPT : m_owner(std::move(owner)) {}

	bool instance::is_valid() const AZO_NOEXCEPT
	{
		return m_owner.is_valid();
	}

	rhi::instance instance::get() const AZO_NOEXCEPT
	{
		return m_owner.get();
	}

	graphics_api_id instance::get_graphics_api_id() const AZO_NOEXCEPT
	{
		return m_owner.get().get_graphics_api_id();
	}

	rhi::result<std::uint32_t> instance::enumerate_adapters(const std::span<adapter_info> adapters) const AZO_NOEXCEPT
	{
		return m_owner.get().enumerate_adapters_with_result(adapters);
	}

	selection::selection(const backend_preference & preference) : m_backends(preference) {}

	backend_selection & selection::get() AZO_NOEXCEPT
	{
		return m_backends;
	}

	const backend_selection & selection::get() const AZO_NOEXCEPT
	{
		return m_backends;
	}

	rhi::result<instance> selection::create_instance(const instance_desc & desc)
	{
		rhi::result<unique_instance> made = m_backends.create_instance(desc);
		if (!made)
		{
			return made.get_error();
		}

		return instance{ std::move(made.value()) };
	}

	rhi::result<device> selection::create_device(const device_desc & desc)
	{
		rhi::result<unique_device> made = m_backends.create_device(desc);
		if (!made)
		{
			return made.get_error();
		}

		return device{ std::move(made.value()) };
	}
} // namespace azo::rhi::raii
