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

#include "azoth/rhi/builders/descriptor_builders.hpp"

#include <cstdint>
#include <span>
#include <string_view>

namespace azo::rhi
{
	descriptor_binding_builder & descriptor_binding_builder::binding(std::uint32_t binding) AZO_NOEXCEPT
	{
		m_desc.binding = binding;

		return *this;
	}

	descriptor_binding_builder & descriptor_binding_builder::type(descriptor_type type) AZO_NOEXCEPT
	{
		m_desc.type = type;

		return *this;
	}

	descriptor_binding_builder & descriptor_binding_builder::count(std::uint32_t count) AZO_NOEXCEPT
	{
		m_desc.count = count;

		return *this;
	}

	descriptor_binding_builder & descriptor_binding_builder::stages(rhi::flags<shader_stage> stages) AZO_NOEXCEPT
	{
		m_desc.stages = stages;

		return *this;
	}

	descriptor_binding_builder & descriptor_binding_builder::flags(rhi::flags<descriptor_binding_flag> flags) AZO_NOEXCEPT
	{
		m_desc.flags = flags;

		return *this;
	}

	descriptor_binding_builder & descriptor_binding_builder::add_flag(descriptor_binding_flag flag) AZO_NOEXCEPT
	{
		m_desc.flags = m_desc.flags | flag;

		return *this;
	}

	descriptor_set_layout_builder & descriptor_set_layout_builder::binding(descriptor_binding binding)
	{
		m_bindings.push_back(binding);

		return *this;
	}

	descriptor_set_layout_builder & descriptor_set_layout_builder::bindings(std::span<const descriptor_binding> bindings)
	{
		m_bindings.assign(bindings.begin(), bindings.end());

		return *this;
	}

	descriptor_set_layout_builder & descriptor_set_layout_builder::clear_bindings() AZO_NOEXCEPT
	{
		m_bindings.clear();

		return *this;
	}

	descriptor_set_layout_builder & descriptor_set_layout_builder::debug_name(std::string_view name)
	{
		m_debugName.assign(name.data(), name.size());

		return *this;
	}

	descriptor_set_layout_desc descriptor_set_layout_builder::build() const AZO_NOEXCEPT
	{
		return descriptor_set_layout_desc{
			.bindings  = std::span<const descriptor_binding>{ m_bindings.data(), m_bindings.size() },
			.debugName = m_debugName.empty() ? nullptr : m_debugName.c_str(),
		};
	}

	pipeline_layout_builder & pipeline_layout_builder::set(descriptor_set_layout_handle set)
	{
		m_sets.push_back(set);

		return *this;
	}

	pipeline_layout_builder & pipeline_layout_builder::sets(std::span<const descriptor_set_layout_handle> sets)
	{
		m_sets.assign(sets.begin(), sets.end());

		return *this;
	}

	pipeline_layout_builder & pipeline_layout_builder::push_constant(push_constant_range range)
	{
		m_pushConstants.push_back(range);

		return *this;
	}

	pipeline_layout_builder & pipeline_layout_builder::push_constant(flags<shader_stage> stages, std::uint32_t offset, std::uint32_t size)
	{
		m_pushConstants.push_back(push_constant_range{
			.stages = stages,
			.offset = offset,
			.size	= size,
		});

		return *this;
	}

	pipeline_layout_builder & pipeline_layout_builder::push_constants(std::span<const push_constant_range> ranges)
	{
		m_pushConstants.assign(ranges.begin(), ranges.end());

		return *this;
	}

	pipeline_layout_builder & pipeline_layout_builder::clear_sets() AZO_NOEXCEPT
	{
		m_sets.clear();

		return *this;
	}

	pipeline_layout_builder & pipeline_layout_builder::clear_push_constants() AZO_NOEXCEPT
	{
		m_pushConstants.clear();

		return *this;
	}

	pipeline_layout_builder & pipeline_layout_builder::debug_name(std::string_view name)
	{
		m_debugName.assign(name.data(), name.size());

		return *this;
	}

	pipeline_layout_desc pipeline_layout_builder::build() const AZO_NOEXCEPT
	{
		return pipeline_layout_desc{
			.sets		   = std::span<const descriptor_set_layout_handle>{ m_sets.data(), m_sets.size() },
			.pushConstants = std::span<const push_constant_range>{ m_pushConstants.data(), m_pushConstants.size() },
			.debugName	   = m_debugName.empty() ? nullptr : m_debugName.c_str(),
		};
	}

	descriptor_arena_builder & descriptor_arena_builder::type(descriptor_arena_type type) AZO_NOEXCEPT
	{
		m_desc.type = type;

		return *this;
	}

	descriptor_arena_builder & descriptor_arena_builder::frame_transient() AZO_NOEXCEPT
	{
		return type(descriptor_arena_type::eFrameTransient);
	}

	descriptor_arena_builder & descriptor_arena_builder::persistent() AZO_NOEXCEPT
	{
		return type(descriptor_arena_type::ePersistent);
	}

	descriptor_arena_builder & descriptor_arena_builder::max_sets(std::uint32_t maxSets) AZO_NOEXCEPT
	{
		m_desc.maxSets = maxSets;

		return *this;
	}

	descriptor_arena_builder & descriptor_arena_builder::max_descriptors(std::uint32_t maxDescriptors) AZO_NOEXCEPT
	{
		m_desc.maxDescriptors = maxDescriptors;

		return *this;
	}

	descriptor_arena_builder & descriptor_arena_builder::shader_visible(bool enabled) AZO_NOEXCEPT
	{
		m_desc.shaderVisible = enabled;

		return *this;
	}

	descriptor_arena_builder & descriptor_arena_builder::debug_name(std::string_view name)
	{
		m_debugName.assign(name.data(), name.size());

		return *this;
	}

	descriptor_arena_desc descriptor_arena_builder::build() const AZO_NOEXCEPT
	{
		descriptor_arena_desc desc = m_desc;
		desc.debugName			   = m_debugName.empty() ? nullptr : m_debugName.c_str();

		return desc;
	}

	descriptor_set_alloc_builder & descriptor_set_alloc_builder::layout(descriptor_set_layout_handle layout) AZO_NOEXCEPT
	{
		m_desc.layout = layout;

		return *this;
	}

	descriptor_set_alloc_builder & descriptor_set_alloc_builder::variable_descriptor_count(std::uint32_t count) AZO_NOEXCEPT
	{
		m_desc.variableDescriptorCount = count;

		return *this;
	}

	descriptor_set_alloc_builder & descriptor_set_alloc_builder::debug_name(std::string_view name)
	{
		m_debugName.assign(name.data(), name.size());

		return *this;
	}

	descriptor_set_alloc_desc descriptor_set_alloc_builder::build() const AZO_NOEXCEPT
	{
		descriptor_set_alloc_desc desc = m_desc;
		desc.debugName				   = m_debugName.empty() ? nullptr : m_debugName.c_str();

		return desc;
	}

	descriptor_write_buffer_builder & descriptor_write_buffer_builder::set(descriptor_set_handle set) AZO_NOEXCEPT
	{
		m_desc.set = set;

		return *this;
	}

	descriptor_write_buffer_builder & descriptor_write_buffer_builder::binding(std::uint32_t binding, std::uint32_t arrayIndex) AZO_NOEXCEPT
	{
		m_desc.binding	  = binding;
		m_desc.arrayIndex = arrayIndex;

		return *this;
	}

	descriptor_write_buffer_builder & descriptor_write_buffer_builder::type(descriptor_type type) AZO_NOEXCEPT
	{
		m_desc.type = type;

		return *this;
	}

	descriptor_write_buffer_builder & descriptor_write_buffer_builder::buffer(buffer_handle buffer) AZO_NOEXCEPT
	{
		m_desc.buffer = buffer;

		return *this;
	}

	descriptor_write_buffer_builder & descriptor_write_buffer_builder::range(std::uint64_t offset, std::uint64_t range) AZO_NOEXCEPT
	{
		m_desc.offset = offset;
		m_desc.range  = range;

		return *this;
	}

	descriptor_write_texture_builder & descriptor_write_texture_builder::set(descriptor_set_handle set) AZO_NOEXCEPT
	{
		m_desc.set = set;

		return *this;
	}

	descriptor_write_texture_builder & descriptor_write_texture_builder::binding(std::uint32_t binding, std::uint32_t arrayIndex) AZO_NOEXCEPT
	{
		m_desc.binding	  = binding;
		m_desc.arrayIndex = arrayIndex;

		return *this;
	}

	descriptor_write_texture_builder & descriptor_write_texture_builder::type(descriptor_type type) AZO_NOEXCEPT
	{
		m_desc.type = type;

		return *this;
	}

	descriptor_write_texture_builder & descriptor_write_texture_builder::view(texture_view_handle view) AZO_NOEXCEPT
	{
		m_desc.view = view;

		return *this;
	}

	descriptor_write_texture_builder & descriptor_write_texture_builder::sampler(sampler_handle sampler) AZO_NOEXCEPT
	{
		m_desc.sampler = sampler;

		return *this;
	}

	descriptor_write_texture_builder & descriptor_write_texture_builder::expected_use(flags<resource_use> use) AZO_NOEXCEPT
	{
		m_desc.expectedUse = use;

		return *this;
	}

	descriptor_write_sampler_builder & descriptor_write_sampler_builder::set(descriptor_set_handle set) AZO_NOEXCEPT
	{
		m_desc.set = set;

		return *this;
	}

	descriptor_write_sampler_builder & descriptor_write_sampler_builder::binding(std::uint32_t binding, std::uint32_t arrayIndex) AZO_NOEXCEPT
	{
		m_desc.binding	  = binding;
		m_desc.arrayIndex = arrayIndex;

		return *this;
	}

	descriptor_write_sampler_builder & descriptor_write_sampler_builder::sampler(sampler_handle sampler) AZO_NOEXCEPT
	{
		m_desc.sampler = sampler;

		return *this;
	}

	descriptor_write_acceleration_structure_builder & descriptor_write_acceleration_structure_builder::set(descriptor_set_handle set) AZO_NOEXCEPT
	{
		m_desc.set = set;

		return *this;
	}

	descriptor_write_acceleration_structure_builder & descriptor_write_acceleration_structure_builder::binding(
		std::uint32_t binding, std::uint32_t arrayIndex) AZO_NOEXCEPT
	{
		m_desc.binding	  = binding;
		m_desc.arrayIndex = arrayIndex;

		return *this;
	}

	descriptor_write_acceleration_structure_builder & descriptor_write_acceleration_structure_builder::acceleration_structure(
		acceleration_structure_handle accelerationStructure) AZO_NOEXCEPT
	{
		m_desc.accelerationStructure = accelerationStructure;

		return *this;
	}
} // namespace azo::rhi
