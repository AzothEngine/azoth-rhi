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
#include "azoth/rhi/commands/command.hpp"
#include "azoth/rhi/commands/sync.hpp"
#include "azoth/rhi/core/api.hpp"
#include "azoth/rhi/core/resource_handles.hpp"
#include "azoth/rhi/core/result.hpp"
#include "azoth/rhi/device/api_tags.hpp"
#include "azoth/rhi/device/device.hpp"
#include "azoth/rhi/device/selection.hpp"
#include "azoth/rhi/ownership/unique.hpp"
#include "azoth/rhi/present/swapchain.hpp"
#include "azoth/rhi/resources/descriptors.hpp"
#include "azoth/rhi/resources/pipeline.hpp"
#include "azoth/rhi/resources/query.hpp"
#include "azoth/rhi/resources/resources.hpp"
#include "azoth/rhi/resources/texture_view.hpp"

#include <concepts>
#include <cstdint>
#include <span>
#include <utility>

namespace azo::rhi::raii
{

	using buffer				 = unique<buffer_handle>;
	using texture				 = unique<texture_handle>;
	using texture_view			 = unique<texture_view_handle>;
	using sampler				 = unique<sampler_handle>;
	using heap					 = unique<heap_handle>;
	using descriptor_set_layout	 = unique<descriptor_set_layout_handle>;
	using pipeline_layout		 = unique<pipeline_layout_handle>;
	using graphics_pipeline		 = unique<graphics_pipeline_handle>;
	using compute_pipeline		 = unique<compute_pipeline_handle>;
	using ray_tracing_pipeline	 = unique<ray_tracing_pipeline_handle>;
	using pipeline_cache		 = unique<pipeline_cache_handle>;
	using acceleration_structure = unique<acceleration_structure_handle>;
	using query_pool			 = unique<query_pool_handle>;
	using timeline				 = unique<timeline_handle>;
	using binary_semaphore		 = unique<binary_semaphore_handle>;

	using rhi::command_list;
	using descriptor_set = descriptor_set_handle;

	using rhi::command_pool;
	using rhi::descriptor_arena;
	using rhi::queue;
	using rhi::swapchain;

	class AZO_RHI_API device final
	{
	public:
		device() = default;

		explicit device(unique_device owner) AZO_NOEXCEPT;

		device(const device &)				   = delete;
		device & operator=(const device &)	   = delete;
		device(device &&) AZO_NOEXCEPT			   = default;
		device & operator=(device &&) AZO_NOEXCEPT = default;

		~device() = default;

		[[nodiscard]] bool is_valid() const AZO_NOEXCEPT;

		[[nodiscard]] rhi::device get() const AZO_NOEXCEPT;

		[[nodiscard]] rhi::result<buffer> create_buffer(const buffer_desc & desc) AZO_NOEXCEPT;

		[[nodiscard]] rhi::result<buffer> create_placed_buffer(const placed_buffer_desc & desc) AZO_NOEXCEPT;

		[[nodiscard]] rhi::result<texture> create_texture(const texture_desc & desc) AZO_NOEXCEPT;

		[[nodiscard]] rhi::result<texture> create_placed_texture(const placed_texture_desc & desc) AZO_NOEXCEPT;

		[[nodiscard]] rhi::result<texture_view> create_texture_view(texture_handle texture, const texture_view_desc & desc) AZO_NOEXCEPT;

		[[nodiscard]] rhi::result<sampler> create_sampler(const sampler_desc & desc) AZO_NOEXCEPT;

		[[nodiscard]] rhi::result<heap> create_heap(const heap_desc & desc) AZO_NOEXCEPT;

		[[nodiscard]] rhi::result<descriptor_set_layout> create_descriptor_set_layout(const descriptor_set_layout_desc & desc) AZO_NOEXCEPT;

		[[nodiscard]] rhi::result<pipeline_layout> create_pipeline_layout(const pipeline_layout_desc & desc) AZO_NOEXCEPT;

		[[nodiscard]] rhi::result<graphics_pipeline> create_graphics_pipeline(const graphics_pipeline_desc & desc) AZO_NOEXCEPT;

		[[nodiscard]] rhi::result<compute_pipeline> create_compute_pipeline(const compute_pipeline_desc & desc) AZO_NOEXCEPT;

		[[nodiscard]] rhi::result<ray_tracing_pipeline> create_ray_tracing_pipeline(const ray_tracing_pipeline_desc & desc) AZO_NOEXCEPT;

		[[nodiscard]] rhi::result<pipeline_cache> create_pipeline_cache(const pipeline_cache_desc & desc) AZO_NOEXCEPT;

		[[nodiscard]] rhi::result<acceleration_structure> create_acceleration_structure(const acceleration_structure_desc & desc) AZO_NOEXCEPT;

		[[nodiscard]] rhi::result<query_pool> create_query_pool(const query_pool_desc & desc) AZO_NOEXCEPT;

		[[nodiscard]] rhi::result<timeline> create_timeline(const timeline_desc & desc) AZO_NOEXCEPT;

		[[nodiscard]] rhi::result<binary_semaphore> create_binary_semaphore(const binary_semaphore_desc & desc) AZO_NOEXCEPT;

		[[nodiscard]] rhi::result<command_pool> create_command_pool(const command_pool_desc & desc) AZO_NOEXCEPT;

		[[nodiscard]] rhi::result<descriptor_arena> create_descriptor_arena(const descriptor_arena_desc & desc) AZO_NOEXCEPT;

		[[nodiscard]] rhi::result<swapchain> create_swapchain(const swapchain_desc & desc) AZO_NOEXCEPT;

	private:
		template <class OwnerT, class HandleT>
		[[nodiscard]] rhi::result<OwnerT> own(const rhi::result<HandleT> & made) AZO_NOEXCEPT
		{
			if (!made)
			{
				return made.get_error();
			}

			return OwnerT{ m_owner.get(), made.value() };
		}

		unique_device m_owner;
	};

	class AZO_RHI_API instance final
	{
	public:
		instance() = default;

		explicit instance(unique_instance owner) AZO_NOEXCEPT;

		instance(const instance &)				   = delete;
		instance & operator=(const instance &)	   = delete;
		instance(instance &&) AZO_NOEXCEPT			   = default;
		instance & operator=(instance &&) AZO_NOEXCEPT = default;

		~instance() = default;

		[[nodiscard]] bool is_valid() const AZO_NOEXCEPT;

		[[nodiscard]] rhi::instance get() const AZO_NOEXCEPT;

		[[nodiscard]] graphics_api_id get_graphics_api_id() const AZO_NOEXCEPT;

		[[nodiscard]] rhi::result<std::uint32_t> enumerate_adapters(std::span<adapter_info> adapters) const AZO_NOEXCEPT;

	private:
		unique_instance m_owner;
	};

	class AZO_RHI_API selection final
	{
	public:
		selection() = default;

		explicit selection(const backend_preference & preference);

		selection(const selection &)				 = delete;
		selection & operator=(const selection &)	 = delete;
		selection(selection &&) AZO_NOEXCEPT			 = default;
		selection & operator=(selection &&) AZO_NOEXCEPT = default;

		~selection() = default;

		[[nodiscard]] backend_selection & get() AZO_NOEXCEPT;

		[[nodiscard]] const backend_selection & get() const AZO_NOEXCEPT;

		[[nodiscard]] rhi::result<instance> create_instance(const instance_desc & desc = {});

		[[nodiscard]] rhi::result<device> create_device(const device_desc & desc = {});

	private:
		backend_selection m_backends;
	};

	namespace detail_raii
	{

		template <class T>
		inline constexpr bool Owns = false;

		template <class HandleT>
		inline constexpr bool Owns<unique<HandleT>> = true;

		template <class T>
		inline constexpr bool Borrows = !Owns<T>;

		template <class HandleT>
		concept device_destroyable = requires(rhi::device device, HandleT handle)
		{
			{ device.destroy(handle, destroy_desc{}) } -> std::same_as<bool>;
		};

	} // namespace detail_raii

} // namespace azo::rhi::raii
