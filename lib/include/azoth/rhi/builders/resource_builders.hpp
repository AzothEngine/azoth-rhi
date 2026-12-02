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
#include "azoth/core/stl/string.hpp"
#include "azoth/rhi/core/api.hpp"
#include "azoth/rhi/core/enums.hpp"
#include "azoth/rhi/core/flags.hpp"
#include "azoth/rhi/core/resource_handles.hpp"
#include "azoth/rhi/resources/resources.hpp"

#include <cstdint>
#include <string_view>

namespace azo::rhi
{
	class AZO_RHI_API buffer_builder final
	{
	public:
		buffer_builder & size(std::uint64_t size) AZO_NOEXCEPT;
		buffer_builder & stride(std::uint64_t stride) AZO_NOEXCEPT;
		buffer_builder & usage(flags<buffer_usage> usage) AZO_NOEXCEPT;
		buffer_builder & add_usage(buffer_usage usage) AZO_NOEXCEPT;
		buffer_builder & memory(memory_usage memory) AZO_NOEXCEPT;
		buffer_builder & gpu_only() AZO_NOEXCEPT;
		buffer_builder & cpu_upload() AZO_NOEXCEPT;
		buffer_builder & cpu_readback() AZO_NOEXCEPT;
		buffer_builder & aliasing(bool enabled = true) AZO_NOEXCEPT;
		buffer_builder & sparse_binding(bool enabled = true) AZO_NOEXCEPT;
		buffer_builder & debug_name(std::string_view name);

		[[nodiscard]] buffer_desc build() const AZO_NOEXCEPT;

	private:
		buffer_desc m_desc{};
		azo::string m_debugName;
	};

	class AZO_RHI_API texture_builder final
	{
	public:
		texture_builder & type(texture_type type) AZO_NOEXCEPT;
		texture_builder & format(rhi::format format) AZO_NOEXCEPT;
		texture_builder & extent(std::uint32_t width, std::uint32_t height = 1, std::uint32_t depth = 1) AZO_NOEXCEPT;
		texture_builder & mips(std::uint32_t mipLevels) AZO_NOEXCEPT;
		texture_builder & layers(std::uint32_t arrayLayers) AZO_NOEXCEPT;
		texture_builder & samples(sample_count samples) AZO_NOEXCEPT;
		texture_builder & usage(flags<texture_usage> usage) AZO_NOEXCEPT;
		texture_builder & add_usage(texture_usage usage) AZO_NOEXCEPT;
		texture_builder & memory(memory_usage memory) AZO_NOEXCEPT;
		texture_builder & aliasing(bool enabled = true) AZO_NOEXCEPT;
		texture_builder & sparse_binding(bool enabled = true) AZO_NOEXCEPT;
		texture_builder & format_views(bool enabled = true) AZO_NOEXCEPT;
		texture_builder & debug_name(std::string_view name);

		[[nodiscard]] texture_desc build() const AZO_NOEXCEPT;

	private:
		texture_desc m_desc{};
		azo::string m_debugName;
	};

	class AZO_RHI_API map_builder final
	{
	public:
		map_builder & mode(map_mode mode) AZO_NOEXCEPT;
		map_builder & read() AZO_NOEXCEPT;
		map_builder & write() AZO_NOEXCEPT;
		map_builder & read_write() AZO_NOEXCEPT;
		map_builder & offset(std::uint64_t offset) AZO_NOEXCEPT;
		map_builder & size(std::uint64_t size) AZO_NOEXCEPT;
		map_builder & whole_buffer() AZO_NOEXCEPT;

		[[nodiscard]] constexpr map_desc build() const AZO_NOEXCEPT
		{
			return m_desc;
		}

	private:
		map_desc m_desc{};
	};

	class AZO_RHI_API heap_builder final
	{
	public:
		heap_builder & type(heap_type type) AZO_NOEXCEPT;
		heap_builder & size(std::uint64_t size) AZO_NOEXCEPT;
		heap_builder & alignment(std::uint64_t alignment) AZO_NOEXCEPT;
		heap_builder & allow_buffers(bool enabled = true) AZO_NOEXCEPT;
		heap_builder & allow_textures(bool enabled = true) AZO_NOEXCEPT;
		heap_builder & aliasing(bool enabled = true) AZO_NOEXCEPT;
		heap_builder & debug_name(std::string_view name);

		[[nodiscard]] heap_desc build() const AZO_NOEXCEPT;

	private:
		heap_desc m_desc{};
		azo::string m_debugName;
	};

	class AZO_RHI_API placed_buffer_builder final
	{
	public:
		placed_buffer_builder & buffer(const buffer_desc & buffer) AZO_NOEXCEPT;
		placed_buffer_builder & heap(heap_handle heap) AZO_NOEXCEPT;
		placed_buffer_builder & offset(std::uint64_t offset) AZO_NOEXCEPT;

		[[nodiscard]] constexpr placed_buffer_desc build() const AZO_NOEXCEPT
		{
			return m_desc;
		}

	private:
		placed_buffer_desc m_desc{};
	};

	class AZO_RHI_API placed_texture_builder final
	{
	public:
		placed_texture_builder & texture(const texture_desc & texture) AZO_NOEXCEPT;
		placed_texture_builder & heap(heap_handle heap) AZO_NOEXCEPT;
		placed_texture_builder & offset(std::uint64_t offset) AZO_NOEXCEPT;

		[[nodiscard]] constexpr placed_texture_desc build() const AZO_NOEXCEPT
		{
			return m_desc;
		}

	private:
		placed_texture_desc m_desc{};
	};

	class AZO_RHI_API residency_priority_builder final
	{
	public:
		residency_priority_builder & buffer(buffer_handle buffer) AZO_NOEXCEPT;
		residency_priority_builder & texture(texture_handle texture) AZO_NOEXCEPT;
		residency_priority_builder & priority(residency_priority priority) AZO_NOEXCEPT;

		[[nodiscard]] constexpr residency_priority_desc build() const AZO_NOEXCEPT
		{
			return m_desc;
		}

	private:
		residency_priority_desc m_desc{};
	};
} // namespace azo::rhi
