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

#include "azoth/rhi/commands/command.hpp"
#include "azoth/rhi/commands/sync.hpp"
#include "azoth/rhi/core/resource_handles.hpp"
#include "azoth/rhi/core/result.hpp"
#include "azoth/rhi/device/device.hpp"
#include "azoth/rhi/native/null_native.hpp"
#include "azoth/rhi/resources/resources.hpp"
#include "azoth/core/stl/array.hpp"

#include "conformance/matchers.hpp"
#include "conformance/recording.hpp"
#include "conformance/samples.hpp"
#include "harness/backends.hpp"

#include <gtest/gtest.h>


namespace rhi  = azo::rhi;
namespace test = azo::rhi::test;

namespace
{

	class placed_texture_test : public test::backend_test
	{
	};

	AZO_RHI_BACKEND_SUITE(placed_texture_test);

	TEST_P(placed_texture_test, ATextureUsableOnlyForCopiesIsPlacedCleanly)
	{
		AZO_RHI_REQUIRE_CAP(caps().supportsPlacedResources || is_null_backend(), "placed resources");

		rhi::error error{};
		const rhi::heap_handle heap = dev().create_heap(test::samples::gpu_heap(), error);
		ASSERT_TRUE(test::ok(heap.is_valid(), error));

		rhi::texture_desc desc			  = test::samples::sampled_texture_2d();
		desc.usage						  = rhi::flags<rhi::texture_usage>(rhi::texture_usage::eCopySrc) | rhi::texture_usage::eCopyDst;
		const rhi::texture_handle texture = dev().create_placed_texture(
			rhi::placed_texture_desc{
				.texture = desc,
				.heap	 = heap,
				.offset	 = 0,
			},
			error);
		EXPECT_TRUE(test::ok(texture.is_valid(), error)) << "a copy-only placed texture was refused";
		AZO_RHI_EXPECT_NO_VALIDATION_ERRORS(dev(), "placing a copy-only texture raised a validation error");

		if (texture.is_valid())
		{
			EXPECT_TRUE(test::ok(dev().destroy(texture, {}, &error), error));
		}

		EXPECT_TRUE(test::ok(dev().destroy(heap, {}, &error), error));
	}

	TEST_P(placed_texture_test, APlacedResourceIsClearedAcrossItsWholeExtent)
	{
		AZO_RHI_REQUIRE_CAP(caps().supportsPlacedResources || is_null_backend(), "placed resources");

		rhi::error error{};
		const rhi::heap_handle heap = dev().create_heap(test::samples::gpu_heap(), error);
		ASSERT_TRUE(test::ok(heap.is_valid(), error));
		const rhi::heap_handle bufferHeap = dev().create_heap(test::samples::gpu_heap(), error);
		ASSERT_TRUE(test::ok(bufferHeap.is_valid(), error));

		rhi::texture_desc textureDesc = test::samples::color_target_2d();
		textureDesc.arrayLayers		  = 2;
		textureDesc.usage |= rhi::texture_usage::eCopyDst;
		const rhi::texture_handle texture = dev().create_placed_texture(
			rhi::placed_texture_desc{
				.texture = textureDesc,
				.heap	 = heap,
				.offset	 = 0,
			},
			error);
		ASSERT_TRUE(test::ok(texture.is_valid(), error));

		const rhi::buffer_handle buffer = dev().create_placed_buffer(
			rhi::placed_buffer_desc{
				.buffer = test::samples::storage_buffer(),
				.heap	= bufferHeap,
				.offset = 0,
			},
			error);
		ASSERT_TRUE(test::ok(buffer.is_valid(), error));

		{
			test::recording recording(dev());
			ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));
			constexpr rhi::resource_state CopyDst
			{
				.use	= rhi::resource_use::eCopyDst,
				.stages = rhi::stage::eCopy,
			};
			const azo::array textures
			{
				rhi::texture_barrier{
					.texture = texture,
					.before	 = { .use = rhi::resource_use::eDiscard },
					.after	 = CopyDst,
					.range	 = test::samples::whole_color_range(),
				},
			};

			const azo::array buffers
			{
				rhi::buffer_barrier{
					.buffer = buffer,
					.before = { .use = rhi::resource_use::eDiscard },
					.after	= CopyDst,
				},
			};
			ASSERT_TRUE(test::ok(recording.list().barriers(
									 rhi::barrier_batch{
										 .buffers  = buffers,
										 .textures = textures,
									 },
									 error),
				error));

			rhi::texture_subresource_range secondLayer{};
			secondLayer.baseLayer  = 1;
			secondLayer.layerCount = 1;
			const azo::array ranges{ secondLayer };
			rhi::error callError{};
			EXPECT_TRUE(test::ok(recording.list().clear_texture(texture, rhi::clear_color{}, ranges, callError), callError))
				<< "a clear of the second layer of a placed texture was refused";
			EXPECT_TRUE(test::ok(recording.list().clear_buffer(buffer, 0, test::samples::BufferSize, 0u, callError), callError))
				<< "a clear of a whole placed buffer was refused";
			ASSERT_TRUE(test::ok(recording.end(), recording.get_error()));
		}

		AZO_RHI_EXPECT_NO_VALIDATION_ERRORS(dev(), "clearing placed resources raised a validation error");

		EXPECT_TRUE(test::ok(dev().destroy(buffer, {}, &error), error));
		EXPECT_TRUE(test::ok(dev().destroy(texture, {}, &error), error));
		EXPECT_TRUE(test::ok(dev().destroy(bufferHeap, {}, &error), error));
		EXPECT_TRUE(test::ok(dev().destroy(heap, {}, &error), error));
	}

	TEST_P(placed_texture_test, AnAdoptedResourceIsClearedAcrossItsWholeExtent)
	{
		if (!is_null_backend())
		{
			GTEST_SKIP() << "adopting needs a native object, which only the Null backend can make from nothing";
		}

		rhi::texture_desc textureDesc = test::samples::color_target_2d();
		textureDesc.arrayLayers		  = 2;
		textureDesc.usage |= rhi::texture_usage::eCopyDst;

		rhi::error error{};
		const rhi::texture_handle texture = dev().adopt_texture(rhi::native_texture<rhi::null_api>{}, rhi::adopted_texture_desc{ .desc = textureDesc }, error);
		ASSERT_TRUE(test::ok(texture.is_valid(), error));
		const rhi::buffer_handle buffer =
			dev().adopt_buffer(rhi::native_buffer<rhi::null_api>{}, rhi::adopted_buffer_desc{ .desc = test::samples::storage_buffer() }, error);
		ASSERT_TRUE(test::ok(buffer.is_valid(), error));

		{
			test::recording recording(dev());
			ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));

			rhi::texture_subresource_range secondLayer{};
			secondLayer.baseLayer  = 1;
			secondLayer.layerCount = 1;
			const azo::array ranges{ secondLayer };
			rhi::error callError{};
			EXPECT_TRUE(test::ok(recording.list().clear_texture(texture, rhi::clear_color{}, ranges, callError), callError))
				<< "a clear of the second layer of an adopted texture was refused";
			EXPECT_TRUE(test::ok(recording.list().clear_buffer(buffer, 0, test::samples::BufferSize, 0u, callError), callError))
				<< "a clear of a whole adopted buffer was refused";
			ASSERT_TRUE(test::ok(recording.end(), recording.get_error()));
		}

		EXPECT_TRUE(test::ok(dev().destroy(buffer, {}, &error), error));
		EXPECT_TRUE(test::ok(dev().destroy(texture, {}, &error), error));
	}

} // namespace
