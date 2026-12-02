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

#include "azoth/rhi/builders/descriptor_builders.hpp"
#include "azoth/rhi/commands/sync.hpp"
#include "azoth/rhi/core/flags.hpp"
#include "azoth/rhi/core/resource_handles.hpp"
#include "azoth/rhi/resources/descriptors.hpp"
#include "azoth/core/stl/array.hpp"

#include "harness/spans.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint> // NOLINT
#include <iterator>
#include <limits>

namespace rhi  = azo::rhi;
namespace test = azo::rhi::test;

namespace
{

	TEST(DescriptorBindingBuilder, DefaultsToASingleUniformBufferVisibleEverywhere)
	{
		constexpr rhi::descriptor_binding binding = rhi::descriptor_binding_builder{}.build();

		static_assert(binding.binding == 0);
		static_assert(binding.type == rhi::descriptor_type::eUniformBuffer);
		static_assert(binding.count == 1);
		static_assert(binding.flags.empty());

		EXPECT_TRUE(binding.stages.contains(rhi::shader_stage::eVertex));
		EXPECT_TRUE(binding.stages.contains(rhi::shader_stage::eFragment));
	}

	TEST(DescriptorBindingBuilder, CarriesSlotTypeCountAndVisibility)
	{
		const rhi::descriptor_binding binding = rhi::descriptor_binding_builder{}
													.binding(3)
													.type(rhi::descriptor_type::eTextureSRV)
													.count(64)
													.stages(rhi::flags<rhi::shader_stage>(rhi::shader_stage::eFragment) | rhi::shader_stage::eCompute)
													.build();

		EXPECT_EQ(binding.binding, 3u);
		EXPECT_EQ(binding.type, rhi::descriptor_type::eTextureSRV);
		EXPECT_EQ(binding.count, 64u);
		EXPECT_TRUE(binding.stages.contains(rhi::shader_stage::eFragment));
		EXPECT_FALSE(binding.stages.contains(rhi::shader_stage::eVertex));
	}

	TEST(DescriptorBindingBuilder, FlagsReplacesWhileAddFlagAccumulates)
	{
		const rhi::descriptor_binding replaced =
			rhi::descriptor_binding_builder{}.flags(rhi::descriptor_binding_flag::eBindless).flags(rhi::descriptor_binding_flag::ePartiallyBound).build();
		EXPECT_FALSE(replaced.flags.contains(rhi::descriptor_binding_flag::eBindless));
		EXPECT_TRUE(replaced.flags.contains(rhi::descriptor_binding_flag::ePartiallyBound));

		const rhi::descriptor_binding accumulated = rhi::descriptor_binding_builder{}
														.add_flag(rhi::descriptor_binding_flag::eBindless)
														.add_flag(rhi::descriptor_binding_flag::ePartiallyBound)
														.add_flag(rhi::descriptor_binding_flag::eUpdateAfterBind)
														.build();
		EXPECT_TRUE(accumulated.flags.contains(rhi::descriptor_binding_flag::eBindless));
		EXPECT_TRUE(accumulated.flags.contains(rhi::descriptor_binding_flag::ePartiallyBound));
		EXPECT_TRUE(accumulated.flags.contains(rhi::descriptor_binding_flag::eUpdateAfterBind));
	}

	TEST(DescriptorSetLayoutBuilder, StartsEmpty)
	{
		const rhi::descriptor_set_layout_builder builder;
		const rhi::descriptor_set_layout_desc desc = builder.build();

		EXPECT_TRUE(desc.bindings.empty());
		EXPECT_EQ(desc.debugName, nullptr);
	}

	TEST(DescriptorSetLayoutBuilder, AccumulatesBindingsInTheOrderTheyWereAdded)
	{
		rhi::descriptor_set_layout_builder builder;
		builder.binding(rhi::descriptor_binding_builder{}.binding(0).type(rhi::descriptor_type::eUniformBuffer).build())
			.binding(rhi::descriptor_binding_builder{}.binding(1).type(rhi::descriptor_type::eTextureSRV).build())
			.binding(rhi::descriptor_binding_builder{}.binding(2).type(rhi::descriptor_type::eSampler).build());

		const rhi::descriptor_set_layout_desc desc = builder.build();

		ASSERT_EQ(desc.bindings.size(), 3u);
		EXPECT_EQ(test::at(desc.bindings, 0).type, rhi::descriptor_type::eUniformBuffer);
		EXPECT_EQ(test::at(desc.bindings, 1).type, rhi::descriptor_type::eTextureSRV);
		EXPECT_EQ(test::at(desc.bindings, 2).type, rhi::descriptor_type::eSampler);
	}

	TEST(DescriptorSetLayoutBuilder, TakesABatchOfBindingsAndCopiesThem)
	{
		rhi::descriptor_set_layout_builder builder;
		{
			const azo::array bindings{ rhi::descriptor_binding_builder{}.binding(0).build(), rhi::descriptor_binding_builder{}.binding(1).build() };
			builder.bindings(bindings);
		}

		const rhi::descriptor_set_layout_desc desc = builder.build();
		ASSERT_EQ(desc.bindings.size(), 2u);
		EXPECT_EQ(test::at(desc.bindings, 0).binding, 0u);
		EXPECT_EQ(test::at(desc.bindings, 1).binding, 1u);
	}

	TEST(DescriptorSetLayoutBuilder, ClearBindingsEmptiesTheLayoutForReuse)
	{
		rhi::descriptor_set_layout_builder builder;
		builder.binding(rhi::descriptor_binding_builder{}.binding(0).build()).clear_bindings().binding(rhi::descriptor_binding_builder{}.binding(9).build());

		const rhi::descriptor_set_layout_desc desc = builder.build();
		ASSERT_EQ(desc.bindings.size(), 1u);
		EXPECT_EQ(test::at(desc.bindings, 0).binding, 9u);
	}

	TEST(DescriptorSetLayoutBuilder, BindingSpanPointsIntoStorageTheBuilderOwns)
	{
		rhi::descriptor_set_layout_builder builder;
		for (std::uint32_t slot = 0; slot < 32; ++slot)
		{
			builder.binding(rhi::descriptor_binding_builder{}.binding(slot).build());
		}

		const rhi::descriptor_set_layout_desc desc = builder.build();
		ASSERT_EQ(desc.bindings.size(), 32u);
		for (std::uint32_t slot = 0; slot < 32; ++slot)
		{
			EXPECT_EQ(test::at(desc.bindings, slot).binding, slot);
		}
	}

	TEST(PipelineLayoutBuilder, StartsWithNoSetsAndNoPushConstants)
	{
		const rhi::pipeline_layout_builder builder;
		const rhi::pipeline_layout_desc desc = builder.build();

		EXPECT_TRUE(desc.sets.empty());
		EXPECT_TRUE(desc.pushConstants.empty());
	}

	TEST(PipelineLayoutBuilder, KeepsSetOrderBecauseTheIndexIsTheBindingSlot)
	{
		constexpr rhi::descriptor_set_layout_handle first
		{
			.index		= 1,
			.generation = 1,
		};

		constexpr rhi::descriptor_set_layout_handle second
		{
			.index		= 2,
			.generation = 1,
		};

		constexpr rhi::descriptor_set_layout_handle third
		{
			.index		= 3,
			.generation = 1,
		};

		rhi::pipeline_layout_builder builder;
		builder.set(first).set(second).set(third);

		const rhi::pipeline_layout_desc desc = builder.build();
		ASSERT_EQ(desc.sets.size(), 3u);
		const azo::array expected{ first, second, third };
		const auto disagreement = std::ranges::mismatch(desc.sets, expected);
		EXPECT_EQ(disagreement.in1, desc.sets.end()) << "the sets differ at " << std::ranges::distance(desc.sets.begin(), disagreement.in1);
	}

	TEST(PipelineLayoutBuilder, TakesPushConstantsEitherAsARangeOrAsItsParts)
	{
		rhi::pipeline_layout_builder builder;
		builder
			.push_constant(rhi::push_constant_range{
				.stages = rhi::shader_stage::eVertex,
				.offset = 0,
				.size	= 16,
			})
			.push_constant(rhi::shader_stage::eFragment, 16, 32);

		const rhi::pipeline_layout_desc desc = builder.build();
		ASSERT_EQ(desc.pushConstants.size(), 2u);

		EXPECT_TRUE(test::at(desc.pushConstants, 0).stages.contains(rhi::shader_stage::eVertex));
		EXPECT_EQ(test::at(desc.pushConstants, 0).size, 16u);

		EXPECT_TRUE(test::at(desc.pushConstants, 1).stages.contains(rhi::shader_stage::eFragment));
		EXPECT_EQ(test::at(desc.pushConstants, 1).offset, 16u);
		EXPECT_EQ(test::at(desc.pushConstants, 1).size, 32u);
	}

	TEST(PipelineLayoutBuilder, ClearsSetsAndPushConstantsIndependently)
	{
		constexpr rhi::descriptor_set_layout_handle layout
		{
			.index		= 1,
			.generation = 1,
		};

		rhi::pipeline_layout_builder builder;
		builder.set(layout).push_constant(rhi::shader_stage::eAll, 0, 4).clear_sets();

		const rhi::pipeline_layout_desc afterClearSets = builder.build();
		EXPECT_TRUE(afterClearSets.sets.empty());
		EXPECT_EQ(afterClearSets.pushConstants.size(), 1u) << "clearing the sets also dropped the push constants";

		builder.clear_push_constants();
		EXPECT_TRUE(builder.build().pushConstants.empty());
	}

	TEST(DescriptorArenaBuilder, DefaultsToAFrameTransientShaderVisibleArena)
	{
		const rhi::descriptor_arena_desc desc = rhi::descriptor_arena_builder{}.build();

		EXPECT_EQ(desc.type, rhi::descriptor_arena_type::eFrameTransient);
		EXPECT_TRUE(desc.shaderVisible);
		EXPECT_EQ(desc.maxSets, 0u);
		EXPECT_EQ(desc.maxDescriptors, 0u);
	}

	TEST(DescriptorArenaBuilder, TypeShorthandsMatchTheEnumeratorsTheyName)
	{
		EXPECT_EQ(rhi::descriptor_arena_builder{}.persistent().build().type, rhi::descriptor_arena_type::ePersistent);
		EXPECT_EQ(rhi::descriptor_arena_builder{}.persistent().frame_transient().build().type, rhi::descriptor_arena_type::eFrameTransient);

		const rhi::descriptor_arena_desc sized = rhi::descriptor_arena_builder{}.max_sets(8).max_descriptors(256).shader_visible(false).build();
		EXPECT_EQ(sized.maxSets, 8u);
		EXPECT_EQ(sized.maxDescriptors, 256u);
		EXPECT_FALSE(sized.shaderVisible);
	}

	TEST(DescriptorSetAllocBuilder, CarriesTheLayoutAndTheVariableCount)
	{
		constexpr rhi::descriptor_set_layout_handle layout
		{
			.index		= 5,
			.generation = 2,
		};

		const rhi::descriptor_set_alloc_desc desc = rhi::descriptor_set_alloc_builder{}.layout(layout).variable_descriptor_count(1024).build();

		EXPECT_EQ(desc.layout, layout);
		EXPECT_EQ(desc.variableDescriptorCount, 1024u);
	}

	TEST(DescriptorWriteBuilders, DefaultTheRangeToTheWholeBufferAndTheLayoutToShaderReadOnly)
	{
		constexpr rhi::descriptor_write_buffer buffer = rhi::descriptor_write_buffer_builder{}.build();
		static_assert(buffer.range == std::numeric_limits<std::uint64_t>::max());
		static_assert(buffer.offset == 0);
		static_assert(buffer.type == rhi::descriptor_type::eUniformBuffer);

		constexpr rhi::descriptor_write_texture texture = rhi::descriptor_write_texture_builder{}.build();
		static_assert(texture.expectedUse == rhi::resource_use::eSampledRead);
		static_assert(texture.type == rhi::descriptor_type::eTextureSRV);

		SUCCEED();
	}

	TEST(DescriptorWriteBuilders, TakeTheBindingAndTheArrayIndexTogether)
	{
		constexpr rhi::descriptor_set_handle set
		{
			.index		= 1,
			.generation = 1,
		};

		constexpr rhi::buffer_handle buffer
		{
			.index		= 2,
			.generation = 1,
		};

		const rhi::descriptor_write_buffer write =
			rhi::descriptor_write_buffer_builder{}.set(set).binding(4, 17).type(rhi::descriptor_type::eStorageBuffer).buffer(buffer).range(64, 128).build();

		EXPECT_EQ(write.set, set);
		EXPECT_EQ(write.binding, 4u);
		EXPECT_EQ(write.arrayIndex, 17u);
		EXPECT_EQ(write.type, rhi::descriptor_type::eStorageBuffer);
		EXPECT_EQ(write.buffer, buffer);
		EXPECT_EQ(write.offset, 64u);
		EXPECT_EQ(write.range, 128u);
	}

	TEST(DescriptorWriteBuilders, CarryAViewAndASamplerTogetherForCombinedBindings)
	{
		constexpr rhi::texture_view_handle view
		{
			.index		= 3,
			.generation = 1,
		};

		constexpr rhi::sampler_handle sampler
		{
			.index		= 4,
			.generation = 1,
		};

		const rhi::descriptor_write_texture write = rhi::descriptor_write_texture_builder{}
														.view(view)
														.sampler(sampler)
														.expected_use(rhi::resource_use::eStorageWrite)
														.type(rhi::descriptor_type::eTextureUAV)
														.build();

		EXPECT_EQ(write.view, view);
		EXPECT_EQ(write.sampler, sampler);
		EXPECT_EQ(write.expectedUse, rhi::resource_use::eStorageWrite);
		EXPECT_EQ(write.type, rhi::descriptor_type::eTextureUAV);

		const rhi::descriptor_write_sampler samplerOnly = rhi::descriptor_write_sampler_builder{}.binding(2).sampler(sampler).build();
		EXPECT_EQ(samplerOnly.binding, 2u);
		EXPECT_EQ(samplerOnly.sampler, sampler);
	}

} // namespace
