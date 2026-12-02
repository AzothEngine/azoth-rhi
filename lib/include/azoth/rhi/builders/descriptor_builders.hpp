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
#include "azoth/rhi/resources/descriptors.hpp"

#include <cstdint>
#include <span>
#include <string_view>

namespace azo::rhi
{
	class AZO_RHI_API descriptor_binding_builder final
	{
	public:
		descriptor_binding_builder & binding(std::uint32_t binding) AZO_NOEXCEPT;
		descriptor_binding_builder & type(descriptor_type type) AZO_NOEXCEPT;
		descriptor_binding_builder & count(std::uint32_t count) AZO_NOEXCEPT;
		descriptor_binding_builder & stages(rhi::flags<shader_stage> stages) AZO_NOEXCEPT;
		descriptor_binding_builder & flags(rhi::flags<descriptor_binding_flag> flags) AZO_NOEXCEPT;
		descriptor_binding_builder & add_flag(descriptor_binding_flag flag) AZO_NOEXCEPT;

		[[nodiscard]] constexpr descriptor_binding build() const AZO_NOEXCEPT
		{
			return m_desc;
		}

	private:
		descriptor_binding m_desc{};
	};

	class AZO_RHI_API descriptor_set_layout_builder final
	{
	public:
		descriptor_set_layout_builder & binding(descriptor_binding binding);
		descriptor_set_layout_builder & bindings(std::span<const descriptor_binding> bindings);
		descriptor_set_layout_builder & clear_bindings() AZO_NOEXCEPT;
		descriptor_set_layout_builder & debug_name(std::string_view name);

		[[nodiscard]] descriptor_set_layout_desc build() const AZO_NOEXCEPT;

	private:
		azo::small_vector<descriptor_binding, 8> m_bindings;
		azo::string m_debugName;
	};

	class AZO_RHI_API pipeline_layout_builder final
	{
	public:
		pipeline_layout_builder & set(descriptor_set_layout_handle set);
		pipeline_layout_builder & sets(std::span<const descriptor_set_layout_handle> sets);
		pipeline_layout_builder & push_constant(push_constant_range range);
		pipeline_layout_builder & push_constant(flags<shader_stage> stages, std::uint32_t offset, std::uint32_t size);
		pipeline_layout_builder & push_constants(std::span<const push_constant_range> ranges);
		pipeline_layout_builder & clear_sets() AZO_NOEXCEPT;
		pipeline_layout_builder & clear_push_constants() AZO_NOEXCEPT;
		pipeline_layout_builder & debug_name(std::string_view name);

		[[nodiscard]] pipeline_layout_desc build() const AZO_NOEXCEPT;

	private:
		azo::small_vector<descriptor_set_layout_handle, 4> m_sets;
		azo::small_vector<push_constant_range, 4> m_pushConstants;
		azo::string m_debugName;
	};

	class AZO_RHI_API descriptor_arena_builder final
	{
	public:
		descriptor_arena_builder & type(descriptor_arena_type type) AZO_NOEXCEPT;
		descriptor_arena_builder & frame_transient() AZO_NOEXCEPT;
		descriptor_arena_builder & persistent() AZO_NOEXCEPT;
		descriptor_arena_builder & max_sets(std::uint32_t maxSets) AZO_NOEXCEPT;
		descriptor_arena_builder & max_descriptors(std::uint32_t maxDescriptors) AZO_NOEXCEPT;
		descriptor_arena_builder & shader_visible(bool enabled = true) AZO_NOEXCEPT;
		descriptor_arena_builder & debug_name(std::string_view name);

		[[nodiscard]] descriptor_arena_desc build() const AZO_NOEXCEPT;

	private:
		descriptor_arena_desc m_desc{};
		azo::string m_debugName;
	};

	class AZO_RHI_API descriptor_set_alloc_builder final
	{
	public:
		descriptor_set_alloc_builder & layout(descriptor_set_layout_handle layout) AZO_NOEXCEPT;
		descriptor_set_alloc_builder & variable_descriptor_count(std::uint32_t count) AZO_NOEXCEPT;
		descriptor_set_alloc_builder & debug_name(std::string_view name);

		[[nodiscard]] descriptor_set_alloc_desc build() const AZO_NOEXCEPT;

	private:
		descriptor_set_alloc_desc m_desc{};
		azo::string m_debugName;
	};

	class AZO_RHI_API descriptor_write_buffer_builder final
	{
	public:
		descriptor_write_buffer_builder & set(descriptor_set_handle set) AZO_NOEXCEPT;
		descriptor_write_buffer_builder & binding(std::uint32_t binding, std::uint32_t arrayIndex = 0) AZO_NOEXCEPT;
		descriptor_write_buffer_builder & type(descriptor_type type) AZO_NOEXCEPT;
		descriptor_write_buffer_builder & buffer(buffer_handle buffer) AZO_NOEXCEPT;
		descriptor_write_buffer_builder & range(std::uint64_t offset, std::uint64_t range) AZO_NOEXCEPT;

		[[nodiscard]] constexpr descriptor_write_buffer build() const AZO_NOEXCEPT
		{
			return m_desc;
		}

	private:
		descriptor_write_buffer m_desc{};
	};

	class AZO_RHI_API descriptor_write_texture_builder final
	{
	public:
		descriptor_write_texture_builder & set(descriptor_set_handle set) AZO_NOEXCEPT;
		descriptor_write_texture_builder & binding(std::uint32_t binding, std::uint32_t arrayIndex = 0) AZO_NOEXCEPT;
		descriptor_write_texture_builder & type(descriptor_type type) AZO_NOEXCEPT;
		descriptor_write_texture_builder & view(texture_view_handle view) AZO_NOEXCEPT;
		descriptor_write_texture_builder & sampler(sampler_handle sampler) AZO_NOEXCEPT;
		descriptor_write_texture_builder & expected_use(flags<resource_use> use) AZO_NOEXCEPT;

		[[nodiscard]] constexpr descriptor_write_texture build() const AZO_NOEXCEPT
		{
			return m_desc;
		}

	private:
		descriptor_write_texture m_desc{};
	};

	class AZO_RHI_API descriptor_write_sampler_builder final
	{
	public:
		descriptor_write_sampler_builder & set(descriptor_set_handle set) AZO_NOEXCEPT;
		descriptor_write_sampler_builder & binding(std::uint32_t binding, std::uint32_t arrayIndex = 0) AZO_NOEXCEPT;
		descriptor_write_sampler_builder & sampler(sampler_handle sampler) AZO_NOEXCEPT;

		[[nodiscard]] constexpr descriptor_write_sampler build() const AZO_NOEXCEPT
		{
			return m_desc;
		}

	private:
		descriptor_write_sampler m_desc{};
	};

	class AZO_RHI_API descriptor_write_acceleration_structure_builder final
	{
	public:
		descriptor_write_acceleration_structure_builder & set(descriptor_set_handle set) AZO_NOEXCEPT;
		descriptor_write_acceleration_structure_builder & binding(std::uint32_t binding, std::uint32_t arrayIndex = 0) AZO_NOEXCEPT;
		descriptor_write_acceleration_structure_builder & acceleration_structure(acceleration_structure_handle accelerationStructure) AZO_NOEXCEPT;

		[[nodiscard]] constexpr descriptor_write_acceleration_structure build() const AZO_NOEXCEPT
		{
			return m_desc;
		}

	private:
		descriptor_write_acceleration_structure m_desc{};
	};
} // namespace azo::rhi
