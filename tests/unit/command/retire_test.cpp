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
#include "azoth/rhi/core/enums.hpp"
#include "azoth/rhi/core/resource_handles.hpp"
#include "azoth/rhi/core/result.hpp"
#include "azoth/rhi/device/device.hpp"
#include "azoth/core/stl/array.hpp"

#include "conformance/matchers.hpp"
#include "conformance/samples.hpp"
#include "harness/backends.hpp"

#include <gtest/gtest.h>

#include <cstdint> // NOLINT
#include <limits>

namespace rhi  = azo::rhi;
namespace test = azo::rhi::test;

namespace
{

	class retire_test : public test::backend_test
	{
	};

	AZO_RHI_BACKEND_SUITE(retire_test);

	constexpr std::uint64_t Rounds	= 500;
	constexpr std::uint64_t Forever = std::numeric_limits<std::uint64_t>::max();

	TEST_P(retire_test, ResetsAPoolTheMomentAWaitOnItsOwnSignalReturns)
	{
		rhi::error error{};
		rhi::queue queue = dev().get_queue(rhi::queue_type::eGraphics, 0, error);
		ASSERT_TRUE(test::ok(queue.is_valid(), error));

		const rhi::timeline_handle timeline = dev().create_timeline(test::samples::timeline(), error);
		ASSERT_TRUE(test::ok(timeline.is_valid(), error));

		rhi::command_pool pool = dev().create_command_pool(test::samples::command_pool(), error);
		ASSERT_TRUE(test::ok(pool.is_valid(), error));

		for (std::uint64_t round = 1; round <= Rounds; ++round)
		{
			rhi::command_list list = pool.allocate("azoth.rhi.test.list", error);
			ASSERT_TRUE(test::ok(list.is_valid(), error));
			ASSERT_TRUE(test::ok(list.begin(error), error));
			ASSERT_TRUE(test::ok(list.end(error), error));

			azo::array<const rhi::command_list *, 1> lists{ &list };
			const azo::array signals
			{
				rhi::timeline_point{
					.timeline = timeline,
					.value	  = round,
				},
			};
			ASSERT_TRUE(test::ok(queue.submit(
									 rhi::submit_desc{
										 .commandLists = lists,
										 .signals	   = signals,
									 },
									 error),
				error));

			ASSERT_TRUE(test::ok(queue.wait(timeline, round, Forever, error), error));
			ASSERT_TRUE(test::ok(pool.reset(
									 rhi::retire_point{
										 .timeline = timeline,
										 .value	   = round,
									 },
									 error),
				error))
				<< "round " << round;
		}

		EXPECT_TRUE(test::ok(queue.wait_idle(error), error));
		EXPECT_TRUE(test::ok(dev().destroy(timeline, {}, &error), error));
	}

	TEST_P(retire_test, ResetsAPoolTheMomentAWaitOnALaterSubmitsSignalReturns)
	{
		rhi::error error{};
		rhi::queue queue = dev().get_queue(rhi::queue_type::eGraphics, 0, error);
		ASSERT_TRUE(test::ok(queue.is_valid(), error));

		const rhi::timeline_handle timeline = dev().create_timeline(test::samples::timeline(), error);
		ASSERT_TRUE(test::ok(timeline.is_valid(), error));

		rhi::command_pool pool = dev().create_command_pool(test::samples::command_pool(), error);
		ASSERT_TRUE(test::ok(pool.is_valid(), error));

		for (std::uint64_t round = 1; round <= Rounds; ++round)
		{
			rhi::command_list unsignaled = pool.allocate("azoth.rhi.test.unsignaled", error);
			ASSERT_TRUE(test::ok(unsignaled.is_valid(), error));
			ASSERT_TRUE(test::ok(unsignaled.begin(error), error));
			ASSERT_TRUE(test::ok(unsignaled.end(error), error));

			rhi::command_list signaled = pool.allocate("azoth.rhi.test.signaled", error);
			ASSERT_TRUE(test::ok(signaled.is_valid(), error));
			ASSERT_TRUE(test::ok(signaled.begin(error), error));
			ASSERT_TRUE(test::ok(signaled.end(error), error));

			azo::array<const rhi::command_list *, 1> first{ &unsignaled };
			ASSERT_TRUE(test::ok(queue.submit(rhi::submit_desc{ .commandLists = first }, error), error));

			azo::array<const rhi::command_list *, 1> second{ &signaled };
			const azo::array signals
			{
				rhi::timeline_point{
					.timeline = timeline,
					.value	  = round,
				},
			};
			ASSERT_TRUE(test::ok(queue.submit(
									 rhi::submit_desc{
										 .commandLists = second,
										 .signals	   = signals,
									 },
									 error),
				error));

			ASSERT_TRUE(test::ok(queue.wait(timeline, round, Forever, error), error));
			ASSERT_TRUE(test::ok(pool.reset(
									 rhi::retire_point{
										 .timeline = timeline,
										 .value	   = round,
									 },
									 error),
				error))
				<< "round " << round;
		}

		EXPECT_TRUE(test::ok(queue.wait_idle(error), error));
		EXPECT_TRUE(test::ok(dev().destroy(timeline, {}, &error), error));
	}

	TEST_P(retire_test, ResubmitsAListTheMomentAWaitOnItsOwnSignalReturns)
	{
		if (!dev().get_caps().supportsCommandListResubmit)
		{
			GTEST_SKIP() << "this backend does not submit a list twice";
		}

		rhi::error error{};
		rhi::queue queue = dev().get_queue(rhi::queue_type::eGraphics, 0, error);
		ASSERT_TRUE(test::ok(queue.is_valid(), error));

		const rhi::timeline_handle timeline = dev().create_timeline(test::samples::timeline(), error);
		ASSERT_TRUE(test::ok(timeline.is_valid(), error));

		rhi::command_pool pool = dev().create_command_pool(test::samples::command_pool(), error);
		ASSERT_TRUE(test::ok(pool.is_valid(), error));

		rhi::command_list list = pool.allocate("azoth.rhi.test.list", error);
		ASSERT_TRUE(test::ok(list.is_valid(), error));
		ASSERT_TRUE(test::ok(list.begin(error), error));
		ASSERT_TRUE(test::ok(list.end(error), error));

		azo::array<const rhi::command_list *, 1> lists{ &list };
		for (std::uint64_t round = 1; round <= Rounds; ++round)
		{
			const azo::array signals
			{
				rhi::timeline_point{
					.timeline = timeline,
					.value	  = round,
				},
			};
			ASSERT_TRUE(test::ok(queue.submit(
									 rhi::submit_desc{
										 .commandLists = lists,
										 .signals	   = signals,
									 },
									 error),
				error))
				<< "round " << round;
			ASSERT_TRUE(test::ok(queue.wait(timeline, round, Forever, error), error));
		}

		EXPECT_TRUE(test::ok(queue.wait_idle(error), error));
		EXPECT_TRUE(test::ok(dev().destroy(timeline, {}, &error), error));
	}

} // namespace
