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
#include "azoth/rhi/commands/sync.hpp"
#include "azoth/rhi/core/flags.hpp"
#include "azoth/rhi/core/resource_handles.hpp"
#include "azoth/rhi/core/result.hpp"
#include "azoth/rhi/device/device.hpp"
#include "azoth/rhi/resources/descriptors.hpp"
#include "azoth/rhi/resources/resources.hpp"
#include "azoth/core/stl/array.hpp"

#include "conformance/matchers.hpp"
#include "conformance/recording.hpp"
#include "conformance/samples.hpp"
#include "harness/backends.hpp"

#include <gtest/gtest.h>

#include <cstdint> // NOLINT
#include <span>

namespace rhi  = azo::rhi;
namespace test = azo::rhi::test;

namespace
{

	class descriptor_test : public test::backend_test
	{
	};

	AZO_RHI_BACKEND_SUITE(descriptor_test);

	TEST_P(descriptor_test, CreatesAndDestroysASetLayout)
	{
		const test::samples::uniform_layout layout;

		rhi::error error{};
		const rhi::descriptor_set_layout_handle handle = dev().create_descriptor_set_layout(layout.desc(), error);

		ASSERT_TRUE(test::ok(handle.is_valid(), error));
		EXPECT_TRUE(test::ok(dev().destroy(handle, {}, &error), error));
	}

	TEST_P(descriptor_test, CreatesALayoutWithNoBindingsAtAll)
	{
		rhi::error error{};
		const rhi::descriptor_set_layout_handle handle =
			dev().create_descriptor_set_layout(rhi::descriptor_set_layout_desc{ .debugName = "azoth.rhi.test.emptySet" }, error);

		ASSERT_TRUE(test::ok(handle.is_valid(), error));
		EXPECT_TRUE(test::ok(dev().destroy(handle, {}, &error), error));
	}

	TEST_P(descriptor_test, CreatesALayoutCoveringTheDescriptorTypesTheBaselineUses)
	{
		const azo::array bindings
		{
			rhi::descriptor_binding{
				.binding = 0,
				.type	 = rhi::descriptor_type::eUniformBuffer,
				.count	 = 1,
			},
			rhi::descriptor_binding{
				.binding = 1,
				.type	 = rhi::descriptor_type::eStorageBuffer,
				.count	 = 1,
			},
			rhi::descriptor_binding{
				.binding = 2,
				.type	 = rhi::descriptor_type::eTextureSRV,
				.count	 = 1,
			},
			rhi::descriptor_binding{
				.binding = 3,
				.type	 = rhi::descriptor_type::eSampler,
				.count	 = 1,
			},
		};

		rhi::error error{};
		const rhi::descriptor_set_layout_handle handle = dev().create_descriptor_set_layout(
			rhi::descriptor_set_layout_desc{
				.bindings  = bindings,
				.debugName = "azoth.rhi.test.mixedSet",
			},
			error);

		ASSERT_TRUE(test::ok(handle.is_valid(), error));
		EXPECT_TRUE(test::ok(dev().destroy(handle, {}, &error), error));
	}

	TEST_P(descriptor_test, CreatesAPipelineLayoutOverASetAndAPushConstantRange)
	{
		const test::samples::uniform_layout layout;

		rhi::error error{};
		const rhi::descriptor_set_layout_handle setLayout = dev().create_descriptor_set_layout(layout.desc(), error);
		ASSERT_TRUE(test::ok(setLayout.is_valid(), error));

		const test::samples::simple_pipeline_layout pipelineLayout(setLayout);
		const rhi::pipeline_layout_handle handle = dev().create_pipeline_layout(pipelineLayout.desc(), error);
		ASSERT_TRUE(test::ok(handle.is_valid(), error));

		EXPECT_TRUE(test::ok(dev().destroy(handle, {}, &error), error));
		EXPECT_TRUE(test::ok(dev().destroy(setLayout, {}, &error), error));
	}

	TEST_P(descriptor_test, CreatesAPipelineLayoutWithNothingInIt)
	{
		rhi::error error{};
		const rhi::pipeline_layout_handle handle = dev().create_pipeline_layout(rhi::pipeline_layout_desc{ .debugName = "azoth.rhi.test.emptyLayout" }, error);

		ASSERT_TRUE(test::ok(handle.is_valid(), error));
		EXPECT_TRUE(test::ok(dev().destroy(handle, {}, &error), error));
	}

	TEST_P(descriptor_test, CreatesADescriptorArena)
	{
		rhi::error error{};
		rhi::descriptor_arena arena = dev().create_descriptor_arena(test::samples::descriptor_arena(), error);

		EXPECT_TRUE(test::ok(arena.is_valid(), error));
	}

	TEST_P(descriptor_test, AllocatesSetsFromAnArena)
	{
		const test::samples::uniform_layout layout;

		rhi::error error{};
		const rhi::descriptor_set_layout_handle setLayout = dev().create_descriptor_set_layout(layout.desc(), error);
		ASSERT_TRUE(test::ok(setLayout.is_valid(), error));

		rhi::descriptor_arena arena = dev().create_descriptor_arena(test::samples::descriptor_arena(), error);
		ASSERT_TRUE(test::ok(arena.is_valid(), error));

		const rhi::descriptor_set_alloc_desc alloc
		{
			.layout					 = setLayout,
			.variableDescriptorCount = 0,
			.debugName				 = "azoth.rhi.test.set",
		};

		const rhi::descriptor_set_handle first = arena.allocate(alloc, error);
		ASSERT_TRUE(test::ok(first.is_valid(), error));

		const rhi::descriptor_set_handle second = arena.allocate(alloc, error);
		ASSERT_TRUE(test::ok(second.is_valid(), error));

		EXPECT_NE(first, second) << "two sets from the same arena share a handle";

		EXPECT_TRUE(test::ok(dev().destroy(setLayout, {}, &error), error));
	}

	TEST_P(descriptor_test, TakesBackADescriptorSetTheSameWayEveryBackendDoes)
	{
		const test::samples::uniform_layout layout;

		rhi::error error{};
		const rhi::descriptor_set_layout_handle setLayout = dev().create_descriptor_set_layout(layout.desc(), error);
		ASSERT_TRUE(test::ok(setLayout.is_valid(), error));

		rhi::descriptor_arena arena = dev().create_descriptor_arena(test::samples::descriptor_arena(), error);
		ASSERT_TRUE(test::ok(arena.is_valid(), error));

		const rhi::descriptor_set_handle set = arena.allocate(
			rhi::descriptor_set_alloc_desc{
				.layout					 = setLayout,
				.variableDescriptorCount = 0,
				.debugName				 = "azoth.rhi.test.destroyedSet",
			},
			error);
		ASSERT_TRUE(test::ok(set.is_valid(), error));

		EXPECT_TRUE(test::ok(dev().destroy(set, {}, &error), error)) << "this backend declines to take back a descriptor set the others do";

		rhi::error twiceError{};
		EXPECT_FALSE(dev().destroy(set, {}, &twiceError)) << "the set was not retired, so destroying it twice was accepted";

		EXPECT_TRUE(test::ok(dev().destroy(setLayout, {}, &error), error));
	}

	TEST_P(descriptor_test, RefusesAnAccelerationStructureWriteToABindingDeclaredAsSomethingElse)
	{
		AZO_RHI_REQUIRE_FULL_VALIDATION();

		const test::samples::uniform_layout layout;

		rhi::error error{};
		const rhi::descriptor_set_layout_handle setLayout = dev().create_descriptor_set_layout(layout.desc(), error);
		ASSERT_TRUE(test::ok(setLayout.is_valid(), error));

		rhi::descriptor_arena arena = dev().create_descriptor_arena(test::samples::descriptor_arena(), error);
		ASSERT_TRUE(test::ok(arena.is_valid(), error));

		const rhi::descriptor_set_handle set = arena.allocate(
			rhi::descriptor_set_alloc_desc{
				.layout					 = setLayout,
				.variableDescriptorCount = 0,
				.debugName				 = "azoth.rhi.test.accelWrite",
			},
			error);
		ASSERT_TRUE(test::ok(set.is_valid(), error));

		const azo::array writes
		{
			rhi::descriptor_write_acceleration_structure{
				.set		= set,
				.binding	= 0,
				.arrayIndex = 0,
			},
		};

		rhi::error writeError{};
		EXPECT_FALSE(dev().update_descriptors(std::span<const rhi::descriptor_write_acceleration_structure>{ writes }, writeError))
			<< "an acceleration structure was written to a binding the layout declared as a uniform buffer";
		EXPECT_TRUE(test::error_is_populated(writeError));

		EXPECT_TRUE(test::ok(dev().destroy(setLayout, {}, &error), error));
	}

	TEST_P(descriptor_test, ResetsAnArenaAndAllocatesFromItAgain)
	{
		const test::samples::uniform_layout layout;

		rhi::error error{};
		const rhi::descriptor_set_layout_handle setLayout = dev().create_descriptor_set_layout(layout.desc(), error);
		ASSERT_TRUE(test::ok(setLayout.is_valid(), error));

		rhi::descriptor_arena arena = dev().create_descriptor_arena(test::samples::descriptor_arena(), error);
		ASSERT_TRUE(test::ok(arena.is_valid(), error));

		const rhi::descriptor_set_alloc_desc alloc
		{
			.layout					 = setLayout,
			.variableDescriptorCount = 0,
			.debugName				 = "azoth.rhi.test.set",
		};

		ASSERT_TRUE(arena.allocate(alloc, error).is_valid());
		ASSERT_TRUE(test::ok(arena.reset(rhi::retire_point{}, error), error));

		const rhi::descriptor_set_handle afterReset = arena.allocate(alloc, error);
		EXPECT_TRUE(test::ok(afterReset.is_valid(), error)) << "a reset arena stopped handing out sets";

		EXPECT_TRUE(test::ok(dev().destroy(setLayout, {}, &error), error));
	}

	TEST_P(descriptor_test, RejectsBindingASetThatItsArenaHasSinceReset)
	{
		AZO_RHI_REQUIRE_FULL_VALIDATION();

		const test::samples::uniform_layout layout;

		rhi::error error{};
		const rhi::descriptor_set_layout_handle setLayout = dev().create_descriptor_set_layout(layout.desc(), error);
		ASSERT_TRUE(test::ok(setLayout.is_valid(), error));

		const test::samples::simple_pipeline_layout pipelineLayout(setLayout);
		const rhi::pipeline_layout_handle layoutHandle = dev().create_pipeline_layout(pipelineLayout.desc(), error);
		ASSERT_TRUE(test::ok(layoutHandle.is_valid(), error));

		rhi::descriptor_arena arena = dev().create_descriptor_arena(test::samples::descriptor_arena(), error);
		ASSERT_TRUE(test::ok(arena.is_valid(), error));

		const rhi::descriptor_set_handle stale = arena.allocate(
			rhi::descriptor_set_alloc_desc{
				.layout					 = setLayout,
				.variableDescriptorCount = 0,
				.debugName				 = "azoth.rhi.test.staleSet",
			},
			error);
		ASSERT_TRUE(test::ok(stale.is_valid(), error));

		ASSERT_TRUE(test::ok(arena.reset(rhi::retire_point{}, error), error));

		test::recording recording(dev());
		ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));

		rhi::error bindError{};
		EXPECT_FALSE(recording.list().bind_descriptor_set(layoutHandle, 0, stale, {}, bindError)) << "a set outlived the arena reset that invalidated it";
		EXPECT_TRUE(test::error_is_populated(bindError));

		AZO_DISCARD(recording.end());
		EXPECT_TRUE(test::ok(dev().destroy(layoutHandle, {}, &error), error));
		EXPECT_TRUE(test::ok(dev().destroy(setLayout, {}, &error), error));
	}

	TEST_P(descriptor_test, BindsASetThatIsStillLive)
	{
		const test::samples::uniform_layout layout;

		rhi::error error{};
		const rhi::descriptor_set_layout_handle setLayout = dev().create_descriptor_set_layout(layout.desc(), error);
		ASSERT_TRUE(test::ok(setLayout.is_valid(), error));

		const test::samples::simple_pipeline_layout pipelineLayout(setLayout);
		const rhi::pipeline_layout_handle layoutHandle = dev().create_pipeline_layout(pipelineLayout.desc(), error);
		ASSERT_TRUE(test::ok(layoutHandle.is_valid(), error));

		rhi::descriptor_arena arena = dev().create_descriptor_arena(test::samples::descriptor_arena(), error);
		ASSERT_TRUE(test::ok(arena.is_valid(), error));

		const rhi::descriptor_set_handle live = arena.allocate(
			rhi::descriptor_set_alloc_desc{
				.layout					 = setLayout,
				.variableDescriptorCount = 0,
				.debugName				 = "azoth.rhi.test.liveSet",
			},
			error);
		ASSERT_TRUE(test::ok(live.is_valid(), error));

		test::recording recording(dev());
		ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));

		EXPECT_TRUE(test::ok(recording.list().bind_descriptor_set(layoutHandle, 0, live, {}, error), error));

		EXPECT_TRUE(recording.end());
		EXPECT_TRUE(test::ok(dev().destroy(layoutHandle, {}, &error), error));
		EXPECT_TRUE(test::ok(dev().destroy(setLayout, {}, &error), error));
	}

	TEST_P(descriptor_test, ADynamicOffsetGoesToTheBindingItNamesRatherThanItsPlaceInTheList)
	{
		AZO_RHI_REQUIRE_CAP(caps().supportsDynamicBufferOffsets, "dynamic buffer offsets");

		rhi::error error{};

		constexpr std::uint64_t range	  = 256;
		constexpr std::uint64_t roomySize = 4096;
		constexpr std::uint64_t snugSize  = range;
		constexpr std::uint64_t farOffset = 1024;

		const auto uniformOf = [](const std::uint64_t size) AZO_NOEXCEPT
		{
			return rhi::buffer_desc{
				.size	   = size,
				.usage	   = rhi::flags<rhi::buffer_usage>(rhi::buffer_usage::eUniform),
				.debugName = "azoth.rhi.test.dynamicUniform",
			};
		};

		const rhi::buffer_handle roomy = dev().create_buffer(uniformOf(roomySize), error);
		const rhi::buffer_handle snug  = dev().create_buffer(uniformOf(snugSize), error);
		ASSERT_TRUE(test::ok(roomy.is_valid() && snug.is_valid(), error));

		constexpr azo::array bindings
		{
			rhi::descriptor_binding{
				.binding = 0,
				.type	 = rhi::descriptor_type::eDynamicUniformBuffer,
				.stages	 = rhi::shader_stage::eCompute,
			},
			rhi::descriptor_binding{
				.binding = 1,
				.type	 = rhi::descriptor_type::eDynamicUniformBuffer,
				.stages	 = rhi::shader_stage::eCompute,
			},
		};

		const rhi::descriptor_set_layout_handle setLayout = dev().create_descriptor_set_layout(
			rhi::descriptor_set_layout_desc{
				.bindings  = bindings,
				.debugName = "azoth.rhi.test.dynamicSet",
			},
			error);
		ASSERT_TRUE(test::ok(setLayout.is_valid(), error));

		const azo::array setLayouts{ setLayout };
		const rhi::pipeline_layout_handle pipelineLayout = dev().create_pipeline_layout(
			rhi::pipeline_layout_desc{
				.sets	   = setLayouts,
				.debugName = "azoth.rhi.test.dynamicLayout",
			},
			error);
		ASSERT_TRUE(test::ok(pipelineLayout.is_valid(), error));

		rhi::descriptor_arena arena = dev().create_descriptor_arena(
			rhi::descriptor_arena_desc{
				.type			= rhi::descriptor_arena_type::ePersistent,
				.maxSets		= 1,
				.maxDescriptors = 2,
			},
			error);
		ASSERT_TRUE(test::ok(arena.is_valid(), error));

		const rhi::descriptor_set_handle set = arena.allocate(rhi::descriptor_set_alloc_desc{ .layout = setLayout }, error);
		ASSERT_TRUE(test::ok(set.is_valid(), error));

		const azo::array writes
		{
			rhi::descriptor_write_buffer{
				.set	 = set,
				.binding = 0,
				.type	 = rhi::descriptor_type::eDynamicUniformBuffer,
				.buffer	 = roomy,
				.offset	 = 0,
				.range	 = range,
			},
			rhi::descriptor_write_buffer{
				.set	 = set,
				.binding = 1,
				.type	 = rhi::descriptor_type::eDynamicUniformBuffer,
				.buffer	 = snug,
				.offset	 = 0,
				.range	 = range,
			},
		};
		ASSERT_TRUE(test::ok(dev().update_descriptors(std::span(writes), error), error));

		const azo::array offsets
		{
			rhi::dynamic_descriptor_offset{
				.binding	= 1,
				.arrayIndex = 0,
				.offset		= 0,
			},
			rhi::dynamic_descriptor_offset{
				.binding	= 0,
				.arrayIndex = 0,
				.offset		= farOffset,
			},
		};

		test::recording recording(dev());
		ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));

		EXPECT_TRUE(test::ok(recording.list().bind_descriptor_set(pipelineLayout, 0, set, std::span(offsets), error), error));
		EXPECT_TRUE(recording.end());

		AZO_RHI_EXPECT_NO_VALIDATION_ERRORS(dev(), "a dynamic offset was applied to the wrong binding, which put a range outside its buffer");

		EXPECT_TRUE(test::ok(dev().destroy(pipelineLayout, {}, &error), error));
		EXPECT_TRUE(test::ok(dev().destroy(setLayout, {}, &error), error));
		EXPECT_TRUE(test::ok(dev().destroy(snug, {}, &error), error));
		EXPECT_TRUE(test::ok(dev().destroy(roomy, {}, &error), error));
	}

	TEST_P(descriptor_test, WritesABufferDescriptorIntoASet)
	{
		const test::samples::uniform_layout layout;

		rhi::error error{};
		const rhi::descriptor_set_layout_handle setLayout = dev().create_descriptor_set_layout(layout.desc(), error);
		ASSERT_TRUE(test::ok(setLayout.is_valid(), error));

		rhi::descriptor_arena arena = dev().create_descriptor_arena(test::samples::descriptor_arena(), error);
		ASSERT_TRUE(test::ok(arena.is_valid(), error));

		const rhi::descriptor_set_handle set = arena.allocate(
			rhi::descriptor_set_alloc_desc{
				.layout					 = setLayout,
				.variableDescriptorCount = 0,
				.debugName				 = "azoth.rhi.test.set",
			},
			error);
		ASSERT_TRUE(test::ok(set.is_valid(), error));

		rhi::buffer_desc uniformDesc	 = test::samples::storage_buffer();
		uniformDesc.usage				 = rhi::buffer_usage::eUniform;
		const rhi::buffer_handle uniform = dev().create_buffer(uniformDesc, error);
		ASSERT_TRUE(test::ok(uniform.is_valid(), error));

		const azo::array writes
		{
			rhi::descriptor_write_buffer{
				.set		= set,
				.binding	= 0,
				.arrayIndex = 0,
				.type		= rhi::descriptor_type::eUniformBuffer,
				.buffer		= uniform,
				.offset		= 0,
				.range		= test::samples::BufferSize,
			},
		};

		EXPECT_TRUE(test::ok(dev().update_descriptors(writes, error), error));

		EXPECT_TRUE(test::ok(dev().destroy(uniform, {}, &error), error));
		EXPECT_TRUE(test::ok(dev().destroy(setLayout, {}, &error), error));
	}

	TEST_P(descriptor_test, WritesACombinedImageSamplerThroughOneBinding)
	{
		const azo::array bindings
		{
			rhi::descriptor_binding{
				.binding = 0,
				.type	 = rhi::descriptor_type::eCombinedImageSampler,
				.count	 = 1,
				.stages	 = rhi::shader_stage::eFragment,
			},
		};

		rhi::error error{};
		const rhi::descriptor_set_layout_handle setLayout = dev().create_descriptor_set_layout(
			rhi::descriptor_set_layout_desc{
				.bindings  = bindings,
				.debugName = "azoth.rhi.test.combinedLayout",
			},
			error);
		ASSERT_TRUE(test::ok(setLayout.is_valid(), error));

		const test::samples::simple_pipeline_layout pipelineLayout(setLayout);
		const rhi::pipeline_layout_handle pipeline = dev().create_pipeline_layout(pipelineLayout.desc(), error);
		EXPECT_TRUE(test::ok(pipeline.is_valid(), error)) << "a pipeline layout over a combined binding was refused";

		rhi::descriptor_arena arena = dev().create_descriptor_arena(test::samples::descriptor_arena(), error);
		ASSERT_TRUE(test::ok(arena.is_valid(), error));

		const rhi::descriptor_set_handle set = arena.allocate(
			rhi::descriptor_set_alloc_desc{
				.layout					 = setLayout,
				.variableDescriptorCount = 0,
				.debugName				 = "azoth.rhi.test.combinedSet",
			},
			error);
		ASSERT_TRUE(test::ok(set.is_valid(), error));

		const rhi::texture_handle texture = dev().create_texture(test::samples::sampled_texture_2d(), error);
		ASSERT_TRUE(test::ok(texture.is_valid(), error));

		const rhi::texture_view_handle view = dev().create_texture_view(texture, test::samples::full_texture_view(), error);
		ASSERT_TRUE(test::ok(view.is_valid(), error));

		const rhi::sampler_handle sampler = dev().create_sampler(test::samples::linear_sampler(), error);
		ASSERT_TRUE(test::ok(sampler.is_valid(), error));

		const azo::array writes
		{
			rhi::descriptor_write_texture{
				.set		 = set,
				.binding	 = 0,
				.arrayIndex	 = 0,
				.type		 = rhi::descriptor_type::eCombinedImageSampler,
				.view		 = view,
				.sampler	 = sampler,
				.expectedUse = rhi::resource_use::eSampledRead,
			},
		};

		EXPECT_TRUE(test::ok(dev().update_descriptors(writes, error), error)) << "a combined image sampler write was refused";
		AZO_RHI_EXPECT_NO_VALIDATION_ERRORS(dev(), "a combined image sampler write tripped native validation");

		EXPECT_TRUE(test::ok(dev().destroy(sampler, {}, &error), error));
		EXPECT_TRUE(test::ok(dev().destroy(view, {}, &error), error));
		EXPECT_TRUE(test::ok(dev().destroy(texture, {}, &error), error));
		if (pipeline.is_valid())
		{
			EXPECT_TRUE(test::ok(dev().destroy(pipeline, {}, &error), error));
		}

		EXPECT_TRUE(test::ok(dev().destroy(setLayout, {}, &error), error));
	}

	TEST_P(descriptor_test, AcceptsAnEmptyBatchOfDescriptorWrites)
	{
		rhi::error error{};
		EXPECT_TRUE(test::ok(dev().update_descriptors(std::span<const rhi::descriptor_write_buffer>{}, error), error));
		EXPECT_TRUE(test::ok(dev().update_descriptors(std::span<const rhi::descriptor_write_texture>{}, error), error));
		EXPECT_TRUE(test::ok(dev().update_descriptors(std::span<const rhi::descriptor_write_sampler>{}, error), error));
	}

	TEST_P(descriptor_test, ADefaultConstructedArenaIsInert)
	{
		rhi::descriptor_arena arena;
		EXPECT_FALSE(arena.is_valid());
	}

} // namespace
