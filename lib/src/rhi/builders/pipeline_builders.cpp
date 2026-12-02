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

#include "azoth/rhi/builders/pipeline_builders.hpp"

#include "azoth/rhi/backend/support/containers.hpp"

#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>
#include <utility>

namespace azo::rhi
{
	pipeline_cache_builder & pipeline_cache_builder::initial_data(const void * data, std::size_t size) AZO_NOEXCEPT
	{
		m_desc.initialData = data;
		m_desc.initialSize = size;

		return *this;
	}

	pipeline_cache_builder & pipeline_cache_builder::debug_name(std::string_view name)
	{
		m_debugName.assign(name.data(), name.size());

		return *this;
	}

	built<pipeline_cache_builder> pipeline_cache_builder::build() &&
	{
		return built{ std::move(*this) };
	}

	built<pipeline_cache_builder> pipeline_cache_builder::build() const &
	{
		return built{ *this };
	}

	pipeline_cache_desc pipeline_cache_builder::borrowedDesc() const AZO_NOEXCEPT
	{
		pipeline_cache_desc desc = m_desc;
		desc.debugName			 = m_debugName.empty() ? nullptr : m_debugName.c_str();

		return desc;
	}

	shader_binary_builder & shader_binary_builder::stage(shader_stage stage) AZO_NOEXCEPT
	{
		m_desc.stage = stage;

		return *this;
	}

	shader_binary_builder & shader_binary_builder::format(shader_binary_format format) AZO_NOEXCEPT
	{
		m_desc.format = format;

		return *this;
	}

	shader_binary_builder & shader_binary_builder::spir_v() AZO_NOEXCEPT
	{
		return format(shader_binary_format::eSpirV);
	}

	shader_binary_builder & shader_binary_builder::dxil() AZO_NOEXCEPT
	{
		return format(shader_binary_format::eDxil);
	}

	shader_binary_builder & shader_binary_builder::data(const void * data, std::size_t size) AZO_NOEXCEPT
	{
		m_desc.data = data;
		m_desc.size = size;

		return *this;
	}

	shader_binary_builder & shader_binary_builder::entry_point(const char * entryPoint) AZO_NOEXCEPT
	{
		m_desc.entryPoint = entryPoint;

		return *this;
	}

	shader_binary_builder & shader_binary_builder::binding_map(const shader_binding_map * map) AZO_NOEXCEPT
	{
		m_desc.bindingMap = map;

		return *this;
	}

	shader_binary_builder & shader_binary_builder::debug_name(std::string_view name)
	{
		m_debugName.assign(name.data(), name.size());

		return *this;
	}

	built<shader_binary_builder> shader_binary_builder::build() &&
	{
		return built{ std::move(*this) };
	}

	built<shader_binary_builder> shader_binary_builder::build() const &
	{
		return built{ *this };
	}

	shader_binary shader_binary_builder::borrowedDesc() const AZO_NOEXCEPT
	{
		shader_binary desc = m_desc;
		desc.debugName	   = m_debugName.empty() ? nullptr : m_debugName.c_str();

		return desc;
	}

	vertex_binding_builder & vertex_binding_builder::binding(std::uint32_t binding) AZO_NOEXCEPT
	{
		m_desc.binding = binding;

		return *this;
	}

	vertex_binding_builder & vertex_binding_builder::stride(std::uint32_t stride) AZO_NOEXCEPT
	{
		m_desc.stride = stride;

		return *this;
	}

	vertex_binding_builder & vertex_binding_builder::per_instance(bool enabled) AZO_NOEXCEPT
	{
		m_desc.perInstance = enabled;

		return *this;
	}

	vertex_attribute_builder & vertex_attribute_builder::location(std::uint32_t location) AZO_NOEXCEPT
	{
		m_desc.location = location;

		return *this;
	}

	vertex_attribute_builder & vertex_attribute_builder::binding(std::uint32_t binding) AZO_NOEXCEPT
	{
		m_desc.binding = binding;

		return *this;
	}

	vertex_attribute_builder & vertex_attribute_builder::format(rhi::format format) AZO_NOEXCEPT
	{
		m_desc.format = format;

		return *this;
	}

	vertex_attribute_builder & vertex_attribute_builder::offset(std::uint32_t offset) AZO_NOEXCEPT
	{
		m_desc.offset = offset;

		return *this;
	}

	raster_state_builder & raster_state_builder::fill(fill_mode fillMode) AZO_NOEXCEPT
	{
		m_desc.fillMode = fillMode;

		return *this;
	}

	raster_state_builder & raster_state_builder::cull(cull_mode cullMode) AZO_NOEXCEPT
	{
		m_desc.cullMode = cullMode;

		return *this;
	}

	raster_state_builder & raster_state_builder::front_face(azo::rhi::front_face frontFace) AZO_NOEXCEPT
	{
		m_desc.frontFace = frontFace;

		return *this;
	}

	raster_state_builder & raster_state_builder::depth_clamp(bool enabled) AZO_NOEXCEPT
	{
		m_desc.depthClampEnable = enabled;

		return *this;
	}

	raster_state_builder & raster_state_builder::rasterizer_discard(bool enabled) AZO_NOEXCEPT
	{
		m_desc.rasterizerDiscardEnable = enabled;

		return *this;
	}

	raster_state_builder & raster_state_builder::depth_bias(float constantFactor, float slopeFactor, float clamp) AZO_NOEXCEPT
	{
		m_desc.depthBiasEnable		   = true;
		m_desc.depthBiasConstantFactor = constantFactor;
		m_desc.depthBiasSlopeFactor	   = slopeFactor;
		m_desc.depthBiasClamp		   = clamp;

		return *this;
	}

	raster_state_builder & raster_state_builder::disable_depth_bias() AZO_NOEXCEPT
	{
		m_desc.depthBiasEnable = false;

		return *this;
	}

	depth_stencil_state_builder & depth_stencil_state_builder::depth_test(bool enabled) AZO_NOEXCEPT
	{
		m_desc.depthTestEnable = enabled;

		return *this;
	}

	depth_stencil_state_builder & depth_stencil_state_builder::depth_write(bool enabled) AZO_NOEXCEPT
	{
		m_desc.depthWriteEnable = enabled;

		return *this;
	}

	depth_stencil_state_builder & depth_stencil_state_builder::depth_compare(compare_op op) AZO_NOEXCEPT
	{
		m_desc.depthCompareOp = op;

		return *this;
	}

	depth_stencil_state_builder & depth_stencil_state_builder::depth_bounds(float minDepth, float maxDepth, bool enabled) AZO_NOEXCEPT
	{
		m_desc.depthBoundsTestEnable = enabled;
		m_desc.minDepthBounds		 = minDepth;
		m_desc.maxDepthBounds		 = maxDepth;

		return *this;
	}

	depth_stencil_state_builder & depth_stencil_state_builder::stencil_test(bool enabled) AZO_NOEXCEPT
	{
		m_desc.stencilTestEnable = enabled;

		return *this;
	}

	depth_stencil_state_builder & depth_stencil_state_builder::front(stencil_face_desc front) AZO_NOEXCEPT
	{
		m_desc.front = front;

		return *this;
	}

	depth_stencil_state_builder & depth_stencil_state_builder::back(stencil_face_desc back) AZO_NOEXCEPT
	{
		m_desc.back = back;

		return *this;
	}

	color_blend_attachment_builder & color_blend_attachment_builder::enable(bool enabled) AZO_NOEXCEPT
	{
		m_desc.blendEnable = enabled;

		return *this;
	}

	color_blend_attachment_builder & color_blend_attachment_builder::color(blend_factor src, blend_factor dst, blend_op op) AZO_NOEXCEPT
	{
		m_desc.srcColorBlendFactor = src;
		m_desc.dstColorBlendFactor = dst;
		m_desc.colorBlendOp		   = op;

		return *this;
	}

	color_blend_attachment_builder & color_blend_attachment_builder::alpha(blend_factor src, blend_factor dst, blend_op op) AZO_NOEXCEPT
	{
		m_desc.srcAlphaBlendFactor = src;
		m_desc.dstAlphaBlendFactor = dst;
		m_desc.alphaBlendOp		   = op;

		return *this;
	}

	color_blend_attachment_builder & color_blend_attachment_builder::write_mask(rhi::flags<color_write> mask) AZO_NOEXCEPT
	{
		m_desc.colorWriteMask = mask;

		return *this;
	}

	blend_state_builder & blend_state_builder::logic_op(bool enabled) AZO_NOEXCEPT
	{
		m_desc.logicOpEnable = enabled;

		return *this;
	}

	blend_state_builder & blend_state_builder::constants(float r, float g, float b, float a) AZO_NOEXCEPT
	{
		m_desc.blendConstants = { r, g, b, a };

		return *this;
	}

	blend_state_builder & blend_state_builder::attachment(color_blend_attachment_desc attachment)
	{
		if (m_desc.attachmentCount < m_desc.attachments.size())
		{
			azo::rhi::detail_rhi::at(m_desc.attachments, m_desc.attachmentCount) = attachment;
			++m_desc.attachmentCount;
		}

		return *this;
	}

	blend_state_builder & blend_state_builder::attachment(std::uint32_t index, color_blend_attachment_desc attachment) AZO_NOEXCEPT
	{
		if (index < m_desc.attachments.size())
		{
			detail_rhi::at(m_desc.attachments, index) = attachment;

			if (m_desc.attachmentCount <= index)
			{
				m_desc.attachmentCount = index + 1;
			}
		}

		return *this;
	}

	blend_state_builder & blend_state_builder::attachment_count(std::uint32_t count) AZO_NOEXCEPT
	{
		m_desc.attachmentCount = count;

		return *this;
	}

	graphics_pipeline_builder & graphics_pipeline_builder::layout(pipeline_layout_handle layout) AZO_NOEXCEPT
	{
		m_desc.layout = layout;

		return *this;
	}

	graphics_pipeline_builder & graphics_pipeline_builder::shader(const shader_binary & shader)
	{
		m_shaders.push_back(shader);

		return *this;
	}

	graphics_pipeline_builder & graphics_pipeline_builder::shaders(std::span<const shader_binary> shaders)
	{
		m_shaders.assign(shaders.begin(), shaders.end());

		return *this;
	}

	graphics_pipeline_builder & graphics_pipeline_builder::vertex_binding(vertex_binding_desc binding)
	{
		m_vertexBindings.push_back(binding);

		return *this;
	}

	graphics_pipeline_builder & graphics_pipeline_builder::vertex_bindings(std::span<const vertex_binding_desc> bindings)
	{
		m_vertexBindings.assign(bindings.begin(), bindings.end());

		return *this;
	}

	graphics_pipeline_builder & graphics_pipeline_builder::vertex_attribute(vertex_attribute_desc attribute)
	{
		m_vertexAttributes.push_back(attribute);

		return *this;
	}

	graphics_pipeline_builder & graphics_pipeline_builder::vertex_attributes(std::span<const vertex_attribute_desc> attributes)
	{
		m_vertexAttributes.assign(attributes.begin(), attributes.end());

		return *this;
	}

	graphics_pipeline_builder & graphics_pipeline_builder::topology(primitive_topology topology) AZO_NOEXCEPT
	{
		m_vertexInput.topology = topology;

		return *this;
	}

	graphics_pipeline_builder & graphics_pipeline_builder::primitive_restart(bool enabled) AZO_NOEXCEPT
	{
		m_vertexInput.primitiveRestartEnable = enabled;

		return *this;
	}

	graphics_pipeline_builder & graphics_pipeline_builder::no_vertex_input() AZO_NOEXCEPT
	{
		m_sourcesVertices = false;

		return *this;
	}

	graphics_pipeline_builder & graphics_pipeline_builder::raster(raster_state_desc raster) AZO_NOEXCEPT
	{
		m_desc.raster = raster;

		return *this;
	}

	graphics_pipeline_builder & graphics_pipeline_builder::depth_stencil(depth_stencil_state_desc depthStencil) AZO_NOEXCEPT
	{
		m_desc.depthStencil = depthStencil;

		return *this;
	}

	graphics_pipeline_builder & graphics_pipeline_builder::blend(blend_state_desc blend) AZO_NOEXCEPT
	{
		m_desc.blend = blend;

		return *this;
	}

	graphics_pipeline_builder & graphics_pipeline_builder::color_format(rhi::format format)
	{
		if (m_renderTarget.colorFormatCount < m_renderTarget.colorFormats.size())
		{
			detail_rhi::at(m_renderTarget.colorFormats, m_renderTarget.colorFormatCount) = format;
			++m_renderTarget.colorFormatCount;
		}

		return *this;
	}

	graphics_pipeline_builder & graphics_pipeline_builder::color_format(std::uint32_t index, rhi::format format) AZO_NOEXCEPT
	{
		if (index < m_renderTarget.colorFormats.size())
		{
			detail_rhi::at(m_renderTarget.colorFormats, index) = format;

			if (m_renderTarget.colorFormatCount <= index)
			{
				m_renderTarget.colorFormatCount = index + 1;
			}
		}

		return *this;
	}

	graphics_pipeline_builder & graphics_pipeline_builder::depth_stencil_format(rhi::format format) AZO_NOEXCEPT
	{
		m_renderTarget.depthStencilFormat = format;

		return *this;
	}

	graphics_pipeline_builder & graphics_pipeline_builder::samples(sample_count samples) AZO_NOEXCEPT
	{
		m_renderTarget.samples = samples;

		return *this;
	}

	graphics_pipeline_builder & graphics_pipeline_builder::sample_mask(std::uint32_t sampleMask) AZO_NOEXCEPT
	{
		m_renderTarget.sampleMask = sampleMask;

		return *this;
	}

	graphics_pipeline_builder & graphics_pipeline_builder::alpha_to_coverage(bool enabled) AZO_NOEXCEPT
	{
		m_renderTarget.alphaToCoverageEnable = enabled;

		return *this;
	}

	graphics_pipeline_builder & graphics_pipeline_builder::pipeline_cache(pipeline_cache_handle pipelineCache) AZO_NOEXCEPT
	{
		m_desc.pipelineCache = pipelineCache;

		return *this;
	}

	graphics_pipeline_builder & graphics_pipeline_builder::dynamic_states(rhi::flags<dynamic_state> dynamicStates) AZO_NOEXCEPT
	{
		m_desc.dynamicStates = dynamicStates;

		return *this;
	}

	graphics_pipeline_builder & graphics_pipeline_builder::add_dynamic_state(dynamic_state state) AZO_NOEXCEPT
	{
		m_desc.dynamicStates = m_desc.dynamicStates | state;

		return *this;
	}

	graphics_pipeline_builder & graphics_pipeline_builder::dynamic_viewport_scissor() AZO_NOEXCEPT
	{
		return add_dynamic_state(dynamic_state::eViewport).add_dynamic_state(dynamic_state::eScissor);
	}

	graphics_pipeline_builder & graphics_pipeline_builder::debug_name(std::string_view name)
	{
		m_debugName.assign(name.data(), name.size());

		return *this;
	}

	built<graphics_pipeline_builder> graphics_pipeline_builder::build() &&
	{
		return built{ std::move(*this) };
	}

	built<graphics_pipeline_builder> graphics_pipeline_builder::build() const &
	{
		return built{ *this };
	}

	graphics_pipeline_desc graphics_pipeline_builder::borrowedDesc() const AZO_NOEXCEPT
	{
		m_vertexInput.bindings	 = std::span{ m_vertexBindings.data(), m_vertexBindings.size() };
		m_vertexInput.attributes = std::span{ m_vertexAttributes.data(), m_vertexAttributes.size() };

		graphics_pipeline_desc desc = m_desc;
		desc.shaders				= std::span{ m_shaders.data(), m_shaders.size() };
		desc.vertexInput			= m_sourcesVertices ? &m_vertexInput : nullptr;
		desc.renderTarget			= m_renderTarget;
		desc.debugName				= m_debugName.empty() ? nullptr : m_debugName.c_str();

		return desc;
	}

	compute_pipeline_builder & compute_pipeline_builder::layout(pipeline_layout_handle layout) AZO_NOEXCEPT
	{
		m_desc.layout = layout;

		return *this;
	}

	compute_pipeline_builder & compute_pipeline_builder::shader(shader_binary shader) AZO_NOEXCEPT
	{
		m_desc.shader = shader;

		return *this;
	}

	compute_pipeline_builder & compute_pipeline_builder::pipeline_cache(pipeline_cache_handle pipelineCache) AZO_NOEXCEPT
	{
		m_desc.pipelineCache = pipelineCache;

		return *this;
	}

	compute_pipeline_builder & compute_pipeline_builder::debug_name(std::string_view name)
	{
		m_debugName.assign(name.data(), name.size());

		return *this;
	}

	built<compute_pipeline_builder> compute_pipeline_builder::build() &&
	{
		return built{ std::move(*this) };
	}

	built<compute_pipeline_builder> compute_pipeline_builder::build() const &
	{
		return built{ *this };
	}

	compute_pipeline_desc compute_pipeline_builder::borrowedDesc() const AZO_NOEXCEPT
	{
		compute_pipeline_desc desc = m_desc;
		desc.debugName			   = m_debugName.empty() ? nullptr : m_debugName.c_str();

		return desc;
	}

	acceleration_structure_builder & acceleration_structure_builder::type(acceleration_structure_type type) AZO_NOEXCEPT
	{
		m_desc.type = type;

		return *this;
	}

	acceleration_structure_builder & acceleration_structure_builder::bottom_level() AZO_NOEXCEPT
	{
		return type(acceleration_structure_type::eBottomLevel);
	}

	acceleration_structure_builder & acceleration_structure_builder::top_level() AZO_NOEXCEPT
	{
		return type(acceleration_structure_type::eTopLevel);
	}

	acceleration_structure_builder & acceleration_structure_builder::storage(buffer_handle storage, std::uint64_t offset, std::uint64_t size) AZO_NOEXCEPT
	{
		m_desc.storage		 = storage;
		m_desc.storageOffset = offset;
		m_desc.size			 = size;

		return *this;
	}

	acceleration_structure_builder & acceleration_structure_builder::debug_name(std::string_view name)
	{
		m_debugName.assign(name.data(), name.size());

		return *this;
	}

	built<acceleration_structure_builder> acceleration_structure_builder::build() &&
	{
		return built{ std::move(*this) };
	}

	built<acceleration_structure_builder> acceleration_structure_builder::build() const &
	{
		return built{ *this };
	}

	acceleration_structure_desc acceleration_structure_builder::borrowedDesc() const AZO_NOEXCEPT
	{
		acceleration_structure_desc desc = m_desc;
		desc.debugName					 = m_debugName.empty() ? nullptr : m_debugName.c_str();

		return desc;
	}

	acceleration_structure_build_builder & acceleration_structure_build_builder::dst(acceleration_structure_handle dst) AZO_NOEXCEPT
	{
		m_desc.dst = dst;

		return *this;
	}

	acceleration_structure_build_builder & acceleration_structure_build_builder::src(acceleration_structure_handle src) AZO_NOEXCEPT
	{
		m_desc.src = src;

		return *this;
	}

	acceleration_structure_build_builder & acceleration_structure_build_builder::mode(acceleration_structure_build_mode mode) AZO_NOEXCEPT
	{
		m_desc.mode = mode;

		return *this;
	}

	acceleration_structure_build_builder & acceleration_structure_build_builder::flags(rhi::flags<acceleration_structure_build_flag> flags) AZO_NOEXCEPT
	{
		m_desc.flags = flags;

		return *this;
	}

	acceleration_structure_build_builder & acceleration_structure_build_builder::add_flag(acceleration_structure_build_flag flag) AZO_NOEXCEPT
	{
		m_desc.flags = m_desc.flags | flag;

		return *this;
	}

	acceleration_structure_build_builder & acceleration_structure_build_builder::geometry(acceleration_structure_geometry_desc geometry)
	{
		m_geometries.push_back(geometry);

		return *this;
	}

	acceleration_structure_build_builder & acceleration_structure_build_builder::geometries(std::span<const acceleration_structure_geometry_desc> geometries)
	{
		m_geometries.assign(geometries.begin(), geometries.end());

		return *this;
	}

	acceleration_structure_build_builder & acceleration_structure_build_builder::instances(
		buffer_handle instanceBuffer, std::uint64_t offset, std::uint32_t count) AZO_NOEXCEPT
	{
		m_desc.instanceBuffer = instanceBuffer;
		m_desc.instanceOffset = offset;
		m_desc.instanceCount  = count;

		return *this;
	}

	acceleration_structure_build_builder & acceleration_structure_build_builder::scratch(buffer_handle scratchBuffer, std::uint64_t offset) AZO_NOEXCEPT
	{
		m_desc.scratchBuffer = scratchBuffer;
		m_desc.scratchOffset = offset;

		return *this;
	}

	built<acceleration_structure_build_builder> acceleration_structure_build_builder::build() &&
	{
		return built{ std::move(*this) };
	}

	built<acceleration_structure_build_builder> acceleration_structure_build_builder::build() const &
	{
		return built{ *this };
	}

	acceleration_structure_build_desc acceleration_structure_build_builder::borrowedDesc() const AZO_NOEXCEPT
	{
		acceleration_structure_build_desc desc = m_desc;
		desc.geometries						   = std::span{ m_geometries.data(), m_geometries.size() };

		return desc;
	}

	ray_tracing_pipeline_builder & ray_tracing_pipeline_builder::layout(pipeline_layout_handle layout) AZO_NOEXCEPT
	{
		m_desc.layout = layout;

		return *this;
	}

	ray_tracing_pipeline_builder & ray_tracing_pipeline_builder::shader(shader_binary shader)
	{
		m_shaders.push_back(shader);

		return *this;
	}

	ray_tracing_pipeline_builder & ray_tracing_pipeline_builder::shaders(std::span<const shader_binary> shaders)
	{
		m_shaders.assign(shaders.begin(), shaders.end());

		return *this;
	}

	ray_tracing_pipeline_builder & ray_tracing_pipeline_builder::group(ray_tracing_shader_group_desc group)
	{
		m_groups.push_back(group);

		return *this;
	}

	ray_tracing_pipeline_builder & ray_tracing_pipeline_builder::groups(std::span<const ray_tracing_shader_group_desc> groups)
	{
		m_groups.assign(groups.begin(), groups.end());

		return *this;
	}

	ray_tracing_pipeline_builder & ray_tracing_pipeline_builder::max_ray_recursion_depth(std::uint32_t depth) AZO_NOEXCEPT
	{
		m_desc.maxRayRecursionDepth = depth;

		return *this;
	}

	ray_tracing_pipeline_builder & ray_tracing_pipeline_builder::max_payload_bytes(std::uint32_t bytes) AZO_NOEXCEPT
	{
		m_desc.maxPayloadBytes = bytes;

		return *this;
	}

	ray_tracing_pipeline_builder & ray_tracing_pipeline_builder::max_attribute_bytes(std::uint32_t bytes) AZO_NOEXCEPT
	{
		m_desc.maxAttributeBytes = bytes;

		return *this;
	}

	ray_tracing_pipeline_builder & ray_tracing_pipeline_builder::pipeline_cache(pipeline_cache_handle pipelineCache) AZO_NOEXCEPT
	{
		m_desc.pipelineCache = pipelineCache;

		return *this;
	}

	ray_tracing_pipeline_builder & ray_tracing_pipeline_builder::debug_name(std::string_view name)
	{
		m_debugName.assign(name.data(), name.size());

		return *this;
	}

	built<ray_tracing_pipeline_builder> ray_tracing_pipeline_builder::build() &&
	{
		return built{ std::move(*this) };
	}

	built<ray_tracing_pipeline_builder> ray_tracing_pipeline_builder::build() const &
	{
		return built{ *this };
	}

	ray_tracing_pipeline_desc ray_tracing_pipeline_builder::borrowedDesc() const AZO_NOEXCEPT
	{
		ray_tracing_pipeline_desc desc = m_desc;
		desc.shaders				   = std::span{ m_shaders.data(), m_shaders.size() };
		desc.groups					   = std::span{ m_groups.data(), m_groups.size() };
		desc.debugName				   = m_debugName.empty() ? nullptr : m_debugName.c_str();

		return desc;
	}
} // namespace azo::rhi
