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

#include "azoth/rhi/commands/copy_types.hpp"
#include "azoth/rhi/commands/sync.hpp"
#include "azoth/rhi/core/enums.hpp"
#include "azoth/rhi/core/external.hpp"
#include "azoth/rhi/core/flags.hpp"
#include "azoth/rhi/core/resource_handles.hpp"

#include <cstdint>
#include <limits>
#include <span>

namespace azo::rhi
{

	enum class buffer_usage : std::uint32_t // NOLINT(performance-enum-size)
	{
		eCopySrc = 1u << 0u,
		eCopyDst = 1u << 1u,
		eVertex	 = 1u << 2u,
		eIndex	 = 1u << 3u,

		eUniform = 1u << 4u,

		eStorage = 1u << 5u,

		eIndirect = 1u << 6u,

		eShaderBindingTable = 1u << 7u,

		eAccelerationStructureInput = 1u << 8u,

		eAccelerationStructureStorage = 1u << 9u,

		eSparseBinding = 1u << 10u,
	};

	enum class texture_usage : std::uint32_t // NOLINT(performance-enum-size)
	{
		eCopySrc = 1u << 0u,
		eCopyDst = 1u << 1u,

		eSampled = 1u << 2u,

		eStorage = 1u << 3u,

		eColorAttachment		= 1u << 4u,
		eDepthStencilAttachment = 1u << 5u,

		eTransientAttachment = 1u << 6u,

		ePresent = 1u << 7u,

		eSparseBinding = 1u << 8u,
	};

	enum class memory_usage : std::uint8_t
	{
		eGpuOnly,

		eCpuUpload,

		eCpuReadback,

		eCpuToGpu,

		eGpuToCpu,

		eTransient,

		eReserved,
	};

	enum class memory_access : std::uint8_t
	{
		eGpuOnly,

		eCpuVisible,

		eCpuVisibleCoherent,

		eCpuVisibleCached,
	};

	struct buffer_desc final
	{
		std::uint64_t size	 = 0;
		std::uint64_t stride = 0;
		flags<buffer_usage> usage;
		memory_usage memory = memory_usage::eGpuOnly;

		bool allowAliasing = false;

		bool allowSparseBinding = false;

		const char * debugName = nullptr;

		flags<external_handle_type> exportableHandleTypes;
	};

	struct texture_desc final
	{
		texture_type type		  = texture_type::eTex2D;
		rhi::format format		  = format::eUndefined;
		std::uint32_t width		  = 1;
		std::uint32_t height	  = 1;
		std::uint32_t depth		  = 1;
		std::uint32_t mipLevels	  = 1;
		std::uint32_t arrayLayers = 1;
		sample_count samples	  = sample_count::e1;
		flags<texture_usage> usage;
		memory_usage memory = memory_usage::eGpuOnly;

		bool allowAliasing = false;

		bool allowSparseBinding = false;

		bool allowFormatViews = false;

		const char * debugName = nullptr;

		flags<external_handle_type> exportableHandleTypes;
	};

	struct external_buffer_import_desc final
	{
		external_handle handle{};
		buffer_desc desc{};
	};

	struct external_texture_import_desc final
	{
		external_handle handle{};
		texture_desc desc{};
	};

	struct buffer_info final
	{
		buffer_desc desc{};
		std::uint64_t allocationSize = 0;
		memory_access memoryAccess	 = memory_access::eGpuOnly;
	};

	struct texture_info final
	{
		texture_desc desc{};
		std::uint64_t allocationSize = 0;
	};

	enum class map_mode : std::uint8_t
	{
		eRead,
		eWrite,
		eReadWrite,
	};

	struct map_desc final
	{
		map_mode mode		 = map_mode::eWrite;
		std::uint64_t offset = 0;
		std::uint64_t size	 = (std::numeric_limits<std::uint64_t>::max)();
	};

	struct mapped_memory final
	{
		void * data		   = nullptr;
		std::uint64_t size = 0;
		bool coherent	   = false;
	};

	enum class heap_type : std::uint8_t
	{
		eGpuLocal,
		eCpuUpload,
		eCpuReadback,

		eTransient,
	};

	struct heap_desc final
	{
		heap_type type			= heap_type::eGpuLocal;
		std::uint64_t size		= 0;
		std::uint64_t alignment = 0;

		bool allowBuffers = true;

		bool allowTextures = true;

		bool allowAliasing = false;

		const char * debugName = nullptr;

		flags<external_handle_type> exportableHandleTypes;
	};

	struct external_heap_import_desc final
	{
		external_handle handle{};
		heap_desc desc{};
	};

	struct placed_buffer_desc final
	{
		buffer_desc buffer{};
		heap_handle heap{};
		std::uint64_t offset = 0;
	};

	struct placed_texture_desc final
	{
		texture_desc texture{};
		heap_handle heap{};
		std::uint64_t offset = 0;
	};

	struct memory_info final
	{
		std::uint64_t size		= 0;
		std::uint64_t alignment = 0;
	};

	struct alias_barrier final
	{
		buffer_handle beforeBuffer{};
		texture_handle beforeTexture{};
		buffer_handle afterBuffer{};
		texture_handle afterTexture{};
	};

	struct memory_budget_info final
	{
		heap_type heap							   = heap_type::eGpuLocal;
		std::uint64_t budgetBytes				   = 0;
		std::uint64_t usageBytes				   = 0;
		std::uint64_t availableForReservationBytes = 0;

		bool budgetIsPrecise = false;
	};

	enum class residency_priority : std::uint8_t
	{
		eMinimum,
		eLow,
		eNormal,
		eHigh,
		eCritical,
	};

	struct residency_priority_desc final
	{
		buffer_handle buffer{};
		texture_handle texture{};
		residency_priority priority = residency_priority::eNormal;
	};

	struct sparse_memory_page final
	{
		heap_handle heap{};
		std::uint64_t heapOffset = 0;
		std::uint64_t size		 = 0;
	};

	struct sparse_buffer_bind final
	{
		buffer_handle buffer{};
		std::uint64_t resourceOffset = 0;
		sparse_memory_page page{};
	};

	struct sparse_texture_bind final
	{
		texture_handle texture{};
		texture_subresource subresource{};
		offset_3d offset{};
		extent_3d extent{};
		sparse_memory_page page{};
	};

	struct sparse_bind_desc final
	{
		std::span<const sparse_buffer_bind> buffers;
		std::span<const sparse_texture_bind> textures;
		std::span<const timeline_point> timelineWaits;
		std::span<const timeline_point> timelineSignals;
		const char * debugName = nullptr;
	};

} // namespace azo::rhi
