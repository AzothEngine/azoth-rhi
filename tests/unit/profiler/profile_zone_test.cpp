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

#if defined(AZOTH_RHI_BACKEND_METAL) || defined(AZOTH_RHI_BACKEND_METAL4)

	#include "azoth/base/pp/noexcept.hpp"
	#include "azoth/core/platform/env.hpp"
	#include "azoth/core/stl/array.hpp"
	#include "azoth/rhi/backend/blocks/command_list.hpp"
	#include "azoth/rhi/backend/dispatch.hpp"
	#include "azoth/rhi/commands/command.hpp"
	#include "azoth/rhi/core/result.hpp"
	#include "azoth/rhi/device/device.hpp"
	#include "azoth/rhi/resources/resources.hpp"

	#include "harness/local_devices.hpp"
	#include "harness/native_zones.hpp"
	#include "harness/spies.hpp"
	#include "host/tracy_metal.hpp"

	#include <gtest/gtest.h>

	#include <cstddef>
	#include <memory>
	#include <string_view>
	#include <thread>

namespace rhi  = azo::rhi;
namespace test = azo::rhi::test;

namespace
{

	void hold(void * const context) AZO_NOEXCEPT
	{
		++*static_cast<int *>(context);
	}

	void drop(void * const context) AZO_NOEXCEPT
	{
		--*static_cast<int *>(context);
	}

	int g_ZonesEnded = 0;

	void count_end(rhi::detail_rhi::tracy_metal_zone & /*zone*/) AZO_NOEXCEPT
	{
		++g_ZonesEnded;
	}

	TEST(TracyMetalZone, AZoneStillOpenWhenDestroyedEndsItself)
	{
		g_ZonesEnded = 0;

		{
			rhi::detail_rhi::tracy_metal_zone zone;
			zone.finish = &count_end;
			EXPECT_TRUE(zone.open());
		}

		EXPECT_EQ(g_ZonesEnded, 1) << "a zone destroyed while open never ended";

		{
			rhi::detail_rhi::tracy_metal_zone zone;
			zone.finish = &count_end;
			zone.end();
			EXPECT_FALSE(zone.open());
			zone.end();
		}

		EXPECT_EQ(g_ZonesEnded, 2) << "a zone ended more than once";
	}

	TEST(ProfileZoneStack, TheInnermostLocationIsOnTop)
	{
		const azo::array<int, 2> locations{};
		int context = 0;
		rhi::detail_rhi::profile_zone_stack stack;
		EXPECT_EQ(stack.top(), nullptr);

		stack.push(&context, &locations.at(0), &hold, &drop);
		stack.push(&context, &locations.at(1), &hold, &drop);
		EXPECT_EQ(stack.context, &context);
		EXPECT_EQ(stack.top(), &locations.at(1));

		stack.pop();
		EXPECT_EQ(stack.top(), &locations.at(0));
		stack.pop();
		EXPECT_EQ(stack.top(), nullptr);
		stack.pop();
		EXPECT_EQ(stack.depth, 0u) << "a pop with no zone open underflowed the stack";
	}

	TEST(ProfileZoneStack, ZonesPastTheDeepestSlotStillBalance)
	{
		const azo::array<int, 20> locations{};
		int context = 0;
		rhi::detail_rhi::profile_zone_stack stack;
		const std::size_t slots = stack.locations.size();
		ASSERT_LT(slots, locations.size());
		for (const int & location : locations)
		{
			stack.push(&context, &location, &hold, &drop);
		}

		EXPECT_EQ(stack.top(), &locations.at(slots - 1));

		for (std::size_t open = locations.size(); open > slots; --open)
		{
			stack.pop();
		}

		EXPECT_EQ(stack.top(), &locations.at(slots - 1));
		stack.pop();
		EXPECT_EQ(stack.top(), &locations.at(slots - 2)) << "the zones opened past the last slot unbalanced the ones under them";
	}

	TEST(ProfileZoneStack, AContextIsHeldFromItsFirstPushUntilTheStackResets)
	{
		const int location = 0;
		int first		   = 0;
		int second		   = 0;
		{
			rhi::detail_rhi::profile_zone_stack stack;
			stack.push(&first, &location, &hold, &drop);
			stack.push(&first, &location, &hold, &drop);
			EXPECT_EQ(first, 1) << "a second zone under the same context held it twice";
			stack.pop();
			stack.pop();
			EXPECT_EQ(first, 1) << "closing the last zone let go of a context the list may still open encoders under";

			stack.push(&second, &location, &hold, &drop);
			EXPECT_EQ(first, 1) << "a second context let go of one an open encoder zone may still end under";
			EXPECT_EQ(second, 0);
			EXPECT_EQ(stack.top(), nullptr) << "a zone opened under a context the stack does not hold";
			stack.push(nullptr, &location, &hold, &drop);
			EXPECT_EQ(stack.top(), nullptr);
			stack.reset();
			EXPECT_EQ(first, 0);
			EXPECT_EQ(stack.top(), nullptr);

			stack.push(&second, &location, &hold, &drop);
			EXPECT_EQ(second, 1);
			EXPECT_EQ(stack.top(), &location);
		}

		EXPECT_EQ(second, 0) << "a stack destroyed with a context kept holding it";
	}

	class profile_zone_test : public test::local_backend_test
	{
	};

	AZO_RHI_LOCAL_BACKEND_SUITE(profile_zone_test);

	TEST_P(profile_zone_test, OnlyAMetalListPublishesTheProfileZoneBlock)
	{
		rhi::error error{};
		rhi::command_pool pool = dev().create_command_pool(rhi::command_pool_desc{ .debugName = "azoth.rhi.test.pool" }, error);
		ASSERT_TRUE(pool.is_valid());
		rhi::command_list list = pool.allocate("azoth.rhi.test.profileZone", error);
		ASSERT_TRUE(list.is_valid());

		void * const native = rhi::detail_rhi::native_impl_of(rhi::detail_rhi::facade_builder::impl_of(list));
		ASSERT_NE(native, nullptr);
		const auto * const block = rhi::detail_rhi::query_block<rhi::profile_zone_api>(native);
		if (backend_name().rfind("metal", 0) != 0)
		{
			EXPECT_EQ(block, nullptr);
			return;
		}

		ASSERT_NE(block, nullptr);
		EXPECT_NE(block->pushProfileZone, nullptr);
		EXPECT_NE(block->popProfileZone, nullptr);

		static constexpr int Location = 0;
		test::profile_zones::push_profile_zone(list, nullptr, &Location);
		test::profile_zones::pop_profile_zone(list);
		ASSERT_TRUE(list.begin(error));
		test::profile_zones::pop_profile_zone(list);
		test::profile_zones::push_profile_zone(list, nullptr, &Location);
		ASSERT_TRUE(list.end(error)) << "a zone left open kept the list from closing";
	}

	TEST_P(profile_zone_test, PushAndPopOnAListThatIsNotRecordingDoNothing)
	{
		const test::native_zone_context context(dev(), backend_name());
		if (context.get() == nullptr)
		{
			GTEST_SKIP() << "this build carries no Tracy bridge for this backend";
		}

		rhi::error error{};
		rhi::command_pool pool = dev().create_command_pool(rhi::command_pool_desc{ .debugName = "azoth.rhi.test.pool" }, error);
		ASSERT_TRUE(pool.is_valid());
		rhi::command_list list = pool.allocate("azoth.rhi.test.notRecording", error);
		ASSERT_TRUE(list.is_valid());

		test::profile_zones::push_profile_zone(list, context.get(), test::native_zone_location());
		test::native_zone_state state = test::read_native_zones(list, backend_name());
		ASSERT_TRUE(state.known);
		EXPECT_EQ(state.depth, 0u) << "a list that never began recorded a zone";
		EXPECT_EQ(state.context, nullptr) << "a list that never began took hold of a context";

		ASSERT_TRUE(list.begin(error));
		ASSERT_TRUE(list.end(error));
		test::profile_zones::push_profile_zone(list, context.get(), test::native_zone_location());
		state = test::read_native_zones(list, backend_name());
		EXPECT_EQ(state.depth, 0u) << "a list that stopped recording recorded a zone";
		EXPECT_EQ(state.context, nullptr) << "a list that stopped recording took hold of a context";
		test::profile_zones::pop_profile_zone(list);
		EXPECT_EQ(test::read_native_zones(list, backend_name()).depth, 0u);
	}

	TEST_P(profile_zone_test, PushAndPopFromAThreadThatDidNotBeginTheListDoNothing)
	{
		if (backend_name().rfind("metal", 0) != 0)
		{
			GTEST_SKIP() << "only a Metal list keeps a profile zone stack";
		}

		const test::local_device local(backend_name().c_str(), rhi::device_desc{ .validation = rhi::validation_mode::eDeveloper });
		ASSERT_TRUE(local.is_valid());

		rhi::error error{};
		rhi::command_pool pool = local.get().create_command_pool(rhi::command_pool_desc{ .debugName = "azoth.rhi.test.pool" }, error);
		ASSERT_TRUE(pool.is_valid());
		rhi::command_list list = pool.allocate("azoth.rhi.test.foreignThread", error);
		ASSERT_TRUE(list.is_valid());
		ASSERT_TRUE(list.begin(error));

		static constexpr int Location = 0;
		std::thread pusher(
			[&]
			{
				test::profile_zones::push_profile_zone(list, nullptr, &Location);
			});
		pusher.join();
		EXPECT_EQ(test::read_native_zones(list, backend_name()).depth, 0u) << "a zone pushed from another thread reached the list";

		test::profile_zones::push_profile_zone(list, nullptr, &Location);
		std::thread popper(
			[&]
			{
				test::profile_zones::pop_profile_zone(list);
			});
		popper.join();
		EXPECT_EQ(test::read_native_zones(list, backend_name()).depth, 1u) << "a zone popped from another thread reached the list";

		test::profile_zones::pop_profile_zone(list);
		ASSERT_TRUE(list.end(error));
	}

	TEST_P(profile_zone_test, ADeviceTornDownUnderARecordingListEndsItsEncoderZone)
	{
		if (backend_name() != "metal4")
		{
			GTEST_SKIP() << "only Metal 4 keeps a zone open across an encoder";
		}
	#ifdef TRACY_ON_DEMAND
		GTEST_SKIP() << "an on-demand zone with no viewer writes no stamp at teardown";
	#endif
		if (azo::getenv("MTL_DEBUG_LAYER") != "1")
		{
			GTEST_SKIP() << "Metal validation is off so a stamp under an open encoder would go unseen";
		}

		auto local = std::make_unique<test::local_device>("metal4");
		ASSERT_TRUE(local->is_valid());
		auto context = std::make_unique<test::native_zone_context>(local->get(), backend_name());
		if (context->get() == nullptr)
		{
			GTEST_SKIP() << "this build carries no Tracy bridge for Metal 4";
		}

		{
			rhi::error error{};
			const rhi::buffer_handle cells = local->get().create_buffer(
				rhi::buffer_desc{
					.size  = 256,
					.usage = rhi::flags<rhi::buffer_usage>(rhi::buffer_usage::eStorage) | rhi::buffer_usage::eCopyDst,
				},
				error);
			ASSERT_TRUE(cells.is_valid());
			rhi::command_pool pool = local->get().create_command_pool(rhi::command_pool_desc{ .debugName = "azoth.rhi.test.pool" }, error);
			ASSERT_TRUE(pool.is_valid());
			rhi::command_list list = pool.allocate("azoth.rhi.test.tornDown", error);
			ASSERT_TRUE(list.is_valid());
			ASSERT_TRUE(list.begin(error));
			test::profile_zones::push_profile_zone(list, context->get(), test::native_zone_location());
			ASSERT_TRUE(list.clear_buffer(cells, 0, 256, 0, error)) << (error.message != nullptr ? error.message : "");
			ASSERT_TRUE(test::read_native_zones(list, backend_name()).encoderZoneOpen) << "the clear opened no encoder zone";
		}

		context.reset();
		local.reset();
	}

} // namespace

#endif
