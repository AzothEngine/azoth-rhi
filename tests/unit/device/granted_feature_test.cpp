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
#include "azoth/base/pp/noexcept.hpp"
#include "azoth/rhi/backend/dispatch.hpp"
#include "azoth/rhi/commands/command.hpp"
#include "azoth/rhi/commands/render.hpp"
#include "azoth/rhi/core/enums.hpp"
#include "azoth/rhi/device/device.hpp"
#include "azoth/rhi/resources/pipeline.hpp"
#include "azoth/rhi/resources/query.hpp"
#include "azoth/rhi/resources/resources.hpp"
#include "azoth/rhi/resources/texture_view.hpp"
#include "azoth/core/stl/array.hpp"

#include "conformance/matchers.hpp"
#include "conformance/recording.hpp"
#include "conformance/samples.hpp"
#include "harness/backends.hpp"

#include <gtest/gtest.h>

#include <cstdint> // NOLINT
#include <memory>
#include <string_view>

namespace rhi  = azo::rhi;
namespace test = azo::rhi::test;

namespace
{

	class granted_feature_test : public test::backend_test
	{
	protected:
		void SetUp() override
		{
			test::backend_test::SetUp();

			if (IsSkipped() || HasFatalFailure())
			{
				return;
			}

			rhi::device_desc silent	 = make_device_desc();
			silent.requiredFeatures	 = {};
			silent.preferredFeatures = {};

			m_undeclared = std::make_unique<test::device_harness>(current_backend(), silent);
			if (!m_undeclared->is_valid())
			{
				GTEST_SKIP() << "this backend does not allow a second device: " << test::describe(m_undeclared->get_error());
			}
		}

		[[nodiscard]] rhi::device undeclared() const AZO_NOEXCEPT
		{
			return m_undeclared->get();
		}

	private:
		std::unique_ptr<test::device_harness> m_undeclared;
	};

	AZO_RHI_BACKEND_SUITE(granted_feature_test);

	// Pass named as false where a missing block may decline first. That decline names no feature.
	[[nodiscard]] testing::AssertionResult ungranted(const bool succeeded, const rhi::error & error, const std::string_view feature, const bool named = true,
		const rhi::error_code code = rhi::error_code::eUnsupportedFeature)
	{
		testing::AssertionResult refused = test::failed(succeeded, error, code);
		if (!refused || !named)
		{
			return refused;
		}

		if (error.message == nullptr || !std::string_view(error.message).contains(feature))
		{
			return testing::AssertionFailure() << "refused, but not for the feature the device was never granted (" << feature
											   << "): " << test::describe(error);
		}

		return testing::AssertionSuccess();
	}

	[[nodiscard]] rhi::graphics_pipeline_desc two_target_pipeline(const rhi::pipeline_layout_handle layout, const rhi::vertex_input_desc & vertexInput)
	{
		rhi::graphics_pipeline_desc desc{};
		desc.layout							 = layout;
		desc.vertexInput					 = &vertexInput;
		desc.renderTarget.colorFormats.at(0) = rhi::format::eRGBA8UNorm;
		desc.renderTarget.colorFormats.at(1) = rhi::format::eRGBA8UNorm;
		desc.renderTarget.colorFormatCount	 = 2;
		desc.debugName						 = "azoth.rhi.test.grantedPipeline";

		return desc;
	}

	[[nodiscard]] rhi::color_blend_attachment_desc alpha_blend()
	{
		return rhi::color_blend_attachment_desc{
			.blendEnable		 = true,
			.srcColorBlendFactor = rhi::blend_factor::eSrcAlpha,
			.dstColorBlendFactor = rhi::blend_factor::eOneMinusSrcAlpha,
		};
	}

	constexpr rhi::sampler_ycbcr_conversion_desc Conversion
	{
		.format = rhi::format::eG8B8R8Biplanar420UNorm,
		.model	= rhi::ycbcr_model::eYcbcr709,
		.range	= rhi::ycbcr_range::eNarrow,
	};

	TEST_P(granted_feature_test, AnUndeclaredDeviceRefusesATimestampPool)
	{
		rhi::error refusal{};
		const rhi::query_pool_handle refused = undeclared().create_query_pool(test::samples::timestamp_pool(), refusal);
		EXPECT_TRUE(ungranted(refused.is_valid(), refusal, "device_feature::eTimestampQueries", caps().supportsTimestampQueries));
		if (refused.is_valid())
		{
			AZO_DISCARD(undeclared().destroy(refused, {}, &refusal));
		}

		AZO_RHI_REQUIRE_CAP(caps().supportsTimestampQueries, "timestamp queries");

		rhi::error error{};
		const rhi::query_pool_handle pool = dev().create_query_pool(test::samples::timestamp_pool(), error);
		ASSERT_TRUE(test::ok(pool.is_valid(), error)) << "the device that declared timestamp queries was refused a pool";
		EXPECT_TRUE(test::ok(dev().destroy(pool, {}, &error), error));
	}

	TEST_P(granted_feature_test, AnUndeclaredDeviceRefusesAPipelineStatisticsPool)
	{
		const rhi::query_pool_desc statistics
		{
			.type		= rhi::query_type::ePipelineStatistics,
			.queryCount = 2,
			.statistics = rhi::pipeline_statistic::eVertexShaderInvocations,
			.debugName	= "azoth.rhi.test.statisticsPool",
		};

		rhi::error refusal{};
		const rhi::query_pool_handle refused = undeclared().create_query_pool(statistics, refusal);
		EXPECT_TRUE(ungranted(refused.is_valid(), refusal, "device_feature::ePipelineStatisticsQueries", caps().supportsPipelineStatisticsQueries));
		if (refused.is_valid())
		{
			AZO_DISCARD(undeclared().destroy(refused, {}, &refusal));
		}

		AZO_RHI_REQUIRE_CAP(caps().supportsPipelineStatisticsQueries, "pipeline statistics queries");

		rhi::error error{};
		const rhi::query_pool_handle pool = dev().create_query_pool(statistics, error);
		ASSERT_TRUE(test::ok(pool.is_valid(), error)) << "the device that declared pipeline statistics was refused a pool";
		EXPECT_TRUE(test::ok(dev().destroy(pool, {}, &error), error));
	}

	TEST_P(granted_feature_test, AnUndeclaredDeviceStillCreatesAnOcclusionPool)
	{
		const rhi::query_pool_desc occlusion
		{
			.type		= rhi::query_type::eOcclusion,
			.queryCount = 2,
			.debugName	= "azoth.rhi.test.occlusionPool",
		};

		rhi::error error{};
		const rhi::query_pool_handle pool = undeclared().create_query_pool(occlusion, error);
		if (!pool.is_valid())
		{
			EXPECT_TRUE(error.message == nullptr || !std::string_view(error.message).contains("device_feature::"))
				<< "occlusion queries need no feature, yet were refused for one: " << test::describe(error);
			return;
		}

		EXPECT_TRUE(test::ok(undeclared().destroy(pool, {}, &error), error));
	}

	TEST_P(granted_feature_test, AnUndeclaredDeviceRefusesToWriteATimestamp)
	{
		rhi::error ignored{};
		const rhi::query_pool_handle pool = undeclared().create_query_pool(test::samples::timestamp_pool(), ignored);

		{
			test::recording recording(undeclared());
			ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));

			rhi::error refusal{};
			const bool written = recording.list().write_timestamp(pool, 0, rhi::stage::eAllCommands, refusal);
			EXPECT_TRUE(ungranted(written, refusal, "device_feature::eTimestampQueries", caps().supportsTimestampQueries));
			EXPECT_FALSE(recording.list().write_timestamp(pool, 0, rhi::stage::eAllCommands)) << "the overload without an error took the timestamp";
			EXPECT_TRUE(recording.end());
		}

		if (pool.is_valid())
		{
			AZO_DISCARD(undeclared().destroy(pool));
		}

		AZO_RHI_REQUIRE_CAP(caps().supportsTimestampQueries, "timestamp queries");

		rhi::error error{};
		const rhi::query_pool_handle granted = dev().create_query_pool(test::samples::timestamp_pool(), error);
		ASSERT_TRUE(test::ok(granted.is_valid(), error));
		{
			test::recording recording(dev());
			ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));
			EXPECT_TRUE(test::ok(recording.list().reset_query_pool(granted, 0, 8, error), error));
			EXPECT_TRUE(test::ok(recording.list().write_timestamp(granted, 0, rhi::stage::eAllCommands, error), error))
				<< "the device that declared timestamp queries was refused a write";
			EXPECT_TRUE(recording.end());
		}

		EXPECT_TRUE(test::ok(dev().destroy(granted, {}, &error), error));
	}

	TEST_P(granted_feature_test, AnUndeclaredDeviceRefusesRenderingScopeTimestamps)
	{
		rhi::error error{};
		const rhi::query_pool_handle pool = undeclared().create_query_pool(test::samples::timestamp_pool(), error);
		const rhi::texture_handle target  = undeclared().create_texture(test::samples::color_target_2d(), error);
		ASSERT_TRUE(test::ok(target.is_valid(), error));
		const rhi::texture_view_handle view = undeclared().create_texture_view(target, test::samples::full_texture_view(), error);
		ASSERT_TRUE(test::ok(view.is_valid(), error));

		const azo::array colors
		{
			rhi::rendering_attachment{
				.view  = view,
				.state = {
					.use	= rhi::resource_use::eColorTarget,
					.stages = rhi::stage::eColorOutput,
				},
				.load  = rhi::load_op::eClear,
				.store = rhi::store_op::eStore,
			},
		};

		const rhi::rendering_timestamp_writes writes
		{
			.pool		= pool,
			.beginQuery = 0,
			.endQuery	= 1,
		};
		const rhi::begin_rendering_desc rendering
		{
			.colors		= colors,
			.width		= 64,
			.height		= 64,
			.layers		= 1,
			.timestamps = &writes,
		};

		{
			test::recording recording(undeclared());
			ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));

			rhi::error refusal{};
			const bool opened = recording.list().begin_rendering(rendering, refusal);
			EXPECT_TRUE(ungranted(opened, refusal, "device_feature::eTimestampQueries"));
			if (opened)
			{
				AZO_DISCARD(recording.list().end_rendering(error));
			}

			const rhi::begin_rendering_desc untimed
			{
				.colors = colors,
				.width	= 64,
				.height = 64,
				.layers = 1,
			};
			EXPECT_TRUE(test::ok(recording.list().begin_rendering(untimed, error), error)) << "a scope with no timestamps needs no feature";
			EXPECT_TRUE(test::ok(recording.list().end_rendering(error), error));
			EXPECT_TRUE(recording.end());
		}

		if (pool.is_valid())
		{
			AZO_DISCARD(undeclared().destroy(pool, {}, &error));
		}

		EXPECT_TRUE(test::ok(undeclared().destroy(view, {}, &error), error));
		EXPECT_TRUE(test::ok(undeclared().destroy(target, {}, &error), error));
	}

	TEST_P(granted_feature_test, AnUndeclaredDeviceRefusesToCalibrateItsClocks)
	{
		rhi::error refusal{};
		rhi::timestamp_calibration calibration{};
		const bool calibrated = undeclared().calibrate_timestamp(rhi::queue_type::eGraphics, calibration, refusal);
		EXPECT_TRUE(ungranted(calibrated, refusal, "device_feature::eTimestampQueries", caps().supportsTimestampCalibration));
		EXPECT_FALSE(calibration.calibrated) << "a refused calibration still handed back a calibrated pair";

		rhi::error error{};
		const bool answered = dev().calibrate_timestamp(rhi::queue_type::eGraphics, calibration, error);
		if (!caps().supportsTimestampCalibration)
		{
			EXPECT_TRUE(test::failed(answered, error, rhi::error_code::eUnsupportedFeature)) << "a device reporting no calibration calibrated anyway";
			return;
		}

		EXPECT_TRUE(test::ok(answered, error)) << "the device that declared timestamp queries was refused a calibration";
	}

	TEST_P(granted_feature_test, AnUndeclaredDeviceRefusesAnAnisotropicSampler)
	{
		rhi::sampler_desc anisotropic = test::samples::linear_sampler();
		anisotropic.anisotropyEnable  = true;
		anisotropic.maxAnisotropy	  = 4.0f;

		rhi::error refusal{};
		const rhi::sampler_handle refused = undeclared().create_sampler(anisotropic, refusal);
		EXPECT_TRUE(ungranted(refused.is_valid(), refusal, "device_feature::eSamplerAnisotropy"));
		if (refused.is_valid())
		{
			AZO_DISCARD(undeclared().destroy(refused, {}, &refusal));
		}

		rhi::error error{};
		const rhi::sampler_handle plain = undeclared().create_sampler(test::samples::linear_sampler(), error);
		EXPECT_TRUE(test::ok(plain.is_valid(), error)) << "a sampler without anisotropy needs no feature";
		if (plain.is_valid())
		{
			EXPECT_TRUE(test::ok(undeclared().destroy(plain, {}, &error), error));
		}

		AZO_RHI_REQUIRE_CAP(caps().supportsAnisotropy, "sampler anisotropy");

		const rhi::sampler_handle sampler = dev().create_sampler(anisotropic, error);
		ASSERT_TRUE(test::ok(sampler.is_valid(), error)) << "the device that declared anisotropy was refused an anisotropic sampler";
		EXPECT_TRUE(test::ok(dev().destroy(sampler, {}, &error), error));
	}

	TEST_P(granted_feature_test, AnUndeclaredDeviceRefusesAYcbcrConversion)
	{
		rhi::sampler_desc converting = test::samples::linear_sampler();
		converting.addressU			 = rhi::address_mode::eClampToEdge;
		converting.addressV			 = rhi::address_mode::eClampToEdge;
		converting.addressW			 = rhi::address_mode::eClampToEdge;
		converting.ycbcrConversion	 = &Conversion;

		rhi::error refusal{};
		const rhi::sampler_handle refused = undeclared().create_sampler(converting, refusal);
		EXPECT_TRUE(ungranted(refused.is_valid(), refusal, "device_feature::eSamplerYcbcrConversion"));
		if (refused.is_valid())
		{
			AZO_DISCARD(undeclared().destroy(refused, {}, &refusal));
		}

		rhi::error error{};
		const rhi::texture_handle texture = undeclared().create_texture(test::samples::sampled_texture_2d(), error);
		ASSERT_TRUE(test::ok(texture.is_valid(), error));

		rhi::texture_view_desc convertingView = test::samples::full_texture_view();
		convertingView.ycbcrConversion		  = &Conversion;

		rhi::error viewRefusal{};
		const rhi::texture_view_handle view = undeclared().create_texture_view(texture, convertingView, viewRefusal);
		EXPECT_TRUE(ungranted(view.is_valid(), viewRefusal, "device_feature::eSamplerYcbcrConversion"));
		if (view.is_valid())
		{
			AZO_DISCARD(undeclared().destroy(view, {}, &viewRefusal));
		}

		EXPECT_TRUE(test::ok(undeclared().destroy(texture, {}, &error), error));

		AZO_RHI_REQUIRE_CAP(caps().supportsSamplerYcbcrConversion, "sampler Y'CbCr conversion");

		const rhi::sampler_handle sampler = dev().create_sampler(converting, error);
		ASSERT_TRUE(test::ok(sampler.is_valid(), error)) << "the device that declared Y'CbCr conversion was refused a converting sampler";
		EXPECT_TRUE(test::ok(dev().destroy(sampler, {}, &error), error));
	}

	TEST_P(granted_feature_test, AnUndeclaredDeviceRefusesASwizzledView)
	{
		rhi::texture_view_desc swizzled = test::samples::full_texture_view();
		swizzled.usage					= rhi::texture_usage::eSampled;
		swizzled.swizzle				= rhi::component_mapping{
			.r = rhi::component_swizzle::eB,
			.g = rhi::component_swizzle::eG,
			.b = rhi::component_swizzle::eR,
			.a = rhi::component_swizzle::eOne,
		};

		rhi::error error{};
		const rhi::texture_handle texture = undeclared().create_texture(test::samples::sampled_texture_2d(), error);
		ASSERT_TRUE(test::ok(texture.is_valid(), error));

		rhi::error refusal{};
		const rhi::texture_view_handle refused = undeclared().create_texture_view(texture, swizzled, refusal);
		EXPECT_TRUE(ungranted(refused.is_valid(), refusal, "device_feature::eTextureViewSwizzle"));
		if (refused.is_valid())
		{
			AZO_DISCARD(undeclared().destroy(refused, {}, &refusal));
		}

		EXPECT_TRUE(test::ok(undeclared().destroy(texture, {}, &error), error));

		AZO_RHI_REQUIRE_CAP(caps().supportsTextureViewSwizzle, "texture view swizzle");

		const rhi::texture_handle granted = dev().create_texture(test::samples::sampled_texture_2d(), error);
		ASSERT_TRUE(test::ok(granted.is_valid(), error));
		const rhi::texture_view_handle view = dev().create_texture_view(granted, swizzled, error);
		EXPECT_TRUE(test::ok(view.is_valid(), error)) << "the device that declared swizzle was refused a swizzled view";
		if (view.is_valid())
		{
			EXPECT_TRUE(test::ok(dev().destroy(view, {}, &error), error));
		}

		EXPECT_TRUE(test::ok(dev().destroy(granted, {}, &error), error));
	}

	TEST_P(granted_feature_test, AnUndeclaredDeviceRefusesACubeArrayView)
	{
		rhi::texture_desc cubes				   = test::samples::sampled_texture_2d(32);
		cubes.type							   = rhi::texture_type::eTexCube;
		cubes.arrayLayers					   = 12;
		rhi::texture_view_desc cubeArray	   = test::samples::full_texture_view(rhi::texture_view_type::eTexCubeArray);
		cubeArray.range.layerCount			   = cubes.arrayLayers;

		rhi::error error{};
		const rhi::texture_handle texture = undeclared().create_texture(cubes, error);
		ASSERT_TRUE(test::ok(texture.is_valid(), error));

		rhi::error refusal{};
		const rhi::texture_view_handle refused = undeclared().create_texture_view(texture, cubeArray, refusal);
		EXPECT_TRUE(ungranted(refused.is_valid(), refusal, "device_feature::eTextureCubeArray"));
		if (refused.is_valid())
		{
			AZO_DISCARD(undeclared().destroy(refused, {}, &refusal));
		}

		EXPECT_TRUE(test::ok(undeclared().destroy(texture, {}, &error), error));

		AZO_RHI_REQUIRE_CAP(caps().supportsCubeArrays, "cube array textures");

		const rhi::texture_handle granted = dev().create_texture(cubes, error);
		ASSERT_TRUE(test::ok(granted.is_valid(), error));
		const rhi::texture_view_handle view = dev().create_texture_view(granted, cubeArray, error);
		EXPECT_TRUE(test::ok(view.is_valid(), error)) << "the device that declared cube arrays was refused a cube array view";
		if (view.is_valid())
		{
			EXPECT_TRUE(test::ok(dev().destroy(view, {}, &error), error));
		}

		EXPECT_TRUE(test::ok(dev().destroy(granted, {}, &error), error));
	}

	TEST_P(granted_feature_test, AnUndeclaredDeviceRefusesAMultiPlanarTextureAndReportsNoSupportForIt)
	{
		const rhi::texture_desc video = test::samples::sampled_texture_2d(test::samples::TextureDim, rhi::format::eG8B8R8Biplanar420UNorm);

		rhi::error refusal{};
		const rhi::texture_handle refused = undeclared().create_texture(video, refusal);
		EXPECT_TRUE(ungranted(refused.is_valid(), refusal, "device_feature::eMultiPlanarFormats", true, rhi::error_code::eUnsupportedFormat));
		if (refused.is_valid())
		{
			AZO_DISCARD(undeclared().destroy(refused, {}, &refusal));
		}

		const rhi::format_support reported = undeclared().get_format_support(video.format);
		EXPECT_EQ(reported.format, video.format);
		EXPECT_FALSE(reported.sampled || reported.storage || reported.colorAttachment || reported.depthStencilAttachment || reported.copySrc ||
					 reported.copyDst || reported.linearFiltering || reported.blendable || reported.blitSrc || reported.blitDst)
			<< "a device never granted multi-planar formats reported support for one";

		AZO_RHI_REQUIRE_CAP(caps().supportsMultiPlanarFormats, "multi-planar formats");

		rhi::error error{};
		const rhi::texture_handle texture = dev().create_texture(video, error);
		ASSERT_TRUE(test::ok(texture.is_valid(), error)) << "the device that declared multi-planar formats was refused one";
		EXPECT_TRUE(test::ok(dev().destroy(texture, {}, &error), error));
	}

	TEST_P(granted_feature_test, AnUndeclaredDeviceRefusesSparseResources)
	{
		rhi::buffer_desc sparseBuffer	 = test::samples::storage_buffer(std::uint64_t{ 64 } * 1024 * 4);
		sparseBuffer.allowSparseBinding	 = true;
		rhi::texture_desc sparseTexture	 = test::samples::sampled_texture_2d(512);
		sparseTexture.allowSparseBinding = true;
		rhi::texture_desc sparseVolume	 = sparseTexture;
		sparseVolume.type				 = rhi::texture_type::eTex3D;
		sparseVolume.width				 = 64;
		sparseVolume.height				 = 64;
		sparseVolume.depth				 = 64;

		rhi::error bufferRefusal{};
		const rhi::buffer_handle buffer = undeclared().create_buffer(sparseBuffer, bufferRefusal);
		EXPECT_TRUE(ungranted(buffer.is_valid(), bufferRefusal, "device_feature::eSparseBuffers"));

		rhi::error textureRefusal{};
		const rhi::texture_handle texture = undeclared().create_texture(sparseTexture, textureRefusal);
		EXPECT_TRUE(ungranted(texture.is_valid(), textureRefusal, "device_feature::eSparseTextures"));

		rhi::error volumeRefusal{};
		const rhi::texture_handle volume = undeclared().create_texture(sparseVolume, volumeRefusal);
		EXPECT_TRUE(ungranted(volume.is_valid(), volumeRefusal, "device_feature::eSparseVolumes"));

		if (buffer.is_valid())
		{
			AZO_DISCARD(undeclared().destroy(buffer));
		}

		if (texture.is_valid())
		{
			AZO_DISCARD(undeclared().destroy(texture));
		}

		if (volume.is_valid())
		{
			AZO_DISCARD(undeclared().destroy(volume));
		}

		AZO_RHI_REQUIRE_CAP(caps().sparseTier >= rhi::sparse_tier::eBuffers, "sparse buffers");

		rhi::error error{};
		const rhi::buffer_handle granted = dev().create_buffer(sparseBuffer, error);
		ASSERT_TRUE(test::ok(granted.is_valid(), error)) << "the device that declared sparse buffers was refused one";
		EXPECT_TRUE(test::ok(dev().destroy(granted, {}, &error), error));
	}

	TEST_P(granted_feature_test, PlacedAndImportedResourcesNeedTheSameGrant)
	{
		rhi::buffer_desc sparseBuffer	= test::samples::storage_buffer(std::uint64_t{ 64 } * 1024 * 4);
		sparseBuffer.allowSparseBinding = true;
		const rhi::texture_desc video	= test::samples::sampled_texture_2d(test::samples::TextureDim, rhi::format::eG8B8R8Biplanar420UNorm);

		if (caps().supportsPlacedResources)
		{
			rhi::error placedBuffer{};
			EXPECT_TRUE(ungranted(undeclared().create_placed_buffer(rhi::placed_buffer_desc{ .buffer = sparseBuffer }, placedBuffer).is_valid(),
				placedBuffer,
				"device_feature::eSparseBuffers"));

			rhi::error placedTexture{};
			EXPECT_TRUE(ungranted(undeclared().create_placed_texture(rhi::placed_texture_desc{ .texture = video }, placedTexture).is_valid(),
				placedTexture,
				"device_feature::eMultiPlanarFormats",
				true,
				rhi::error_code::eUnsupportedFormat));

			rhi::memory_info info{};
			rhi::error bufferInfo{};
			EXPECT_TRUE(ungranted(undeclared().get_buffer_memory_info(sparseBuffer, info, bufferInfo), bufferInfo, "device_feature::eSparseBuffers"));

			rhi::error textureInfo{};
			EXPECT_TRUE(ungranted(undeclared().get_texture_memory_info(video, info, textureInfo),
				textureInfo,
				"device_feature::eMultiPlanarFormats",
				true,
				rhi::error_code::eUnsupportedFormat));
		}

		// A plain import detects missing external sharing support before testing feature grants.
		rhi::error plain{};
		AZO_DISCARD(dev().import_buffer(rhi::external_buffer_import_desc{ .desc = test::samples::storage_buffer() }, plain));
		AZO_RHI_REQUIRE_CAP(plain.code != rhi::error_code::eUnsupportedFeature, "external memory import");

		rhi::error importedBuffer{};
		EXPECT_TRUE(ungranted(undeclared().import_buffer(rhi::external_buffer_import_desc{ .desc = sparseBuffer }, importedBuffer).is_valid(),
			importedBuffer,
			"device_feature::eSparseBuffers"));

		rhi::error importedTexture{};
		EXPECT_TRUE(ungranted(undeclared().import_texture(rhi::external_texture_import_desc{ .desc = video }, importedTexture).is_valid(),
			importedTexture,
			"device_feature::eMultiPlanarFormats",
			true,
			rhi::error_code::eUnsupportedFormat));
	}

	TEST_P(granted_feature_test, AnUndeclaredDeviceRefusesADepthBoundsTest)
	{
		rhi::error error{};
		const rhi::pipeline_layout_handle undeclaredLayout = undeclared().create_pipeline_layout(rhi::pipeline_layout_desc{}, error);
		ASSERT_TRUE(test::ok(undeclaredLayout.is_valid(), error));
		const rhi::pipeline_layout_handle layout = dev().create_pipeline_layout(rhi::pipeline_layout_desc{}, error);
		ASSERT_TRUE(test::ok(layout.is_valid(), error));

		const rhi::vertex_input_desc vertexInput{};
		rhi::graphics_pipeline_desc desc		= two_target_pipeline(undeclaredLayout, vertexInput);
		desc.renderTarget.depthStencilFormat	= rhi::format::eD32Float;
		desc.depthStencil.depthTestEnable		= true;
		desc.depthStencil.depthBoundsTestEnable = true;
		desc.depthStencil.minDepthBounds		= 0.25f;
		desc.depthStencil.maxDepthBounds		= 0.75f;

		// Missing shaders force pipeline creation to fail. The error code tells an ungranted feature apart.
		rhi::error refusal{};
		EXPECT_TRUE(ungranted(undeclared().create_graphics_pipeline(desc, refusal).is_valid(), refusal, "device_feature::eDepthBounds"));

		if (caps().supportsDepthBounds)
		{
			desc.layout = layout;
			rhi::error granted{};
			EXPECT_FALSE(dev().create_graphics_pipeline(desc, granted).is_valid()) << "this pipeline has no stages, so nothing here should have produced one";
			EXPECT_NE(granted.code, rhi::error_code::eUnsupportedFeature) << "the device that declared depth bounds refused them: " << test::describe(granted);
		}

		EXPECT_TRUE(test::ok(dev().destroy(layout, {}, &error), error));
		EXPECT_TRUE(test::ok(undeclared().destroy(undeclaredLayout, {}, &error), error));
	}

	TEST_P(granted_feature_test, AnUndeclaredDeviceRefusesBlendStatesThatDifferAcrossTargets)
	{
		rhi::error error{};
		const rhi::pipeline_layout_handle undeclaredLayout = undeclared().create_pipeline_layout(rhi::pipeline_layout_desc{}, error);
		ASSERT_TRUE(test::ok(undeclaredLayout.is_valid(), error));
		const rhi::pipeline_layout_handle layout = dev().create_pipeline_layout(rhi::pipeline_layout_desc{}, error);
		ASSERT_TRUE(test::ok(layout.is_valid(), error));

		const rhi::vertex_input_desc vertexInput{};

		rhi::graphics_pipeline_desc differing = two_target_pipeline(undeclaredLayout, vertexInput);
		differing.blend.attachments.at(0)	  = alpha_blend();
		differing.blend.attachmentCount		  = 2;

		// Slots past attachmentCount have blending off so one blending slot over two targets differs too.
		rhi::graphics_pipeline_desc defaulted = two_target_pipeline(undeclaredLayout, vertexInput);
		defaulted.blend.attachments.at(0)	  = alpha_blend();
		defaulted.blend.attachmentCount		  = 1;

		rhi::graphics_pipeline_desc masked			  = two_target_pipeline(undeclaredLayout, vertexInput);
		masked.blend.attachments.at(1).colorWriteMask = rhi::flags<rhi::color_write>(rhi::color_write::eR);
		masked.blend.attachmentCount				  = 2;

		for (const rhi::graphics_pipeline_desc * independent : { &differing, &defaulted, &masked })
		{
			rhi::error refusal{};
			EXPECT_TRUE(ungranted(undeclared().create_graphics_pipeline(*independent, refusal).is_valid(), refusal, "device_feature::eIndependentBlend"));
		}

		rhi::graphics_pipeline_desc matching = two_target_pipeline(undeclaredLayout, vertexInput);
		matching.blend.attachments.at(0)	 = alpha_blend();
		matching.blend.attachments.at(1)	 = alpha_blend();
		matching.blend.attachmentCount		 = 2;

		rhi::graphics_pipeline_desc unlisted = two_target_pipeline(undeclaredLayout, vertexInput);

		for (const rhi::graphics_pipeline_desc * uniform : { &matching, &unlisted })
		{
			rhi::error other{};
			EXPECT_FALSE(undeclared().create_graphics_pipeline(*uniform, other).is_valid())
				<< "this pipeline has no stages, so nothing here should have produced one";
			EXPECT_NE(other.code, rhi::error_code::eUnsupportedFeature) << "every target blends alike, so no feature is needed: " << test::describe(other);
		}

		if (caps().supportsIndependentBlend)
		{
			differing.layout = layout;
			rhi::error granted{};
			EXPECT_FALSE(dev().create_graphics_pipeline(differing, granted).is_valid())
				<< "this pipeline has no stages, so nothing here should have produced one";
			EXPECT_NE(granted.code, rhi::error_code::eUnsupportedFeature)
				<< "the device that declared independent blend refused it: " << test::describe(granted);
		}

		EXPECT_TRUE(test::ok(dev().destroy(layout, {}, &error), error));
		EXPECT_TRUE(test::ok(undeclared().destroy(undeclaredLayout, {}, &error), error));
	}

	TEST_P(granted_feature_test, AListBuiltFromHandMadeBlocksRefusesOptionalFeaturesRatherThanCrashing)
	{
		test::recording recording(dev());
		ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));

		void * const impl							= rhi::detail_rhi::facade_builder::impl_of(recording.list());
		const rhi::command_list_blocks * const real = rhi::detail_rhi::facade_builder::blocks_of(dev())->command_list(impl);
		ASSERT_NE(real, nullptr);

		rhi::command_list_blocks handMade{};
		handMade.render		   = real->render;
		handMade.query		   = real->query;
		rhi::command_list list = rhi::detail_rhi::facade_builder::make_command_list(impl, &handMade);

		const rhi::rendering_timestamp_writes writes
		{
			.pool =
				rhi::query_pool_handle{
					.index		= 1,
					.generation = 1,
				},
			.beginQuery = 0,
			.endQuery	= 1,
		};
		const rhi::begin_rendering_desc rendering
		{
			.width		= 64,
			.height		= 64,
			.layers		= 1,
			.timestamps = &writes,
		};

		rhi::error scopeRefusal{};
		EXPECT_TRUE(ungranted(list.begin_rendering(rendering, scopeRefusal), scopeRefusal, "device_feature::eTimestampQueries"));
		EXPECT_FALSE(list.begin_rendering(rendering)) << "the overload without an error opened the scope";

		rhi::error writeRefusal{};
		EXPECT_TRUE(ungranted(list.write_timestamp(writes.pool, 0, rhi::stage::eAllCommands, writeRefusal),
			writeRefusal,
			"device_feature::eTimestampQueries",
			handMade.query != nullptr));
		EXPECT_FALSE(list.write_timestamp(writes.pool, 0, rhi::stage::eAllCommands)) << "the overload without an error took the timestamp";

		EXPECT_TRUE(recording.end());
	}

	TEST_P(granted_feature_test, DeclaringYcbcrConversionAloneAlsoGrantsMultiPlanarFormats)
	{
		AZO_RHI_REQUIRE_CAP(caps().supportsSamplerYcbcrConversion && caps().supportsMultiPlanarFormats, "sampler Y'CbCr conversion");

		static constexpr azo::array ycbcrOnly{ rhi::device_feature::eSamplerYcbcrConversion };
		rhi::device_desc ycbcr	= make_device_desc();
		ycbcr.requiredFeatures	= {};
		ycbcr.preferredFeatures = ycbcrOnly;

		const test::device_harness converting(current_backend(), ycbcr);
		ASSERT_TRUE(converting.is_valid()) << test::describe(converting.get_error());

		const rhi::device_caps & granted = converting.get().get_caps();
		EXPECT_TRUE(granted.supportsSamplerYcbcrConversion);
		EXPECT_TRUE(granted.supportsMultiPlanarFormats) << "a Y'CbCr conversion was granted with no multi-planar format to convert";

		rhi::error error{};
		const rhi::texture_handle video =
			converting.get().create_texture(test::samples::sampled_texture_2d(test::samples::TextureDim, rhi::format::eG8B8R8Biplanar420UNorm), error);
		EXPECT_TRUE(test::ok(video.is_valid(), error)) << "the device that declared Y'CbCr conversion was refused the texture it converts";
		if (video.is_valid())
		{
			EXPECT_TRUE(test::ok(converting.get().destroy(video, {}, &error), error));
		}

		static constexpr azo::array planesOnly{ rhi::device_feature::eMultiPlanarFormats };
		rhi::device_desc planes	 = make_device_desc();
		planes.requiredFeatures	 = {};
		planes.preferredFeatures = planesOnly;

		const test::device_harness planar(current_backend(), planes);
		ASSERT_TRUE(planar.is_valid()) << test::describe(planar.get_error());
		EXPECT_TRUE(planar.get().get_caps().supportsMultiPlanarFormats);
		EXPECT_FALSE(planar.get().get_caps().supportsSamplerYcbcrConversion) << "the implication runs one way only";
	}

} // namespace
