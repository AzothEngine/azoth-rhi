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
#include "azoth/rhi/core/resource_handles.hpp"
#include "azoth/rhi/core/result.hpp"
#include "azoth/rhi/device/device.hpp"
#include "azoth/rhi/device/threading.hpp"
#include "azoth/rhi/host/profiler.hpp"
#include "azoth/core/stl/array.hpp"

#include "conformance/matchers.hpp"
#include "conformance/recording.hpp"
#include "conformance/samples.hpp"
#include "harness/backends.hpp"
#include "harness/spies.hpp"

#include <type_traits>

#ifdef TRACY_ENABLE
	#include "azoth/rhi/host/tracy_profiler.hpp"
#endif

#include <gtest/gtest.h>

#include <string>

namespace rhi  = azo::rhi;
namespace test = azo::rhi::test;

namespace
{

	TEST(ProfilerSeam, NothingIsInstalledByDefault)
	{
		EXPECT_EQ(rhi::get_profiler(), nullptr);
	}

	TEST(ProfilerSeam, InstallingIsVisibleAndReversible)
	{
		test::recording_profiler sink;
		{
			const test::scoped_profiler scope(&sink);
			EXPECT_EQ(rhi::get_profiler(), &sink);
		}

		EXPECT_EQ(rhi::get_profiler(), nullptr);
	}

	TEST(ProfilerSeam, ClearingWithNullIsSafe)
	{
		const test::scoped_profiler scope(nullptr);
		EXPECT_EQ(rhi::get_profiler(), nullptr);
	}

	TEST(ProfilerSeam, TheSinkIsNeitherCopyableNorMovable)
	{
		static_assert(!std::is_copy_constructible_v<rhi::profiler>);
		static_assert(!std::is_move_constructible_v<rhi::profiler>);

		SUCCEED();
	}

	TEST(ProfilerSeam, EveryMethodHasADoNothingDefault)
	{
		class silent_profiler final : public rhi::profiler
		{
		};

		silent_profiler sink;
		const test::scoped_profiler scope(&sink);

		sink.begin_zone(rhi::zone_location{
			.name  = "test",
			.file  = __FILE__,
			.line  = __LINE__,
			.color = 0,
		});
		sink.end_zone();
		sink.plot("test", 1);
		sink.gpu_free(nullptr, "test");
		sink.leave_fiber(rhi::fiber_id{ 1 });
		sink.enter_fiber(rhi::fiber_id{ 1 }, nullptr);

		rhi::command_list unset;
		EXPECT_FALSE(sink.initialize_gpu(rhi::device{}, unset));
	}

	TEST(ProfilerSeam, InstallingForAScopePutsBackWhatItDisplaced)
	{
		test::recording_profiler outer;
		test::recording_profiler inner;

		const rhi::scoped_profiler outerScope(&outer);
		ASSERT_EQ(rhi::get_profiler(), &outer);
		{
			const rhi::scoped_profiler innerScope(&inner);
			EXPECT_EQ(rhi::get_profiler(), &inner);
			EXPECT_EQ(innerScope.previous(), &outer);
		}

		EXPECT_EQ(rhi::get_profiler(), &outer);
	}

	TEST(ProfilerSeam, ABroadcastReachesEverySink)
	{
		test::recording_profiler first;
		test::recording_profiler second;
		const azo::array<rhi::profiler *, 2> sinks{ &first, &second };
		rhi::broadcast_profiler broadcast(sinks);

		const rhi::scoped_profiler scope(&broadcast);
		rhi::get_profiler()->begin_zone(rhi::zone_location{
			.name = "broadcast",
			.file = __FILE__,
			.line = __LINE__,
		});
		rhi::get_profiler()->end_zone();
		rhi::get_profiler()->plot("depth", 3);
		rhi::get_profiler()->enter_fiber(rhi::fiber_id{ 7 }, "worker");

		EXPECT_EQ(first.beginZoneCalls, 1);
		EXPECT_EQ(second.beginZoneCalls, 1);
		EXPECT_EQ(first.endZoneCalls, 1);
		EXPECT_EQ(second.endZoneCalls, 1);
		EXPECT_EQ(first.plots.size(), 1u);
		EXPECT_EQ(second.plots.size(), 1u);

		ASSERT_EQ(first.fiberEvents.size(), 1u);
		ASSERT_EQ(second.fiberEvents.size(), 1u);
		EXPECT_EQ(first.fiberEvents.front().fiber, rhi::fiber_id{ 7 });
		EXPECT_EQ(second.fiberEvents.front().name, "worker");
	}

	TEST(ProfilerSeam, ABroadcastSkipsNullSinksRatherThanCrashing)
	{
		test::recording_profiler only;
		const azo::array<rhi::profiler *, 3> sinks{ nullptr, &only, nullptr };
		rhi::broadcast_profiler broadcast(sinks);

		broadcast.begin_zone(rhi::zone_location{
			.name = "sparse",
			.file = __FILE__,
			.line = __LINE__,
		});
		broadcast.end_zone();

		EXPECT_EQ(only.beginZoneCalls, 1);
		EXPECT_EQ(only.endZoneCalls, 1);

		rhi::command_list unset;
		EXPECT_FALSE(broadcast.initialize_gpu(rhi::device{}, unset));
	}

	class profiler_test : public test::backend_test
	{
	protected:
		void TearDown() override
		{
			EXPECT_EQ(rhi::get_profiler(), nullptr);
		}

		test::recording_profiler m_sink;
	};

	AZO_RHI_BACKEND_SUITE(profiler_test);

	TEST_P(profiler_test, BringingUpADeviceWithNoSinkInstalledIsSafe)
	{
		ASSERT_EQ(rhi::get_profiler(), nullptr);

		rhi::error error{};
		const rhi::buffer_handle buffer = dev().create_buffer(test::samples::storage_buffer(), error);
		EXPECT_TRUE(test::ok(buffer.is_valid(), error));
	}

#ifdef AZOTH_RHI_ENABLE_PROFILING

	TEST_P(profiler_test, LibraryWorkReachesAnInstalledSink)
	{
		const test::scoped_profiler scope(&m_sink);

		rhi::error error{};
		const rhi::buffer_handle buffer = dev().create_buffer(test::samples::storage_buffer(), error);
		ASSERT_TRUE(test::ok(buffer.is_valid(), error));

		EXPECT_GT(m_sink.beginZoneCalls, 0) << "the RHI's own zones are not reaching an installed sink";
		EXPECT_EQ(m_sink.beginZoneCalls, m_sink.endZoneCalls) << "zones are unbalanced";
		EXPECT_EQ(m_sink.depth, 0) << "a zone was left open";
		EXPECT_GT(m_sink.maxDepth, 0);
		EXPECT_TRUE(m_sink.everySiteHadFileAndLine) << "a zone location is missing its file or line";
		EXPECT_FALSE(m_sink.zoneNames.empty());
	}

	TEST_P(profiler_test, ZoneNamesAreNamespaced)
	{
		const test::scoped_profiler scope(&m_sink);

		rhi::error error{};
		const rhi::buffer_handle buffer = dev().create_buffer(test::samples::storage_buffer(), error);
		ASSERT_TRUE(test::ok(buffer.is_valid(), error));
		ASSERT_FALSE(m_sink.zoneNames.empty());

		for (const std::string & name : m_sink.zoneNames)
		{
			EXPECT_TRUE(name.starts_with("rhi.")) << "unprefixed zone name: " << name;
		}
	}

	TEST_P(profiler_test, ZonesStayBalancedAcrossAWholeRecording)
	{
		const test::scoped_profiler scope(&m_sink);

		rhi::error error{};
		const rhi::buffer_handle source		 = dev().create_buffer(test::samples::upload_buffer(), error);
		const rhi::buffer_handle destination = dev().create_buffer(test::samples::storage_buffer(), error);
		ASSERT_TRUE(test::ok(source.is_valid(), error));
		ASSERT_TRUE(test::ok(destination.is_valid(), error));

		{
			test::recording recording(dev());
			ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));
			EXPECT_TRUE(test::ok(recording.list().copy_buffer(destination, 0, source, 0, test::samples::BufferSize, error), error));
			EXPECT_TRUE(recording.end());
		}

		EXPECT_EQ(m_sink.beginZoneCalls, m_sink.endZoneCalls);
		EXPECT_EQ(m_sink.depth, 0);
	}

	TEST_P(profiler_test, InstallingMidRunPicksUpTheWorkThatFollows)
	{
		rhi::error error{};
		const rhi::buffer_handle before = dev().create_buffer(test::samples::storage_buffer(), error);
		ASSERT_TRUE(test::ok(before.is_valid(), error));
		EXPECT_EQ(m_sink.beginZoneCalls, 0);

		const test::scoped_profiler scope(&m_sink);
		const rhi::buffer_handle after = dev().create_buffer(test::samples::storage_buffer(), error);
		ASSERT_TRUE(test::ok(after.is_valid(), error));

		EXPECT_GT(m_sink.beginZoneCalls, 0);
	}

#else

	TEST_P(profiler_test, CompiledOutProfilingNeverCallsTheSink)
	{
		const test::scoped_profiler scope(&m_sink);

		rhi::error error{};
		const rhi::buffer_handle buffer = dev().create_buffer(test::samples::storage_buffer(), error);
		ASSERT_TRUE(test::ok(buffer.is_valid(), error));

		EXPECT_EQ(m_sink.beginZoneCalls, 0) << "instrumentation ran with AZOTH_RHI_ENABLE_PROFILING off";
		EXPECT_EQ(m_sink.endZoneCalls, 0);
		EXPECT_TRUE(m_sink.zoneNames.empty());
	}

#endif

#ifdef TRACY_ENABLE

	TEST_P(profiler_test, TheTracySinkHandlesRealWorkWithoutUnbalancingZones)
	{
		rhi::tracy_profiler tracy;
		const test::scoped_profiler scope(&tracy);

		rhi::error error{};
		const rhi::buffer_handle buffer = dev().create_buffer(test::samples::storage_buffer(), error);
		EXPECT_TRUE(test::ok(buffer.is_valid(), error));
	}

	TEST(ProfilerSeam, TheTracySinkKeepsOneStableNamePerFiber)
	{
		constexpr std::uint64_t fibers = 8;

		rhi::tracy_profiler tracy;

		for (std::uint64_t pass = 0; pass < 3; ++pass)
		{
			for (std::uint64_t id = 1; id <= fibers; ++id)
			{
				const rhi::fiber_id fiber{ id };

				tracy.enter_fiber(fiber, pass == 0 ? "azoth.rhi.test.fiber" : nullptr);
				tracy.leave_fiber(fiber);
			}
		}
	}

#endif

} // namespace
