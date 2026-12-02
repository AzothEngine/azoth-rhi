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
#include "azoth/rhi/core/api.hpp"
#include "azoth/rhi/core/enums.hpp"
#include "azoth/rhi/core/flags.hpp"
#include "azoth/rhi/core/resource_handles.hpp"
#include "azoth/rhi/resources/descriptors.hpp"
#include "azoth/rhi/resources/pipeline.hpp"

#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>
#include <utility>

namespace azo::rhi
{
	template <class BuilderT>
	class built final
	{
	public:
		using desc_type = decltype(std::declval<const BuilderT &>().borrowedDesc());

		[[nodiscard]] desc_type desc() const & AZO_NOEXCEPT
		{
			return m_storage.borrowedDesc();
		}

		[[nodiscard]] desc_type desc() const && = delete;

		// NOLINTNEXTLINE(cppcoreguidelines-explicit-constructor,hicpp-explicit-conversions,misc-explicit-constructor)
		[[nodiscard]] operator desc_type() const & AZO_NOEXCEPT
		{
			return m_storage.borrowedDesc();
		}

		[[nodiscard]] operator desc_type() const && = delete;

	private:
		friend BuilderT;

		explicit built(BuilderT storage) AZO_NOEXCEPT : m_storage(std::move(storage)) {}

		BuilderT m_storage;
	};

	class AZO_RHI_API pipeline_cache_builder final
	{
	public:
		pipeline_cache_builder & initial_data(const void * data, std::size_t size) AZO_NOEXCEPT;
		pipeline_cache_builder & debug_name(std::string_view name);

		[[nodiscard]] built<pipeline_cache_builder> build() &&;
		[[nodiscard]] built<pipeline_cache_builder> build() const &;

	private:
		friend class built<pipeline_cache_builder>;

		[[nodiscard]] pipeline_cache_desc borrowedDesc() const AZO_NOEXCEPT;

		pipeline_cache_desc m_desc{};
		azo::string m_debugName;
	};

	class AZO_RHI_API shader_binary_builder final
	{
	public:
		shader_binary_builder & stage(shader_stage stage) AZO_NOEXCEPT;
		shader_binary_builder & format(shader_binary_format format) AZO_NOEXCEPT;
		shader_binary_builder & spir_v() AZO_NOEXCEPT;
		shader_binary_builder & dxil() AZO_NOEXCEPT;
		shader_binary_builder & data(const void * data, std::size_t size) AZO_NOEXCEPT;
		shader_binary_builder & entry_point(const char * entryPoint) AZO_NOEXCEPT;
		shader_binary_builder & binding_map(const shader_binding_map * map) AZO_NOEXCEPT;
		shader_binary_builder & debug_name(std::string_view name);

		[[nodiscard]] built<shader_binary_builder> build() &&;
		[[nodiscard]] built<shader_binary_builder> build() const &;

	private:
		friend class built<shader_binary_builder>;

		[[nodiscard]] shader_binary borrowedDesc() const AZO_NOEXCEPT;

		shader_binary m_desc{};
		azo::string m_debugName;
	};

	class AZO_RHI_API vertex_binding_builder final
	{
	public:
		vertex_binding_builder & binding(std::uint32_t binding) AZO_NOEXCEPT;
		vertex_binding_builder & stride(std::uint32_t stride) AZO_NOEXCEPT;
		vertex_binding_builder & per_instance(bool enabled = true) AZO_NOEXCEPT;

		[[nodiscard]] constexpr vertex_binding_desc build() const AZO_NOEXCEPT
		{
			return m_desc;
		}

	private:
		vertex_binding_desc m_desc{};
	};

	class AZO_RHI_API vertex_attribute_builder final
	{
	public:
		vertex_attribute_builder & location(std::uint32_t location) AZO_NOEXCEPT;
		vertex_attribute_builder & binding(std::uint32_t binding) AZO_NOEXCEPT;
		vertex_attribute_builder & format(rhi::format format) AZO_NOEXCEPT;
		vertex_attribute_builder & offset(std::uint32_t offset) AZO_NOEXCEPT;

		[[nodiscard]] constexpr vertex_attribute_desc build() const AZO_NOEXCEPT
		{
			return m_desc;
		}

	private:
		vertex_attribute_desc m_desc{};
	};

	class AZO_RHI_API raster_state_builder final
	{
	public:
		raster_state_builder & fill(fill_mode fillMode) AZO_NOEXCEPT;
		raster_state_builder & cull(cull_mode cullMode) AZO_NOEXCEPT;
		raster_state_builder & front_face(front_face frontFace) AZO_NOEXCEPT;
		raster_state_builder & depth_clamp(bool enabled = true) AZO_NOEXCEPT;
		raster_state_builder & rasterizer_discard(bool enabled = true) AZO_NOEXCEPT;
		raster_state_builder & depth_bias(float constantFactor, float slopeFactor, float clamp = 0.0f) AZO_NOEXCEPT;
		raster_state_builder & disable_depth_bias() AZO_NOEXCEPT;

		[[nodiscard]] constexpr raster_state_desc build() const AZO_NOEXCEPT
		{
			return m_desc;
		}

	private:
		raster_state_desc m_desc{};
	};

	class AZO_RHI_API depth_stencil_state_builder final
	{
	public:
		depth_stencil_state_builder & depth_test(bool enabled = true) AZO_NOEXCEPT;
		depth_stencil_state_builder & depth_write(bool enabled = true) AZO_NOEXCEPT;
		depth_stencil_state_builder & depth_compare(compare_op op) AZO_NOEXCEPT;
		depth_stencil_state_builder & depth_bounds(float minDepth, float maxDepth, bool enabled = true) AZO_NOEXCEPT;
		depth_stencil_state_builder & stencil_test(bool enabled = true) AZO_NOEXCEPT;
		depth_stencil_state_builder & front(stencil_face_desc front) AZO_NOEXCEPT;
		depth_stencil_state_builder & back(stencil_face_desc back) AZO_NOEXCEPT;

		[[nodiscard]] constexpr depth_stencil_state_desc build() const AZO_NOEXCEPT
		{
			return m_desc;
		}

	private:
		depth_stencil_state_desc m_desc{};
	};

	class AZO_RHI_API color_blend_attachment_builder final
	{
	public:
		color_blend_attachment_builder & enable(bool enabled = true) AZO_NOEXCEPT;
		color_blend_attachment_builder & color(blend_factor src, blend_factor dst, blend_op op = blend_op::eAdd) AZO_NOEXCEPT;
		color_blend_attachment_builder & alpha(blend_factor src, blend_factor dst, blend_op op = blend_op::eAdd) AZO_NOEXCEPT;
		color_blend_attachment_builder & write_mask(rhi::flags<color_write> mask) AZO_NOEXCEPT;

		[[nodiscard]] constexpr color_blend_attachment_desc build() const AZO_NOEXCEPT
		{
			return m_desc;
		}

	private:
		color_blend_attachment_desc m_desc{};
	};

	class AZO_RHI_API blend_state_builder final
	{
	public:
		blend_state_builder & logic_op(bool enabled = true) AZO_NOEXCEPT;
		blend_state_builder & constants(float r, float g, float b, float a) AZO_NOEXCEPT;
		blend_state_builder & attachment(color_blend_attachment_desc attachment);
		blend_state_builder & attachment(std::uint32_t index, color_blend_attachment_desc attachment) AZO_NOEXCEPT;
		blend_state_builder & attachment_count(std::uint32_t count) AZO_NOEXCEPT;

		[[nodiscard]] constexpr blend_state_desc build() const AZO_NOEXCEPT
		{
			return m_desc;
		}

	private:
		blend_state_desc m_desc{};
	};

	class AZO_RHI_API graphics_pipeline_builder final
	{
	public:
		graphics_pipeline_builder & layout(pipeline_layout_handle layout) AZO_NOEXCEPT;
		graphics_pipeline_builder & shader(const shader_binary & shader);
		graphics_pipeline_builder & shaders(std::span<const shader_binary> shaders);
		graphics_pipeline_builder & vertex_binding(vertex_binding_desc binding);
		graphics_pipeline_builder & vertex_bindings(std::span<const vertex_binding_desc> bindings);
		graphics_pipeline_builder & vertex_attribute(vertex_attribute_desc attribute);
		graphics_pipeline_builder & vertex_attributes(std::span<const vertex_attribute_desc> attributes);
		graphics_pipeline_builder & topology(primitive_topology topology) AZO_NOEXCEPT;
		graphics_pipeline_builder & primitive_restart(bool enabled = true) AZO_NOEXCEPT;
		graphics_pipeline_builder & no_vertex_input() AZO_NOEXCEPT;
		graphics_pipeline_builder & raster(raster_state_desc raster) AZO_NOEXCEPT;
		graphics_pipeline_builder & depth_stencil(depth_stencil_state_desc depthStencil) AZO_NOEXCEPT;
		graphics_pipeline_builder & blend(blend_state_desc blend) AZO_NOEXCEPT;
		graphics_pipeline_builder & color_format(rhi::format format);
		graphics_pipeline_builder & color_format(std::uint32_t index, rhi::format format) AZO_NOEXCEPT;
		graphics_pipeline_builder & depth_stencil_format(rhi::format format) AZO_NOEXCEPT;
		graphics_pipeline_builder & samples(sample_count samples) AZO_NOEXCEPT;
		graphics_pipeline_builder & sample_mask(std::uint32_t sampleMask) AZO_NOEXCEPT;
		graphics_pipeline_builder & alpha_to_coverage(bool enabled = true) AZO_NOEXCEPT;
		graphics_pipeline_builder & pipeline_cache(pipeline_cache_handle pipelineCache) AZO_NOEXCEPT;
		graphics_pipeline_builder & dynamic_states(rhi::flags<dynamic_state> dynamicStates) AZO_NOEXCEPT;
		graphics_pipeline_builder & add_dynamic_state(dynamic_state state) AZO_NOEXCEPT;
		graphics_pipeline_builder & dynamic_viewport_scissor() AZO_NOEXCEPT;
		graphics_pipeline_builder & debug_name(std::string_view name);

		[[nodiscard]] built<graphics_pipeline_builder> build() &&;
		[[nodiscard]] built<graphics_pipeline_builder> build() const &;

	private:
		friend class built<graphics_pipeline_builder>;

		[[nodiscard]] graphics_pipeline_desc borrowedDesc() const AZO_NOEXCEPT;

		graphics_pipeline_desc m_desc{};

		mutable vertex_input_desc m_vertexInput{};
		render_target_desc m_renderTarget{};
		bool m_sourcesVertices = true;

		azo::small_vector<shader_binary, 4> m_shaders;
		azo::small_vector<vertex_binding_desc, 4> m_vertexBindings;
		azo::small_vector<vertex_attribute_desc, 8> m_vertexAttributes;
		azo::string m_debugName;
	};

	class AZO_RHI_API compute_pipeline_builder final
	{
	public:
		compute_pipeline_builder & layout(pipeline_layout_handle layout) AZO_NOEXCEPT;
		compute_pipeline_builder & shader(shader_binary shader) AZO_NOEXCEPT;
		compute_pipeline_builder & pipeline_cache(pipeline_cache_handle pipelineCache) AZO_NOEXCEPT;
		compute_pipeline_builder & debug_name(std::string_view name);

		[[nodiscard]] built<compute_pipeline_builder> build() &&;
		[[nodiscard]] built<compute_pipeline_builder> build() const &;

	private:
		friend class built<compute_pipeline_builder>;

		[[nodiscard]] compute_pipeline_desc borrowedDesc() const AZO_NOEXCEPT;

		compute_pipeline_desc m_desc{};
		azo::string m_debugName;
	};

	class AZO_RHI_API acceleration_structure_builder final
	{
	public:
		acceleration_structure_builder & type(acceleration_structure_type type) AZO_NOEXCEPT;
		acceleration_structure_builder & bottom_level() AZO_NOEXCEPT;
		acceleration_structure_builder & top_level() AZO_NOEXCEPT;
		acceleration_structure_builder & storage(buffer_handle storage, std::uint64_t offset, std::uint64_t size) AZO_NOEXCEPT;
		acceleration_structure_builder & debug_name(std::string_view name);

		[[nodiscard]] built<acceleration_structure_builder> build() &&;
		[[nodiscard]] built<acceleration_structure_builder> build() const &;

	private:
		friend class built<acceleration_structure_builder>;

		[[nodiscard]] acceleration_structure_desc borrowedDesc() const AZO_NOEXCEPT;

		acceleration_structure_desc m_desc{};
		azo::string m_debugName;
	};

	class AZO_RHI_API acceleration_structure_build_builder final
	{
	public:
		acceleration_structure_build_builder & dst(acceleration_structure_handle dst) AZO_NOEXCEPT;
		acceleration_structure_build_builder & src(acceleration_structure_handle src) AZO_NOEXCEPT;
		acceleration_structure_build_builder & mode(acceleration_structure_build_mode mode) AZO_NOEXCEPT;
		acceleration_structure_build_builder & flags(rhi::flags<acceleration_structure_build_flag> flags) AZO_NOEXCEPT;
		acceleration_structure_build_builder & add_flag(acceleration_structure_build_flag flag) AZO_NOEXCEPT;
		acceleration_structure_build_builder & geometry(acceleration_structure_geometry_desc geometry);
		acceleration_structure_build_builder & geometries(std::span<const acceleration_structure_geometry_desc> geometries);
		acceleration_structure_build_builder & instances(buffer_handle instanceBuffer, std::uint64_t offset, std::uint32_t count) AZO_NOEXCEPT;
		acceleration_structure_build_builder & scratch(buffer_handle scratchBuffer, std::uint64_t offset) AZO_NOEXCEPT;

		[[nodiscard]] built<acceleration_structure_build_builder> build() &&;
		[[nodiscard]] built<acceleration_structure_build_builder> build() const &;

	private:
		friend class built<acceleration_structure_build_builder>;

		[[nodiscard]] acceleration_structure_build_desc borrowedDesc() const AZO_NOEXCEPT;

		acceleration_structure_build_desc m_desc{};
		azo::small_vector<acceleration_structure_geometry_desc, 4> m_geometries;
	};

	class AZO_RHI_API ray_tracing_pipeline_builder final
	{
	public:
		ray_tracing_pipeline_builder & layout(pipeline_layout_handle layout) AZO_NOEXCEPT;
		ray_tracing_pipeline_builder & shader(shader_binary shader);
		ray_tracing_pipeline_builder & shaders(std::span<const shader_binary> shaders);
		ray_tracing_pipeline_builder & group(ray_tracing_shader_group_desc group);
		ray_tracing_pipeline_builder & groups(std::span<const ray_tracing_shader_group_desc> groups);
		ray_tracing_pipeline_builder & max_ray_recursion_depth(std::uint32_t depth) AZO_NOEXCEPT;
		ray_tracing_pipeline_builder & max_payload_bytes(std::uint32_t bytes) AZO_NOEXCEPT;
		ray_tracing_pipeline_builder & max_attribute_bytes(std::uint32_t bytes) AZO_NOEXCEPT;
		ray_tracing_pipeline_builder & pipeline_cache(pipeline_cache_handle pipelineCache) AZO_NOEXCEPT;
		ray_tracing_pipeline_builder & debug_name(std::string_view name);

		[[nodiscard]] built<ray_tracing_pipeline_builder> build() &&;
		[[nodiscard]] built<ray_tracing_pipeline_builder> build() const &;

	private:
		friend class built<ray_tracing_pipeline_builder>;

		[[nodiscard]] ray_tracing_pipeline_desc borrowedDesc() const AZO_NOEXCEPT;

		ray_tracing_pipeline_desc m_desc{};
		azo::small_vector<shader_binary, 4> m_shaders;
		azo::small_vector<ray_tracing_shader_group_desc, 4> m_groups;
		azo::string m_debugName;
	};
} // namespace azo::rhi
