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

#include "azoth/base/pp/discard.hpp"
#include "azoth/rhi/core/enums.hpp"
#include "azoth/rhi/core/flags.hpp"
#include "azoth/rhi/core/resource_handles.hpp"
#include "azoth/rhi/core/result.hpp"
#include "azoth/rhi/device/api_tags.hpp"
#include "azoth/rhi/device/device.hpp"
#include "azoth/rhi/resources/binding_abi.hpp"
#include "azoth/rhi/resources/descriptors.hpp"
#include "azoth/rhi/resources/native_slot.hpp"
#include "azoth/rhi/resources/pipeline.hpp"
#include "azoth/rhi/resources/query.hpp"
#include "azoth/core/stl/array.hpp"

#include "conformance/matchers.hpp"
#include "conformance/samples.hpp"
#include "harness/backends.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint> // NOLINT
#include <string_view>
#include <type_traits>
#include <utility>

namespace rhi  = azo::rhi;
namespace test = azo::rhi::test;

namespace
{

	class pipeline_test : public test::backend_test
	{
	};

	AZO_RHI_BACKEND_SUITE(pipeline_test);

	TEST_P(pipeline_test, CreatesAndDestroysAPipelineCache)
	{
		AZO_RHI_REQUIRE_CAP(caps().supportsPipelineCache || is_null_backend(), "pipeline caches");

		rhi::error error{};
		const rhi::pipeline_cache_handle cache = dev().create_pipeline_cache(rhi::pipeline_cache_desc{ .debugName = "azoth.rhi.test.cache" }, error);

		ASSERT_TRUE(test::ok(cache.is_valid(), error));
		EXPECT_TRUE(test::ok(dev().destroy(cache, {}, &error), error));
	}

	TEST_P(pipeline_test, RejectsCacheDataFromSomewhereElseRatherThanTrustingIt)
	{
		AZO_RHI_REQUIRE_CAP(caps().supportsPipelineCache || is_null_backend(), "pipeline caches");

		constexpr azo::array<std::byte, 32> junk{};

		rhi::error error{};
		const rhi::pipeline_cache_handle cache = dev().create_pipeline_cache(
			rhi::pipeline_cache_desc{
				.initialData = junk.data(),
				.initialSize = junk.size(),
				.debugName	 = "azoth.rhi.test.foreignCache",
			},
			error);

		if (!cache.is_valid())
		{
			EXPECT_TRUE(test::error_is_populated(error)) << "cache data was rejected with no diagnostic";
			SUCCEED() << "the backend rejected foreign cache data outright";
			return;
		}

		rhi::pipeline_cache_data readBack{};
		if (dev().get_pipeline_cache_data(cache, readBack, error))
		{
			EXPECT_TRUE(readBack.data != nullptr || readBack.size == 0) << "the cache reported a size for a null blob";
		}

		EXPECT_TRUE(test::ok(dev().destroy(cache, {}, &error), error));
	}

	TEST_P(pipeline_test, ReadsBackCacheDataOrSaysItCannot)
	{
		AZO_RHI_REQUIRE_CAP(caps().supportsPipelineCache || is_null_backend(), "pipeline caches");

		rhi::error error{};
		const rhi::pipeline_cache_handle cache = dev().create_pipeline_cache(rhi::pipeline_cache_desc{ .debugName = "azoth.rhi.test.cache" }, error);
		ASSERT_TRUE(test::ok(cache.is_valid(), error));

		rhi::pipeline_cache_data data{};
		const bool serialized = dev().get_pipeline_cache_data(cache, data, error);
		if (!serialized)
		{
			EXPECT_TRUE(test::error_is_populated(error));
			AZO_DISCARD(dev().destroy(cache));
		}

		AZO_RHI_REQUIRE_SUPPORTED(serialized, error, "pipeline cache serialization");

		EXPECT_TRUE(data.data != nullptr || data.size == 0);

		EXPECT_TRUE(test::ok(dev().destroy(cache, {}, &error), error));
	}

	TEST_P(pipeline_test, RefusesAGraphicsPipelineWithNoShadersRatherThanProducingOne)
	{
		rhi::error error{};
		const rhi::pipeline_layout_handle layout = dev().create_pipeline_layout(rhi::pipeline_layout_desc{ .debugName = "azoth.rhi.test.layout" }, error);
		ASSERT_TRUE(test::ok(layout.is_valid(), error));

		rhi::graphics_pipeline_desc desc{};
		desc.layout	   = layout;
		desc.debugName = "azoth.rhi.test.emptyPipeline";

		rhi::error pipelineError{};
		const rhi::graphics_pipeline_handle pipeline = dev().create_graphics_pipeline(desc, pipelineError);

		EXPECT_FALSE(pipeline.is_valid()) << "a graphics pipeline was created with no shader stages";
		EXPECT_TRUE(test::error_is_populated(pipelineError));

		EXPECT_TRUE(test::ok(dev().destroy(layout, {}, &error), error));
	}

	TEST_P(pipeline_test, TheReportedShaderFormatIsTheOneItActuallyTakes)
	{
		constexpr azo::array<std::byte, 4> notAShader{};

		rhi::error error{};
		const rhi::pipeline_layout_handle layout = dev().create_pipeline_layout(rhi::pipeline_layout_desc{ .debugName = "azoth.rhi.test.layout" }, error);
		ASSERT_TRUE(test::ok(layout.is_valid(), error));

		const rhi::shader_binary shader
		{
			.stage			 = rhi::shader_stage::eCompute,
			.format			 = caps().shaderBinaryFormat,
			.data			 = notAShader.data(),
			.size			 = notAShader.size(),
			.threadgroupSize = {
				.x = 1,
				.y = 1,
				.z = 1,
			},
		};

		rhi::error shaderError{};
		const rhi::compute_pipeline_handle pipeline = dev().create_compute_pipeline(
			rhi::compute_pipeline_desc{
				.layout	   = layout,
				.shader	   = shader,
				.debugName = "azoth.rhi.test.format",
			},
			shaderError);

		if (!is_null_backend())
		{
			EXPECT_FALSE(pipeline.is_valid());
			EXPECT_TRUE(test::error_is_populated(shaderError)) << "malformed bytes were refused with no diagnostic";
		}

		if (!caps().supportsShaderSource)
		{
			rhi::shader_binary asSource = shader;
			asSource.isSource			= true;

			rhi::error sourceError{};
			EXPECT_FALSE(dev()
					.create_compute_pipeline(
						rhi::compute_pipeline_desc{
							.layout	   = layout,
							.shader	   = asSource,
							.debugName = "azoth.rhi.test.source",
						},
						sourceError)
					.is_valid());
			EXPECT_EQ(sourceError.code, rhi::error_code::eUnsupportedFormat) << "a device reporting no source support took a source binary anyway";
		}

		EXPECT_TRUE(test::ok(dev().destroy(layout, {}, &error), error));
	}

	TEST_P(pipeline_test, RefusesADescNamingMoreColorAttachmentsThanItCanHold)
	{
		rhi::error error{};
		const rhi::pipeline_layout_handle layout = dev().create_pipeline_layout(rhi::pipeline_layout_desc{ .debugName = "azoth.rhi.test.layout" }, error);
		ASSERT_TRUE(test::ok(layout.is_valid(), error));

		const rhi::vertex_input_desc vertexInput{};
		rhi::graphics_pipeline_desc desc{};
		desc.layout		 = layout;
		desc.vertexInput = &vertexInput;
		desc.debugName	 = "azoth.rhi.test.overrunPipeline";

		desc.renderTarget.colorFormatCount = static_cast<std::uint32_t>(desc.renderTarget.colorFormats.size()) + 1;

		rhi::error colorError{};
		EXPECT_FALSE(dev().create_graphics_pipeline(desc, colorError).is_valid()) << "a colorFormatCount past the array was accepted";
		EXPECT_EQ(colorError.code, rhi::error_code::eInvalidArgument);

		desc.renderTarget.colorFormatCount = 0;
		desc.blend.attachmentCount		   = static_cast<std::uint32_t>(desc.blend.attachments.size()) + 1;

		rhi::error blendError{};
		EXPECT_FALSE(dev().create_graphics_pipeline(desc, blendError).is_valid()) << "an attachmentCount past the array was accepted";
		EXPECT_EQ(blendError.code, rhi::error_code::eInvalidArgument);

		EXPECT_TRUE(test::ok(dev().destroy(layout, {}, &error), error));
	}

	TEST_P(pipeline_test, ConservativeRasterIsRefusedExactlyWhenTheDeviceReportsNoTier)
	{
		rhi::error error{};
		const rhi::pipeline_layout_handle layout = dev().create_pipeline_layout(rhi::pipeline_layout_desc{ .debugName = "azoth.rhi.test.layout" }, error);
		ASSERT_TRUE(test::ok(layout.is_valid(), error));

		const rhi::vertex_input_desc vertexInput{};
		rhi::graphics_pipeline_desc desc{};
		desc.layout							 = layout;
		desc.vertexInput					 = &vertexInput;
		desc.raster.conservativeRasterEnable = true;
		desc.debugName						 = "azoth.rhi.test.conservativePipeline";

		rhi::error pipelineError{};
		const rhi::graphics_pipeline_handle pipeline = dev().create_graphics_pipeline(desc, pipelineError);
		EXPECT_FALSE(pipeline.is_valid()) << "this pipeline has no stages, so nothing here should have produced one";

		if (caps().conservativeRasterTier == rhi::conservative_raster_tier::eNone)
		{
			EXPECT_EQ(pipelineError.code, rhi::error_code::eUnsupportedFeature) << "a device reporting no tier accepted the request past its capability gate";
		}
		else
		{
			EXPECT_NE(pipelineError.code, rhi::error_code::eUnsupportedFeature)
				<< "a device reporting tier " << static_cast<int>(std::to_underlying(caps().conservativeRasterTier))
				<< " refused the request as unsupported anyway";
		}

		EXPECT_TRUE(test::ok(dev().destroy(layout, {}, &error), error));
	}

	TEST_P(pipeline_test, RefusesAShaderBinaryInAContainerItCannotConsume)
	{
		AZO_RHI_REQUIRE_CAP(!is_null_backend(), "a native shader container");

		rhi::error error{};
		const rhi::pipeline_layout_handle layout = dev().create_pipeline_layout(rhi::pipeline_layout_desc{ .debugName = "azoth.rhi.test.layout" }, error);
		ASSERT_TRUE(test::ok(layout.is_valid(), error));

		const azo::array<std::uint32_t, 4> bytes{ 1, 2, 3, 4 };

		const rhi::shader_binary_format wrong = caps().apiId == rhi::vulkan_api::Id ? rhi::shader_binary_format::eDxil : rhi::shader_binary_format::eSpirV;

		rhi::compute_pipeline_desc desc{};
		desc.layout					= layout;
		desc.shader.stage			= rhi::shader_stage::eCompute;
		desc.shader.format			= wrong;
		desc.shader.data			= bytes.data();
		desc.shader.size			= sizeof(bytes);
		desc.shader.threadgroupSize = {
			.x = 8,
			.y = 8,
			.z = 1,
		};
		desc.debugName = "azoth.rhi.test.wrongContainer";

		rhi::error pipelineError{};
		const rhi::compute_pipeline_handle pipeline = dev().create_compute_pipeline(desc, pipelineError);

		EXPECT_FALSE(pipeline.is_valid()) << "a shader in a container this backend cannot consume was accepted";
		EXPECT_TRUE(test::error_is_populated(pipelineError));

		EXPECT_TRUE(test::ok(dev().destroy(layout, {}, &error), error));
	}

	TEST_P(pipeline_test, RefusesAComputePipelineThatDidNotStateItsThreadgroupSize)
	{
		rhi::error error{};
		const rhi::pipeline_layout_handle layout = dev().create_pipeline_layout(rhi::pipeline_layout_desc{ .debugName = "azoth.rhi.test.layout" }, error);
		ASSERT_TRUE(test::ok(layout.is_valid(), error));

		rhi::compute_pipeline_desc desc{};
		desc.layout		  = layout;
		desc.shader.stage = rhi::shader_stage::eCompute;
		desc.debugName	  = "azoth.rhi.test.sizelessCompute";

		rhi::error pipelineError{};
		const rhi::compute_pipeline_handle pipeline = dev().create_compute_pipeline(desc, pipelineError);

		EXPECT_FALSE(pipeline.is_valid()) << "a compute pipeline was created without a threadgroup size";
		EXPECT_EQ(pipelineError.code, rhi::error_code::eInvalidArgument);

		EXPECT_TRUE(test::ok(dev().destroy(layout, {}, &error), error));
	}

	[[nodiscard]] rhi::shader_binary_format native_shader_format(const rhi::graphics_api_id api)
	{
		if (api == rhi::vulkan_api::Id)
		{
			return rhi::shader_binary_format::eSpirV;
		}

		return api == rhi::d3d12_api::Id ? rhi::shader_binary_format::eDxil : rhi::shader_binary_format::eBackendNative;
	}

	[[nodiscard]] rhi::descriptor_set_layout_handle make_one_binding_set_layout(rhi::device device, rhi::error & error)
	{
		static constexpr azo::array bindings
		{
			rhi::descriptor_binding{
				.binding = 0,
				.type	 = rhi::descriptor_type::eUniformBuffer,
			},
		};

		return device.create_descriptor_set_layout(
			rhi::descriptor_set_layout_desc{
				.bindings  = bindings,
				.debugName = "azoth.rhi.test.mappedSet",
			},
			error);
	}

	TEST_P(pipeline_test, RefusesAShaderBinaryWhoseBindingMapDisagreesWithTheLayout)
	{
		AZO_RHI_REQUIRE_CAP(!is_null_backend(), "a backend that resolves native binding slots");

		rhi::error error{};
		const rhi::descriptor_set_layout_handle setLayout = make_one_binding_set_layout(dev(), error);
		ASSERT_TRUE(test::ok(setLayout.is_valid(), error));

		const azo::array sets{ setLayout };
		const rhi::pipeline_layout_handle layout = dev().create_pipeline_layout(
			rhi::pipeline_layout_desc{
				.sets	   = sets,
				.debugName = "azoth.rhi.test.layout",
			},
			error);
		ASSERT_TRUE(test::ok(layout.is_valid(), error));

		static constexpr azo::array abiBindings
		{
			rhi::descriptor_binding{
				.binding = 0,
				.type	 = rhi::descriptor_type::eUniformBuffer,
			},
		};
		const azo::array abiSets{ rhi::descriptor_set_layout_desc{ .bindings = abiBindings } };
		const rhi::native_binding actual = rhi::native_binding_for(caps().apiId, caps().bindingTier, rhi::shader_abi_layout{ .sets = abiSets }, 0, 0);
		ASSERT_TRUE(actual.exists) << "the ABI has no slot for a binding the layout declares";

		rhi::native_slot moved = actual.resource;
		moved.index += 1;

		const azo::array entries
		{
			rhi::shader_binding_entry{
				.set	  = 0,
				.binding  = 0,
				.resource = moved,
			},
		};
		const rhi::shader_binding_map map{ .bindings = entries };

		const azo::array<std::uint32_t, 4> bytes{ 1, 2, 3, 4 };

		rhi::compute_pipeline_desc desc{};
		desc.layout					= layout;
		desc.shader.stage			= rhi::shader_stage::eCompute;
		desc.shader.format			= native_shader_format(caps().apiId);
		desc.shader.data			= bytes.data();
		desc.shader.size			= sizeof(bytes);
		desc.shader.threadgroupSize = {
			.x = 8,
			.y = 8,
			.z = 1,
		};
		desc.shader.bindingMap = &map;
		desc.debugName		   = "azoth.rhi.test.movedBinding";

		rhi::error pipelineError{};
		const rhi::compute_pipeline_handle pipeline = dev().create_compute_pipeline(desc, pipelineError);

		EXPECT_FALSE(pipeline.is_valid()) << "a shader claiming a slot the layout does not bind was accepted";
		EXPECT_EQ(pipelineError.code, rhi::error_code::eInvalidArgument);

		EXPECT_TRUE(test::ok(dev().destroy(layout, {}, &error), error));
		EXPECT_TRUE(test::ok(dev().destroy(setLayout, {}, &error), error));
	}

	TEST_P(pipeline_test, RefusesAShaderBinaryBuiltAgainstAnAbiRevisionThisBuildDoesNotImplement)
	{
		AZO_RHI_REQUIRE_CAP(!is_null_backend(), "a backend that resolves native binding slots");

		rhi::error error{};
		const rhi::pipeline_layout_handle layout = dev().create_pipeline_layout(rhi::pipeline_layout_desc{ .debugName = "azoth.rhi.test.layout" }, error);
		ASSERT_TRUE(test::ok(layout.is_valid(), error));

		const rhi::shader_binding_map map{ .abi = rhi::shader_abi_version{ rhi::ShaderAbiVersion.value + 1 } };

		const azo::array<std::uint32_t, 4> bytes{ 1, 2, 3, 4 };

		rhi::compute_pipeline_desc desc{};
		desc.layout					= layout;
		desc.shader.stage			= rhi::shader_stage::eCompute;
		desc.shader.format			= native_shader_format(caps().apiId);
		desc.shader.data			= bytes.data();
		desc.shader.size			= sizeof(bytes);
		desc.shader.threadgroupSize = {
			.x = 8,
			.y = 8,
			.z = 1,
		};
		desc.shader.bindingMap = &map;
		desc.debugName		   = "azoth.rhi.test.futureAbi";

		rhi::error pipelineError{};
		const rhi::compute_pipeline_handle pipeline = dev().create_compute_pipeline(desc, pipelineError);

		EXPECT_FALSE(pipeline.is_valid()) << "a shader built against another revision of the binding ABI was accepted";
		EXPECT_EQ(pipelineError.code, rhi::error_code::eUnsupportedFormat);

		EXPECT_TRUE(test::ok(dev().destroy(layout, {}, &error), error));
	}

	TEST_P(pipeline_test, RefusesABindingMapNamingABindingTheLayoutNeverDeclared)
	{
		AZO_RHI_REQUIRE_CAP(!is_null_backend(), "a backend that resolves native binding slots");

		rhi::error error{};
		const rhi::pipeline_layout_handle layout = dev().create_pipeline_layout(rhi::pipeline_layout_desc{ .debugName = "azoth.rhi.test.layout" }, error);
		ASSERT_TRUE(test::ok(layout.is_valid(), error));

		const azo::array entries
		{
			rhi::shader_binding_entry{
				.set	 = 0,
				.binding = 0,
				.resource =
					rhi::native_slot{
						.space = 0,
						.index = 0,
					},
			},
		};
		const rhi::shader_binding_map map{ .bindings = entries };

		const azo::array<std::uint32_t, 4> bytes{ 1, 2, 3, 4 };

		rhi::compute_pipeline_desc desc{};
		desc.layout					= layout;
		desc.shader.stage			= rhi::shader_stage::eCompute;
		desc.shader.format			= native_shader_format(caps().apiId);
		desc.shader.data			= bytes.data();
		desc.shader.size			= sizeof(bytes);
		desc.shader.threadgroupSize = {
			.x = 8,
			.y = 8,
			.z = 1,
		};
		desc.shader.bindingMap = &map;
		desc.debugName		   = "azoth.rhi.test.strayBinding";

		rhi::error pipelineError{};
		const rhi::compute_pipeline_handle pipeline = dev().create_compute_pipeline(desc, pipelineError);

		EXPECT_FALSE(pipeline.is_valid()) << "a shader claiming a binding the layout never declared was accepted";
		EXPECT_EQ(pipelineError.code, rhi::error_code::eInvalidArgument);

		EXPECT_TRUE(test::ok(dev().destroy(layout, {}, &error), error));
	}

	TEST_P(pipeline_test, RefusesAStageItCannotBuildRatherThanBuildingTheRestWithoutIt)
	{
		if (caps().apiId != rhi::metal_api::Id && caps().apiId != rhi::metal4_api::Id)
		{
			GTEST_SKIP() << "this is the Metal pipeline's stage handling, and other backends build these stages";
		}

		constexpr std::string_view source = R"(
			#include <metal_stdlib>
			using namespace metal;
			vertex float4 vertexMain() { return float4(0.0, 0.0, 0.0, 1.0); }
		)";

		rhi::error error{};
		const rhi::pipeline_layout_handle layout = dev().create_pipeline_layout(rhi::pipeline_layout_desc{ .debugName = "azoth.rhi.test.layout" }, error);
		ASSERT_TRUE(test::ok(layout.is_valid(), error));

		rhi::shader_binary vertex{};
		vertex.stage	  = rhi::shader_stage::eVertex;
		vertex.format	  = rhi::shader_binary_format::eBackendNative;
		vertex.isSource	  = true;
		vertex.entryPoint = "vertexMain";
		vertex.data		  = source.data();
		vertex.size		  = source.size();

		const rhi::vertex_input_desc vertexInput{};

		const azo::array vertexOnly{ vertex };
		rhi::graphics_pipeline_desc alone{};
		alone.layout	  = layout;
		alone.vertexInput = &vertexInput;
		alone.shaders	  = vertexOnly;
		alone.debugName	  = "azoth.rhi.test.vertexOnly";

		rhi::error aloneError{};
		const rhi::graphics_pipeline_handle built = dev().create_graphics_pipeline(alone, aloneError);
		ASSERT_TRUE(test::ok(built.is_valid(), aloneError)) << "the vertex shader alone was refused, so the refusal below would prove nothing";

		struct unbuildable_stage final
		{
			rhi::shader_stage stage;
			rhi::error_code code;
		};

		constexpr azo::array unbuildable
		{
			unbuildable_stage{
				.stage = rhi::shader_stage::eGeometry,
				.code  = rhi::error_code::eUnsupportedFeature,
			},
			unbuildable_stage{
				.stage = rhi::shader_stage::eTessellationControl,
				.code  = rhi::error_code::eUnsupportedFeature,
			},
			unbuildable_stage{
				.stage = rhi::shader_stage::eTessellationEvaluation,
				.code  = rhi::error_code::eUnsupportedFeature,
			},
			unbuildable_stage{
				.stage = rhi::shader_stage::eCompute,
				.code  = rhi::error_code::eInvalidArgument,
			},
		};

		for (const unbuildable_stage & unbuilt : unbuildable)
		{
			rhi::shader_binary extra = vertex;
			extra.stage				 = unbuilt.stage;

			const azo::array stages{ vertex, extra };
			rhi::graphics_pipeline_desc dropped = alone;
			dropped.shaders						= stages;
			dropped.debugName					= "azoth.rhi.test.unbuildableStage";

			rhi::error droppedError{};
			const rhi::graphics_pipeline_handle silent = dev().create_graphics_pipeline(dropped, droppedError);

			EXPECT_FALSE(silent.is_valid()) << "a stage Metal cannot build was dropped and the pipeline handed back as if it had been honoured";
			EXPECT_EQ(droppedError.code, unbuilt.code) << "refused, but not with the code that says why";
		}

		EXPECT_TRUE(test::ok(dev().destroy(built, {}, &error), error));
		EXPECT_TRUE(test::ok(dev().destroy(layout, {}, &error), error));
	}

	TEST_P(pipeline_test, RefusesAGraphicsPipelineWithNoVertexInputByName)
	{
		rhi::error error{};
		const rhi::pipeline_layout_handle layout = dev().create_pipeline_layout(rhi::pipeline_layout_desc{ .debugName = "azoth.rhi.test.layout" }, error);
		ASSERT_TRUE(test::ok(layout.is_valid(), error));

		rhi::graphics_pipeline_desc desc{};
		desc.layout		 = layout;
		desc.vertexInput = nullptr;
		desc.debugName	 = "azoth.rhi.test.meshlessPipeline";

		rhi::error pipelineError{};
		const rhi::graphics_pipeline_handle pipeline = dev().create_graphics_pipeline(desc, pipelineError);

		EXPECT_FALSE(pipeline.is_valid()) << "a graphics pipeline was created with no vertex input";

		EXPECT_EQ(pipelineError.code, rhi::error_code::eUnsupportedFeature) << "refused, but not as a missing capability";

		EXPECT_TRUE(test::ok(dev().destroy(layout, {}, &error), error));
	}

	TEST_P(pipeline_test, ReportsRayTracingSupportHonestly)
	{
		rhi::error error{};

		rhi::acceleration_structure_desc structureDesc{};
		structureDesc.debugName							   = "azoth.rhi.test.accelerationStructure";
		const rhi::acceleration_structure_handle structure = dev().create_acceleration_structure(structureDesc, error);

		rhi::ray_tracing_pipeline_desc pipelineDesc{};
		pipelineDesc.debugName							= "azoth.rhi.test.rayTracingPipeline";
		const rhi::ray_tracing_pipeline_handle pipeline = dev().create_ray_tracing_pipeline(pipelineDesc, error);

		if (!caps().supportsRayTracing && !is_null_backend())
		{
			EXPECT_FALSE(structure.is_valid()) << "a backend reporting no ray tracing still created an acceleration structure";
			EXPECT_FALSE(pipeline.is_valid()) << "a backend reporting no ray tracing still created a ray tracing pipeline";
			return;
		}

		if (structure.is_valid())
		{
			EXPECT_TRUE(test::ok(dev().destroy(structure, {}, &error), error));
		}

		if (pipeline.is_valid())
		{
			EXPECT_TRUE(test::ok(dev().destroy(pipeline, {}, &error), error));
		}
	}

	TEST_P(pipeline_test, CreatesAQueryPoolOfEachTypeTheDeviceReports)
	{
		rhi::error error{};

		if (caps().supportsTimestampQueries || is_null_backend())
		{
			const rhi::query_pool_handle pool = dev().create_query_pool(test::samples::timestamp_pool(), error);
			EXPECT_TRUE(test::ok(pool.is_valid(), error));
			if (pool.is_valid())
			{
				EXPECT_TRUE(test::ok(dev().destroy(pool, {}, &error), error));
			}
		}

		rhi::query_pool_desc occlusion{};
		occlusion.type		 = rhi::query_type::eOcclusion;
		occlusion.queryCount = 4;
		occlusion.debugName	 = "azoth.rhi.test.occlusionPool";

		const rhi::query_pool_handle occlusionPool = dev().create_query_pool(occlusion, error);
		if (occlusionPool.is_valid())
		{
			EXPECT_TRUE(test::ok(dev().destroy(occlusionPool, {}, &error), error));
		}
	}

	TEST_P(pipeline_test, CreatesAPipelineStatisticsPoolOnlyWhenItSaysItCan)
	{
		AZO_RHI_REQUIRE_CAP(caps().supportsPipelineStatisticsQueries, "pipeline statistics queries");

		rhi::error error{};
		rhi::query_pool_desc desc{};
		desc.type		= rhi::query_type::ePipelineStatistics;
		desc.queryCount = 4;
		desc.statistics =
			rhi::flags<rhi::pipeline_statistic>(rhi::pipeline_statistic::eVertexShaderInvocations) | rhi::pipeline_statistic::eFragmentShaderInvocations;
		desc.debugName = "azoth.rhi.test.statisticsPool";

		const rhi::query_pool_handle pool = dev().create_query_pool(desc, error);
		ASSERT_TRUE(test::ok(pool.is_valid(), error));
		EXPECT_TRUE(test::ok(dev().destroy(pool, {}, &error), error));
	}

	TEST_P(pipeline_test, CalibratesTimestampsOrSaysItCannot)
	{
		rhi::error error{};
		rhi::timestamp_calibration calibration{};

		const bool calibrated = dev().calibrate_timestamp(rhi::queue_type::eGraphics, calibration, error);
		EXPECT_TRUE(calibrated || test::error_is_populated(error));
		AZO_RHI_REQUIRE_SUPPORTED(calibrated, error, "timestamp calibration");

		EXPECT_EQ(calibration.queueType, rhi::queue_type::eGraphics) << "the calibration came back describing a different queue";
		EXPECT_GT(calibration.gpuPeriodNanoseconds, 0.0f) << "a timestamp period of zero would make every duration zero";
	}

	TEST_P(pipeline_test, KeepsThePipelineHandleDomainsApart)
	{
		static_assert(!std::is_convertible_v<rhi::graphics_pipeline_handle, rhi::compute_pipeline_handle>);
		static_assert(!std::is_convertible_v<rhi::compute_pipeline_handle, rhi::ray_tracing_pipeline_handle>);
		static_assert(!std::is_convertible_v<rhi::pipeline_layout_handle, rhi::graphics_pipeline_handle>);

		SUCCEED();
	}

} // namespace
