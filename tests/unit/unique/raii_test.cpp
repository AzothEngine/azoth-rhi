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
#include "azoth/rhi/core/resource_handles.hpp"
#include "azoth/rhi/core/result.hpp"
#include "azoth/rhi/device/api_tags.hpp"
#include "azoth/rhi/device/device.hpp"
#include "azoth/rhi/ownership/raii.hpp"
#include "azoth/rhi/ownership/unique.hpp"
#include "azoth/rhi/resources/descriptors.hpp"
#include "azoth/rhi/resources/texture_view.hpp"
#include "azoth/core/stl/array.hpp"

#include "conformance/matchers.hpp"
#include "conformance/samples.hpp"
#include "harness/backends.hpp"
#include "harness/environment.hpp"

#include <gtest/gtest.h>

#include <type_traits>
#include <utility>

namespace rhi  = azo::rhi;
namespace raii = azo::rhi::raii;
namespace test = azo::rhi::test;

namespace
{

	class raii_test : public test::backend_test
	{
	protected:
		[[nodiscard]] raii::device adopt()
		{
			const azo::array only{ current_backend().id };
			rhi::result<rhi::unique_device> owner = rhi::create_device(harness().registry(), only, make_device_desc());
			EXPECT_TRUE(test::ok(owner));

			return raii::device{ std::move(owner.value()) };
		}
	};

	AZO_RHI_BACKEND_SUITE(raii_test);

	TEST(Raii, TierTwoCompleteness)
	{
		static_assert(raii::detail_raii::device_destroyable<rhi::buffer_handle> && raii::detail_raii::Owns<raii::buffer>);
		static_assert(raii::detail_raii::device_destroyable<rhi::texture_handle> && raii::detail_raii::Owns<raii::texture>);
		static_assert(raii::detail_raii::device_destroyable<rhi::texture_view_handle> && raii::detail_raii::Owns<raii::texture_view>);
		static_assert(raii::detail_raii::device_destroyable<rhi::sampler_handle> && raii::detail_raii::Owns<raii::sampler>);
		static_assert(raii::detail_raii::device_destroyable<rhi::heap_handle> && raii::detail_raii::Owns<raii::heap>);
		static_assert(raii::detail_raii::device_destroyable<rhi::descriptor_set_layout_handle> && raii::detail_raii::Owns<raii::descriptor_set_layout>);
		static_assert(raii::detail_raii::device_destroyable<rhi::pipeline_layout_handle> && raii::detail_raii::Owns<raii::pipeline_layout>);
		static_assert(raii::detail_raii::device_destroyable<rhi::graphics_pipeline_handle> && raii::detail_raii::Owns<raii::graphics_pipeline>);
		static_assert(raii::detail_raii::device_destroyable<rhi::compute_pipeline_handle> && raii::detail_raii::Owns<raii::compute_pipeline>);
		static_assert(raii::detail_raii::device_destroyable<rhi::ray_tracing_pipeline_handle> && raii::detail_raii::Owns<raii::ray_tracing_pipeline>);
		static_assert(raii::detail_raii::device_destroyable<rhi::pipeline_cache_handle> && raii::detail_raii::Owns<raii::pipeline_cache>);
		static_assert(raii::detail_raii::device_destroyable<rhi::acceleration_structure_handle> && raii::detail_raii::Owns<raii::acceleration_structure>);
		static_assert(raii::detail_raii::device_destroyable<rhi::query_pool_handle> && raii::detail_raii::Owns<raii::query_pool>);
		static_assert(raii::detail_raii::device_destroyable<rhi::timeline_handle> && raii::detail_raii::Owns<raii::timeline>);
		static_assert(raii::detail_raii::device_destroyable<rhi::binary_semaphore_handle> && raii::detail_raii::Owns<raii::binary_semaphore>);

		static_assert(raii::detail_raii::Borrows<raii::command_list>);
		static_assert(raii::detail_raii::Borrows<raii::descriptor_set>);

		static_assert(raii::detail_raii::Borrows<raii::queue>);
		static_assert(raii::detail_raii::Borrows<raii::command_pool>);
		static_assert(raii::detail_raii::Borrows<raii::descriptor_arena>);
		static_assert(raii::detail_raii::Borrows<raii::swapchain>);

		static_assert(raii::detail_raii::device_destroyable<rhi::descriptor_set_handle> && raii::detail_raii::Borrows<raii::descriptor_set>,
			"a descriptor set is destroyable on the device and must stay borrowed");

		static_assert(!raii::detail_raii::device_destroyable<rhi::descriptor_arena_handle>);

		SUCCEED();
	}

	TEST(Raii, ANullDeviceIsHarmlessToDestroy)
	{
		raii::device device;
		EXPECT_FALSE(device.is_valid());

		raii::device moved = std::move(device);
		EXPECT_FALSE(moved.is_valid());

		static_assert(!std::is_copy_constructible_v<raii::device>);
		static_assert(std::is_move_constructible_v<raii::device>);
	}

	TEST_P(raii_test, TierParity)
	{
		raii::device device = adopt();
		ASSERT_TRUE(device.is_valid());

		const rhi::texture_handle never{};

		rhi::error flat{};
		const rhi::texture_view_handle fromFlat = device.get().create_texture_view(never, rhi::texture_view_desc{}, flat);
		ASSERT_FALSE(fromFlat.is_valid()) << "the flat API accepted a texture it never handed out, so there is no failure to compare";

		const rhi::result<rhi::texture_view_handle> fromTierOne = device.get().create_texture_view_with_result(never, rhi::texture_view_desc{});
		ASSERT_FALSE(fromTierOne.has_value());

		const rhi::result<raii::texture_view> fromTierTwo = device.create_texture_view(never, rhi::texture_view_desc{});
		ASSERT_FALSE(fromTierTwo.has_value());

		EXPECT_EQ(fromTierOne.get_error().code, flat.code) << "the result form and the error out-parameter form disagree about why this failed";
		EXPECT_EQ(fromTierTwo.get_error().code, flat.code) << "tier two reports a different code than the flat API it forwards to";
		EXPECT_TRUE(test::error_is_populated(fromTierTwo.get_error())) << "tier two lost the diagnostic on its way out";
	}

	TEST_P(raii_test, VendsWhatItCreatesAndDestroysItAtScopeExit)
	{
		raii::device device = adopt();
		ASSERT_TRUE(device.is_valid());

		rhi::buffer_handle raw{};
		{
			rhi::result<raii::buffer> buffer = device.create_buffer(test::samples::storage_buffer());
			ASSERT_TRUE(test::ok(buffer));
			ASSERT_TRUE(buffer.value().is_valid());
			raw = buffer.value().get();
		}

		if (test::ValidatesHandles)
		{
			rhi::error error{};
			EXPECT_FALSE(device.get().destroy(raw, {}, &error)) << "the scope ended without destroying the buffer tier two vended";
		}
	}

	TEST_P(raii_test, DestructionOrder)
	{
		rhi::buffer_handle raw{};

		{
			raii::device device = adopt();
			ASSERT_TRUE(device.is_valid());

			rhi::result<raii::buffer> buffer = device.create_buffer(test::samples::storage_buffer());
			ASSERT_TRUE(test::ok(buffer));
			raw = buffer.value().get();

			rhi::error error{};
			EXPECT_TRUE(test::ok(buffer.value().reset(error), error));
			EXPECT_FALSE(buffer.value().is_valid());
		}

		EXPECT_TRUE(raw.is_valid()) << "destroying the owner changed the caller's copy of the handle";
	}

	TEST_P(raii_test, ResetOutlivesItsBorrowings)
	{
		if constexpr (!test::ValidatesHandles)
		{
			GTEST_SKIP() << "handle liveness is not tracked under " << AZOTH_RHI_TEST_CONFIGURATION_NAME;
		}

		raii::device device = adopt();
		ASSERT_TRUE(device.is_valid());

		const test::samples::uniform_layout layout;

		rhi::error error{};
		const rhi::result<rhi::descriptor_set_layout_handle> setLayout = device.get().create_descriptor_set_layout_with_result(layout.desc());
		ASSERT_TRUE(test::ok(setLayout));

		rhi::result<raii::descriptor_arena> arena = device.create_descriptor_arena(test::samples::descriptor_arena());
		ASSERT_TRUE(test::ok(arena));

		const raii::descriptor_set borrowed = arena.value().allocate(
			rhi::descriptor_set_alloc_desc{
				.layout					 = setLayout.value(),
				.variableDescriptorCount = 0,
				.debugName				 = "azoth.rhi.test.borrowed",
			},
			error);
		ASSERT_TRUE(test::ok(borrowed.is_valid(), error));

		ASSERT_TRUE(test::ok(arena.value().reset(rhi::retire_point{}, error), error));

		error = {};
		EXPECT_FALSE(device.get().destroy(borrowed, {}, &error)) << "a descriptor set survived the reset of the arena that owns it";
		EXPECT_TRUE(test::error_is_populated(error)) << "the refusal came back with no diagnostic";

		AZO_DISCARD(device.get().destroy(setLayout.value(), {}, &error));
	}

} // namespace
