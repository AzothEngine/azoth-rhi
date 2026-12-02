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
#include "azoth/rhi/core/constants.hpp"
#include "azoth/rhi/core/enums.hpp"
#include "azoth/rhi/core/flags.hpp"
#include "azoth/rhi/core/resource_handles.hpp"
#include "azoth/rhi/resources/descriptors.hpp"
#include "azoth/rhi/resources/native_slot.hpp"
#include "azoth/core/stl/array.hpp"

#include <cstddef>
#include <cstdint>
#include <span>

namespace azo::rhi
{

	struct pipeline_cache_desc final
	{
		const void * initialData = nullptr;
		std::size_t initialSize	 = 0;
		const char * debugName	 = nullptr;
	};

	struct pipeline_cache_data final
	{
		const void * data = nullptr;
		std::size_t size  = 0;
	};

	enum class shader_binary_format : std::uint8_t
	{
		eSpirV,
		eDxil,

		eBackendNative,
	};

	struct shader_binding_entry final
	{
		std::uint32_t set	  = 0;
		std::uint32_t binding = 0;

		native_slot resource{};

		native_slot sampler{};
		bool hasSampler = false;
	};

	struct shader_binding_map final
	{
		shader_abi_version abi{};

		std::span<const shader_binding_entry> bindings;

		const char * vertexSemanticName = nullptr;
	};

	struct threadgroup_size final
	{
		std::uint32_t x = 0;
		std::uint32_t y = 0;
		std::uint32_t z = 0;

		[[nodiscard]] constexpr bool is_stated() const AZO_NOEXCEPT
		{
			return x != 0 && y != 0 && z != 0;
		}
	};

	struct shader_binary final
	{
		shader_stage stage			= shader_stage::eNone;
		shader_binary_format format = shader_binary_format::eBackendNative;
		const void * data			= nullptr;
		std::size_t size			= 0;
		const char * entryPoint		= "main";

		bool isSource = false;

		const shader_binding_map * bindingMap = nullptr;

		threadgroup_size threadgroupSize{};

		const char * debugName = nullptr;
	};

	struct vertex_binding_desc final
	{
		std::uint32_t binding = 0;
		std::uint32_t stride  = 0;

		bool perInstance = false;
	};

	struct vertex_attribute_desc final
	{
		std::uint32_t location = 0;
		std::uint32_t binding  = 0;
		rhi::format format	   = format::eUndefined;

		std::uint32_t offset = 0;
	};

	struct raster_state_desc final
	{
		fill_mode fillMode	 = fill_mode::eSolid;
		cull_mode cullMode	 = cull_mode::eBack;
		front_face frontFace = front_face::eCounterClockwise;

		bool depthClampEnable = false;

		bool conservativeRasterEnable = false;

		bool rasterizerDiscardEnable = false;

		bool depthBiasEnable		  = false;
		float depthBiasConstantFactor = 0.0f;

		float depthBiasClamp = 0.0f;

		float depthBiasSlopeFactor = 0.0f;
	};

	struct stencil_face_desc final
	{
		stencil_op failOp	   = stencil_op::eKeep;
		stencil_op passOp	   = stencil_op::eKeep;
		stencil_op depthFailOp = stencil_op::eKeep;
		compare_op compareOp   = compare_op::eAlways;

		std::uint32_t compareMask = 0xffffffffu;

		std::uint32_t writeMask = 0xffffffffu;

		std::uint32_t reference = 0;
	};

	struct depth_stencil_state_desc final
	{
		bool depthTestEnable = false;

		bool depthWriteEnable = false;

		compare_op depthCompareOp = compare_op::eLess;

		bool depthBoundsTestEnable = false;

		bool stencilTestEnable = false;
		stencil_face_desc front{};
		stencil_face_desc back{};
		float minDepthBounds = 0.0f;
		float maxDepthBounds = 1.0f;
	};

	enum class color_write : std::uint8_t
	{
		eR = 1u << 0u,
		eG = 1u << 1u,
		eB = 1u << 2u,
		eA = 1u << 3u,
	};

	struct color_blend_attachment_desc final
	{
		bool blendEnable				 = false;
		blend_factor srcColorBlendFactor = blend_factor::eOne;
		blend_factor dstColorBlendFactor = blend_factor::eZero;
		blend_op colorBlendOp			 = blend_op::eAdd;

		blend_factor srcAlphaBlendFactor = blend_factor::eOne;

		blend_factor dstAlphaBlendFactor = blend_factor::eZero;
		blend_op alphaBlendOp			 = blend_op::eAdd;

		rhi::flags<color_write> colorWriteMask = rhi::flags<color_write>(color_write::eR) | color_write::eG | color_write::eB | color_write::eA;
	};

	struct blend_state_desc final
	{
		bool logicOpEnable = false;

		azo::array<float, 4> blendConstants{ 0.0f, 0.0f, 0.0f, 0.0f };

		azo::array<color_blend_attachment_desc, 8> attachments{};

		std::uint32_t attachmentCount = 0;
	};

	enum class dynamic_state : std::uint32_t // NOLINT(performance-enum-size)
	{
		eViewport = 1u << 0u,
		eScissor  = 1u << 1u,

		eBlendConstants = 1u << 2u,

		eStencilReference = 1u << 3u,

		eDepthBias = 1u << 4u,
	};

	struct vertex_input_desc final
	{
		std::span<const vertex_binding_desc> bindings;
		std::span<const vertex_attribute_desc> attributes;
		primitive_topology topology = primitive_topology::eTriangleList;
		bool primitiveRestartEnable = false;

		std::uint32_t patchControlPoints = 0;
	};

	struct render_target_desc final
	{
		azo::array<rhi::format, 8> colorFormats{};
		std::uint32_t colorFormatCount = 0;
		rhi::format depthStencilFormat = format::eUndefined;
		sample_count samples		   = sample_count::e1;
		std::uint32_t sampleMask	   = 0xffffffffu;
		bool alphaToCoverageEnable	   = false;
	};

	struct graphics_pipeline_desc final
	{
		pipeline_layout_handle layout{};
		std::span<const shader_binary> shaders;

		const vertex_input_desc * vertexInput = nullptr;

		raster_state_desc raster{};
		depth_stencil_state_desc depthStencil{};
		blend_state_desc blend{};
		render_target_desc renderTarget{};

		pipeline_cache_handle pipelineCache{};
		rhi::flags<dynamic_state> dynamicStates;
		const char * debugName = nullptr;
	};

	struct compute_pipeline_desc final
	{
		pipeline_layout_handle layout{};
		shader_binary shader{};
		pipeline_cache_handle pipelineCache{};
		const char * debugName = nullptr;
	};

	enum class acceleration_structure_type : std::uint8_t
	{
		eBottomLevel,

		eTopLevel,
	};

	enum class acceleration_structure_build_flag : std::uint32_t // NOLINT(performance-enum-size)
	{
		eAllowUpdate = 1u << 0u,

		eAllowCompaction = 1u << 1u,

		ePreferFastTrace = 1u << 2u,

		ePreferFastBuild = 1u << 3u,

		eMinimizeMemory = 1u << 4u,
	};

	enum class acceleration_structure_build_mode : std::uint8_t
	{
		eBuild,

		eUpdate,
	};

	struct acceleration_structure_desc final
	{
		acceleration_structure_type type = acceleration_structure_type::eBottomLevel;
		buffer_handle storage{};
		std::uint64_t storageOffset = 0;
		std::uint64_t size			= 0;
		const char * debugName		= nullptr;
	};

	struct acceleration_structure_geometry_desc final
	{
		buffer_handle vertexBuffer{};
		std::uint64_t vertexOffset = 0;
		std::uint32_t vertexStride = 0;
		rhi::format vertexFormat   = format::eRGB32Float;
		buffer_handle indexBuffer{};
		std::uint64_t indexOffset	 = 0;
		bool index32				 = true;
		std::uint32_t primitiveCount = 0;
		bool opaque					 = true;
	};

	struct acceleration_structure_build_desc final
	{
		acceleration_structure_handle dst{};
		acceleration_structure_handle src{};
		acceleration_structure_build_mode mode = acceleration_structure_build_mode::eBuild;
		rhi::flags<acceleration_structure_build_flag> flags;
		std::span<const acceleration_structure_geometry_desc> geometries;
		buffer_handle instanceBuffer{};
		std::uint64_t instanceOffset = 0;
		std::uint32_t instanceCount	 = 0;
		buffer_handle scratchBuffer{};
		std::uint64_t scratchOffset = 0;
	};

	enum class ray_tracing_shader_group_type : std::uint8_t
	{
		eRayGeneration,

		eMiss,

		eTrianglesHitGroup,

		eProceduralHitGroup,

		eCallable,
	};

	struct ray_tracing_shader_group_desc final
	{
		ray_tracing_shader_group_type type = ray_tracing_shader_group_type::eRayGeneration;
		std::uint32_t generalShader		   = InvalidIndex;
		std::uint32_t closestHitShader	   = InvalidIndex;
		std::uint32_t anyHitShader		   = InvalidIndex;
		std::uint32_t intersectionShader   = InvalidIndex;
	};

	struct ray_tracing_pipeline_desc final
	{
		pipeline_layout_handle layout{};
		std::span<const shader_binary> shaders;
		std::span<const ray_tracing_shader_group_desc> groups;
		std::uint32_t maxRayRecursionDepth = 1;
		std::uint32_t maxPayloadBytes	   = 0;
		std::uint32_t maxAttributeBytes	   = 8;
		pipeline_cache_handle pipelineCache{};
		const char * debugName = nullptr;
	};

	struct shader_binding_table_region final
	{
		buffer_handle buffer{};
		std::uint64_t offset = 0;
		std::uint64_t size	 = 0;
		std::uint64_t stride = 0;
	};

	struct shader_binding_table_desc final
	{
		shader_binding_table_region rayGeneration{};
		shader_binding_table_region miss{};
		shader_binding_table_region hit{};
		shader_binding_table_region callable{};
	};

} // namespace azo::rhi
