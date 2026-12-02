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

#include "azoth/rhi/commands/sync.hpp"
#include "azoth/rhi/core/enums.hpp"
#include "azoth/rhi/core/resource_handles.hpp"
#include "azoth/rhi/core/result.hpp"
#include "azoth/rhi/device/device.hpp"
#include "azoth/rhi/ownership/unique.hpp"

#include "conformance/matchers.hpp"
#include "conformance/samples.hpp"
#include "harness/backends.hpp"
#include "harness/environment.hpp"

#include <gtest/gtest.h>

#include <type_traits>
#include <utility>

namespace rhi  = azo::rhi;
namespace test = azo::rhi::test;

namespace
{

	class unique_test : public test::backend_test
	{
	protected:
		[[nodiscard]] rhi::buffer_handle make_buffer()
		{
			rhi::error error{};
			const rhi::buffer_handle handle = dev().create_buffer(test::samples::storage_buffer(), error);
			EXPECT_TRUE(test::ok(handle.is_valid(), error));

			return handle;
		}
	};

	AZO_RHI_BACKEND_SUITE(unique_test);

	TEST_P(unique_test, DestroysTheHandleWhenTheScopeEnds)
	{
		const rhi::buffer_handle handle = make_buffer();
		ASSERT_TRUE(handle.is_valid());

		{
			const rhi::unique_buffer owner(dev(), handle);
			EXPECT_TRUE(owner.is_valid());
			EXPECT_EQ(owner.get(), handle);
		}

		if (test::ValidatesHandles)
		{
			rhi::error error{};
			EXPECT_FALSE(dev().destroy(handle, {}, &error)) << "the scope ended without destroying the buffer";
		}
	}

	TEST_P(unique_test, IsMoveOnlyAndLeavesAMovedFromOwnerEmpty)
	{
		static_assert(!std::is_copy_constructible_v<rhi::unique_buffer>);
		static_assert(!std::is_copy_assignable_v<rhi::unique_buffer>);
		static_assert(std::is_move_constructible_v<rhi::unique_buffer>);
		static_assert(std::is_move_assignable_v<rhi::unique_buffer>);

		const rhi::buffer_handle handle = make_buffer();

		rhi::unique_buffer source(dev(), handle);
		rhi::unique_buffer moved = std::move(source);

		EXPECT_TRUE(moved.is_valid());
		EXPECT_EQ(moved.get(), handle);
		EXPECT_FALSE(source.is_valid()) << "the moved-from owner still claims the handle"; // NOLINT(bugprone-use-after-move, clang-analyzer-cplusplus.Move)
	}

	TEST_P(unique_test, MoveAssignmentDestroysWhatTheTargetHeld)
	{
		const rhi::buffer_handle first	= make_buffer();
		const rhi::buffer_handle second = make_buffer();
		ASSERT_NE(first, second);

		{
			rhi::unique_buffer target(dev(), first);
			rhi::unique_buffer source(dev(), second);
			target = std::move(source);
			EXPECT_EQ(target.get(), second);
		}

		if (test::ValidatesHandles)
		{
			rhi::error error{};
			EXPECT_FALSE(dev().destroy(first, {}, &error)) << "move assignment leaked the handle the target already owned";
		}
	}

	TEST_P(unique_test, ReleaseHandsOwnershipBackToTheCaller)
	{
		const rhi::buffer_handle handle = make_buffer();

		rhi::buffer_handle released{};
		{
			rhi::unique_buffer owner(dev(), handle);
			released = owner.release();
			EXPECT_FALSE(owner.is_valid()) << "the owner still holds a handle it gave up";
		}

		EXPECT_EQ(released, handle);

		rhi::error error{};
		EXPECT_TRUE(test::ok(dev().destroy(released, {}, &error), error)) << "release destroyed the handle instead of handing it over";
	}

	TEST_P(unique_test, ResetDestroysEarlyAndIsSafeToRepeat)
	{
		const rhi::buffer_handle handle = make_buffer();
		rhi::unique_buffer owner(dev(), handle);

		rhi::error error{};
		EXPECT_TRUE(test::ok(owner.reset(error), error));
		EXPECT_FALSE(owner.is_valid());

		rhi::error again{};
		EXPECT_TRUE(owner.reset(again));
		EXPECT_EQ(again.code, rhi::error_code::eOk);
	}

	TEST_P(unique_test, ADefaultOwnerHoldsNothingAndDestroysNothing)
	{
		rhi::unique_buffer owner;
		EXPECT_FALSE(owner.is_valid());
		EXPECT_FALSE(static_cast<bool>(owner));

		rhi::error error{};
		EXPECT_TRUE(owner.reset(error));
	}

	TEST_P(unique_test, CarriesTheDestroyPolicyItWasGiven)
	{
		const rhi::buffer_handle handle = make_buffer();

		rhi::unique_buffer owner(dev(), handle);
		EXPECT_EQ(owner.get_destroy_desc().policy, rhi::destroy_policy::eDeferUntilSafe);

		owner.set_destroy_desc(rhi::destroy_desc{ .policy = rhi::destroy_policy::eRequireAlreadyIdle });
		EXPECT_EQ(owner.get_destroy_desc().policy, rhi::destroy_policy::eRequireAlreadyIdle);

		rhi::error error{};
		rhi::queue queue = dev().get_queue(rhi::queue_type::eGraphics, 0, error);
		ASSERT_TRUE(test::ok(queue.is_valid(), error));
		ASSERT_TRUE(test::ok(queue.wait_idle(error), error));

		EXPECT_TRUE(test::ok(owner.reset(error), error)) << "the policy the owner was given did not reach the destroy";
	}

	TEST_P(unique_test, OwnsEveryResourceTypeTheDeviceCanDestroy)
	{
		static_assert(std::is_same_v<rhi::unique_buffer, rhi::unique<rhi::buffer_handle>>);
		static_assert(std::is_same_v<rhi::unique_texture, rhi::unique<rhi::texture_handle>>);
		static_assert(std::is_same_v<rhi::unique_texture_view, rhi::unique<rhi::texture_view_handle>>);
		static_assert(std::is_same_v<rhi::unique_sampler, rhi::unique<rhi::sampler_handle>>);
		static_assert(std::is_same_v<rhi::unique_heap, rhi::unique<rhi::heap_handle>>);
		static_assert(std::is_same_v<rhi::unique_descriptor_set_layout, rhi::unique<rhi::descriptor_set_layout_handle>>);
		static_assert(std::is_same_v<rhi::unique_pipeline_layout, rhi::unique<rhi::pipeline_layout_handle>>);
		static_assert(std::is_same_v<rhi::unique_graphics_pipeline, rhi::unique<rhi::graphics_pipeline_handle>>);
		static_assert(std::is_same_v<rhi::unique_compute_pipeline, rhi::unique<rhi::compute_pipeline_handle>>);
		static_assert(std::is_same_v<rhi::unique_ray_tracing_pipeline, rhi::unique<rhi::ray_tracing_pipeline_handle>>);
		static_assert(std::is_same_v<rhi::unique_pipeline_cache, rhi::unique<rhi::pipeline_cache_handle>>);
		static_assert(std::is_same_v<rhi::unique_acceleration_structure, rhi::unique<rhi::acceleration_structure_handle>>);
		static_assert(std::is_same_v<rhi::unique_query_pool, rhi::unique<rhi::query_pool_handle>>);
		static_assert(std::is_same_v<rhi::unique_timeline, rhi::unique<rhi::timeline_handle>>);
		static_assert(std::is_same_v<rhi::unique_binary_semaphore, rhi::unique<rhi::binary_semaphore_handle>>);

		SUCCEED();
	}

	TEST(UniqueNames, TheWholeLifetimeOnlyTierSitsTogetherInOneNamespace)
	{
		static_assert(std::is_same_v<decltype(std::declval<rhi::unique_buffer>().owner()), rhi::device>);
		static_assert(std::is_same_v<decltype(std::declval<rhi::unique_device>().get()), rhi::device>);

		SUCCEED();
	}

} // namespace
