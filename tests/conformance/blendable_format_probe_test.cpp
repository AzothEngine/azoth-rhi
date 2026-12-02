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
#include "azoth/rhi/core/resource_handles.hpp"
#include "azoth/rhi/core/result.hpp"
#include "azoth/rhi/device/api_tags.hpp"
#include "azoth/rhi/device/device.hpp"
#include "azoth/rhi/resources/descriptors.hpp"
#include "azoth/rhi/resources/pipeline.hpp"
#include "azoth/core/stl/array.hpp"

#include "conformance/matchers.hpp"
#include "harness/backends.hpp"

#include <gtest/gtest.h>

#include <string_view>
#include <utility>

namespace rhi  = azo::rhi;
namespace test = azo::rhi::test;

namespace
{

	class blendable_format_probe : public test::backend_test
	{
	};

	AZO_RHI_BACKEND_SUITE(blendable_format_probe);

	constexpr std::string_view Source = R"(
		#include <metal_stdlib>
		using namespace metal;
		vertex float4 vertexMain() { return float4(0.0, 0.0, 0.0, 1.0); }
		fragment float4 fragmentMain() { return float4(1.0, 0.0, 0.0, 1.0); }
	)";

	[[nodiscard]] bool blend_pipeline_builds(rhi::device device, const rhi::format format, rhi::error & error)
	{
		rhi::pipeline_layout_handle layout = device.create_pipeline_layout(rhi::pipeline_layout_desc{ .debugName = "azoth.rhi.probe.layout" }, error);
		if (!layout.is_valid())
		{
			return false;
		}

		rhi::shader_binary vertex{};
		vertex.stage	  = rhi::shader_stage::eVertex;
		vertex.format	  = rhi::shader_binary_format::eBackendNative;
		vertex.isSource	  = true;
		vertex.entryPoint = "vertexMain";
		vertex.data		  = Source.data();
		vertex.size		  = Source.size();

		rhi::shader_binary fragment = vertex;
		fragment.stage				= rhi::shader_stage::eFragment;
		fragment.entryPoint			= "fragmentMain";

		const azo::array shaders{ vertex, fragment };
		const rhi::vertex_input_desc vertexInput{};

		rhi::graphics_pipeline_desc desc{};
		desc.layout										 = layout;
		desc.vertexInput								 = &vertexInput;
		desc.shaders									 = shaders;
		desc.renderTarget.colorFormats.at(0)			 = format;
		desc.renderTarget.colorFormatCount				 = 1;
		desc.blend.attachmentCount						 = 1;
		desc.blend.attachments.at(0).blendEnable		 = true;
		desc.blend.attachments.at(0).srcColorBlendFactor = rhi::blend_factor::eSrcAlpha;
		desc.blend.attachments.at(0).dstColorBlendFactor = rhi::blend_factor::eOneMinusSrcAlpha;
		desc.debugName									 = "azoth.rhi.probe.blend";

		const rhi::graphics_pipeline_handle pipeline = device.create_graphics_pipeline(desc, error);
		const bool built							 = pipeline.is_valid();

		if (built)
		{
			AZO_DISCARD(device.destroy(pipeline));
		}

		AZO_DISCARD(device.destroy(layout));

		return built;
	}

	TEST_P(blendable_format_probe, ABlendingPipelineIsBuiltExactlyWhenTheFormatIsAdvertisedAsBlendable)
	{
		if (caps().apiId != rhi::metal_api::Id && caps().apiId != rhi::metal4_api::Id)
		{
			GTEST_SKIP() << "this probe compiles MSL source, so it only runs on the Metal backends";
		}

		rhi::device_desc unguarded = test::default_device_desc();
		unguarded.validation	   = rhi::validation_mode::eOff;

		const test::device_harness driver{ current_backend(), unguarded };
		ASSERT_TRUE(test::ok(driver.is_valid(), driver.get_error()))
			<< "no unvalidated device, so the answer below would come from the decorator rather than from Metal";

		rhi::error control{};
		ASSERT_TRUE(test::ok(blend_pipeline_builds(driver.get(), rhi::format::eRGBA8UNorm, control), control))
			<< "blending was refused on a format with required blend support";

		constexpr azo::array probed{ rhi::format::eRGB9E5Float, rhi::format::eR32UInt, rhi::format::eBC7UNorm };
		for (const rhi::format format : probed)
		{
			const rhi::format_support support = driver.get().get_format_support(format);

			rhi::error error{};
			const bool built = blend_pipeline_builds(driver.get(), format, error);

			EXPECT_EQ(built, support.blendable) << "format " << static_cast<int>(std::to_underlying(format))
												<< ": get_format_support says blendable=" << support.blendable
												<< " but building a blending pipeline on it returned " << built << ": " << test::describe(error);
		}
	}

} // namespace
