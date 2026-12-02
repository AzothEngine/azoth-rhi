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
#include "azoth/rhi/commands/command.hpp"
#include "azoth/rhi/commands/render.hpp"
#include "azoth/rhi/commands/sync.hpp"
#include "azoth/rhi/core/enums.hpp"
#include "azoth/rhi/core/flags.hpp"
#include "azoth/rhi/core/resource_handles.hpp"
#include "azoth/rhi/core/result.hpp"
#include "azoth/rhi/device/device.hpp"
#include "azoth/rhi/resources/descriptors.hpp"
#include "azoth/rhi/resources/pipeline.hpp"
#include "azoth/rhi/resources/resources.hpp"
#include "azoth/rhi/resources/texture_view.hpp"
#include "azoth/core/stl/array.hpp"

#include "harness/local_devices.hpp"
#include "harness/native_zones.hpp"
#include "harness/spies.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <cstring>
#include <iostream>
#include <string>

namespace rhi  = azo::rhi;
namespace test = azo::rhi::test;

namespace
{

	constexpr const char * AccumulateKernel = R"MSL(
#include <metal_stdlib>
using namespace metal;
struct azothRhiTestAmount
{
	uint amount;
};
struct azothRhiTestCells
{
	device uint * cells [[id(0)]];
};
kernel void azothRhiTestAccumulate(constant azothRhiTestAmount & push [[buffer(0)]], constant azothRhiTestCells & set0 [[buffer(1)]])
{
	set0.cells[0] += push.amount;
}
)MSL";

	constexpr std::uint64_t CellBytes = 16;
	constexpr std::uint32_t TargetDim = 16;

	enum class split : std::uint8_t
	{
		eNone,
		eCopy,
		eRenderingScope,
		eTimestampWrite,
		ePassScope,
		eProfileZone,
		eNullZoneLocation,
		eForeignZoneContext,
		eZonePastTheLastSlot,
	};

	[[nodiscard]] std::string describe(const rhi::error & error)
	{
		return error.message != nullptr ? error.message : "no message";
	}

	class compute_state_test : public test::local_backend_test
	{
	protected:
		[[nodiscard]] rhi::device_desc make_device_desc() const override
		{
			static constexpr azo::array timestamps{ rhi::device_feature::eTimestampQueries };

			rhi::device_desc desc{};
			desc.preferredFeatures = timestamps;

			return desc;
		}

		[[nodiscard]] rhi::buffer_handle make_buffer(const rhi::flags<rhi::buffer_usage> usage, const rhi::memory_usage memory, const char * const name)
		{
			rhi::error error{};
			const rhi::buffer_handle buffer = dev().create_buffer(
				rhi::buffer_desc{
					.size	   = CellBytes,
					.usage	   = usage,
					.memory	   = memory,
					.debugName = name,
				},
				error);
			EXPECT_TRUE(buffer.is_valid()) << name << ": " << describe(error);

			return buffer;
		}

		void accumulate_twice(split between, std::uint32_t amount, std::uint32_t & total);

		azo::array<std::uint64_t, 2> m_stamps{};
		azo::array<std::uint64_t, 3> m_epochs{};
		bool m_sampled = false;
	};

	AZO_RHI_LOCAL_BACKEND_SUITE(compute_state_test);

	void compute_state_test::accumulate_twice(const split between, const std::uint32_t amount, std::uint32_t & total)
	{
		if (!caps().supportsShaderSource || backend_name().rfind("metal", 0) != 0)
		{
			GTEST_SKIP() << "the kernel is Metal source, which only a Metal backend compiles at run time";
		}

		if (caps().bindingTier < rhi::binding_tier::eUnbounded)
		{
			GTEST_SKIP() << "the kernel reads its set through an argument buffer";
		}

		const bool timed = between == split::eTimestampWrite || between == split::ePassScope;
		if (timed && !caps().supportsTimestampQueries)
		{
			GTEST_SKIP() << "this device writes no timestamps";
		}

		const bool zoned = between == split::eProfileZone || between == split::eNullZoneLocation || between == split::eForeignZoneContext ||
						   between == split::eZonePastTheLastSlot;
		const test::native_zone_context zoneContext(dev(), backend_name());
		if (zoned && zoneContext.get() == nullptr)
		{
			GTEST_SKIP() << "this build carries no Tracy bridge for this backend";
		}

		rhi::error error{};

		const azo::array bindings
		{
			rhi::descriptor_binding{
				.binding = 0,
				.type	 = rhi::descriptor_type::eStorageBuffer,
				.count	 = 1,
				.stages	 = rhi::shader_stage::eCompute,
			},
		};
		const rhi::descriptor_set_layout_handle setLayout = dev().create_descriptor_set_layout(
			rhi::descriptor_set_layout_desc{
				.bindings  = bindings,
				.debugName = "azoth.rhi.test.cells",
			},
			error);
		ASSERT_TRUE(setLayout.is_valid()) << describe(error);

		const azo::array sets{ setLayout };
		const azo::array ranges
		{
			rhi::push_constant_range{
				.stages = rhi::shader_stage::eCompute,
				.offset = 0,
				.size	= sizeof(std::uint32_t),
			},
		};
		const rhi::pipeline_layout_handle layout = dev().create_pipeline_layout(
			rhi::pipeline_layout_desc{
				.sets		   = sets,
				.pushConstants = ranges,
				.debugName	   = "azoth.rhi.test.layout",
			},
			error);
		ASSERT_TRUE(layout.is_valid()) << describe(error);

		const rhi::compute_pipeline_handle pipeline = dev().create_compute_pipeline(
			rhi::compute_pipeline_desc{
				.layout = layout,
				.shader =
					rhi::shader_binary{
						.stage			 = rhi::shader_stage::eCompute,
						.format			 = rhi::shader_binary_format::eBackendNative,
						.data			 = AccumulateKernel,
						.size			 = std::strlen(AccumulateKernel),
						.entryPoint		 = "azothRhiTestAccumulate",
						.isSource		 = true,
						.threadgroupSize = {
							.x = 1,
							.y = 1,
							.z = 1,
						},
					},
				.debugName = "azoth.rhi.test.accumulate",
			},
			error);
		ASSERT_TRUE(pipeline.is_valid()) << describe(error);

		const rhi::buffer_handle cells =
			make_buffer(rhi::flags<rhi::buffer_usage>(rhi::buffer_usage::eStorage) | rhi::buffer_usage::eCopySrc | rhi::buffer_usage::eCopyDst,
				rhi::memory_usage::eGpuOnly,
				"azoth.rhi.test.cells");

		const rhi::buffer_handle scratchSource = make_buffer(rhi::flags<rhi::buffer_usage>(rhi::buffer_usage::eCopySrc) | rhi::buffer_usage::eCopyDst,
			rhi::memory_usage::eGpuOnly,
			"azoth.rhi.test.scratchSource");
		const rhi::buffer_handle scratchTarget = make_buffer(rhi::buffer_usage::eCopyDst, rhi::memory_usage::eGpuOnly, "azoth.rhi.test.scratchTarget");
		const rhi::buffer_handle readback	   = make_buffer(rhi::buffer_usage::eCopyDst, rhi::memory_usage::eCpuReadback, "azoth.rhi.test.readback");
		ASSERT_TRUE(cells.is_valid() && scratchSource.is_valid() && scratchTarget.is_valid() && readback.is_valid());

		rhi::query_pool_handle queries{};
		rhi::buffer_handle stamps{};
		if (timed)
		{
			rhi::query_pool_desc queryDesc{};
			queryDesc.type		 = rhi::query_type::eTimestamp;
			queryDesc.queryCount = 2;
			queryDesc.debugName	 = "azoth.rhi.test.queries";
			const auto made		 = dev().create_query_pool_with_result(queryDesc);
			ASSERT_TRUE(made);
			queries = made.value();
			stamps	= make_buffer(rhi::buffer_usage::eCopyDst, rhi::memory_usage::eCpuReadback, "azoth.rhi.test.stamps");
			ASSERT_TRUE(stamps.is_valid());
		}

		const rhi::texture_handle target = dev().create_texture(
			rhi::texture_desc{
				.type	   = rhi::texture_type::eTex2D,
				.format	   = rhi::format::eRGBA8UNorm,
				.width	   = TargetDim,
				.height	   = TargetDim,
				.usage	   = rhi::texture_usage::eColorAttachment,
				.debugName = "azoth.rhi.test.target",
			},
			error);
		ASSERT_TRUE(target.is_valid()) << describe(error);
		const rhi::texture_view_handle targetView = dev().create_texture_view(target,
			rhi::texture_view_desc{
				.type	   = rhi::texture_view_type::eTex2D,
				.debugName = "azoth.rhi.test.targetView",
			},
			error);
		ASSERT_TRUE(targetView.is_valid()) << describe(error);

		rhi::descriptor_arena arena = dev().create_descriptor_arena(
			rhi::descriptor_arena_desc{
				.type			= rhi::descriptor_arena_type::ePersistent,
				.maxSets		= 1,
				.maxDescriptors = 1,
				.debugName		= "azoth.rhi.test.arena",
			},
			error);
		ASSERT_TRUE(arena.is_valid()) << describe(error);

		const rhi::descriptor_set_handle set = arena.allocate(
			rhi::descriptor_set_alloc_desc{
				.layout	   = setLayout,
				.debugName = "azoth.rhi.test.set",
			},
			error);
		ASSERT_TRUE(set.is_valid()) << describe(error);

		const azo::array writes
		{
			rhi::descriptor_write_buffer{
				.set	 = set,
				.binding = 0,
				.type	 = rhi::descriptor_type::eStorageBuffer,
				.buffer	 = cells,
			},
		};
		ASSERT_TRUE(dev().update_descriptors(writes, error)) << describe(error);

		rhi::queue queue = dev().get_queue(rhi::queue_type::eGraphics, 0, error);
		ASSERT_TRUE(queue.is_valid()) << describe(error);
		rhi::command_pool pool = dev().create_command_pool(rhi::command_pool_desc{ .debugName = "azoth.rhi.test.pool" }, error);
		ASSERT_TRUE(pool.is_valid()) << describe(error);
		rhi::command_list list = pool.allocate("azoth.rhi.test.computeState", error);
		ASSERT_TRUE(list.is_valid()) << describe(error);

		const rhi::flags<rhi::resource_use> storage = rhi::flags<rhi::resource_use>(rhi::resource_use::eStorageRead) | rhi::resource_use::eStorageWrite;

		ASSERT_TRUE(list.begin(error)) << describe(error);
		const std::size_t outerZones = between == split::eForeignZoneContext	? 1
									   : between == split::eZonePastTheLastSlot ? rhi::detail_rhi::profile_zone_stack{}.locations.size()
																				: 0;
		for (std::size_t outer = 0; outer < outerZones; ++outer)
		{
			test::profile_zones::push_profile_zone(list, zoneContext.get(), test::native_zone_location());
		}

		if (timed)
		{
			ASSERT_TRUE(list.reset_query_pool(queries, 0, 2));
		}

		ASSERT_TRUE(list.clear_buffer(cells, 0, CellBytes, 0, error)) << describe(error);
		ASSERT_TRUE(list.transition(cells, rhi::resource_use::eCopyDst, storage, error)) << describe(error);
		ASSERT_TRUE(list.set_compute_pipeline(pipeline, error)) << describe(error);
		ASSERT_TRUE(list.bind_descriptor_set(layout, 0, set, {}, error)) << describe(error);
		ASSERT_TRUE(list.push_constants(layout, rhi::shader_stage::eCompute, 0, sizeof(amount), &amount, error)) << describe(error);
		ASSERT_TRUE(list.dispatch(1, 1, 1, error)) << describe(error);
		m_epochs[0] = test::read_native_zones(list, backend_name()).encoderEpoch;
		if (between == split::eCopy)
		{
			ASSERT_TRUE(list.copy_buffer(scratchTarget, 0, scratchSource, 0, CellBytes, error)) << describe(error);
		}

		if (between == split::eRenderingScope)
		{
			const azo::array colors
			{
				rhi::rendering_attachment{
					.view  = targetView,
					.state = {
						.use	= rhi::resource_use::eColorTarget,
						.stages = rhi::stage::eColorOutput,
					},
					.load  = rhi::load_op::eClear,
					.store = rhi::store_op::eStore,
				},
			};
			ASSERT_TRUE(list.transition(target, rhi::resource_use::eDiscard, rhi::resource_use::eColorTarget, error)) << describe(error);
			ASSERT_TRUE(list.begin_rendering(
				rhi::begin_rendering_desc{
					.colors = colors,
					.width	= TargetDim,
					.height = TargetDim,
				},
				error))
				<< describe(error);
			ASSERT_TRUE(list.end_rendering(error)) << describe(error);
		}

		if (between == split::eTimestampWrite)
		{
			ASSERT_TRUE(list.write_timestamp(queries, 0, rhi::stage::eCompute, error)) << describe(error);
		}

		if (between == split::ePassScope)
		{
			const rhi::rendering_timestamp_writes writes{ queries, 0, 1 };
			ASSERT_TRUE(test::pass_timer::set_pass_timestamps(list, &writes, nullptr));
		}

		if (zoned)
		{
			static int foreign	 = 0;
			void * const context = between == split::eForeignZoneContext ? &foreign : zoneContext.get();
			test::profile_zones::push_profile_zone(list, context, between == split::eNullZoneLocation ? nullptr : test::native_zone_location());
		}

		ASSERT_TRUE(list.transition(cells, storage, storage, error)) << describe(error);
		ASSERT_TRUE(list.dispatch(1, 1, 1, error)) << describe(error);
		m_epochs[1] = test::read_native_zones(list, backend_name()).encoderEpoch;
		if (zoned)
		{
			test::profile_zones::pop_profile_zone(list);
			ASSERT_TRUE(list.transition(cells, storage, storage, error)) << describe(error);
			ASSERT_TRUE(list.dispatch(1, 1, 1, error)) << describe(error);
			m_epochs[2] = test::read_native_zones(list, backend_name()).encoderEpoch;
		}

		if (between == split::ePassScope)
		{
			ASSERT_TRUE(test::pass_timer::set_pass_timestamps(list, nullptr, &m_sampled));
			ASSERT_TRUE(list.resolve_query_data(queries, 0, 2, stamps, 0));
		}

		ASSERT_TRUE(list.transition(cells, storage, rhi::resource_use::eCopySrc, error)) << describe(error);
		ASSERT_TRUE(list.copy_buffer(readback, 0, cells, 0, CellBytes, error)) << describe(error);
		ASSERT_TRUE(list.end(error)) << describe(error);

		azo::array<const rhi::command_list *, 1> lists{ &list };
		ASSERT_TRUE(queue.submit(
			rhi::submit_desc{
				.commandLists = lists,
				.debugName	  = "azoth.rhi.test.computeState",
			},
			error))
			<< describe(error);
		ASSERT_TRUE(queue.wait_idle(error)) << describe(error);

		const rhi::mapped_memory mapped = dev().map(readback,
			rhi::map_desc{
				.mode = rhi::map_mode::eRead,
				.size = CellBytes,
			},
			error);
		ASSERT_NE(mapped.data, nullptr) << describe(error);

		std::memcpy(&total, mapped.data, sizeof(total));

		AZO_DISCARD(dev().unmap(readback));

		if (between == split::ePassScope)
		{
			const rhi::mapped_memory stamped = dev().map(stamps,
				rhi::map_desc{
					.mode = rhi::map_mode::eRead,
					.size = CellBytes,
				},
				error);
			ASSERT_NE(stamped.data, nullptr) << describe(error);
			std::memcpy(m_stamps.data(), stamped.data, sizeof(m_stamps));
			AZO_DISCARD(dev().unmap(stamps));
		}
	}

	TEST_P(compute_state_test, ADispatchAfterATimestampWriteStillSeesThePipelineSetAndPushConstants)
	{
		constexpr std::uint32_t amount = 5;

		std::uint32_t total = 0;
		accumulate_twice(split::eTimestampWrite, amount, total);

		if (IsSkipped() || HasFatalFailure())
		{
			return;
		}

		EXPECT_EQ(total, 2 * amount) << "the dispatch after the timestamp write ran without the state bound before it";
	}

	TEST_P(compute_state_test, APassScopeTimesTheDispatchRecordedUnderIt)
	{
		constexpr std::uint32_t amount = 5;

		std::uint32_t total = 0;
		accumulate_twice(split::ePassScope, amount, total);

		if (IsSkipped() || HasFatalFailure())
		{
			return;
		}

		EXPECT_EQ(total, 2 * amount) << "opening a pass scope between the dispatches changed what they computed";
		EXPECT_TRUE(m_sampled) << "the scope held a dispatch and reported that nothing was sampled";
		std::cout << "[pass] " << backend_name() << " dispatch=" << m_stamps[0] << ".." << m_stamps[1] << '\n';
		EXPECT_NE(m_stamps[0], 0u);
		EXPECT_NE(m_stamps[1], 0u);
		EXPECT_LE(m_stamps[0], m_stamps[1]);
	}

	TEST_P(compute_state_test, TwoDispatchesSeeTheStateBoundOnce)
	{
		constexpr std::uint32_t amount = 5;

		std::uint32_t total = 0;
		accumulate_twice(split::eNone, amount, total);

		if (IsSkipped() || HasFatalFailure())
		{
			return;
		}

		EXPECT_EQ(total, 2 * amount);
	}

	TEST_P(compute_state_test, ADispatchAfterARenderingScopeStillSeesThePipelineSetAndPushConstants)
	{
		constexpr std::uint32_t amount = 5;

		std::uint32_t total = 0;
		accumulate_twice(split::eRenderingScope, amount, total);

		if (IsSkipped() || HasFatalFailure())
		{
			return;
		}

		EXPECT_EQ(total, 2 * amount) << "the dispatch after the rendering scope ran without the state bound before it";
	}

	TEST_P(compute_state_test, DispatchesAcrossAProfileZoneStillSeeThePipelineSetAndPushConstants)
	{
		constexpr std::uint32_t amount = 5;

		std::uint32_t total = 0;
		accumulate_twice(split::eProfileZone, amount, total);

		if (IsSkipped() || HasFatalFailure())
		{
			return;
		}

		EXPECT_EQ(total, 3 * amount) << "a dispatch on either side of a profile zone boundary ran without the state bound before it";
		EXPECT_LT(m_epochs[0], m_epochs[1]) << "opening the zone kept the encoder the dispatch before it ran in";
		EXPECT_LT(m_epochs[1], m_epochs[2]) << "closing the zone kept the encoder the dispatch inside it ran in";
	}

	TEST_P(compute_state_test, AZoneWithNoLocationKeepsTheOpenEncoder)
	{
		constexpr std::uint32_t amount = 5;

		std::uint32_t total = 0;
		accumulate_twice(split::eNullZoneLocation, amount, total);

		if (IsSkipped() || HasFatalFailure())
		{
			return;
		}

		EXPECT_EQ(total, 3 * amount);
		EXPECT_EQ(m_epochs[0], m_epochs[1]) << "a zone that records nothing split the encoder when it opened";
		EXPECT_EQ(m_epochs[1], m_epochs[2]) << "a zone that records nothing split the encoder when it closed";
	}

	TEST_P(compute_state_test, AZoneUnderAContextTheListDoesNotHoldKeepsTheOpenEncoder)
	{
		constexpr std::uint32_t amount = 5;

		std::uint32_t total = 0;
		accumulate_twice(split::eForeignZoneContext, amount, total);

		if (IsSkipped() || HasFatalFailure())
		{
			return;
		}

		EXPECT_EQ(total, 3 * amount);
		EXPECT_EQ(m_epochs[0], m_epochs[1]) << "a zone the list stored no location for split the encoder when it opened";
		EXPECT_EQ(m_epochs[1], m_epochs[2]) << "a zone the list stored no location for split the encoder when it closed";
	}

	TEST_P(compute_state_test, AZonePastTheLastSlotKeepsTheOpenEncoder)
	{
		constexpr std::uint32_t amount = 5;

		std::uint32_t total = 0;
		accumulate_twice(split::eZonePastTheLastSlot, amount, total);

		if (IsSkipped() || HasFatalFailure())
		{
			return;
		}

		EXPECT_EQ(total, 3 * amount);
		EXPECT_EQ(m_epochs[0], m_epochs[1]) << "a zone the list stored no location for split the encoder when it opened";
		EXPECT_EQ(m_epochs[1], m_epochs[2]) << "a zone the list stored no location for split the encoder when it closed";
	}

	TEST_P(compute_state_test, ADispatchAfterACopyStillSeesThePipelineSetAndPushConstants)
	{
		constexpr std::uint32_t amount = 5;

		std::uint32_t total = 0;
		accumulate_twice(split::eCopy, amount, total);

		if (IsSkipped() || HasFatalFailure())
		{
			return;
		}

		EXPECT_EQ(total, 2 * amount) << "the dispatch after the copy ran without the state bound before it";
	}

} // namespace
