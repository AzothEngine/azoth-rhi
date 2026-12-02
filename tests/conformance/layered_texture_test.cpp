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
#include "azoth/rhi/commands/command.hpp"
#include "azoth/rhi/commands/copy_types.hpp"
#include "azoth/rhi/commands/sync.hpp"
#include "azoth/rhi/core/resource_handles.hpp"
#include "azoth/rhi/core/result.hpp"
#include "azoth/rhi/device/device.hpp"
#include "azoth/rhi/resources/resources.hpp"
#include "azoth/core/stl/array.hpp"
#include "azoth/core/stl/vector.hpp"

#include "conformance/matchers.hpp"
#include "conformance/recording.hpp"
#include "conformance/samples.hpp"
#include "harness/backends.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint> // NOLINT
#include <cstring>

namespace rhi  = azo::rhi;
namespace test = azo::rhi::test;

namespace
{

	constexpr std::uint32_t Dim = 8;

	constexpr rhi::resource_state Discarded{ .use = rhi::resource_use::eDiscard };
	constexpr rhi::resource_state CopyDst
	{
		.use	= rhi::resource_use::eCopyDst,
		.stages = rhi::stage::eCopy,
	};
	constexpr rhi::resource_state CopySrc
	{
		.use	= rhi::resource_use::eCopySrc,
		.stages = rhi::stage::eCopy,
	};

	[[nodiscard]] rhi::texture_desc layered(const rhi::texture_type type, const std::uint32_t layers) AZO_NOEXCEPT
	{
		rhi::texture_desc desc = test::samples::sampled_texture_2d(Dim);
		desc.type			   = type;
		desc.height			   = type == rhi::texture_type::eTex1D ? 1 : Dim;
		desc.arrayLayers	   = layers;
		desc.usage |= rhi::texture_usage::eCopySrc;

		return desc;
	}

	class layered_texture_test : public test::backend_test
	{
	protected:
		void submit(test::recording & recording)
		{
			rhi::error error{};
			const rhi::timeline_handle done = dev().create_timeline(test::samples::timeline(), error);
			ASSERT_TRUE(test::ok(done.is_valid(), error));

			ASSERT_TRUE(test::ok(recording.end(), recording.get_error()));
			rhi::queue queue = dev().get_queue(rhi::queue_type::eGraphics);
			azo::array<const rhi::command_list *, 1> lists{ &recording.list() };
			const azo::array signals
			{
				rhi::timeline_point{
					.timeline = done,
					.value	  = 1,
				},
			};
			ASSERT_TRUE(test::ok(queue.submit(
									 {
										 .commandLists = lists,
										 .signals	   = signals,
										 .debugName	   = "layeredTexture",
									 },
									 error),
				error));
			ASSERT_TRUE(test::ok(queue.wait(done, 1, test::WaitTimeoutNanoseconds, error), error));
			EXPECT_TRUE(test::ok(dev().destroy(done, {}, &error), error));
		}

		// Writes a distinct byte into each layer and reads every layer back.
		void expect_layers_round_trip(const rhi::texture_desc & desc)
		{
			const std::uint64_t layerBytes = static_cast<std::uint64_t>(desc.width) * desc.height * 4u;
			const std::uint64_t totalBytes = layerBytes * desc.arrayLayers;

			rhi::error error{};
			const rhi::texture_handle texture = dev().create_texture(desc, error);
			ASSERT_TRUE(test::ok(texture.is_valid(), error));
			const rhi::buffer_handle seed = dev().create_buffer(test::samples::upload_buffer(totalBytes), error);
			ASSERT_TRUE(test::ok(seed.is_valid(), error));
			const rhi::buffer_handle readback = dev().create_buffer(test::samples::readback_buffer(totalBytes), error);
			ASSERT_TRUE(test::ok(readback.is_valid(), error));

			azo::vector<std::uint8_t> expected(totalBytes, 0);
			azo::vector<rhi::buffer_texture_copy> regions;
			for (std::uint32_t layer = 0; layer < desc.arrayLayers; ++layer)
			{
				std::memset(expected.data() + (layer * layerBytes), static_cast<int>(0x10u + layer), layerBytes);

				rhi::buffer_texture_copy region{};
				region.bufferOffset		 = layer * layerBytes;
				region.subresource.layer = layer;
				region.textureExtent	 = rhi::extent_3d{
					.width	= desc.width,
					.height = desc.height,
					.depth	= 1,
				};
				regions.push_back(region);
			}

			const bool mappable = !is_null_backend();
			if (mappable)
			{
				const rhi::mapped_memory mapped = dev().map(seed, rhi::map_desc{ .mode = rhi::map_mode::eWrite }, error);
				ASSERT_NE(mapped.data, nullptr) << test::describe(error);
				std::memcpy(mapped.data, expected.data(), expected.size());
				if (!mapped.coherent)
				{
					ASSERT_TRUE(test::ok(dev().flush_mapped_range(seed, 0, totalBytes, error), error));
				}

				AZO_DISCARD(dev().unmap(seed, error));
			}

			const auto whole = [&](const rhi::resource_state before, const rhi::resource_state after)
			{
				return rhi::texture_barrier{
					.texture = texture,
					.before	 = before,
					.after	 = after,
					.range	 = test::samples::whole_color_range(),
				};
			};

			{
				test::recording recording(dev());
				ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));
				const azo::array toCopyDst{ whole(Discarded, CopyDst) };
				ASSERT_TRUE(test::ok(recording.list().barriers(rhi::barrier_batch{ .textures = toCopyDst }, error), error));
				ASSERT_TRUE(test::ok(recording.list().copy_buffer_to_texture(texture, seed, regions, error), error));
				const azo::array toCopySrc{ whole(CopyDst, CopySrc) };
				ASSERT_TRUE(test::ok(recording.list().barriers(rhi::barrier_batch{ .textures = toCopySrc }, error), error));
				ASSERT_TRUE(test::ok(recording.list().copy_texture_to_buffer(readback, texture, regions, error), error));
				submit(recording);
			}

			if (mappable)
			{
				const rhi::mapped_memory mapped = dev().map(readback, rhi::map_desc{ .mode = rhi::map_mode::eRead }, error);
				ASSERT_NE(mapped.data, nullptr) << test::describe(error);
				if (!mapped.coherent)
				{
					ASSERT_TRUE(test::ok(dev().invalidate_mapped_range(readback, 0, totalBytes, error), error));
				}

				azo::vector<std::uint8_t> observed(totalBytes, 0);
				std::memcpy(observed.data(), mapped.data, observed.size());
				AZO_DISCARD(dev().unmap(readback, error));
				EXPECT_EQ(observed, expected) << "a layer did not hold the bytes written into it";
			}

			AZO_RHI_EXPECT_NO_VALIDATION_ERRORS(dev(), "a layered texture raised a validation error");

			EXPECT_TRUE(test::ok(dev().destroy(readback, {}, &error), error));
			EXPECT_TRUE(test::ok(dev().destroy(seed, {}, &error), error));
			EXPECT_TRUE(test::ok(dev().destroy(texture, {}, &error), error));
		}
	};

	AZO_RHI_BACKEND_SUITE(layered_texture_test);

	TEST_P(layered_texture_test, ALayered2DTextureIsAnArray)
	{
		expect_layers_round_trip(layered(rhi::texture_type::eTex2D, 3));
	}

	TEST_P(layered_texture_test, ALayered1DTextureIsAnArray)
	{
		expect_layers_round_trip(layered(rhi::texture_type::eTex1D, 3));
	}

	TEST_P(layered_texture_test, ACubeTextureHoldsSixFaces)
	{
		expect_layers_round_trip(layered(rhi::texture_type::eTexCube, 6));
	}

	TEST_P(layered_texture_test, ACubeTextureWithTwelveLayersIsACubeArray)
	{
		expect_layers_round_trip(layered(rhi::texture_type::eTexCube, 12));
	}

} // namespace
