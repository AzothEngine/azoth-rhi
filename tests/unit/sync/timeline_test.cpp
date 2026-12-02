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
#include "azoth/rhi/commands/sync.hpp"
#include "azoth/rhi/core/enums.hpp"
#include "azoth/rhi/core/resource_handles.hpp"
#include "azoth/rhi/core/result.hpp"
#include "azoth/rhi/device/device.hpp"
#include "azoth/core/stl/array.hpp"

#include "conformance/matchers.hpp"
#include "conformance/samples.hpp"
#include "harness/backends.hpp"
#include "harness/environment.hpp"

#include <gtest/gtest.h>

#include <chrono>
#include <cstdint> // NOLINT
#include <limits>
#include <thread>
#include <type_traits>

namespace rhi  = azo::rhi;
namespace test = azo::rhi::test;

namespace
{

	class timeline_test : public test::backend_test
	{
	};

	AZO_RHI_BACKEND_SUITE(timeline_test);

	TEST_P(timeline_test, CreatesAndDestroysATimeline)
	{
		rhi::error error{};
		const rhi::timeline_handle timeline = dev().create_timeline(test::samples::timeline(), error);

		ASSERT_TRUE(test::ok(timeline.is_valid(), error));
		EXPECT_TRUE(test::ok(dev().destroy(timeline, {}, &error), error));
	}

	TEST_P(timeline_test, CreatesATimelineSeededAtANonZeroValue)
	{
		rhi::error error{};
		const rhi::timeline_handle timeline = dev().create_timeline(test::samples::timeline(64), error);

		ASSERT_TRUE(test::ok(timeline.is_valid(), error));
		EXPECT_TRUE(test::ok(dev().destroy(timeline, {}, &error), error));
	}

	TEST_P(timeline_test, ReadsBackACompletedValue)
	{
		rhi::error error{};
		const rhi::timeline_handle timeline = dev().create_timeline(test::samples::timeline(), error);
		ASSERT_TRUE(test::ok(timeline.is_valid(), error));

		rhi::queue queue = dev().get_queue(rhi::queue_type::eGraphics, 0, error);
		ASSERT_TRUE(test::ok(queue.is_valid(), error));

		std::uint64_t completed = 0;
		EXPECT_TRUE(test::ok(queue.get_completed_value(timeline, completed, error), error));

		EXPECT_TRUE(test::ok(dev().destroy(timeline, {}, &error), error));
	}

	TEST_P(timeline_test, TheThreeCompletedValueOverloadsAgree)
	{
		rhi::error error{};
		const rhi::timeline_handle timeline = dev().create_timeline(test::samples::timeline(), error);
		ASSERT_TRUE(test::ok(timeline.is_valid(), error));

		rhi::queue queue = dev().get_queue(rhi::queue_type::eGraphics, 0, error);
		ASSERT_TRUE(test::ok(queue.is_valid(), error));

		std::uint64_t sentinel = 0;
		ASSERT_TRUE(queue.get_completed_value(timeline, sentinel));

		std::uint64_t withError = 0;
		ASSERT_TRUE(test::ok(queue.get_completed_value(timeline, withError, error), error));

		const rhi::result<std::uint64_t> asResult = queue.get_completed_value_with_result(timeline);
		ASSERT_TRUE(test::ok(asResult));

		EXPECT_EQ(sentinel, withError);
		EXPECT_EQ(withError, asResult.value());

		EXPECT_TRUE(test::ok(dev().destroy(timeline, {}, &error), error));
	}

	TEST_P(timeline_test, ACompletedValueNeverMovesBackwards)
	{
		rhi::error error{};
		const rhi::timeline_handle timeline = dev().create_timeline(test::samples::timeline(8), error);
		ASSERT_TRUE(test::ok(timeline.is_valid(), error));

		rhi::queue queue = dev().get_queue(rhi::queue_type::eGraphics, 0, error);
		ASSERT_TRUE(test::ok(queue.is_valid(), error));

		std::uint64_t previous = 0;
		ASSERT_TRUE(test::ok(queue.get_completed_value(timeline, previous, error), error));

		for (int poll = 0; poll < 16; ++poll)
		{
			std::uint64_t current = 0;
			ASSERT_TRUE(test::ok(queue.get_completed_value(timeline, current, error), error));
			EXPECT_GE(current, previous) << "a timeline's completed value went backwards";
			previous = current;
		}

		EXPECT_TRUE(test::ok(dev().destroy(timeline, {}, &error), error));
	}

	TEST_P(timeline_test, ClearsTheOutputWhenACompletedValueQueryFails)
	{
		AZO_RHI_REQUIRE_HANDLE_VALIDATION();

		rhi::error error{};
		rhi::queue queue = dev().get_queue(rhi::queue_type::eGraphics, 0, error);
		ASSERT_TRUE(test::ok(queue.is_valid(), error));

		std::uint64_t completed = 0xDEADBEEF;
		rhi::error queryError{};

		ASSERT_FALSE(queue.get_completed_value(
			rhi::timeline_handle{
				.index		= 6000,
				.generation = 1,
			},
			completed,
			queryError))
			<< "an unknown timeline handle was accepted";

		EXPECT_EQ(completed, 0u) << "a failed query left the caller's output holding its previous value";
	}

	TEST_P(timeline_test, SignalsAndWaitsThroughTheQueue)
	{
		rhi::error error{};
		const rhi::timeline_handle timeline = dev().create_timeline(test::samples::timeline(), error);
		ASSERT_TRUE(test::ok(timeline.is_valid(), error));

		rhi::queue queue = dev().get_queue(rhi::queue_type::eGraphics, 0, error);
		ASSERT_TRUE(test::ok(queue.is_valid(), error));

		const bool signaled = queue.signal(timeline, 1, error);
		if (!signaled)
		{
			AZO_DISCARD(dev().destroy(timeline));
		}

		AZO_RHI_REQUIRE_SUPPORTED(signaled, error, "a host timeline signal");

		EXPECT_TRUE(test::ok(queue.wait(timeline, 1, test::WaitTimeoutNanoseconds, error), error));
		EXPECT_TRUE(test::ok(dev().destroy(timeline, {}, &error), error));
	}

	TEST_P(timeline_test, PollsACompletedValueAndTimesOutOnAnUnsignaledValue)
	{
		AZO_RHI_REQUIRE_CAP(!is_null_backend(), "native timeline waits");
		rhi::error error{};
		const auto timeline = dev().create_timeline(test::samples::timeline(1), error);
		ASSERT_TRUE(test::ok(timeline.is_valid(), error));
		auto queue = dev().get_queue(rhi::queue_type::eGraphics);
		EXPECT_TRUE(test::ok(queue.wait(timeline, 1, 0, error), error));
		EXPECT_FALSE(queue.wait(timeline, 2, 0, error));
		EXPECT_EQ(error.code, rhi::error_code::eTimeout);
		EXPECT_FALSE(queue.wait(timeline, 2, 1, error));
		EXPECT_EQ(error.code, rhi::error_code::eTimeout);
		EXPECT_FALSE(queue.wait(timeline, 2, 1'000'000, error));
		EXPECT_EQ(error.code, rhi::error_code::eTimeout);
		EXPECT_TRUE(test::ok(dev().destroy(timeline, {}, &error), error));
	}

	TEST_P(timeline_test, AHostSignalWakesFiniteAndInfiniteWaits)
	{
		AZO_RHI_REQUIRE_CAP(!is_null_backend(), "native timeline waits");
		rhi::error error{};
		const auto timeline = dev().create_timeline(test::samples::timeline(), error);
		ASSERT_TRUE(test::ok(timeline.is_valid(), error));
		auto queue = dev().get_queue(rhi::queue_type::eGraphics);
		const azo::array timeouts{ test::WaitTimeoutNanoseconds, std::numeric_limits<std::uint64_t>::max() - 1, std::numeric_limits<std::uint64_t>::max() };
		std::uint64_t value = 0;
		for (const auto timeout : timeouts)
		{
			++value;
			rhi::error signalError{};
			bool signaled = false;
			std::thread signalThread(
				[&]
				{
					std::this_thread::sleep_for(std::chrono::milliseconds{ 100 });
					signaled = queue.signal(timeline, value, signalError);
				});
			const bool waited = queue.wait(timeline, value, timeout, error);
			signalThread.join();
			EXPECT_TRUE(test::ok(signaled, signalError));
			EXPECT_TRUE(test::ok(waited, error)) << "timeout " << timeout;
		}

		EXPECT_TRUE(test::ok(dev().destroy(timeline, {}, &error), error));
	}

	TEST_P(timeline_test, CreatesAndDestroysABinarySemaphore)
	{
		rhi::error error{};
		const rhi::binary_semaphore_handle semaphore =
			dev().create_binary_semaphore(rhi::binary_semaphore_desc{ .debugName = "azoth.rhi.test.semaphore" }, error);

		ASSERT_TRUE(test::ok(semaphore.is_valid(), error));
		EXPECT_TRUE(test::ok(dev().destroy(semaphore, {}, &error), error));
	}

	TEST_P(timeline_test, KeepsTimelineAndSemaphoreHandleDomainsApart)
	{
		static_assert(!std::is_convertible_v<rhi::timeline_handle, rhi::binary_semaphore_handle>);
		static_assert(!std::is_convertible_v<rhi::binary_semaphore_handle, rhi::timeline_handle>);

		SUCCEED();
	}

	TEST_P(timeline_test, WaitIdleReturnsOnAQueueWithNothingSubmitted)
	{
		rhi::error error{};
		rhi::queue queue = dev().get_queue(rhi::queue_type::eGraphics, 0, error);
		ASSERT_TRUE(test::ok(queue.is_valid(), error));

		EXPECT_TRUE(test::ok(queue.wait_idle(error), error));
	}

	TEST_P(timeline_test, CollectsGarbageAgainstATimelineValue)
	{
		rhi::error error{};
		const rhi::timeline_handle timeline = dev().create_timeline(test::samples::timeline(), error);
		ASSERT_TRUE(test::ok(timeline.is_valid(), error));

		const rhi::buffer_handle buffer = dev().create_buffer(test::samples::storage_buffer(), error);
		ASSERT_TRUE(test::ok(buffer.is_valid(), error));

		const rhi::destroy_desc deferred
		{
			.policy = rhi::destroy_policy::eDeferUntilSafe,
			.safeAfter =
				rhi::retire_point{
					.timeline = timeline,
					.value	  = 1,
				},
		};
		ASSERT_TRUE(test::ok(dev().destroy(buffer, deferred, &error), error));

		EXPECT_TRUE(test::ok(dev().collect_garbage(timeline, 1, error), error));
		EXPECT_TRUE(test::ok(dev().destroy(timeline, {}, &error), error));
	}

} // namespace
