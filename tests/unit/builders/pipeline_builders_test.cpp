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
#include "azoth/rhi/core/enums.hpp"
#include "azoth/rhi/core/flags.hpp"
#include "azoth/rhi/resources/descriptors.hpp"
#include "azoth/rhi/resources/pipeline.hpp"
#include "azoth/core/stl/array.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint> // NOLINT
#include <ranges>
#include <span>

namespace rhi = azo::rhi;

namespace
{

	void expect_same(const rhi::vertex_binding_desc & built, const rhi::vertex_binding_desc & direct, const char * what)
	{
		EXPECT_EQ(built.binding, direct.binding) << what;
		EXPECT_EQ(built.stride, direct.stride) << what;
		EXPECT_EQ(built.perInstance, direct.perInstance) << what;
	}

	void expect_same(const rhi::vertex_attribute_desc & built, const rhi::vertex_attribute_desc & direct, const char * what)
	{
		EXPECT_EQ(built.location, direct.location) << what;
		EXPECT_EQ(built.binding, direct.binding) << what;
		EXPECT_EQ(built.format, direct.format) << what;
		EXPECT_EQ(built.offset, direct.offset) << what;
	}

	void expect_same(const rhi::shader_binary & built, const rhi::shader_binary & direct, const char * what)
	{
		EXPECT_EQ(built.stage, direct.stage) << what;
		EXPECT_EQ(built.format, direct.format) << what;
		EXPECT_EQ(built.data, direct.data) << what;
		EXPECT_EQ(built.size, direct.size) << what;
		EXPECT_STREQ(built.entryPoint, direct.entryPoint) << what;
	}

	void expect_same(const rhi::ray_tracing_shader_group_desc & built, const rhi::ray_tracing_shader_group_desc & direct, const char * what)
	{
		EXPECT_EQ(built.type, direct.type) << what;
		EXPECT_EQ(built.generalShader, direct.generalShader) << what;
		EXPECT_EQ(built.closestHitShader, direct.closestHitShader) << what;
		EXPECT_EQ(built.anyHitShader, direct.anyHitShader) << what;
		EXPECT_EQ(built.intersectionShader, direct.intersectionShader) << what;
	}

	template <typename T>
	void expect_same_elements(const std::span<const T> built, const std::span<const T> direct, const char * what)
	{
		ASSERT_EQ(built.size(), direct.size()) << what;
		for (const auto & [builtElement, directElement] : std::views::zip(built, direct))
		{
			expect_same(builtElement, directElement, what);
		}
	}

	[[nodiscard]] rhi::built<rhi::shader_binary_builder> make_shader(const rhi::shader_stage stage, const void * data, const std::size_t size)
	{
		return rhi::shader_binary_builder{}.stage(stage).spir_v().data(data, size).entry_point("main").build();
	}

	TEST(GraphicsPipelineBuilder, DefaultsToAnEmptyDescRatherThanAUsableOne)
	{
		const auto empty					   = rhi::graphics_pipeline_builder{}.build();
		const rhi::graphics_pipeline_desc desc = empty.desc();

		EXPECT_FALSE(desc.layout.is_valid());
		EXPECT_TRUE(desc.shaders.empty());
		ASSERT_NE(desc.vertexInput, nullptr) << "a builder that was not told otherwise still sources vertices";
		EXPECT_TRUE(desc.vertexInput->bindings.empty());
		EXPECT_TRUE(desc.vertexInput->attributes.empty());
		EXPECT_EQ(desc.vertexInput->topology, rhi::primitive_topology::eTriangleList);
		EXPECT_FALSE(desc.vertexInput->primitiveRestartEnable);
		EXPECT_EQ(desc.vertexInput->patchControlPoints, 0u);
		EXPECT_EQ(desc.renderTarget.colorFormatCount, 0u);
		EXPECT_EQ(desc.renderTarget.depthStencilFormat, rhi::format::eUndefined);
		EXPECT_EQ(desc.renderTarget.samples, rhi::sample_count::e1);
		EXPECT_EQ(desc.renderTarget.sampleMask, 0xffffffffu);
		EXPECT_FALSE(desc.renderTarget.alphaToCoverageEnable);
		EXPECT_TRUE(desc.dynamicStates.empty());
		EXPECT_EQ(desc.debugName, nullptr);
	}

	TEST(GraphicsPipelineBuilder, ProducesTheSameDescriptionAsWritingOneDirectly)
	{
		const azo::array<std::uint32_t, 4> vertexCode{ 1, 2, 3, 4 };
		const azo::array<std::uint32_t, 4> fragmentCode{ 5, 6, 7, 8 };

		const auto vertexHeld			  = make_shader(rhi::shader_stage::eVertex, vertexCode.data(), sizeof(vertexCode));
		const rhi::shader_binary vertex	  = vertexHeld.desc();
		const auto fragmentHeld			  = make_shader(rhi::shader_stage::eFragment, fragmentCode.data(), sizeof(fragmentCode));
		const rhi::shader_binary fragment = fragmentHeld.desc();

		const rhi::vertex_binding_desc binding	  = rhi::vertex_binding_builder{}.binding(0).stride(32).build();
		const rhi::vertex_attribute_desc position = rhi::vertex_attribute_builder{}.location(0).binding(0).format(rhi::format::eRGB32Float).offset(0).build();
		const rhi::vertex_attribute_desc normal	  = rhi::vertex_attribute_builder{}.location(1).binding(0).format(rhi::format::eRGB32Float).offset(12).build();

		const rhi::raster_state_desc raster =
			rhi::raster_state_builder{}.fill(rhi::fill_mode::eSolid).cull(rhi::cull_mode::eBack).depth_bias(1.0f, 2.0f).build();
		const rhi::depth_stencil_state_desc depthStencil =
			rhi::depth_stencil_state_builder{}.depth_test().depth_write().depth_compare(rhi::compare_op::eLess).build();
		const rhi::blend_state_desc blend = rhi::blend_state_builder{}.attachment(rhi::color_blend_attachment_builder{}.enable().build()).build();

		const azo::array shaders{ vertex, fragment };
		const azo::array bindings{ binding };
		const azo::array attributes{ position, normal };

		const rhi::graphics_pipeline_builder builder = rhi::graphics_pipeline_builder{}
														   .shaders(shaders)
														   .vertex_bindings(bindings)
														   .vertex_attributes(attributes)
														   .topology(rhi::primitive_topology::eTriangleStrip)
														   .primitive_restart()
														   .raster(raster)
														   .depth_stencil(depthStencil)
														   .blend(blend)
														   .color_format(rhi::format::eRGBA8UNorm)
														   .depth_stencil_format(rhi::format::eD32Float)
														   .samples(rhi::sample_count::e4)
														   .sample_mask(0x0000ffffu)
														   .alpha_to_coverage()
														   .dynamic_viewport_scissor()
														   .debug_name("gbuffer");
		const auto held								 = builder.build();
		const rhi::graphics_pipeline_desc built		 = held.desc();

		rhi::graphics_pipeline_desc direct{};
		direct.shaders = shaders;

		rhi::vertex_input_desc directInput{};
		directInput.bindings					  = bindings;
		directInput.attributes					  = attributes;
		directInput.topology					  = rhi::primitive_topology::eTriangleStrip;
		directInput.primitiveRestartEnable		  = true;
		direct.vertexInput						  = &directInput;
		direct.raster							  = raster;
		direct.depthStencil						  = depthStencil;
		direct.blend							  = blend;
		direct.renderTarget.colorFormats.at(0)	  = rhi::format::eRGBA8UNorm;
		direct.renderTarget.colorFormatCount	  = 1;
		direct.renderTarget.depthStencilFormat	  = rhi::format::eD32Float;
		direct.renderTarget.samples				  = rhi::sample_count::e4;
		direct.renderTarget.sampleMask			  = 0x0000ffffu;
		direct.renderTarget.alphaToCoverageEnable = true;
		direct.dynamicStates					  = rhi::flags<rhi::dynamic_state>(rhi::dynamic_state::eViewport) | rhi::dynamic_state::eScissor;
		direct.debugName						  = "gbuffer";

		expect_same_elements(built.shaders, direct.shaders, "shaders");
		ASSERT_NE(built.vertexInput, nullptr);
		expect_same_elements(built.vertexInput->bindings, direct.vertexInput->bindings, "vertex bindings");
		expect_same_elements(built.vertexInput->attributes, direct.vertexInput->attributes, "vertex attributes");

		EXPECT_EQ(built.layout, direct.layout);
		EXPECT_EQ(built.vertexInput->topology, direct.vertexInput->topology);
		EXPECT_EQ(built.vertexInput->primitiveRestartEnable, direct.vertexInput->primitiveRestartEnable);
		EXPECT_EQ(built.raster.fillMode, direct.raster.fillMode);
		EXPECT_EQ(built.raster.cullMode, direct.raster.cullMode);
		EXPECT_EQ(built.raster.depthBiasConstantFactor, direct.raster.depthBiasConstantFactor);
		EXPECT_EQ(built.raster.depthBiasSlopeFactor, direct.raster.depthBiasSlopeFactor);
		EXPECT_EQ(built.depthStencil.depthTestEnable, direct.depthStencil.depthTestEnable);
		EXPECT_EQ(built.depthStencil.depthWriteEnable, direct.depthStencil.depthWriteEnable);
		EXPECT_EQ(built.depthStencil.depthCompareOp, direct.depthStencil.depthCompareOp);
		EXPECT_EQ(built.blend.attachmentCount, direct.blend.attachmentCount);
		EXPECT_EQ(built.blend.attachments.at(0).blendEnable, direct.blend.attachments.at(0).blendEnable);
		EXPECT_EQ(built.renderTarget.colorFormats, direct.renderTarget.colorFormats);
		EXPECT_EQ(built.renderTarget.colorFormatCount, direct.renderTarget.colorFormatCount);
		EXPECT_EQ(built.renderTarget.depthStencilFormat, direct.renderTarget.depthStencilFormat);
		EXPECT_EQ(built.renderTarget.samples, direct.renderTarget.samples);
		EXPECT_EQ(built.renderTarget.sampleMask, direct.renderTarget.sampleMask);
		EXPECT_EQ(built.renderTarget.alphaToCoverageEnable, direct.renderTarget.alphaToCoverageEnable);
		EXPECT_EQ(built.pipelineCache, direct.pipelineCache);
		EXPECT_EQ(built.dynamicStates, direct.dynamicStates);
		EXPECT_STREQ(built.debugName, direct.debugName);
	}

	TEST(GraphicsPipelineBuilder, ColorFormatAppendsWhileTheIndexedFormOverwrites)
	{
		const auto appendedHeld = rhi::graphics_pipeline_builder{}.color_format(rhi::format::eRGBA8UNorm).color_format(rhi::format::eRG16Float).build();
		const rhi::graphics_pipeline_desc appended = appendedHeld.desc();
		EXPECT_EQ(appended.renderTarget.colorFormatCount, 2u);
		EXPECT_EQ(appended.renderTarget.colorFormats.at(0), rhi::format::eRGBA8UNorm);
		EXPECT_EQ(appended.renderTarget.colorFormats.at(1), rhi::format::eRG16Float);

		const auto placedHeld = rhi::graphics_pipeline_builder{}.color_format(rhi::format::eRGBA8UNorm).color_format(0, rhi::format::eRG16Float).build();
		const rhi::graphics_pipeline_desc placed = placedHeld.desc();
		EXPECT_EQ(placed.renderTarget.colorFormatCount, 1u);
		EXPECT_EQ(placed.renderTarget.colorFormats.at(0), rhi::format::eRG16Float);
	}

	TEST(GraphicsPipelineBuilder, ShaderAppendsWhileShadersReplaces)
	{
		const azo::array<std::uint32_t, 2> code{ 9, 10 };
		const auto vertexHeld			  = make_shader(rhi::shader_stage::eVertex, code.data(), sizeof(code));
		const rhi::shader_binary vertex	  = vertexHeld.desc();
		const auto fragmentHeld			  = make_shader(rhi::shader_stage::eFragment, code.data(), sizeof(code));
		const rhi::shader_binary fragment = fragmentHeld.desc();

		rhi::graphics_pipeline_builder appending;
		appending.shader(vertex).shader(fragment);
		const auto appended = appending.build();
		EXPECT_EQ(appended.desc().shaders.size(), 2u);

		const azo::array only{ fragment };
		rhi::graphics_pipeline_builder replacing;
		replacing.shader(vertex).shaders(only);

		const auto replacedHeld					   = replacing.build();
		const rhi::graphics_pipeline_desc replaced = replacedHeld.desc();
		ASSERT_EQ(replaced.shaders.size(), 1u);
		EXPECT_EQ(replaced.shaders.front().stage, rhi::shader_stage::eFragment);
	}

	TEST(GraphicsPipelineBuilder, TheDescBorrowsTheBuildersStorageRatherThanOwningIt)
	{
		const azo::array<std::uint32_t, 2> code{ 16, 17 };
		const auto vertexHeld			  = make_shader(rhi::shader_stage::eVertex, code.data(), sizeof(code));
		const rhi::shader_binary vertex	  = vertexHeld.desc();
		const auto fragmentHeld			  = make_shader(rhi::shader_stage::eFragment, code.data(), sizeof(code));
		const rhi::shader_binary fragment = fragmentHeld.desc();

		rhi::graphics_pipeline_builder builder;
		builder.shader(vertex);

		const auto beforeHeld					 = builder.build();
		const rhi::graphics_pipeline_desc before = beforeHeld.desc();
		ASSERT_EQ(before.shaders.size(), 1u);
		EXPECT_EQ(before.shaders.front().stage, rhi::shader_stage::eVertex);

		builder.shader(fragment);

		const auto afterHeld					= builder.build();
		const rhi::graphics_pipeline_desc after = afterHeld.desc();
		ASSERT_EQ(after.shaders.size(), 2u);
		EXPECT_EQ(after.shaders.back().stage, rhi::shader_stage::eFragment);
	}

	TEST(GraphicsPipelineBuilder, AddDynamicStateAccumulatesWhileDynamicStatesReplaces)
	{
		const auto accumulatedHeld =
			rhi::graphics_pipeline_builder{}.add_dynamic_state(rhi::dynamic_state::eViewport).add_dynamic_state(rhi::dynamic_state::eDepthBias).build();
		const rhi::graphics_pipeline_desc accumulated = accumulatedHeld.desc();
		EXPECT_TRUE(accumulated.dynamicStates.contains(rhi::dynamic_state::eViewport));
		EXPECT_TRUE(accumulated.dynamicStates.contains(rhi::dynamic_state::eDepthBias));

		const auto replacedHeld					   = rhi::graphics_pipeline_builder{}
														 .add_dynamic_state(rhi::dynamic_state::eViewport)
														 .dynamic_states(rhi::flags<rhi::dynamic_state>(rhi::dynamic_state::eStencilReference))
														 .build();
		const rhi::graphics_pipeline_desc replaced = replacedHeld.desc();
		EXPECT_FALSE(replaced.dynamicStates.contains(rhi::dynamic_state::eViewport));
		EXPECT_TRUE(replaced.dynamicStates.contains(rhi::dynamic_state::eStencilReference));
	}

	TEST(GraphicsPipelineBuilder, DynamicViewportScissorNamesBothAndNothingElse)
	{
		const auto held						   = rhi::graphics_pipeline_builder{}.dynamic_viewport_scissor().build();
		const rhi::graphics_pipeline_desc desc = held.desc();

		EXPECT_EQ(desc.dynamicStates, rhi::flags<rhi::dynamic_state>(rhi::dynamic_state::eViewport) | rhi::dynamic_state::eScissor);
	}

	TEST(GraphicsPipelineBuilder, AnEmptyDebugNameStaysNullRatherThanPointingAtAnEmptyString)
	{
		const auto unnamed = rhi::graphics_pipeline_builder{}.build();
		EXPECT_EQ(unnamed.desc().debugName, nullptr);

		const auto emptyName = rhi::graphics_pipeline_builder{}.debug_name("").build();
		EXPECT_EQ(emptyName.desc().debugName, nullptr);

		const auto named = rhi::graphics_pipeline_builder{}.debug_name("shadow").build();
		EXPECT_STREQ(named.desc().debugName, "shadow");
	}

	TEST(ComputePipelineBuilder, ProducesTheSameDescriptionAsWritingOneDirectly)
	{
		const azo::array<std::uint32_t, 3> code{ 11, 12, 13 };
		const auto shaderHeld			= make_shader(rhi::shader_stage::eCompute, code.data(), sizeof(code));
		const rhi::shader_binary shader = shaderHeld.desc();

		const rhi::compute_pipeline_builder builder = rhi::compute_pipeline_builder{}.shader(shader).debug_name("cull");
		const auto held								= builder.build();
		const rhi::compute_pipeline_desc built		= held.desc();

		rhi::compute_pipeline_desc direct{};
		direct.shader	 = shader;
		direct.debugName = "cull";

		EXPECT_EQ(built.layout, direct.layout);
		expect_same(built.shader, direct.shader, "shader");
		EXPECT_EQ(built.pipelineCache, direct.pipelineCache);
		EXPECT_STREQ(built.debugName, direct.debugName);
	}

	TEST(RayTracingPipelineBuilder, ProducesTheSameDescriptionAsWritingOneDirectly)
	{
		const azo::array<std::uint32_t, 2> code{ 14, 15 };
		const auto raygenHeld			= make_shader(rhi::shader_stage::eRayGeneration, code.data(), sizeof(code));
		const rhi::shader_binary raygen = raygenHeld.desc();
		const auto missHeld				= make_shader(rhi::shader_stage::eMiss, code.data(), sizeof(code));
		const rhi::shader_binary miss	= missHeld.desc();

		rhi::ray_tracing_shader_group_desc rayGenGroup{};
		rayGenGroup.type		  = rhi::ray_tracing_shader_group_type::eRayGeneration;
		rayGenGroup.generalShader = 0;

		const azo::array shaders{ raygen, miss };
		const azo::array groups{ rayGenGroup };

		const rhi::ray_tracing_pipeline_builder builder = rhi::ray_tracing_pipeline_builder{}
															  .shaders(shaders)
															  .groups(groups)
															  .max_ray_recursion_depth(3)
															  .max_payload_bytes(32)
															  .max_attribute_bytes(8)
															  .debug_name("primary rays");
		const auto held									= builder.build();
		const rhi::ray_tracing_pipeline_desc built		= held.desc();

		rhi::ray_tracing_pipeline_desc direct{};
		direct.shaders				= shaders;
		direct.groups				= groups;
		direct.maxRayRecursionDepth = 3;
		direct.maxPayloadBytes		= 32;
		direct.maxAttributeBytes	= 8;
		direct.debugName			= "primary rays";

		expect_same_elements(built.shaders, direct.shaders, "shaders");
		expect_same_elements(built.groups, direct.groups, "groups");

		EXPECT_EQ(built.layout, direct.layout);
		EXPECT_EQ(built.maxRayRecursionDepth, direct.maxRayRecursionDepth);
		EXPECT_EQ(built.maxPayloadBytes, direct.maxPayloadBytes);
		EXPECT_EQ(built.maxAttributeBytes, direct.maxAttributeBytes);
		EXPECT_EQ(built.pipelineCache, direct.pipelineCache);
		EXPECT_STREQ(built.debugName, direct.debugName);
	}

	TEST(PipelineCacheBuilder, ReferencesInitialDataRatherThanCopyingIt)
	{
		const azo::array<std::byte, 4> blob{};
		const auto held						= rhi::pipeline_cache_builder{}.initial_data(blob.data(), blob.size()).debug_name("cache").build();
		const rhi::pipeline_cache_desc desc = held.desc();

		EXPECT_EQ(desc.initialData, blob.data());
		EXPECT_EQ(desc.initialSize, blob.size());
		EXPECT_STREQ(desc.debugName, "cache");
	}

	TEST(ShaderBinaryBuilder, FormatShorthandsMatchTheEnumeratorsTheyName)
	{
		const auto spirv = rhi::shader_binary_builder{}.spir_v().build();
		const auto dxil	 = rhi::shader_binary_builder{}.dxil().build();

		EXPECT_EQ(spirv.desc().format, rhi::shader_binary_format::eSpirV);
		EXPECT_EQ(dxil.desc().format, rhi::shader_binary_format::eDxil);
	}

} // namespace
