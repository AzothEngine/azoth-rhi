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
#include "azoth/rhi/backend/blocks/common.hpp"
#include "azoth/rhi/backend/interface.hpp"
#include "azoth/rhi/core/c_string.hpp"
#include "azoth/rhi/native/native_access.hpp"

#include <cstdint>
#include <span>

namespace azo::rhi
{

	struct render_command_api final
	{
		interface_header header
		{
			.byteSize = sizeof(render_command_api),
			.version  = 1,
		};

		bool (*begin)(void * impl, rhi::error * error) AZO_NOEXCEPT = nullptr;

		bool (*end)(void * impl, rhi::error * error) AZO_NOEXCEPT = nullptr;

		bool (*barriers)(void * impl, const barrier_batch & barriers, rhi::error * error) AZO_NOEXCEPT = nullptr;

		bool (*beginRendering)(void * impl, const begin_rendering_desc & desc, rhi::error * error) AZO_NOEXCEPT = nullptr;

		bool (*endRendering)(void * impl, rhi::error * error) AZO_NOEXCEPT = nullptr;

		bool (*setGraphicsPipeline)(void * impl, graphics_pipeline_handle pipeline, rhi::error * error) AZO_NOEXCEPT = nullptr;

		bool (*setComputePipeline)(void * impl, compute_pipeline_handle pipeline, rhi::error * error) AZO_NOEXCEPT = nullptr;

		/**
		 * \brief Dynamic buffer offsets are in bytes.
		 */
		bool (*bindDescriptorSet)(void * impl, pipeline_layout_handle layout, std::uint32_t setIndex, descriptor_set_handle set,
			std::span<const dynamic_descriptor_offset> dynamicOffsets, rhi::error * error) AZO_NOEXCEPT = nullptr;

		/**
		 * \brief Offset and size are in bytes.
		 */
		bool (*pushConstants)(void * impl, pipeline_layout_handle layout, flags<shader_stage> stages, std::uint32_t offset, std::uint32_t size,
			const void * data, rhi::error * error) AZO_NOEXCEPT = nullptr;

		bool (*setViewport)(void * impl, const rhi::viewport & viewport, rhi::error * error) AZO_NOEXCEPT = nullptr;

		/**
		 * \brief Sets the scissor rectangle in pixels.
		 */
		bool (*setScissor)(void * impl, const rect_2d & scissor, rhi::error * error) AZO_NOEXCEPT = nullptr;

		bool (*setBlendConstants)(void * impl, float r, float g, float b, float a, rhi::error * error) AZO_NOEXCEPT = nullptr;

		/**
		 * \brief Sets the reference value for stencil tests on both faces.
		 */
		bool (*setStencilReference)(void * impl, std::uint32_t reference, rhi::error * error) AZO_NOEXCEPT = nullptr;

		bool (*setDepthBias)(void * impl, float constantFactor, float clamp, float slopeFactor, rhi::error * error) AZO_NOEXCEPT = nullptr;

		/**
		 * \brief The offset is in bytes.
		 */
		bool (*setVertexBuffer)(void * impl, std::uint32_t slot, buffer_handle buffer, std::uint64_t offset, rhi::error * error) AZO_NOEXCEPT = nullptr;

		/**
		 * \brief Binds 32 bit indices when index32 is true or 16 bit when false. The offset is in bytes.
		 */
		bool (*setIndexBuffer)(void * impl, buffer_handle buffer, std::uint64_t offset, bool index32, rhi::error * error) AZO_NOEXCEPT = nullptr;

		bool (*draw)(void * impl, std::uint32_t vertexCount, std::uint32_t instanceCount, std::uint32_t firstVertex, std::uint32_t firstInstance,
			rhi::error * error) AZO_NOEXCEPT = nullptr;

		/**
		 * \brief Draws indexCount indices per instance and adds vertexOffset to each index.
		 */
		bool (*drawIndexed)(void * impl, std::uint32_t indexCount, std::uint32_t instanceCount, std::uint32_t firstIndex, std::int32_t vertexOffset,
			std::uint32_t firstInstance, rhi::error * error) AZO_NOEXCEPT = nullptr;

		bool (*dispatch)(void * impl, std::uint32_t groupCountX, std::uint32_t groupCountY, std::uint32_t groupCountZ, rhi::error * error) AZO_NOEXCEPT = nullptr;

		/**
		 * \brief Both offsets and the copy size are in bytes.
		 */
		bool (*copyBuffer)(void * impl, buffer_handle dst, std::uint64_t dstOffset, buffer_handle src, std::uint64_t srcOffset, std::uint64_t size,
			rhi::error * error) AZO_NOEXCEPT = nullptr;

		bool (*copyBufferToTexture)(
			void * impl, texture_handle dst, buffer_handle src, std::span<const buffer_texture_copy> regions, rhi::error * error) AZO_NOEXCEPT = nullptr;

		bool (*copyTextureToBuffer)(
			void * impl, buffer_handle dst, texture_handle src, std::span<const buffer_texture_copy> regions, rhi::error * error) AZO_NOEXCEPT = nullptr;

		/**
		 * \brief Copies texture regions without scaling.
		 */
		bool (*copyTexture)(void * impl, texture_handle dst, texture_handle src, std::span<const texture_copy> regions, rhi::error * error) AZO_NOEXCEPT = nullptr;

		/**
		 * \brief Fills 32 bit words: offset and size are multiples of 4 (WholeSize is the rest rounded down). An empty fill is a no-op at any offset.
		 */
		bool (*clearBuffer)(
			void * impl, buffer_handle buffer, std::uint64_t offset, std::uint64_t size, std::uint32_t value, rhi::error * error) AZO_NOEXCEPT = nullptr;

		bool (*clearTexture)(void * impl, texture_handle texture, const clear_color & color, std::span<const texture_subresource_range> ranges,
			rhi::error * error) AZO_NOEXCEPT = nullptr;

		bool (*resolveTexture)(
			void * impl, texture_handle dst, texture_handle src, std::span<const texture_resolve> regions, rhi::error * error) AZO_NOEXCEPT = nullptr;

		bool (*blit)(
			void * impl, texture_handle dst, texture_handle src, std::span<const texture_blit> regions, filter filter, rhi::error * error) AZO_NOEXCEPT = nullptr;

		/**
		 * \brief Generates the lower mip levels from mip level zero.
		 */
		bool (*generateMips)(void * impl, texture_handle texture, rhi::error * error) AZO_NOEXCEPT = nullptr;

		/**
		 * \brief Begins a nested debug label. The color is packed RGBA with red in the most significant byte.
		 */
		bool (*beginDebugLabel)(void * impl, c_string name, std::uint32_t color, rhi::error * error) AZO_NOEXCEPT = nullptr;

		bool (*endDebugLabel)(void * impl, rhi::error * error) AZO_NOEXCEPT = nullptr;
	};

	struct aliasing_command_api final
	{
		interface_header header
		{
			.byteSize = sizeof(aliasing_command_api),
			.version  = 1,
		};

		bool (*aliasBarriers)(void * impl, std::span<const alias_barrier> barriers, rhi::error * error) AZO_NOEXCEPT = nullptr;
	};

	/**
	 * \brief Optional command callbacks for ray tracing and acceleration structures.
	 */
	struct ray_tracing_command_api final
	{
		interface_header header
		{
			.byteSize = sizeof(ray_tracing_command_api),
			.version  = 1,
		};

		bool (*setRayTracingPipeline)(void * impl, ray_tracing_pipeline_handle pipeline, rhi::error * error) AZO_NOEXCEPT = nullptr;

		bool (*buildAccelerationStructures)(void * impl, std::span<const acceleration_structure_build_desc> builds, rhi::error * error) AZO_NOEXCEPT = nullptr;

		bool (*copyAccelerationStructure)(
			void * impl, acceleration_structure_handle dst, acceleration_structure_handle src, rhi::error * error) AZO_NOEXCEPT = nullptr;

		bool (*compactAccelerationStructure)(
			void * impl, acceleration_structure_handle dst, acceleration_structure_handle src, rhi::error * error) AZO_NOEXCEPT = nullptr;

		bool (*traceRays)(void * impl, const shader_binding_table_desc & sbt, std::uint32_t width, std::uint32_t height, std::uint32_t depth,
			rhi::error * error) AZO_NOEXCEPT = nullptr;
	};

	/**
	 * \brief Optional command callbacks for GPU queries and timestamps.
	 */
	struct query_command_api final
	{
		interface_header header
		{
			.byteSize = sizeof(query_command_api),
			.version  = 1,
		};

		bool (*resetQueryPool)(void * impl, query_pool_handle pool, std::uint32_t firstQuery, std::uint32_t queryCount, rhi::error * error) AZO_NOEXCEPT = nullptr;

		/**
		 * \brief The stage mask accepts at most one bit.
		 */
		bool (*writeTimestamp)(void * impl, query_pool_handle pool, std::uint32_t query, flags<stage> stage, rhi::error * error) AZO_NOEXCEPT = nullptr;

		bool (*beginQuery)(void * impl, query_pool_handle pool, std::uint32_t query, rhi::error * error) AZO_NOEXCEPT = nullptr;

		bool (*endQuery)(void * impl, query_pool_handle pool, std::uint32_t query, rhi::error * error) AZO_NOEXCEPT = nullptr;

		/**
		 * \brief The destination offset is in bytes.
		 */
		bool (*resolveQueryData)(void * impl, query_pool_handle pool, std::uint32_t firstQuery, std::uint32_t queryCount, buffer_handle dst,
			std::uint64_t dstOffset, rhi::error * error) AZO_NOEXCEPT = nullptr;
	};

	struct pass_timestamp_api final
	{
		interface_header header
		{
			.byteSize = sizeof(pass_timestamp_api),
			.version  = 1,
		};

		bool (*setPassTimestamps)(void * impl, const rendering_timestamp_writes * writes, bool * sampled, rhi::error * error) AZO_NOEXCEPT = nullptr;
	};

	struct profile_zone_api final
	{
		interface_header header
		{
			.byteSize = sizeof(profile_zone_api),
			.version  = 1,
		};

		void (*pushProfileZone)(void * impl, void * context, const void * location) AZO_NOEXCEPT = nullptr;
		void (*popProfileZone)(void * impl) AZO_NOEXCEPT = nullptr;
	};

	/**
	 * \brief Optional indirect draws and dispatches use byte offsets, and draws measure argument stride in bytes.
	 */
	struct indirect_api final
	{
		interface_header header
		{
			.byteSize = sizeof(indirect_api),
			.version  = 1,
		};

		bool (*drawIndirect)(
			void * impl, buffer_handle args, std::uint64_t offset, std::uint32_t drawCount, std::uint32_t stride, rhi::error * error) AZO_NOEXCEPT = nullptr;

		bool (*drawIndexedIndirect)(
			void * impl, buffer_handle args, std::uint64_t offset, std::uint32_t drawCount, std::uint32_t stride, rhi::error * error) AZO_NOEXCEPT = nullptr;

		bool (*dispatchIndirect)(void * impl, buffer_handle args, std::uint64_t offset, rhi::error * error) AZO_NOEXCEPT = nullptr;
	};

	/**
	 * \brief Optional indirect draws cap the buffered count at maxDrawCount, with both offsets and the stride in bytes.
	 */
	struct indirect_count_api final
	{
		interface_header header
		{
			.byteSize = sizeof(indirect_count_api),
			.version  = 1,
		};

		bool (*drawIndirectCount)(void * impl, buffer_handle args, std::uint64_t argsOffset, buffer_handle count, std::uint64_t countOffset,
			std::uint32_t maxDrawCount, std::uint32_t stride, rhi::error * error) AZO_NOEXCEPT = nullptr;

		bool (*drawIndexedIndirectCount)(void * impl, buffer_handle args, std::uint64_t argsOffset, buffer_handle count, std::uint64_t countOffset,
			std::uint32_t maxDrawCount, std::uint32_t stride, rhi::error * error) AZO_NOEXCEPT = nullptr;
	};

	/**
	 * \brief For optional native command list access, list all touched resources and specify each writable resource's final state or mark it unknown.
	 */
	struct native_escape_api final
	{
		interface_header header
		{
			.byteSize = sizeof(native_escape_api),
			.version  = 1,
		};

		bool (*beginNativeMutation)(void * impl, graphics_api_id api, const native_mutation_desc & desc, rhi::error * error) AZO_NOEXCEPT = nullptr;

		bool (*endNativeMutation)(void * impl, const native_mutation_desc & desc, rhi::error * error) AZO_NOEXCEPT = nullptr;
	};

} // namespace azo::rhi
