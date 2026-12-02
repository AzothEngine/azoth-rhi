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

#include "azoth/rhi/commands/frame_ring.hpp"
#include "azoth/rhi/commands/sync.hpp"
#include "azoth/rhi/core/enums.hpp"
#include "azoth/rhi/core/result.hpp"
#include "azoth/rhi/device/device.hpp"
#include "azoth/core/stl/array.hpp"

#include "conformance/matchers.hpp"
#include "harness/backends.hpp"
#include "harness/environment.hpp"

#include <gtest/gtest.h>

#include <cstdint> // NOLINT
#include <utility>

namespace rhi  = azo::rhi;
namespace test = azo::rhi::test;

namespace
{

	class frame_ring_test : public test::backend_test
	{
	protected:
		[[nodiscard]] rhi::queue graphics_queue(rhi::error & error)
		{
			return dev().get_queue(rhi::queue_type::eGraphics, 0, error);
		}
	};

	AZO_RHI_BACKEND_SUITE(frame_ring_test);

	TEST_P(frame_ring_test, CreatesARingWithAPoolPerFrameInFlight)
	{
		rhi::error error{};
		rhi::queue queue = graphics_queue(error);

		rhi::frame_ring ring = rhi::frame_ring::create(dev(),
			queue,
			rhi::frame_ring_desc{
				.framesInFlight = 3,
				.debugName		= "test.ring",
			},
			error);

		EXPECT_TRUE(test::ok(ring.is_valid(), error));
		EXPECT_EQ(ring.frames_in_flight(), 3u);
		EXPECT_EQ(ring.frame_index(), 0u);
		EXPECT_TRUE(ring.timeline().is_valid());
	}

	TEST_P(frame_ring_test, RefusesADepthOutsideWhatItCanHold)
	{
		rhi::error error{};
		rhi::queue queue = graphics_queue(error);

		for (const std::uint32_t depth : { 0u, rhi::MaxFramesInFlight + 1 })
		{
			rhi::error created{};
			const rhi::frame_ring ring = rhi::frame_ring::create(dev(), queue, rhi::frame_ring_desc{ .framesInFlight = depth }, created);

			EXPECT_FALSE(ring.is_valid()) << "accepted a depth of " << depth;
			EXPECT_NE(created.code, rhi::error_code::eOk);
		}
	}

	TEST_P(frame_ring_test, BeginOnAnUncreatedRingFailsRatherThanDividingByZero)
	{
		rhi::frame_ring ring;
		ASSERT_FALSE(ring.is_valid());

		rhi::error error{};
		const rhi::command_list list = ring.begin(error);

		EXPECT_FALSE(list.is_valid());
		EXPECT_NE(error.code, rhi::error_code::eOk);
	}

	TEST_P(frame_ring_test, MovingARingLeavesTheSourceInvalidRatherThanADuplicate)
	{
		rhi::error error{};
		rhi::queue queue = graphics_queue(error);

		rhi::frame_ring source = rhi::frame_ring::create(dev(), queue, rhi::frame_ring_desc{ .framesInFlight = 2 }, error);
		ASSERT_TRUE(test::ok(source.is_valid(), error));

		const rhi::frame_ring moved = std::move(source);

		EXPECT_TRUE(moved.is_valid());
		EXPECT_EQ(moved.frames_in_flight(), 2u);

		// NOLINTNEXTLINE(bugprone-use-after-move, clang-analyzer-cplusplus.Move): this asserts the state after a move.
		EXPECT_FALSE(source.is_valid());

		rhi::error begun{};
		// NOLINTNEXTLINE(bugprone-use-after-move, clang-analyzer-cplusplus.Move)
		const rhi::command_list list = source.begin(begun);
		EXPECT_FALSE(list.is_valid());
		EXPECT_NE(begun.code, rhi::error_code::eOk);
	}

	TEST_P(frame_ring_test, WalksFramesThroughItsSlotsInOrder)
	{
		rhi::error error{};
		rhi::queue queue = graphics_queue(error);

		constexpr std::uint32_t depth = 2;
		rhi::frame_ring ring		  = rhi::frame_ring::create(dev(), queue, rhi::frame_ring_desc{ .framesInFlight = depth }, error);
		ASSERT_TRUE(test::ok(ring.is_valid(), error));

		for (std::uint64_t frame = 1; frame <= 5; ++frame)
		{
			rhi::command_list list = ring.begin(error);
			ASSERT_TRUE(test::ok(list.is_valid(), error)) << "frame " << frame;

			EXPECT_EQ(ring.frame_index(), frame);
			EXPECT_EQ(ring.slot_index(), frame % depth);
			EXPECT_EQ(ring.signal().value, frame);
			EXPECT_EQ(ring.retire().value, frame);
			EXPECT_TRUE(ring.signal().timeline == ring.timeline());

			ASSERT_TRUE(test::ok(list.begin(error), error));
			ASSERT_TRUE(test::ok(list.end(error), error));

			azo::array<const rhi::command_list *, 1> lists{ &list };
			const azo::array signals{ ring.signal() };
			ASSERT_TRUE(test::ok(queue.submit(
									 rhi::submit_desc{
										 .commandLists = lists,
										 .signals	   = signals,
									 },
									 error),
				error));
		}

		EXPECT_TRUE(test::ok(queue.wait_idle(error), error));
	}

	TEST_P(frame_ring_test, DestroysItsTimelineWhenItGoesOutOfScope)
	{
		rhi::error error{};
		rhi::queue queue = graphics_queue(error);

		rhi::timeline_handle timeline{};
		{
			const rhi::frame_ring ring = rhi::frame_ring::create(dev(), queue, rhi::frame_ring_desc{ .framesInFlight = 2 }, error);
			ASSERT_TRUE(test::ok(ring.is_valid(), error));
			timeline = ring.timeline();
		}

		if (test::ValidatesHandles)
		{
			rhi::error destroyed{};
			EXPECT_FALSE(dev().destroy(timeline, {}, &destroyed)) << "the ring left its timeline for the device to reclaim";
		}
	}

	TEST_P(frame_ring_test, ABoundedBeginGivesUpOnAFrameThatWasNeverSubmitted)
	{
		if (is_null_backend())
		{
			GTEST_SKIP() << "the null backend retires timeline values without a queue actually running them";
		}

		rhi::error error{};
		rhi::queue queue = graphics_queue(error);

		rhi::frame_ring ring = rhi::frame_ring::create(dev(), queue, rhi::frame_ring_desc{ .framesInFlight = 1 }, error);
		ASSERT_TRUE(test::ok(ring.is_valid(), error));

		const rhi::command_list dropped = ring.begin(error);
		ASSERT_TRUE(test::ok(dropped.is_valid(), error));

		constexpr std::uint64_t tenMilliseconds = 10'000'000;

		rhi::error waited{};
		const rhi::command_list list = ring.begin(tenMilliseconds, waited);

		EXPECT_FALSE(list.is_valid());
		EXPECT_NE(waited.code, rhi::error_code::eOk);
	}

	TEST_P(frame_ring_test, HandsBackAListThatHasNotBeenBegunYet)
	{
		rhi::error error{};
		rhi::queue queue = graphics_queue(error);

		rhi::frame_ring ring = rhi::frame_ring::create(dev(), queue, rhi::frame_ring_desc{ .framesInFlight = 1 }, error);
		ASSERT_TRUE(test::ok(ring.is_valid(), error));

		rhi::command_list list = ring.begin(error);
		ASSERT_TRUE(test::ok(list.is_valid(), error));

		EXPECT_TRUE(test::ok(list.begin(error), error));
		EXPECT_TRUE(test::ok(list.end(error), error));
	}

} // namespace
