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

#include "azoth/rhi/builders/resource_builders.hpp"
#include "azoth/rhi/core/enums.hpp"
#include "azoth/rhi/core/flags.hpp"
#include "azoth/rhi/core/resource_handles.hpp"
#include "azoth/rhi/resources/resources.hpp"

#include <gtest/gtest.h>

#include <cstdint> // NOLINT
#include <limits>
#include <string>

namespace rhi = azo::rhi;

namespace
{

	TEST(BufferBuilder, DefaultsToAnEmptyDescRatherThanAUsableOne)
	{
		const rhi::buffer_builder builder{};
		const rhi::buffer_desc desc = builder.build();

		EXPECT_EQ(desc.size, 0u);
		EXPECT_EQ(desc.stride, 0u);
		EXPECT_TRUE(desc.usage.empty());
		EXPECT_EQ(desc.memory, rhi::memory_usage::eGpuOnly);
		EXPECT_FALSE(desc.allowAliasing);
		EXPECT_FALSE(desc.allowSparseBinding);
		EXPECT_EQ(desc.debugName, nullptr);
	}

	TEST(BufferBuilder, ChainsEveryFieldOntoTheDesc)
	{
		const rhi::buffer_desc desc = rhi::buffer_builder{}
										  .size(4096)
										  .stride(16)
										  .usage(rhi::flags<rhi::buffer_usage>(rhi::buffer_usage::eVertex) | rhi::buffer_usage::eCopyDst)
										  .cpu_upload()
										  .aliasing()
										  .sparse_binding()
										  .build();

		EXPECT_EQ(desc.size, 4096u);
		EXPECT_EQ(desc.stride, 16u);
		EXPECT_TRUE(desc.usage.contains(rhi::buffer_usage::eVertex));
		EXPECT_TRUE(desc.usage.contains(rhi::buffer_usage::eCopyDst));
		EXPECT_EQ(desc.memory, rhi::memory_usage::eCpuUpload);
		EXPECT_TRUE(desc.allowAliasing);
		EXPECT_TRUE(desc.allowSparseBinding);
	}

	TEST(BufferBuilder, UsageReplacesWhileAddUsageAccumulates)
	{
		const rhi::buffer_desc replaced = rhi::buffer_builder{}.usage(rhi::buffer_usage::eVertex).usage(rhi::buffer_usage::eIndex).build();
		EXPECT_FALSE(replaced.usage.contains(rhi::buffer_usage::eVertex));
		EXPECT_TRUE(replaced.usage.contains(rhi::buffer_usage::eIndex));

		const rhi::buffer_desc accumulated = rhi::buffer_builder{}.usage(rhi::buffer_usage::eVertex).add_usage(rhi::buffer_usage::eIndex).build();
		EXPECT_TRUE(accumulated.usage.contains(rhi::buffer_usage::eVertex));
		EXPECT_TRUE(accumulated.usage.contains(rhi::buffer_usage::eIndex));
	}

	TEST(BufferBuilder, AddUsageIsIdempotent)
	{
		const rhi::buffer_desc desc = rhi::buffer_builder{}.add_usage(rhi::buffer_usage::eStorage).add_usage(rhi::buffer_usage::eStorage).build();

		EXPECT_EQ(desc.usage, rhi::flags<rhi::buffer_usage>(rhi::buffer_usage::eStorage));
	}

	TEST(BufferBuilder, MemoryShorthandsMatchTheEnumeratorsTheyName)
	{
		EXPECT_EQ(rhi::buffer_builder{}.gpu_only().build().memory, rhi::memory_usage::eGpuOnly);
		EXPECT_EQ(rhi::buffer_builder{}.cpu_upload().build().memory, rhi::memory_usage::eCpuUpload);
		EXPECT_EQ(rhi::buffer_builder{}.cpu_readback().build().memory, rhi::memory_usage::eCpuReadback);

		EXPECT_EQ(rhi::buffer_builder{}.memory(rhi::memory_usage::eTransient).build().memory, rhi::memory_usage::eTransient);
	}

	TEST(BufferBuilder, DebugNamePointsIntoTheBuilderAndSurvivesUntilItIsModified)
	{
		rhi::buffer_builder builder;
		builder.size(64).debug_name("azoth.rhi.test.named");

		const rhi::buffer_desc first  = builder.build();
		const rhi::buffer_desc second = builder.build();

		ASSERT_NE(first.debugName, nullptr);
		EXPECT_STREQ(first.debugName, "azoth.rhi.test.named");
		EXPECT_EQ(first.debugName, second.debugName) << "two builds of an untouched builder handed back different storage";
	}

	TEST(BufferBuilder, AnEmptyDebugNameStaysNullRatherThanBecomingAnEmptyString)
	{
		EXPECT_EQ(rhi::buffer_builder{}.debug_name("").build().debugName, nullptr);
		EXPECT_NE(rhi::buffer_builder{}.debug_name("x").build().debugName, nullptr);
	}

	TEST(BufferBuilder, DebugNameAcceptsAViewThatIsNotNullTerminated)
	{
		const std::string source = "prefix.name.suffix";
		rhi::buffer_builder builder;
		const rhi::buffer_desc desc = builder.debug_name(std::string_view{ source }.substr(7, 4)).build();

		ASSERT_NE(desc.debugName, nullptr);
		EXPECT_STREQ(desc.debugName, "name");
	}

	TEST(TextureBuilder, DefaultsToAUsableTwoDimensionalShapeWithNoFormatOrUsage)
	{
		const rhi::texture_desc desc = rhi::texture_builder{}.build();

		EXPECT_EQ(desc.type, rhi::texture_type::eTex2D);
		EXPECT_EQ(desc.format, rhi::format::eUndefined);
		EXPECT_EQ(desc.width, 1u);
		EXPECT_EQ(desc.height, 1u);
		EXPECT_EQ(desc.depth, 1u);
		EXPECT_EQ(desc.mipLevels, 1u);
		EXPECT_EQ(desc.arrayLayers, 1u);
		EXPECT_EQ(desc.samples, rhi::sample_count::e1);
		EXPECT_TRUE(desc.usage.empty());
	}

	TEST(TextureBuilder, ExtentDefaultsTheDimensionsATwoDimensionalTextureDoesNotUse)
	{
		const rhi::texture_desc flat = rhi::texture_builder{}.extent(256).build();
		EXPECT_EQ(flat.width, 256u);
		EXPECT_EQ(flat.height, 1u);
		EXPECT_EQ(flat.depth, 1u);

		const rhi::texture_desc volume = rhi::texture_builder{}.type(rhi::texture_type::eTex3D).extent(32, 16, 8).build();
		EXPECT_EQ(volume.width, 32u);
		EXPECT_EQ(volume.height, 16u);
		EXPECT_EQ(volume.depth, 8u);
	}

	TEST(TextureBuilder, CarriesTheShapeAndUsageThroughToTheDesc)
	{
		const rhi::texture_desc desc = rhi::texture_builder{}
										   .type(rhi::texture_type::eTexCube)
										   .format(rhi::format::eRGBA16Float)
										   .extent(128, 128)
										   .mips(8)
										   .layers(6)
										   .samples(rhi::sample_count::e4)
										   .add_usage(rhi::texture_usage::eSampled)
										   .add_usage(rhi::texture_usage::eColorAttachment)
										   .memory(rhi::memory_usage::eGpuOnly)
										   .build();

		EXPECT_EQ(desc.type, rhi::texture_type::eTexCube);
		EXPECT_EQ(desc.format, rhi::format::eRGBA16Float);
		EXPECT_EQ(desc.mipLevels, 8u);
		EXPECT_EQ(desc.arrayLayers, 6u);
		EXPECT_EQ(desc.samples, rhi::sample_count::e4);
		EXPECT_TRUE(desc.usage.contains(rhi::texture_usage::eSampled));
		EXPECT_TRUE(desc.usage.contains(rhi::texture_usage::eColorAttachment));
	}

	TEST(MapBuilder, DefaultsToWritingTheWholeBuffer)
	{
		constexpr rhi::map_desc desc = rhi::map_builder{}.build();

		static_assert(desc.mode == rhi::map_mode::eWrite);
		static_assert(desc.offset == 0);
		static_assert(desc.size == std::numeric_limits<std::uint64_t>::max());

		SUCCEED();
	}

	TEST(MapBuilder, ModeShorthandsAndTheRangeSettersAgreeWithTheDesc)
	{
		EXPECT_EQ(rhi::map_builder{}.read().build().mode, rhi::map_mode::eRead);
		EXPECT_EQ(rhi::map_builder{}.write().build().mode, rhi::map_mode::eWrite);
		EXPECT_EQ(rhi::map_builder{}.read_write().build().mode, rhi::map_mode::eReadWrite);
		EXPECT_EQ(rhi::map_builder{}.mode(rhi::map_mode::eRead).build().mode, rhi::map_mode::eRead);

		const rhi::map_desc ranged = rhi::map_builder{}.offset(128).size(64).build();
		EXPECT_EQ(ranged.offset, 128u);
		EXPECT_EQ(ranged.size, 64u);

		EXPECT_EQ(rhi::map_builder{}.size(64).whole_buffer().build().size, std::numeric_limits<std::uint64_t>::max());
	}

	TEST(HeapBuilder, DefaultsToAGpuLocalHeapThatTakesBothResourceKinds)
	{
		const rhi::heap_desc desc = rhi::heap_builder{}.build();

		EXPECT_EQ(desc.type, rhi::heap_type::eGpuLocal);
		EXPECT_EQ(desc.size, 0u);
		EXPECT_EQ(desc.alignment, 0u);
		EXPECT_TRUE(desc.allowBuffers);
		EXPECT_TRUE(desc.allowTextures);
		EXPECT_FALSE(desc.allowAliasing);
	}

	TEST(HeapBuilder, NarrowsWhatAHeapWillAccept)
	{
		const rhi::heap_desc buffersOnly = rhi::heap_builder{}.size(1u << 20u).allow_textures(false).aliasing().build();

		EXPECT_EQ(buffersOnly.size, 1u << 20u);
		EXPECT_TRUE(buffersOnly.allowBuffers);
		EXPECT_FALSE(buffersOnly.allowTextures);
		EXPECT_TRUE(buffersOnly.allowAliasing);
	}

	TEST(PlacedBuilders, CarryTheResourceDescTheHeapAndTheOffset)
	{
		constexpr rhi::heap_handle heap
		{
			.index		= 4,
			.generation = 1,
		};

		const rhi::buffer_desc buffer			   = rhi::buffer_builder{}.size(512).add_usage(rhi::buffer_usage::eStorage).build();
		const rhi::placed_buffer_desc placedBuffer = rhi::placed_buffer_builder{}.buffer(buffer).heap(heap).offset(256).build();

		EXPECT_EQ(placedBuffer.heap, heap);
		EXPECT_EQ(placedBuffer.offset, 256u);
		EXPECT_EQ(placedBuffer.buffer.size, 512u);

		const rhi::texture_desc texture				 = rhi::texture_builder{}.format(rhi::format::eRGBA8UNorm).extent(64, 64).build();
		const rhi::placed_texture_desc placedTexture = rhi::placed_texture_builder{}.texture(texture).heap(heap).offset(1024).build();

		EXPECT_EQ(placedTexture.heap, heap);
		EXPECT_EQ(placedTexture.offset, 1024u);
		EXPECT_EQ(placedTexture.texture.width, 64u);
	}

	TEST(ResidencyPriorityBuilder, NamesOneResourceRatherThanBoth)
	{
		constexpr rhi::buffer_handle buffer
		{
			.index		= 1,
			.generation = 1,
		};

		constexpr rhi::texture_handle texture
		{
			.index		= 2,
			.generation = 1,
		};

		const rhi::residency_priority_desc asBuffer = rhi::residency_priority_builder{}.buffer(buffer).priority(rhi::residency_priority::eHigh).build();
		EXPECT_EQ(asBuffer.buffer, buffer);
		EXPECT_FALSE(asBuffer.texture.is_valid());
		EXPECT_EQ(asBuffer.priority, rhi::residency_priority::eHigh);

		const rhi::residency_priority_desc asTexture = rhi::residency_priority_builder{}.buffer(buffer).texture(texture).build();
		EXPECT_EQ(asTexture.texture, texture);
		EXPECT_FALSE(asTexture.buffer.is_valid()) << "naming a texture left the earlier buffer set as well";
		EXPECT_EQ(asTexture.priority, rhi::residency_priority::eNormal);
	}

} // namespace
