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
#include "azoth/rhi/backend/support/object_pool.hpp"
#include "azoth/core/stl/vector.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint> // NOLINT
#include <stdexcept>
#include <utility>

namespace rhi = azo::rhi;

namespace
{

	struct tracked final
	{
		explicit tracked(const int value = 0) AZO_NOEXCEPT : payload(value)
		{
			++s_LiveCount;
			++s_ConstructedCount;
		}

		tracked(const tracked & other) AZO_NOEXCEPT : payload(other.payload)
		{
			++s_LiveCount;
			++s_ConstructedCount;
		}

		tracked & operator=(const tracked &) = delete;

		tracked(tracked &&)				= delete;
		tracked & operator=(tracked &&) = delete;

		~tracked()
		{
			--s_LiveCount;
			++s_DestroyedCount;
		}

		int payload = 0;

		static inline int s_LiveCount		 = 0;
		static inline int s_ConstructedCount = 0;
		static inline int s_DestroyedCount	 = 0;

		static void reset_counters() AZO_NOEXCEPT
		{
			s_LiveCount		   = 0;
			s_ConstructedCount = 0;
			s_DestroyedCount   = 0;
		}
	};

	class object_pool_test : public testing::Test
	{
	protected:
		void SetUp() override
		{
			tracked::reset_counters();
		}

		void TearDown() override
		{
			EXPECT_EQ(tracked::s_LiveCount, 0) << "the pool left objects alive";
		}
	};

	TEST_F(object_pool_test, NewConstructsInPlaceAndCounts)
	{
		rhi::detail_rhi::typed_object_pool<tracked> pool(4);

		tracked * object = pool.New(11);
		ASSERT_NE(object, nullptr);
		EXPECT_EQ(object->payload, 11);
		EXPECT_EQ(pool.live_count(), 1u);
		EXPECT_EQ(tracked::s_ConstructedCount, 1);
	}

	TEST_F(object_pool_test, AddressesSurviveGrowingPastTheFirstPage)
	{
		rhi::detail_rhi::typed_object_pool<tracked> pool(2);

		azo::vector<tracked *> objects;
		for (int index = 0; index < 9; ++index)
		{
			tracked * object = pool.New(index);
			ASSERT_NE(object, nullptr) << "allocation " << index << " failed with no page limit set";
			objects.push_back(object);
		}

		for (std::size_t index = 0; index < objects.size(); ++index)
		{
			EXPECT_EQ(objects.at(index)->payload, static_cast<int>(index)) << "the object at index " << index << " moved or was overwritten";
		}
	}

	TEST_F(object_pool_test, HonoursThePageLimitByRefusingRatherThanGrowing)
	{
		rhi::detail_rhi::typed_object_pool<tracked> pool(2, 2);

		for (int index = 0; index < 4; ++index)
		{
			EXPECT_NE(pool.New(index), nullptr) << "allocation " << index << " failed inside the page budget";
		}

		EXPECT_EQ(pool.New(4), nullptr) << "the pool grew past its page limit";
		EXPECT_EQ(pool.live_count(), 4u);
	}

	TEST_F(object_pool_test, ZeroBlocksPerPageIsTreatedAsOne)
	{
		rhi::detail_rhi::typed_object_pool<tracked> pool(0);

		EXPECT_NE(pool.New(1), nullptr);
		EXPECT_NE(pool.New(2), nullptr);
		EXPECT_EQ(pool.live_count(), 2u);
	}

	TEST_F(object_pool_test, ResetDestroysEverythingAndReleasesThePages)
	{
		rhi::detail_rhi::typed_object_pool<tracked> pool(2);
		for (int index = 0; index < 5; ++index)
		{
			ASSERT_NE(pool.New(index), nullptr);
		}

		ASSERT_EQ(tracked::s_LiveCount, 5);

		pool.reset();

		EXPECT_EQ(tracked::s_LiveCount, 0);
		EXPECT_EQ(tracked::s_DestroyedCount, 5);
		EXPECT_EQ(pool.live_count(), 0u);

		EXPECT_NE(pool.New(99), nullptr);
		EXPECT_EQ(pool.live_count(), 1u);
	}

	TEST_F(object_pool_test, DestructorDestroysWhatResetWasNeverCalledOn)
	{
		{
			rhi::detail_rhi::typed_object_pool<tracked> pool(3);
			for (int index = 0; index < 7; ++index)
			{
				ASSERT_NE(pool.New(index), nullptr);
			}

			EXPECT_EQ(tracked::s_LiveCount, 7);
		}

		EXPECT_EQ(tracked::s_LiveCount, 0);
		EXPECT_EQ(tracked::s_DestroyedCount, 7);
	}

	TEST_F(object_pool_test, MoveConstructionTakesTheStorageWithoutDestroyingIt)
	{
		rhi::detail_rhi::typed_object_pool<tracked> source(2);
		tracked * object = source.New(5);
		ASSERT_NE(object, nullptr);
		ASSERT_NE(source.New(6), nullptr);

		rhi::detail_rhi::typed_object_pool<tracked> moved(std::move(source));

		EXPECT_EQ(tracked::s_DestroyedCount, 0) << "moving the pool destroyed its objects";
		EXPECT_EQ(moved.live_count(), 2u);
		EXPECT_EQ(object->payload, 5) << "the object moved when the pool did";
	}

	TEST_F(object_pool_test, MoveAssignmentDestroysWhatTheTargetHeld)
	{
		rhi::detail_rhi::typed_object_pool<tracked> target(2);
		ASSERT_NE(target.New(1), nullptr);
		ASSERT_NE(target.New(2), nullptr);

		rhi::detail_rhi::typed_object_pool<tracked> source(2);
		tracked * survivor = source.New(3);
		ASSERT_NE(survivor, nullptr);

		target = std::move(source);

		EXPECT_EQ(tracked::s_DestroyedCount, 2) << "the objects the target already held were not released";
		EXPECT_EQ(target.live_count(), 1u);
		EXPECT_EQ(survivor->payload, 3);
	}

	TEST_F(object_pool_test, KeepsTheDebugNameItWasGiven)
	{
		const rhi::detail_rhi::typed_object_pool<tracked> pool(4, 0, "rhi.test.pool");
		ASSERT_NE(pool.debug_name(), nullptr);
		EXPECT_STREQ(pool.debug_name(), "rhi.test.pool");
	}

#if defined(__cpp_exceptions) && !defined(AZOTH_RHI_NO_EXCEPTIONS)
	TEST(ObjectPoolConstruction, AThrowLeavesTheSlotAvailableAndOnlyCompletedObjectsAreDestroyed)
	{
		struct object final
		{
			object(int & destroyedCount, const bool fail) : destroyed(destroyedCount)
			{
				if (fail)
				{
					throw std::runtime_error("construction refused");
				}
			}

			~object()
			{
				++destroyed;
			}

			int & destroyed;
		};

		int destroyed = 0;
		rhi::detail_rhi::typed_object_pool<object> pool(1, 2);
		EXPECT_THROW(AZO_DISCARD(pool.New(destroyed, true)), std::runtime_error);
		EXPECT_EQ(pool.live_count(), 0u);
		ASSERT_NE(pool.New(destroyed, false), nullptr);
		EXPECT_THROW(AZO_DISCARD(pool.New(destroyed, true)), std::runtime_error);
		EXPECT_EQ(pool.live_count(), 1u);
		ASSERT_NE(pool.New(destroyed, false), nullptr);
		EXPECT_EQ(pool.New(destroyed, false), nullptr);
		EXPECT_EQ(destroyed, 0);
		pool.reset();
		EXPECT_EQ(pool.live_count(), 0u);
		EXPECT_EQ(destroyed, 2);
		ASSERT_NE(pool.New(destroyed, false), nullptr);
		pool.reset();
		EXPECT_EQ(destroyed, 3);
	}
#endif

	TEST(ObjectPoolAlignment, RespectsOverAlignedTypes)
	{
		struct alignas(64) CacheLine final
		{
			std::uint64_t value = 0;
		};

		rhi::detail_rhi::typed_object_pool<CacheLine> pool(3);
		for (int index = 0; index < 7; ++index)
		{
			CacheLine * object = pool.New();
			ASSERT_NE(object, nullptr);
			EXPECT_EQ(reinterpret_cast<std::uintptr_t>(object) % 64u, 0u) // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast)
				<< "block " << index << " is not on its required alignment";
		}
	}

} // namespace
