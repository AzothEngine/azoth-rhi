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

#include "azoth/rhi/builders/resource_builders.hpp"

#include <cstdint>
#include <limits>
#include <string_view>

namespace azo::rhi
{
	buffer_builder & buffer_builder::size(std::uint64_t size) AZO_NOEXCEPT
	{
		m_desc.size = size;

		return *this;
	}

	buffer_builder & buffer_builder::stride(std::uint64_t stride) AZO_NOEXCEPT
	{
		m_desc.stride = stride;

		return *this;
	}

	buffer_builder & buffer_builder::usage(flags<buffer_usage> usage) AZO_NOEXCEPT
	{
		m_desc.usage = usage;

		return *this;
	}

	buffer_builder & buffer_builder::add_usage(buffer_usage usage) AZO_NOEXCEPT
	{
		m_desc.usage = m_desc.usage | usage;

		return *this;
	}

	buffer_builder & buffer_builder::memory(memory_usage memory) AZO_NOEXCEPT
	{
		m_desc.memory = memory;

		return *this;
	}

	buffer_builder & buffer_builder::gpu_only() AZO_NOEXCEPT
	{
		return memory(memory_usage::eGpuOnly);
	}

	buffer_builder & buffer_builder::cpu_upload() AZO_NOEXCEPT
	{
		return memory(memory_usage::eCpuUpload);
	}

	buffer_builder & buffer_builder::cpu_readback() AZO_NOEXCEPT
	{
		return memory(memory_usage::eCpuReadback);
	}

	buffer_builder & buffer_builder::aliasing(bool enabled) AZO_NOEXCEPT
	{
		m_desc.allowAliasing = enabled;

		return *this;
	}

	buffer_builder & buffer_builder::sparse_binding(bool enabled) AZO_NOEXCEPT
	{
		m_desc.allowSparseBinding = enabled;

		return *this;
	}

	buffer_builder & buffer_builder::debug_name(std::string_view name)
	{
		m_debugName.assign(name.data(), name.size());

		return *this;
	}

	buffer_desc buffer_builder::build() const AZO_NOEXCEPT
	{
		buffer_desc desc = m_desc;
		desc.debugName	 = m_debugName.empty() ? nullptr : m_debugName.c_str();

		return desc;
	}

	texture_builder & texture_builder::type(texture_type type) AZO_NOEXCEPT
	{
		m_desc.type = type;

		return *this;
	}

	texture_builder & texture_builder::format(rhi::format format) AZO_NOEXCEPT
	{
		m_desc.format = format;

		return *this;
	}

	texture_builder & texture_builder::extent(std::uint32_t width, std::uint32_t height, std::uint32_t depth) AZO_NOEXCEPT
	{
		m_desc.width  = width;
		m_desc.height = height;
		m_desc.depth  = depth;

		return *this;
	}

	texture_builder & texture_builder::mips(std::uint32_t mipLevels) AZO_NOEXCEPT
	{
		m_desc.mipLevels = mipLevels;

		return *this;
	}

	texture_builder & texture_builder::layers(std::uint32_t arrayLayers) AZO_NOEXCEPT
	{
		m_desc.arrayLayers = arrayLayers;

		return *this;
	}

	texture_builder & texture_builder::samples(sample_count samples) AZO_NOEXCEPT
	{
		m_desc.samples = samples;

		return *this;
	}

	texture_builder & texture_builder::usage(flags<texture_usage> usage) AZO_NOEXCEPT
	{
		m_desc.usage = usage;

		return *this;
	}

	texture_builder & texture_builder::add_usage(texture_usage usage) AZO_NOEXCEPT
	{
		m_desc.usage = m_desc.usage | usage;

		return *this;
	}

	texture_builder & texture_builder::memory(memory_usage memory) AZO_NOEXCEPT
	{
		m_desc.memory = memory;

		return *this;
	}

	texture_builder & texture_builder::aliasing(bool enabled) AZO_NOEXCEPT
	{
		m_desc.allowAliasing = enabled;

		return *this;
	}

	texture_builder & texture_builder::sparse_binding(bool enabled) AZO_NOEXCEPT
	{
		m_desc.allowSparseBinding = enabled;

		return *this;
	}

	texture_builder & texture_builder::format_views(bool enabled) AZO_NOEXCEPT
	{
		m_desc.allowFormatViews = enabled;

		return *this;
	}

	texture_builder & texture_builder::debug_name(std::string_view name)
	{
		m_debugName.assign(name.data(), name.size());

		return *this;
	}

	texture_desc texture_builder::build() const AZO_NOEXCEPT
	{
		texture_desc desc = m_desc;
		desc.debugName	  = m_debugName.empty() ? nullptr : m_debugName.c_str();

		return desc;
	}

	map_builder & map_builder::mode(map_mode mode) AZO_NOEXCEPT
	{
		m_desc.mode = mode;

		return *this;
	}

	map_builder & map_builder::read() AZO_NOEXCEPT
	{
		return mode(map_mode::eRead);
	}

	map_builder & map_builder::write() AZO_NOEXCEPT
	{
		return mode(map_mode::eWrite);
	}

	map_builder & map_builder::read_write() AZO_NOEXCEPT
	{
		return mode(map_mode::eReadWrite);
	}

	map_builder & map_builder::offset(std::uint64_t offset) AZO_NOEXCEPT
	{
		m_desc.offset = offset;

		return *this;
	}

	map_builder & map_builder::size(std::uint64_t size) AZO_NOEXCEPT
	{
		m_desc.size = size;

		return *this;
	}

	map_builder & map_builder::whole_buffer() AZO_NOEXCEPT
	{
		m_desc.offset = 0;
		m_desc.size	  = (std::numeric_limits<std::uint64_t>::max)();

		return *this;
	}

	heap_builder & heap_builder::type(heap_type type) AZO_NOEXCEPT
	{
		m_desc.type = type;

		return *this;
	}

	heap_builder & heap_builder::size(std::uint64_t size) AZO_NOEXCEPT
	{
		m_desc.size = size;

		return *this;
	}

	heap_builder & heap_builder::alignment(std::uint64_t alignment) AZO_NOEXCEPT
	{
		m_desc.alignment = alignment;

		return *this;
	}

	heap_builder & heap_builder::allow_buffers(bool enabled) AZO_NOEXCEPT
	{
		m_desc.allowBuffers = enabled;

		return *this;
	}

	heap_builder & heap_builder::allow_textures(bool enabled) AZO_NOEXCEPT
	{
		m_desc.allowTextures = enabled;

		return *this;
	}

	heap_builder & heap_builder::aliasing(bool enabled) AZO_NOEXCEPT
	{
		m_desc.allowAliasing = enabled;

		return *this;
	}

	heap_builder & heap_builder::debug_name(std::string_view name)
	{
		m_debugName.assign(name.data(), name.size());

		return *this;
	}

	heap_desc heap_builder::build() const AZO_NOEXCEPT
	{
		heap_desc desc = m_desc;
		desc.debugName = m_debugName.empty() ? nullptr : m_debugName.c_str();

		return desc;
	}

	placed_buffer_builder & placed_buffer_builder::buffer(const buffer_desc & buffer) AZO_NOEXCEPT
	{
		m_desc.buffer = buffer;

		return *this;
	}

	placed_buffer_builder & placed_buffer_builder::heap(heap_handle heap) AZO_NOEXCEPT
	{
		m_desc.heap = heap;

		return *this;
	}

	placed_buffer_builder & placed_buffer_builder::offset(std::uint64_t offset) AZO_NOEXCEPT
	{
		m_desc.offset = offset;

		return *this;
	}

	placed_texture_builder & placed_texture_builder::texture(const texture_desc & texture) AZO_NOEXCEPT
	{
		m_desc.texture = texture;

		return *this;
	}

	placed_texture_builder & placed_texture_builder::heap(heap_handle heap) AZO_NOEXCEPT
	{
		m_desc.heap = heap;

		return *this;
	}

	placed_texture_builder & placed_texture_builder::offset(std::uint64_t offset) AZO_NOEXCEPT
	{
		m_desc.offset = offset;

		return *this;
	}

	residency_priority_builder & residency_priority_builder::buffer(buffer_handle buffer) AZO_NOEXCEPT
	{
		m_desc.buffer  = buffer;
		m_desc.texture = {};

		return *this;
	}

	residency_priority_builder & residency_priority_builder::texture(texture_handle texture) AZO_NOEXCEPT
	{
		m_desc.texture = texture;
		m_desc.buffer  = {};

		return *this;
	}

	residency_priority_builder & residency_priority_builder::priority(residency_priority priority) AZO_NOEXCEPT
	{
		m_desc.priority = priority;

		return *this;
	}
} // namespace azo::rhi
