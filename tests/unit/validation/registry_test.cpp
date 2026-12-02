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

#include "azoth/base/pp/noexcept.hpp"
#include "azoth/rhi/core/handle.hpp"
#include "azoth/rhi/validation/registry.hpp"

#include <gtest/gtest.h>

#include <atomic>
#include <cstddef>
#include <cstdint> // NOLINT
#include <thread>

namespace rhi = azo::rhi;

namespace
{

	using rhi::validation::handle_registry;
	using rhi::validation::registered_handle;
	using rhi::validation::resource_record;

	[[nodiscard]] std::uint32_t index(const std::uint32_t tag, const std::uint32_t slot) AZO_NOEXCEPT
	{
		return rhi::detail_rhi::compose_index(tag, slot);
	}

	[[nodiscard]] registered_handle buffer(const std::uint32_t tag, const std::uint32_t slot, const std::uint32_t generation = 1) AZO_NOEXCEPT
	{
		return registered_handle{
			.type		= rhi::resource_type::eBuffer,
			.index		= index(tag, slot),
			.generation = generation,
		};
	}

	TEST(HandleRegistry, KnowsNothingBeforeAnythingIsRecorded)
	{
		const handle_registry registry;

		EXPECT_FALSE(registry.is_live(buffer(1, 0)));
		EXPECT_EQ(registry.live_count(), 0u);
	}

	TEST(HandleRegistry, RecognizesAHandleItWasToldAbout)
	{
		handle_registry registry;
		const registered_handle buffer = ::buffer(1, 7);

		ASSERT_TRUE(registry.record(buffer));
		EXPECT_TRUE(registry.is_live(buffer));
		EXPECT_EQ(registry.live_count(rhi::resource_type::eBuffer), 1u);
		EXPECT_EQ(registry.live_count(), 1u);
	}

	TEST(HandleRegistry, AHandleHeldPastItsDestroyNoLongerResolves)
	{
		handle_registry registry;

		const registered_handle first = buffer(1, 3, 1);
		ASSERT_TRUE(registry.record(first));
		ASSERT_TRUE(registry.retire(first));

		EXPECT_FALSE(registry.is_live(first)) << "a retired handle still resolved";

		const registered_handle reused = buffer(1, 3, 2);
		ASSERT_TRUE(registry.record(reused));

		EXPECT_TRUE(registry.is_live(reused));
		EXPECT_FALSE(registry.is_live(first)) << "the old handle came back to life when its slot was reused";
	}

	TEST(HandleRegistry, ASecondDestroyOfTheSameHandleIsRefused)
	{
		handle_registry registry;
		const registered_handle buffer = ::buffer(1, 0);

		ASSERT_TRUE(registry.record(buffer));
		EXPECT_TRUE(registry.retire(buffer));
		EXPECT_FALSE(registry.retire(buffer)) << "a double destroy was accepted";
		EXPECT_EQ(registry.live_count(), 0u);
	}

	TEST(HandleRegistry, AHandleFromAnotherDeviceIsNotThisOnes)
	{
		handle_registry registry;

		ASSERT_TRUE(registry.record(buffer(1, 5)));
		EXPECT_TRUE(registry.is_live(buffer(1, 5)));
		EXPECT_FALSE(registry.is_live(buffer(2, 5))) << "a handle from another device resolved against this one";
		EXPECT_FALSE(registry.retire(buffer(2, 5))) << "another device's handle was accepted for destroy";

		EXPECT_TRUE(registry.is_live(buffer(1, 5)));
	}

	TEST(HandleRegistry, TwoDevicesSharingARowStayApart)
	{
		handle_registry registry;

		ASSERT_TRUE(registry.record(buffer(1, 9)));
		ASSERT_TRUE(registry.record(buffer(2, 9)));

		EXPECT_FALSE(registry.is_live(buffer(1, 9))) << "the second record took the row, so the first is no longer what it names";
		EXPECT_TRUE(registry.is_live(buffer(2, 9)));
	}

	TEST(HandleRegistry, TheInvalidHandleIsNeverRecorded)
	{
		handle_registry registry;
		EXPECT_FALSE(registry.record(registered_handle{ .type = rhi::resource_type::eBuffer }));
		EXPECT_EQ(registry.live_count(), 0u);
	}

	TEST(HandleRegistry, KindsAreKeptApart)
	{
		handle_registry registry;

		const registered_handle buffer
		{
			.type		= rhi::resource_type::eBuffer,
			.index		= index(1, 4),
			.generation = 1,
		};

		const registered_handle texture
		{
			.type		= rhi::resource_type::eTexture,
			.index		= index(1, 4),
			.generation = 1,
		};

		ASSERT_TRUE(registry.record(buffer));
		EXPECT_FALSE(registry.is_live(texture)) << "a buffer answered for a texture of the same index";

		ASSERT_TRUE(registry.record(texture));
		ASSERT_TRUE(registry.retire(buffer));
		EXPECT_TRUE(registry.is_live(texture)) << "retiring a buffer retired the texture beside it";
	}

	TEST(HandleRegistry, HoldsWhatIsKnownAboutALiveResource)
	{
		handle_registry registry;
		const registered_handle buffer = ::buffer(1, 2);

		ASSERT_TRUE(registry.record(buffer));

		resource_record * record = registry.lookup(buffer);
		ASSERT_NE(record, nullptr);

		record->use.store(0x24, std::memory_order_relaxed);
		record->owned.store(true, std::memory_order_relaxed);
		record->owner.store(2, std::memory_order_relaxed);

		const resource_record * again = registry.lookup(buffer);
		ASSERT_EQ(again, record) << "the same handle resolved to a different record";
		EXPECT_EQ(again->use.load(std::memory_order_relaxed), 0x24u);
		EXPECT_TRUE(again->owned.load(std::memory_order_relaxed));
	}

	TEST(HandleRegistry, ARecycledSlotStartsWithNothingKnownAboutIt)
	{
		handle_registry registry;

		const registered_handle first = buffer(1, 6, 1);
		ASSERT_TRUE(registry.record(first));
		registry.lookup(first)->use.store(0x99, std::memory_order_relaxed);
		registry.lookup(first)->owned.store(true, std::memory_order_relaxed);
		ASSERT_TRUE(registry.retire(first));

		const registered_handle reused = buffer(1, 6, 2);
		ASSERT_TRUE(registry.record(reused));

		const resource_record * record = registry.lookup(reused);
		ASSERT_NE(record, nullptr);
		EXPECT_EQ(record->use.load(std::memory_order_relaxed), 0u) << "a new resource inherited its predecessor's state";
		EXPECT_FALSE(record->owned.load(std::memory_order_relaxed));
	}

	TEST(HandleRegistry, GrowsAcrossChunksWithoutMovingWhatItAlreadyHandedOut)
	{
		constexpr std::uint32_t farPastTheFirstChunk = 5000;

		handle_registry registry;

		const registered_handle early = buffer(1, 0);
		ASSERT_TRUE(registry.record(early));

		resource_record * held = registry.lookup(early);
		ASSERT_NE(held, nullptr);
		held->use.store(0x1234, std::memory_order_relaxed);

		for (std::uint32_t slot = 1; slot <= farPastTheFirstChunk; ++slot)
		{
			ASSERT_TRUE(registry.record(buffer(1, slot))) << "the registry refused to grow at slot " << slot;
		}

		EXPECT_EQ(held->use.load(std::memory_order_relaxed), 0x1234u) << "growth moved a record a caller was already holding";
		EXPECT_EQ(registry.lookup(early), held) << "the same handle resolved somewhere else after growth";
		EXPECT_EQ(registry.live_count(), farPastTheFirstChunk + 1u);
	}

	TEST(HandleRegistry, WaitFreeRegistryRead)
	{
		constexpr std::uint32_t atLeastRecorded = 4000;
		constexpr std::size_t atLeastRead		= 64;

		handle_registry registry;

		const registered_handle held = buffer(1, 0);
		ASSERT_TRUE(registry.record(held));
		registry.lookup(held)->use.store(0xABCD, std::memory_order_relaxed);

		std::atomic<bool> writing{ true };
		std::atomic<std::size_t> reads{ 0 };
		std::atomic<std::size_t> wrongAnswers{ 0 };

		std::thread reader(
			[&]
			{
				while (writing.load(std::memory_order_relaxed))
				{
					const resource_record * record = registry.lookup(held);
					if (record == nullptr || record->use.load(std::memory_order_relaxed) != 0xABCDu)
					{
						wrongAnswers.fetch_add(1, std::memory_order_relaxed);
					}

					reads.fetch_add(1, std::memory_order_relaxed);
				}
			});

		constexpr std::uint32_t slotCeiling = 1u << 20;

		std::uint32_t slot = 1;
		while (slot < slotCeiling && (slot <= atLeastRecorded || reads.load(std::memory_order_relaxed) < atLeastRead))
		{
			ASSERT_TRUE(registry.record(buffer(1, slot)));
			++slot;
		}

		writing.store(false, std::memory_order_relaxed);
		reader.join();

		EXPECT_GE(reads.load(std::memory_order_relaxed), atLeastRead) << "the reader never ran alongside the writer, so this proved nothing";
		EXPECT_EQ(wrongAnswers.load(std::memory_order_relaxed), 0u) << "a read got the wrong answer while the registry was growing";
	}

	TEST(HandleRegistry, CountsWhatIsStillLivePerKind)
	{
		handle_registry registry;

		for (std::uint32_t slot = 0; slot < 8; ++slot)
		{
			ASSERT_TRUE(registry.record(buffer(1, slot)));
			ASSERT_TRUE(registry.record(registered_handle{
				.type		= rhi::resource_type::eTexture,
				.index		= index(1, slot),
				.generation = 1,
			}));
		}

		EXPECT_EQ(registry.live_count(rhi::resource_type::eBuffer), 8u);
		EXPECT_EQ(registry.live_count(rhi::resource_type::eTexture), 8u);
		EXPECT_EQ(registry.live_count(), 16u);

		for (std::uint32_t slot = 0; slot < 8; ++slot)
		{
			ASSERT_TRUE(registry.retire(buffer(1, slot)));
		}

		EXPECT_EQ(registry.live_count(rhi::resource_type::eBuffer), 0u);
		EXPECT_EQ(registry.live_count(), 8u) << "retiring the buffers took the textures with them";
	}

} // namespace
