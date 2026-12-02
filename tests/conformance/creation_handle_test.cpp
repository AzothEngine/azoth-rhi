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

#include "azoth/base/pp/noexcept.hpp"
#include "azoth/rhi/core/resource_handles.hpp"
#include "azoth/rhi/core/result.hpp"
#include "azoth/rhi/device/device.hpp"
#include "azoth/rhi/resources/descriptors.hpp"
#include "azoth/rhi/resources/pipeline.hpp"
#include "azoth/rhi/resources/resources.hpp"
#include "azoth/core/stl/array.hpp"
#include "azoth/core/stl/vector.hpp"

#include "conformance/samples.hpp"
#include "harness/backends.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <string>

namespace rhi  = azo::rhi;
namespace test = azo::rhi::test;

namespace
{

	class creation_handle_test : public test::backend_test
	{
	};

	AZO_RHI_BACKEND_SUITE(creation_handle_test);

	constexpr std::uint32_t UnissuedIndex	   = 9999;
	constexpr std::uint32_t UnissuedGeneration = 7;

	template <class HandleT>
	[[nodiscard]] constexpr HandleT unissued() AZO_NOEXCEPT
	{
		return HandleT{
			.index		= UnissuedIndex,
			.generation = UnissuedGeneration,
		};
	}

	TEST_P(creation_handle_test, EveryCreationCallRejectsAHandleTheDeviceNeverIssued)
	{
		AZO_RHI_REQUIRE_HANDLE_VALIDATION();

		rhi::device device = dev();
		rhi::error error{};

		azo::vector<std::string> accepted;
		const auto check = [&accepted](const char * call, const bool wasAccepted)
		{
			if (wasAccepted)
			{
				accepted.emplace_back(call);
			}
		};

		check("create_texture_view(texture)", device.create_texture_view(unissued<rhi::texture_handle>(), test::samples::full_texture_view(), error).is_valid());

		rhi::placed_buffer_desc placedBuffer{};
		placedBuffer.buffer = test::samples::storage_buffer();
		placedBuffer.heap	= unissued<rhi::heap_handle>();
		check("create_placed_buffer(desc.heap)", device.create_placed_buffer(placedBuffer, error).is_valid());

		rhi::placed_texture_desc placedTexture{};
		placedTexture.texture = test::samples::sampled_texture_2d();
		placedTexture.heap	  = unissued<rhi::heap_handle>();
		check("create_placed_texture(desc.heap)", device.create_placed_texture(placedTexture, error).is_valid());

		const azo::array unissuedSets{ unissued<rhi::descriptor_set_layout_handle>() };
		rhi::pipeline_layout_desc pipelineLayout{};
		pipelineLayout.sets = unissuedSets;
		check("create_pipeline_layout(desc.sets)", device.create_pipeline_layout(pipelineLayout, error).is_valid());

		rhi::compute_pipeline_desc computePipeline{};
		computePipeline.layout = unissued<rhi::pipeline_layout_handle>();
		check("create_compute_pipeline(desc.layout)", device.create_compute_pipeline(computePipeline, error).is_valid());

		azo::array<rhi::shader_binary, 1> shaders{};
		shaders.at(0).stage = rhi::shader_stage::eVertex;

		rhi::graphics_pipeline_desc graphicsPipeline{};
		graphicsPipeline.layout	 = unissued<rhi::pipeline_layout_handle>();
		graphicsPipeline.shaders = shaders;
		check("create_graphics_pipeline(desc.layout)", device.create_graphics_pipeline(graphicsPipeline, error).is_valid());

		rhi::acceleration_structure_desc accelerationStructure{};
		accelerationStructure.storage = unissued<rhi::buffer_handle>();
		accelerationStructure.size	  = test::samples::BufferSize;
		check("create_acceleration_structure(desc.storage)", device.create_acceleration_structure(accelerationStructure, error).is_valid());

		rhi::descriptor_arena arena = device.create_descriptor_arena(test::samples::descriptor_arena(), error);
		if (arena.is_valid())
		{
			rhi::descriptor_set_alloc_desc allocation{};
			allocation.layout = unissued<rhi::descriptor_set_layout_handle>();
			check("descriptor_arena::allocate(desc.layout)", arena.allocate(allocation, error).is_valid());
		}

		std::string report;
		for (const std::string & call : accepted)
		{
			report += "\n  ";
			report += call;
		}

		EXPECT_TRUE(accepted.empty()) << accepted.size() << " creation calls accepted a handle this device never issued:" << report;
	}

} // namespace
