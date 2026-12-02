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
#include "azoth/rhi/commands/sync.hpp"
#include "azoth/rhi/core/api.hpp"
#include "azoth/rhi/core/flags.hpp"
#include "azoth/rhi/core/resource_handles.hpp"
#include "azoth/rhi/core/result.hpp"

#include <cstdint>
#include <limits>
#include <span>

namespace azo::rhi
{

	struct descriptor_arena_api;
	class backend_block_set;

	enum class shader_stage : std::uint32_t
	{
		eNone					= 0,
		eVertex					= 1u << 0u,
		eTessellationControl	= 1u << 1u,
		eTessellationEvaluation = 1u << 2u,
		eGeometry				= 1u << 3u,
		eFragment				= 1u << 4u,
		eCompute				= 1u << 5u,
		eRayGeneration			= 1u << 6u,

		eAnyHit = 1u << 7u,

		eClosestHit = 1u << 8u,

		eMiss = 1u << 9u,

		eIntersection = 1u << 10u,

		eCallable = 1u << 11u,

		eAllGraphics = 1u << 28u,

		eAllRayTracing = 1u << 29u,

		eAll = 0xffffffffu,
	};

	enum class descriptor_type : std::uint8_t
	{
		eSampler,

		eCombinedImageSampler,

		eTextureSRV,

		eTextureUAV,

		eBufferSRV,

		eBufferUAV,

		eUniformBuffer,

		eStorageBuffer,

		eDynamicUniformBuffer,

		eDynamicStorageBuffer,

		eTexelBufferSRV,

		eTexelBufferUAV,

		eAccelerationStructure,
	};

	enum class descriptor_binding_flag : std::uint32_t // NOLINT(performance-enum-size)
	{
		eUpdateAfterBind = 1u << 0u,

		ePartiallyBound = 1u << 1u,

		eVariableDescriptorCount = 1u << 2u, //!< Requests an allocation-time binding count on backends that support it.

		eBindless = 1u << 3u,

		eRootDescriptorCandidate = 1u << 4u,
	};

	struct descriptor_binding final
	{
		std::uint32_t binding			= 0;
		descriptor_type type			= descriptor_type::eUniformBuffer;
		std::uint32_t count				= 1;
		rhi::flags<shader_stage> stages = shader_stage::eAll;
		rhi::flags<descriptor_binding_flag> flags;

		std::span<const sampler_handle> immutableSamplers;
	};

	struct descriptor_set_layout_desc final
	{
		std::span<const descriptor_binding> bindings;
		const char * debugName = nullptr;
	};

	struct push_constant_range final
	{
		flags<shader_stage> stages;
		std::uint32_t offset = 0;
		std::uint32_t size	 = 0;
	};

	struct pipeline_layout_desc final
	{
		std::span<const descriptor_set_layout_handle> sets;
		std::span<const push_constant_range> pushConstants;
		const char * debugName = nullptr;
	};

	enum class descriptor_arena_type : std::uint8_t
	{
		eFrameTransient,

		ePersistent,
	};

	struct descriptor_arena_desc final
	{
		descriptor_arena_type type	 = descriptor_arena_type::eFrameTransient;
		std::uint32_t maxSets		 = 0;
		std::uint32_t maxDescriptors = 0;
		bool shaderVisible			 = true;
		const char * debugName		 = nullptr;
	};

	struct descriptor_set_alloc_desc final
	{
		descriptor_set_layout_handle layout{};
		std::uint32_t variableDescriptorCount = 0;
		const char * debugName				  = nullptr;
	};

	struct descriptor_write_buffer final
	{
		descriptor_set_handle set{};
		std::uint32_t binding	 = 0;
		std::uint32_t arrayIndex = 0;
		descriptor_type type	 = descriptor_type::eUniformBuffer;
		buffer_handle buffer{};
		std::uint64_t offset = 0;
		std::uint64_t range	 = (std::numeric_limits<std::uint64_t>::max)();
	};

	struct descriptor_write_texture final
	{
		descriptor_set_handle set{};
		std::uint32_t binding	 = 0;
		std::uint32_t arrayIndex = 0;
		descriptor_type type	 = descriptor_type::eTextureSRV;
		texture_view_handle view{};
		sampler_handle sampler{};
		flags<resource_use> expectedUse = resource_use::eSampledRead;
	};

	struct descriptor_write_sampler final
	{
		descriptor_set_handle set{};
		std::uint32_t binding	 = 0;
		std::uint32_t arrayIndex = 0;
		sampler_handle sampler{};
	};

	struct descriptor_write_acceleration_structure final
	{
		descriptor_set_handle set{};
		std::uint32_t binding	 = 0;
		std::uint32_t arrayIndex = 0;
		acceleration_structure_handle accelerationStructure{};
	};

	struct dynamic_descriptor_offset final
	{
		std::uint32_t binding	 = 0;
		std::uint32_t arrayIndex = 0;
		std::uint64_t offset	 = 0;
	};

	class AZO_RHI_API descriptor_arena final
	{
	public:
		descriptor_arena() = default;

		[[nodiscard]] bool is_valid() const AZO_NOEXCEPT
		{
			return m_impl != nullptr && m_dispatch != nullptr;
		}

		[[nodiscard]] descriptor_set_handle allocate(const descriptor_set_alloc_desc & desc) AZO_NOEXCEPT;
		[[nodiscard]] descriptor_set_handle allocate(const descriptor_set_alloc_desc & desc, rhi::error & error) AZO_NOEXCEPT;
		[[nodiscard]] rhi::result<descriptor_set_handle> allocate_with_result(const descriptor_set_alloc_desc & desc) AZO_NOEXCEPT;
		[[nodiscard]] bool reset(retire_point safeAfter) AZO_NOEXCEPT;
		[[nodiscard]] bool reset(retire_point safeAfter, rhi::error & error) AZO_NOEXCEPT;

	private:
		friend struct detail_rhi::facade_builder;

		descriptor_arena(void * impl, const descriptor_arena_api * dispatch, backend_block_set * blocks) AZO_NOEXCEPT
			: m_impl(impl),
			  m_dispatch(dispatch),
			  m_blocks(blocks)
		{
		}

		void * m_impl							= nullptr;
		const descriptor_arena_api * m_dispatch = nullptr;

		backend_block_set * m_blocks = nullptr;
	};

} // namespace azo::rhi
