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
#include "azoth/rhi/core/enums.hpp"
#include "azoth/rhi/resources/descriptors.hpp"
#include "azoth/rhi/resources/pipeline.hpp"
#include "azoth/rhi/resources/query.hpp"
#include "azoth/rhi/resources/resources.hpp"
#include "azoth/rhi/resources/texture_view.hpp"
#include "azoth/core/stl/array.hpp"

#include <cstdint> // NOLINT

namespace azo::rhi::test::samples
{

	inline constexpr std::uint64_t BufferSize = 256;
	inline constexpr std::uint32_t TextureDim = 64;

	[[nodiscard]] inline buffer_desc storage_buffer(const std::uint64_t size = BufferSize) AZO_NOEXCEPT
	{
		buffer_desc desc{};
		desc.size	   = size;
		desc.usage	   = flags<buffer_usage>(buffer_usage::eStorage) | buffer_usage::eCopyDst | buffer_usage::eCopySrc;
		desc.memory	   = memory_usage::eGpuOnly;
		desc.debugName = "azoth.rhi.test.storageBuffer";

		return desc;
	}

	[[nodiscard]] inline buffer_desc upload_buffer(const std::uint64_t size = BufferSize) AZO_NOEXCEPT
	{
		buffer_desc desc{};
		desc.size	   = size;
		desc.usage	   = buffer_usage::eCopySrc;
		desc.memory	   = memory_usage::eCpuUpload;
		desc.debugName = "azoth.rhi.test.uploadBuffer";

		return desc;
	}

	[[nodiscard]] inline buffer_desc readback_buffer(const std::uint64_t size = BufferSize) AZO_NOEXCEPT
	{
		buffer_desc desc{};
		desc.size	   = size;
		desc.usage	   = buffer_usage::eCopyDst;
		desc.memory	   = memory_usage::eCpuReadback;
		desc.debugName = "azoth.rhi.test.readbackBuffer";

		return desc;
	}

	[[nodiscard]] inline texture_desc sampled_texture_2d(
		const std::uint32_t dimension = TextureDim, const rhi::format format = rhi::format::eRGBA8UNorm) AZO_NOEXCEPT
	{
		texture_desc desc{};
		desc.type	   = texture_type::eTex2D;
		desc.format	   = format;
		desc.width	   = dimension;
		desc.height	   = dimension;
		desc.usage	   = flags<texture_usage>(texture_usage::eSampled) | texture_usage::eCopyDst;
		desc.debugName = "azoth.rhi.test.sampledTexture";

		return desc;
	}

	[[nodiscard]] inline texture_desc color_target_2d(const std::uint32_t dimension = TextureDim, const rhi::format format = rhi::format::eRGBA8UNorm) AZO_NOEXCEPT
	{
		texture_desc desc{};
		desc.type	   = texture_type::eTex2D;
		desc.format	   = format;
		desc.width	   = dimension;
		desc.height	   = dimension;
		desc.usage	   = flags<texture_usage>(texture_usage::eColorAttachment) | texture_usage::eSampled | texture_usage::eCopySrc;
		desc.debugName = "azoth.rhi.test.colorTarget";

		return desc;
	}

	[[nodiscard]] inline texture_desc depth_target_2d(const std::uint32_t dimension = TextureDim) AZO_NOEXCEPT
	{
		texture_desc desc{};
		desc.type	   = texture_type::eTex2D;
		desc.format	   = format::eD32Float;
		desc.width	   = dimension;
		desc.height	   = dimension;
		desc.usage	   = texture_usage::eDepthStencilAttachment;
		desc.debugName = "azoth.rhi.test.depthTarget";

		return desc;
	}

	[[nodiscard]] inline texture_desc mipped_texture_2d(const std::uint32_t dimension = TextureDim, const std::uint32_t mips = 4) AZO_NOEXCEPT
	{
		texture_desc desc = sampled_texture_2d(dimension);
		desc.mipLevels	  = mips;
		desc.usage		  = flags<texture_usage>(texture_usage::eSampled) | texture_usage::eCopyDst | texture_usage::eCopySrc;
		desc.debugName	  = "azoth.rhi.test.mippedTexture";

		return desc;
	}

	[[nodiscard]] inline texture_view_desc full_texture_view(const texture_view_type type = texture_view_type::eTex2D) AZO_NOEXCEPT
	{
		texture_view_desc desc{};
		desc.type	   = type;
		desc.debugName = "azoth.rhi.test.textureView";

		return desc;
	}

	[[nodiscard]] inline sampler_desc linear_sampler() AZO_NOEXCEPT
	{
		sampler_desc desc{};
		desc.debugName = "azoth.rhi.test.sampler";

		return desc;
	}

	[[nodiscard]] inline heap_desc gpu_heap(const std::uint64_t size = 1u << 20u) AZO_NOEXCEPT
	{
		heap_desc desc{};
		desc.type	   = heap_type::eGpuLocal;
		desc.size	   = size;
		desc.debugName = "azoth.rhi.test.heap";

		return desc;
	}

	[[nodiscard]] inline timeline_desc timeline(const std::uint64_t initialValue = 0) AZO_NOEXCEPT
	{
		timeline_desc desc{};
		desc.initialValue = initialValue;
		desc.debugName	  = "azoth.rhi.test.timeline";

		return desc;
	}

	[[nodiscard]] inline command_pool_desc command_pool(const queue_type queueType = queue_type::eGraphics) AZO_NOEXCEPT
	{
		command_pool_desc desc{};
		desc.queueType = queueType;
		desc.debugName = "azoth.rhi.test.commandPool";

		return desc;
	}

	[[nodiscard]] inline descriptor_arena_desc descriptor_arena(const std::uint32_t maxSets = 16, const std::uint32_t maxDescriptors = 64) AZO_NOEXCEPT
	{
		descriptor_arena_desc desc{};
		desc.maxSets		= maxSets;
		desc.maxDescriptors = maxDescriptors;
		desc.debugName		= "azoth.rhi.test.descriptorArena";

		return desc;
	}

	[[nodiscard]] inline query_pool_desc timestamp_pool(const std::uint32_t queryCount = 8) AZO_NOEXCEPT
	{
		query_pool_desc desc{};
		desc.type		= query_type::eTimestamp;
		desc.queryCount = queryCount;
		desc.debugName	= "azoth.rhi.test.queryPool";

		return desc;
	}

	struct uniform_layout final
	{
		azo::array<descriptor_binding, 1> bindings
		{
			descriptor_binding{
				.binding = 0,
				.type	 = descriptor_type::eUniformBuffer,
				.count	 = 1,
			},
		};

		[[nodiscard]] descriptor_set_layout_desc desc() const AZO_NOEXCEPT
		{
			return descriptor_set_layout_desc{
				.bindings  = bindings,
				.debugName = "azoth.rhi.test.setLayout",
			};
		}
	};

	struct simple_pipeline_layout final
	{
		azo::array<descriptor_set_layout_handle, 1> sets{};
		azo::array<push_constant_range, 1> pushConstants
		{
			push_constant_range{
				.stages = shader_stage::eAll,
				.offset = 0,
				.size	= 16,
			},
		};

		explicit simple_pipeline_layout(const descriptor_set_layout_handle layout) AZO_NOEXCEPT : sets{ layout } {}

		[[nodiscard]] pipeline_layout_desc desc() const AZO_NOEXCEPT
		{
			return pipeline_layout_desc{
				.sets		   = sets,
				.pushConstants = pushConstants,
				.debugName	   = "azoth.rhi.test.pipelineLayout",
			};
		}
	};

	[[nodiscard]] inline texture_subresource_range whole_color_range() AZO_NOEXCEPT
	{
		return texture_subresource_range{
			.aspects	= texture_aspect::eColor,
			.baseMip	= 0,
			.mipCount	= AllMips,
			.baseLayer	= 0,
			.layerCount = AllLayers,
		};
	}

} // namespace azo::rhi::test::samples
