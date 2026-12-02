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
#include "azoth/rhi/backend/support/slot_map.hpp"
#include "azoth/rhi/core/handle.hpp"
#include "azoth/core/stl/vector.hpp"

#include <gtest/gtest.h>

#include <atomic>
#include <cstddef>
#include <cstdint> // NOLINT
#include <string>
#include <thread>
#include <utility>

namespace rhi = azo::rhi;

namespace
{

	struct payload_tag final
	{
	};

	using test_map	  = rhi::slot_map<payload_tag, int>;
	using test_handle = rhi::handle<payload_tag>;

	TEST(SlotMap, StoreHandsBackALiveHandle)
	{
		test_map map;
		const test_handle handle = map.store(12);

		ASSERT_TRUE(handle.is_valid());
		ASSERT_NE(map.resolve(handle, true), nullptr);
		EXPECT_EQ(*map.resolve(handle, true), 12);
		EXPECT_EQ(map.live_count(), 1u);
	}

	TEST(SlotMap, HandsOutDistinctIndicesWhileNothingIsRetired)
	{
		test_map map;
		const test_handle first	 = map.store(1);
		const test_handle second = map.store(2);

		EXPECT_NE(first.index, second.index);
		EXPECT_EQ(*map.resolve(first, true), 1);
		EXPECT_EQ(*map.resolve(second, true), 2);
		EXPECT_EQ(map.live_count(), 2u);
	}

	TEST(SlotMap, RetireDropsTheHandleAndTheLiveCount)
	{
		test_map map;
		const test_handle handle = map.store(7);

		EXPECT_TRUE(map.retire(handle, true));
		EXPECT_EQ(map.resolve(handle, true), nullptr);
		EXPECT_EQ(map.live_count(), 0u);
	}

	TEST(SlotMap, ReusesTheSlotWithABumpedGenerationSoTheOldHandleStaysDead)
	{
		test_map map;
		const test_handle first = map.store(1);
		ASSERT_TRUE(map.retire(first, true));

		const test_handle second = map.store(2);
		EXPECT_EQ(second.index, first.index) << "the retired slot was not reused";
		EXPECT_NE(second.generation, first.generation) << "the reused slot kept its old generation";

		EXPECT_EQ(map.resolve(first, true), nullptr);
		ASSERT_NE(map.resolve(second, true), nullptr);
		EXPECT_EQ(*map.resolve(second, true), 2);
	}

	TEST(SlotMap, RejectsADoubleRetireSoNothingIsFreedTwice)
	{
		test_map map;
		const test_handle handle = map.store(1);

		EXPECT_TRUE(map.retire(handle, true));
		EXPECT_FALSE(map.retire(handle, true)) << "a second retire of the same handle was accepted";

		const test_handle reused = map.store(2);
		const test_handle fresh	 = map.store(3);
		EXPECT_NE(reused.index, fresh.index);
	}

	TEST(SlotMap, BoundsAreCheckedEvenWithValidationOff)
	{
		test_map map;
		AZO_DISCARD(map.store(1));

		constexpr test_handle outOfRange
		{
			.index		= 1000,
			.generation = 1,
		};
		EXPECT_EQ(map.resolve(outOfRange, false), nullptr);
		EXPECT_EQ(map.resolve(outOfRange, true), nullptr);
		EXPECT_FALSE(map.retire(outOfRange, false));
		EXPECT_FALSE(map.retire(outOfRange, true));
	}

	TEST(SlotMap, SkippingValidationResolvesAStaleHandleToTheCurrentOccupant)
	{
		test_map map;
		const test_handle first = map.store(1);
		ASSERT_TRUE(map.retire(first, true));
		const test_handle second = map.store(2);
		ASSERT_EQ(second.index, first.index);

		EXPECT_EQ(map.resolve(first, true), nullptr);
		ASSERT_NE(map.resolve(first, false), nullptr);
		EXPECT_EQ(*map.resolve(first, false), 2);
	}

	TEST(SlotMap, TheDeviceTagKeepsTwoMapsFromAliasing)
	{
		test_map owner(1u);
		test_map other(2u);

		const test_handle fromOwner = owner.store(1);
		AZO_DISCARD(other.store(2));

		EXPECT_NE(rhi::detail_rhi::tag_of_index(fromOwner.index), 0u);
		EXPECT_EQ(other.resolve(fromOwner, true), nullptr) << "a foreign handle resolved inside another map";
		EXPECT_FALSE(other.retire(fromOwner, true)) << "a foreign handle was retired by another map";
	}

	TEST(SlotMap, AForeignHandleIsRejectedEvenWithValidationOff)
	{
		test_map owner(1u);
		test_map other(2u);

		const test_handle fromOwner = owner.store(1);
		AZO_DISCARD(other.store(2));

		EXPECT_EQ(other.resolve(fromOwner, false), nullptr) << "a foreign handle resolved with validation off";
		EXPECT_FALSE(other.retire(fromOwner, false)) << "a foreign handle was retired with validation off";
	}

	TEST(SlotMap, RecyclingOneSlotLeavesTheDeviceTagAlone)
	{
		test_map map(1u);
		const test_handle first			 = map.store(0);
		const std::uint32_t expectedTag	 = rhi::detail_rhi::tag_of_index(first.index);
		const std::uint32_t expectedSlot = rhi::detail_rhi::slot_of_index(first.index);
		ASSERT_TRUE(map.retire(first, true));

		test_handle handle{};
		for (int i = 0; i < 100000; ++i)
		{
			handle = map.store(i);
			ASSERT_TRUE(map.retire(handle, true));
		}

		EXPECT_EQ(rhi::detail_rhi::tag_of_index(handle.index), expectedTag) << "the generation counter carried into the device tag";
		EXPECT_EQ(rhi::detail_rhi::slot_of_index(handle.index), expectedSlot);
	}

	TEST(SlotMap, ConstResolveFollowsTheSameRules)
	{
		test_map map;
		const test_handle handle  = map.store(5);
		const test_map & readOnly = map;

		ASSERT_NE(readOnly.resolve(handle, true), nullptr);
		EXPECT_EQ(*readOnly.resolve(handle, true), 5);

		ASSERT_TRUE(map.retire(handle, true));
		EXPECT_EQ(readOnly.resolve(handle, true), nullptr);
	}

	TEST(SlotMap, ForEachLiveVisitsOnlyLiveSlots)
	{
		test_map map;
		const test_handle first = map.store(1);
		AZO_DISCARD(map.store(2));
		const test_handle third = map.store(3);

		ASSERT_TRUE(map.retire(first, true));
		ASSERT_TRUE(map.retire(third, true));

		azo::vector<int> visited;
		map.for_each_live(
			[&visited](const int & payload)
			{
				visited.push_back(payload);
			});

		EXPECT_EQ(visited, azo::vector<int>{ 2 });
	}

	TEST(SlotMap, ResetEmptiesTheMapAndRestartsIndices)
	{
		test_map map;
		AZO_DISCARD(map.store(1));
		AZO_DISCARD(map.store(2));

		map.reset();
		EXPECT_EQ(map.live_count(), 0u);

		const test_handle afterReset = map.store(3);
		EXPECT_EQ(afterReset.index, 0u);
		EXPECT_EQ(map.live_count(), 1u);
	}

	TEST(SlotMap, MovesPayloadsRatherThanCopyingThem)
	{
		rhi::slot_map<payload_tag, std::string> map;

		std::string payload = "a string long enough to have heap storage of its own";
		const char * before = payload.data();

		const rhi::handle<payload_tag> handle = map.store(std::move(payload));
		ASSERT_NE(map.resolve(handle, true), nullptr);
		EXPECT_EQ(static_cast<const void *>(map.resolve(handle, true)->data()), static_cast<const void *>(before)) << "the payload was copied into the slot";
	}

	TEST(SlotMap, SurvivesAlternatingStoreAndRetireWithoutLeakingSlots)
	{
		test_map map;
		azo::vector<std::uint32_t> generations;
		for (int round = 0; round < 64; ++round)
		{
			const test_handle handle = map.store(round);
			EXPECT_EQ(handle.index, 0u) << "a freed slot was not reused on round " << round;
			generations.push_back(handle.generation);
			ASSERT_TRUE(map.retire(handle, true));
		}

		EXPECT_EQ(map.live_count(), 0u);

		for (std::size_t index = 1; index < generations.size(); ++index)
		{
			EXPECT_GT(generations.at(index), generations.at(index - 1)) << "the generation did not advance on reuse";
		}
	}

	TEST(SlotMap, AResolveSurvivesGrowthOnAnotherThread)
	{
		test_map map;

		const test_handle first = map.store(1234);
		ASSERT_TRUE(first.is_valid());

		constexpr std::size_t atLeastRead = 64;
		constexpr int atLeastStored		  = 4096;

		azo::vector<test_handle> grown;
		grown.reserve(static_cast<std::size_t>(atLeastStored));

		std::atomic<bool> stop{ false };
		std::atomic<std::size_t> reads{ 0 };
		std::atomic<int> published{ 0 };
		std::atomic<bool> mismatched{ false };

		std::thread reader(
			[&]
			{
				while (!stop.load(std::memory_order_relaxed))
				{
					const int * payload = map.resolve(first, true);
					if (payload == nullptr || *payload != 1234)
					{
						mismatched.store(true, std::memory_order_relaxed);
						return;
					}

					if (const int reach = published.load(std::memory_order_acquire); reach > 0)
					{
						const int newest		 = reach - 1;
						const int * grownPayload = map.resolve(grown.at(static_cast<std::size_t>(newest)), true);
						if (grownPayload == nullptr || *grownPayload != newest)
						{
							mismatched.store(true, std::memory_order_relaxed);
							return;
						}
					}

					reads.fetch_add(1, std::memory_order_relaxed);
				}
			});

		for (int index = 0; index < atLeastStored; ++index)
		{
			grown.push_back(map.store(index));
			published.store(index + 1, std::memory_order_release);
		}

		while (reads.load(std::memory_order_relaxed) < atLeastRead && !mismatched.load(std::memory_order_relaxed))
		{
			std::this_thread::yield();
		}

		stop.store(true, std::memory_order_relaxed);
		reader.join();

		EXPECT_FALSE(mismatched.load(std::memory_order_relaxed)) << "a resolve taken before growth stopped naming what it named";
		EXPECT_GE(reads.load(std::memory_order_relaxed), atLeastRead) << "the reader never got a turn, so this proved nothing";

		for (int stored = 0; stored < atLeastStored; ++stored)
		{
			const int * payload = map.resolve(grown.at(static_cast<std::size_t>(stored)), true);
			ASSERT_NE(payload, nullptr) << "slot " << stored;
			EXPECT_EQ(*payload, stored);
		}
	}

	TEST(SlotMap, SlotsKeepTheirAddressAcrossGrowth)
	{
		test_map map;

		const test_handle early	 = map.store(7);
		const int * beforeGrowth = map.resolve(early, true);
		ASSERT_NE(beforeGrowth, nullptr);

		for (int index = 0; index < 8192; ++index)
		{
			AZO_DISCARD(map.store(index));
		}

		EXPECT_EQ(map.resolve(early, true), beforeGrowth) << "a slot moved during growth";
	}

} // namespace
