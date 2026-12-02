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

#include "azoth/base/pp/forward.hpp"
#include "azoth/base/pp/noexcept.hpp"
#include "azoth/rhi/commands/copy_types.hpp"
#include "azoth/rhi/commands/render.hpp"
#include "azoth/rhi/commands/sync.hpp"
#include "azoth/rhi/core/api.hpp"
#include "azoth/rhi/core/enums.hpp"
#include "azoth/rhi/core/flags.hpp"
#include "azoth/rhi/core/resource_handles.hpp"
#include "azoth/rhi/core/result.hpp"
#include "azoth/rhi/device/api_tags.hpp"
#include "azoth/rhi/native/native_access.hpp"
#include "azoth/rhi/resources/descriptors.hpp"
#include "azoth/rhi/resources/pipeline.hpp"
#include "azoth/rhi/resources/resources.hpp"
#include "azoth/rhi/resources/texture_view.hpp"

#include <cstdint>
#include <span>

namespace azo::rhi
{

	struct command_list_blocks;

	namespace detail_rhi
	{
		struct facade_builder;
	} // namespace detail_rhi

	struct command_pool_api;
	struct command_pool_blocks;
	class backend_block_set;
	class profiler;

	struct viewport final
	{
		float x		   = 0.0f;
		float y		   = 0.0f;
		float width	   = 0.0f;
		float height   = 0.0f;
		float minDepth = 0.0f;
		float maxDepth = 1.0f;
	};

	struct rect_2d final
	{
		std::int32_t x		 = 0;
		std::int32_t y		 = 0;
		std::uint32_t width	 = 0;
		std::uint32_t height = 0;
	};

	enum class list_reuse : std::uint8_t
	{
		eBulkReset,

		ePerListReset,
	};

	struct command_pool_desc final
	{
		queue_type queueType   = queue_type::eGraphics;
		bool transient		   = true;
		list_reuse reuse	   = list_reuse::eBulkReset;
		const char * debugName = nullptr;
	};

	class AZO_RHI_API command_pool final
	{
	public:
		command_pool() = default;

		[[nodiscard]] bool is_valid() const AZO_NOEXCEPT
		{
			return m_impl != nullptr && m_dispatch != nullptr;
		}

		[[nodiscard]] command_list allocate(const char * debugName = nullptr) AZO_NOEXCEPT;
		[[nodiscard]] command_list allocate(const char * debugName, rhi::error & error) AZO_NOEXCEPT;
		[[nodiscard]] rhi::result<command_list> allocate_with_result(const char * debugName = nullptr) AZO_NOEXCEPT;
		[[nodiscard]] bool reset(retire_point safeAfter) AZO_NOEXCEPT;
		[[nodiscard]] bool reset(retire_point safeAfter, rhi::error & error) AZO_NOEXCEPT;

	private:
		friend struct detail_rhi::facade_builder;

		command_pool(void * impl, const command_pool_blocks * dispatch, backend_block_set * blocks) AZO_NOEXCEPT
			: m_impl(impl),
			  m_dispatch(dispatch),
			  m_blocks(blocks)
		{
		}

		void * m_impl						   = nullptr;
		const command_pool_blocks * m_dispatch = nullptr;

		backend_block_set * m_blocks = nullptr;
	};

	class AZO_RHI_API command_list final
	{
	public:
		command_list() = default;

		[[nodiscard]] rhi::queue_type queue_type() const AZO_NOEXCEPT;

		[[nodiscard]] bool is_valid() const AZO_NOEXCEPT
		{
			return m_impl != nullptr && m_blocks != nullptr;
		}

		[[nodiscard]] bool begin() AZO_NOEXCEPT;
		[[nodiscard]] bool begin(rhi::error & error) AZO_NOEXCEPT;
		[[nodiscard]] bool end() AZO_NOEXCEPT;
		[[nodiscard]] bool end(rhi::error & error) AZO_NOEXCEPT;

		bool barriers(const barrier_batch & barriers) AZO_NOEXCEPT;
		bool barriers(const barrier_batch & barriers, rhi::error & error) AZO_NOEXCEPT;
		bool alias_barriers(std::span<const alias_barrier> barriers) AZO_NOEXCEPT;
		bool alias_barriers(std::span<const alias_barrier> barriers, rhi::error & error) AZO_NOEXCEPT;

		bool transition(texture_handle texture, flags<resource_use> fromUse, flags<resource_use> toUse) AZO_NOEXCEPT;
		bool transition(texture_handle texture, flags<resource_use> fromUse, flags<resource_use> toUse, rhi::error & error) AZO_NOEXCEPT;
		bool transition(buffer_handle buffer, flags<resource_use> fromUse, flags<resource_use> toUse) AZO_NOEXCEPT;
		bool transition(buffer_handle buffer, flags<resource_use> fromUse, flags<resource_use> toUse, rhi::error & error) AZO_NOEXCEPT;

		bool begin_rendering(const begin_rendering_desc & desc) AZO_NOEXCEPT;
		bool begin_rendering(const begin_rendering_desc & desc, rhi::error & error) AZO_NOEXCEPT;
		bool end_rendering() AZO_NOEXCEPT;
		bool end_rendering(rhi::error & error) AZO_NOEXCEPT;

		bool set_graphics_pipeline(graphics_pipeline_handle pipeline) AZO_NOEXCEPT;
		bool set_graphics_pipeline(graphics_pipeline_handle pipeline, rhi::error & error) AZO_NOEXCEPT;
		bool set_compute_pipeline(compute_pipeline_handle pipeline) AZO_NOEXCEPT;
		bool set_compute_pipeline(compute_pipeline_handle pipeline, rhi::error & error) AZO_NOEXCEPT;
		bool set_ray_tracing_pipeline(ray_tracing_pipeline_handle pipeline) AZO_NOEXCEPT;
		bool set_ray_tracing_pipeline(ray_tracing_pipeline_handle pipeline, rhi::error & error) AZO_NOEXCEPT;

		bool bind_descriptor_set(pipeline_layout_handle layout, std::uint32_t setIndex, descriptor_set_handle set,
			std::span<const dynamic_descriptor_offset> dynamicOffsets = {}) AZO_NOEXCEPT;
		bool bind_descriptor_set(pipeline_layout_handle layout, std::uint32_t setIndex, descriptor_set_handle set,
			std::span<const dynamic_descriptor_offset> dynamicOffsets, rhi::error & error) AZO_NOEXCEPT;

		bool push_constants(pipeline_layout_handle layout, flags<shader_stage> stages, std::uint32_t offset, std::uint32_t size, const void * data) AZO_NOEXCEPT;
		bool push_constants(pipeline_layout_handle layout, flags<shader_stage> stages, std::uint32_t offset, std::uint32_t size, const void * data,
			rhi::error & error) AZO_NOEXCEPT;

		bool set_viewport(const rhi::viewport & viewport) AZO_NOEXCEPT;
		bool set_viewport(const rhi::viewport & viewport, rhi::error & error) AZO_NOEXCEPT;
		bool set_scissor(const rect_2d & scissor) AZO_NOEXCEPT;
		bool set_scissor(const rect_2d & scissor, rhi::error & error) AZO_NOEXCEPT;
		bool set_blend_constants(float r, float g, float b, float a) AZO_NOEXCEPT;
		bool set_blend_constants(float r, float g, float b, float a, rhi::error & error) AZO_NOEXCEPT;
		bool set_stencil_reference(std::uint32_t reference) AZO_NOEXCEPT;
		bool set_stencil_reference(std::uint32_t reference, rhi::error & error) AZO_NOEXCEPT;

		bool set_depth_bias(float constantFactor, float clamp, float slopeFactor) AZO_NOEXCEPT;
		bool set_depth_bias(float constantFactor, float clamp, float slopeFactor, rhi::error & error) AZO_NOEXCEPT;

		bool set_vertex_buffer(std::uint32_t slot, buffer_handle buffer, std::uint64_t offset) AZO_NOEXCEPT;
		bool set_vertex_buffer(std::uint32_t slot, buffer_handle buffer, std::uint64_t offset, rhi::error & error) AZO_NOEXCEPT;

		bool set_index_buffer(buffer_handle buffer, std::uint64_t offset, bool index32) AZO_NOEXCEPT;
		bool set_index_buffer(buffer_handle buffer, std::uint64_t offset, bool index32, rhi::error & error) AZO_NOEXCEPT;

		bool draw(std::uint32_t vertexCount, std::uint32_t instanceCount, std::uint32_t firstVertex, std::uint32_t firstInstance) AZO_NOEXCEPT;
		bool draw(std::uint32_t vertexCount, std::uint32_t instanceCount, std::uint32_t firstVertex, std::uint32_t firstInstance, rhi::error & error) AZO_NOEXCEPT;
		bool draw_indexed(
			std::uint32_t indexCount, std::uint32_t instanceCount, std::uint32_t firstIndex, std::int32_t vertexOffset, std::uint32_t firstInstance) AZO_NOEXCEPT;
		bool draw_indexed(std::uint32_t indexCount, std::uint32_t instanceCount, std::uint32_t firstIndex, std::int32_t vertexOffset,
			std::uint32_t firstInstance, rhi::error & error) AZO_NOEXCEPT;

		bool draw_indirect(buffer_handle args, std::uint64_t offset, std::uint32_t drawCount, std::uint32_t stride) AZO_NOEXCEPT;
		bool draw_indirect(buffer_handle args, std::uint64_t offset, std::uint32_t drawCount, std::uint32_t stride, rhi::error & error) AZO_NOEXCEPT;

		bool draw_indexed_indirect(buffer_handle args, std::uint64_t offset, std::uint32_t drawCount, std::uint32_t stride) AZO_NOEXCEPT;
		bool draw_indexed_indirect(buffer_handle args, std::uint64_t offset, std::uint32_t drawCount, std::uint32_t stride, rhi::error & error) AZO_NOEXCEPT;

		bool draw_indirect_count(buffer_handle args, std::uint64_t argsOffset, buffer_handle count, std::uint64_t countOffset, std::uint32_t maxDrawCount,
			std::uint32_t stride) AZO_NOEXCEPT;
		bool draw_indirect_count(buffer_handle args, std::uint64_t argsOffset, buffer_handle count, std::uint64_t countOffset, std::uint32_t maxDrawCount,
			std::uint32_t stride, rhi::error & error) AZO_NOEXCEPT;

		bool draw_indexed_indirect_count(buffer_handle args, std::uint64_t argsOffset, buffer_handle count, std::uint64_t countOffset,
			std::uint32_t maxDrawCount, std::uint32_t stride) AZO_NOEXCEPT;
		bool draw_indexed_indirect_count(buffer_handle args, std::uint64_t argsOffset, buffer_handle count, std::uint64_t countOffset,
			std::uint32_t maxDrawCount, std::uint32_t stride, rhi::error & error) AZO_NOEXCEPT;

		bool dispatch(std::uint32_t groupCountX, std::uint32_t groupCountY, std::uint32_t groupCountZ) AZO_NOEXCEPT;
		bool dispatch(std::uint32_t groupCountX, std::uint32_t groupCountY, std::uint32_t groupCountZ, rhi::error & error) AZO_NOEXCEPT;

		bool dispatch_indirect(buffer_handle args, std::uint64_t offset) AZO_NOEXCEPT;
		bool dispatch_indirect(buffer_handle args, std::uint64_t offset, rhi::error & error) AZO_NOEXCEPT;

		bool build_acceleration_structures(std::span<const acceleration_structure_build_desc> builds) AZO_NOEXCEPT;
		bool build_acceleration_structures(std::span<const acceleration_structure_build_desc> builds, rhi::error & error) AZO_NOEXCEPT;
		bool copy_acceleration_structure(acceleration_structure_handle dst, acceleration_structure_handle src) AZO_NOEXCEPT;
		bool copy_acceleration_structure(acceleration_structure_handle dst, acceleration_structure_handle src, rhi::error & error) AZO_NOEXCEPT;
		bool compact_acceleration_structure(acceleration_structure_handle dst, acceleration_structure_handle src) AZO_NOEXCEPT;
		bool compact_acceleration_structure(acceleration_structure_handle dst, acceleration_structure_handle src, rhi::error & error) AZO_NOEXCEPT;

		bool trace_rays(const shader_binding_table_desc & sbt, std::uint32_t width, std::uint32_t height, std::uint32_t depth) AZO_NOEXCEPT;
		bool trace_rays(const shader_binding_table_desc & sbt, std::uint32_t width, std::uint32_t height, std::uint32_t depth, rhi::error & error) AZO_NOEXCEPT;

		bool copy_buffer(buffer_handle dst, std::uint64_t dstOffset, buffer_handle src, std::uint64_t srcOffset, std::uint64_t size) AZO_NOEXCEPT;
		bool copy_buffer(
			buffer_handle dst, std::uint64_t dstOffset, buffer_handle src, std::uint64_t srcOffset, std::uint64_t size, rhi::error & error) AZO_NOEXCEPT;

		bool copy_buffer_to_texture(texture_handle dst, buffer_handle src, std::span<const buffer_texture_copy> regions) AZO_NOEXCEPT;
		bool copy_buffer_to_texture(texture_handle dst, buffer_handle src, std::span<const buffer_texture_copy> regions, rhi::error & error) AZO_NOEXCEPT;
		bool copy_texture_to_buffer(buffer_handle dst, texture_handle src, std::span<const buffer_texture_copy> regions) AZO_NOEXCEPT;
		bool copy_texture_to_buffer(buffer_handle dst, texture_handle src, std::span<const buffer_texture_copy> regions, rhi::error & error) AZO_NOEXCEPT;
		bool copy_texture(texture_handle dst, texture_handle src, std::span<const texture_copy> regions) AZO_NOEXCEPT;
		bool copy_texture(texture_handle dst, texture_handle src, std::span<const texture_copy> regions, rhi::error & error) AZO_NOEXCEPT;

		// Fills 32 bit words. Unless empty the offset and size are multiples of 4 in the buffer (WholeSize is the rest rounded down).
		bool clear_buffer(buffer_handle buffer, std::uint64_t offset, std::uint64_t size, std::uint32_t value) AZO_NOEXCEPT;
		bool clear_buffer(buffer_handle buffer, std::uint64_t offset, std::uint64_t size, std::uint32_t value, rhi::error & error) AZO_NOEXCEPT;

		bool clear_texture(texture_handle texture, const clear_color & color, std::span<const texture_subresource_range> ranges) AZO_NOEXCEPT;
		bool clear_texture(texture_handle texture, const clear_color & color, std::span<const texture_subresource_range> ranges, rhi::error & error) AZO_NOEXCEPT;
		bool resolve_texture(texture_handle dst, texture_handle src, std::span<const texture_resolve> regions) AZO_NOEXCEPT;
		bool resolve_texture(texture_handle dst, texture_handle src, std::span<const texture_resolve> regions, rhi::error & error) AZO_NOEXCEPT;

		bool blit(texture_handle dst, texture_handle src, std::span<const texture_blit> regions, filter filter) AZO_NOEXCEPT;
		bool blit(texture_handle dst, texture_handle src, std::span<const texture_blit> regions, filter filter, rhi::error & error) AZO_NOEXCEPT;

		bool generate_mips(texture_handle texture) AZO_NOEXCEPT;
		bool generate_mips(texture_handle texture, rhi::error & error) AZO_NOEXCEPT;

		bool reset_query_pool(query_pool_handle pool, std::uint32_t firstQuery, std::uint32_t queryCount) AZO_NOEXCEPT;
		bool reset_query_pool(query_pool_handle pool, std::uint32_t firstQuery, std::uint32_t queryCount, rhi::error & error) AZO_NOEXCEPT;
		bool write_timestamp(query_pool_handle pool, std::uint32_t query, flags<stage> stage) AZO_NOEXCEPT;
		bool write_timestamp(query_pool_handle pool, std::uint32_t query, flags<stage> stage, rhi::error & error) AZO_NOEXCEPT;
		bool begin_query(query_pool_handle pool, std::uint32_t query) AZO_NOEXCEPT;
		bool begin_query(query_pool_handle pool, std::uint32_t query, rhi::error & error) AZO_NOEXCEPT;
		bool end_query(query_pool_handle pool, std::uint32_t query) AZO_NOEXCEPT;
		bool end_query(query_pool_handle pool, std::uint32_t query, rhi::error & error) AZO_NOEXCEPT;

		bool resolve_query_data(
			query_pool_handle pool, std::uint32_t firstQuery, std::uint32_t queryCount, buffer_handle dst, std::uint64_t dstOffset) AZO_NOEXCEPT;
		bool resolve_query_data(query_pool_handle pool, std::uint32_t firstQuery, std::uint32_t queryCount, buffer_handle dst, std::uint64_t dstOffset,
			rhi::error & error) AZO_NOEXCEPT;

		bool begin_debug_label(const char * name, std::uint32_t color = 0) AZO_NOEXCEPT;
		bool begin_debug_label(const char * name, std::uint32_t color, rhi::error & error) AZO_NOEXCEPT;
		bool end_debug_label() AZO_NOEXCEPT;
		bool end_debug_label(rhi::error & error) AZO_NOEXCEPT;

		template <graphics_api_tag Api, class Fn>
		bool modify_native(const native_mutation_desc & desc, Fn && fn) AZO_NOEXCEPT;

		template <graphics_api_tag Api, class Fn>
		bool modify_native(const native_mutation_desc & desc, Fn && fn, rhi::error & error) AZO_NOEXCEPT;

	private:
		friend struct detail_rhi::facade_builder;
		friend class profiler;

		command_list(void * impl, const command_list_blocks * blocks) AZO_NOEXCEPT : m_impl(impl), m_blocks(blocks) {}

		bool beginRendering(const begin_rendering_desc & desc, rhi::error * error) AZO_NOEXCEPT;
		bool endRendering(rhi::error * error) AZO_NOEXCEPT;
		bool setPassTimestamps(const rendering_timestamp_writes * writes, bool * sampled) AZO_NOEXCEPT;
		void pushProfileZone(void * context, const void * location) AZO_NOEXCEPT;
		void popProfileZone() AZO_NOEXCEPT;
		bool beginNativeMutation(graphics_api_id api, const native_mutation_desc & desc, rhi::error * error) AZO_NOEXCEPT;
		bool endNativeMutation(const native_mutation_desc & desc, rhi::error * error) AZO_NOEXCEPT;

		void * m_impl						 = nullptr;
		const command_list_blocks * m_blocks = nullptr;
	};

	template <graphics_api_tag Api, class Fn>
	bool command_list::modify_native(const native_mutation_desc & desc, Fn && fn) AZO_NOEXCEPT
	{
		static_assert(native::has_native_access<Api>, "include azoth/rhi/native/<backend>.hpp for this backend before calling modify_native");

		if (!beginNativeMutation(Api::Id, desc, nullptr))
		{
			return false;
		}

		AZO_FWD(fn)(native::native_access<Api>::make_command_list_view(m_impl));

		return endNativeMutation(desc, nullptr);
	}

	template <graphics_api_tag Api, class Fn>
	bool command_list::modify_native(const native_mutation_desc & desc, Fn && fn, rhi::error & error) AZO_NOEXCEPT
	{
		static_assert(native::has_native_access<Api>, "include azoth/rhi/native/<backend>.hpp for this backend before calling modify_native");

		error = {};
		if (!beginNativeMutation(Api::Id, desc, &error))
		{
			return false;
		}

		AZO_FWD(fn)(native::native_access<Api>::make_command_list_view(m_impl));

		return endNativeMutation(desc, &error);
	}

} // namespace azo::rhi
