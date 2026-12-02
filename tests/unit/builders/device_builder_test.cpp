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

#include "azoth/rhi/builders/device_builder.hpp"
#include "azoth/rhi/core/result.hpp"
#include "azoth/rhi/device/api_tags.hpp"
#include "azoth/rhi/device/device.hpp"
#include "azoth/rhi/device/selection.hpp"
#include "azoth/core/stl/array.hpp"

#include "conformance/matchers.hpp"

#include <gtest/gtest.h>

#include <span>

namespace rhi  = azo::rhi;
namespace test = azo::rhi::test;

namespace
{

	[[nodiscard]] rhi::result<rhi::unique_device> build_against_nothing(const rhi::device_builder & builder)
	{
		rhi::graphics_api_registry registry;
		constexpr azo::array preferred{ rhi::null_api::Id };

		return builder.build(registry, preferred);
	}

	TEST(DeviceBuilder, RejectsAnEmptyPreferredApiList)
	{
		rhi::graphics_api_registry registry;
		const rhi::result<rhi::unique_device> device = rhi::device_builder{}.build(registry, std::span<const rhi::graphics_api_id>{});

		EXPECT_TRUE(test::failed(device, rhi::error_code::eInvalidArgument));
		EXPECT_TRUE(test::error_is_populated(device.get_error()));
	}

	TEST(DeviceBuilder, SuppliesOneGraphicsQueueWhenNothingWasAskedFor)
	{
		const rhi::result<rhi::unique_device> device = build_against_nothing(rhi::device_builder{});

		EXPECT_TRUE(test::failed(device, rhi::error_code::eUnsupportedApi));
	}

	TEST(DeviceBuilder, RejectsARequestWithNoQueuesAtAll)
	{
		const rhi::result<rhi::unique_device> device = build_against_nothing(rhi::device_builder{}.default_graphics_queue(false));

		EXPECT_TRUE(test::failed(device, rhi::error_code::eInvalidArgument));
	}

	TEST(DeviceBuilder, RejectsAQueueRequestForZeroQueues)
	{
		const rhi::result<rhi::unique_device> device = build_against_nothing(rhi::device_builder{}.graphics_queue(0));

		EXPECT_TRUE(test::failed(device, rhi::error_code::eInvalidArgument));
	}

	TEST(DeviceBuilder, RejectsRequiringASwapchainWithoutAGraphicsQueue)
	{
		const rhi::result<rhi::unique_device> device =
			build_against_nothing(rhi::device_builder{}.default_graphics_queue(false).clear_queues().compute_queue().require_swapchain(true));

		EXPECT_TRUE(test::failed(device, rhi::error_code::eInvalidArgument));
	}

	TEST(DeviceBuilder, AllowsAComputeOnlyDeviceOnceTheSwapchainRequirementIsDropped)
	{
		const rhi::result<rhi::unique_device> device =
			build_against_nothing(rhi::device_builder{}.default_graphics_queue(false).clear_queues().compute_queue().require_swapchain(false));

		EXPECT_TRUE(test::failed(device, rhi::error_code::eUnsupportedApi)) << "a headless compute request was rejected by validation";
	}

	TEST(DeviceBuilder, ClearQueuesDropsTheExplicitRequestsAndKeepsTheDefaultSetting)
	{
		const rhi::result<rhi::unique_device> cleared = build_against_nothing(rhi::device_builder{}.compute_queue().copy_queue().clear_queues());
		EXPECT_TRUE(test::failed(cleared, rhi::error_code::eUnsupportedApi));

		const rhi::result<rhi::unique_device> empty = build_against_nothing(rhi::device_builder{}.compute_queue().default_graphics_queue(false).clear_queues());
		EXPECT_TRUE(test::failed(empty, rhi::error_code::eInvalidArgument));
	}

	TEST(DeviceBuilder, ReplacesRatherThanDuplicatesARepeatedQueueType)
	{
		const rhi::result<rhi::unique_device> device = build_against_nothing(rhi::device_builder{}.graphics_queue(4).graphics_queue(1));

		EXPECT_TRUE(test::failed(device, rhi::error_code::eUnsupportedApi));
	}

	TEST(DeviceBuilder, BuildsARealDeviceThroughARegisteredBackend)
	{
		rhi::graphics_api_registry registry;
		ASSERT_TRUE(test::ok(rhi::register_backend<rhi::null_api>(registry)));

		constexpr azo::array preferred{ rhi::null_api::Id };
		const rhi::result<rhi::unique_device> device =
			rhi::device_builder{}.require_swapchain(false).debug_name("azoth.rhi.test.builtDevice").build(registry, preferred);

		ASSERT_TRUE(test::ok(device));
		EXPECT_TRUE(device.value().is_valid());
		EXPECT_EQ(device.value().get().get_graphics_api_id(), rhi::null_api::Id);
	}

	TEST(DeviceBuilder, PassesQueueRequestsThroughToTheBackendRatherThanSwallowingThem)
	{
		rhi::graphics_api_registry registry;
		ASSERT_TRUE(test::ok(rhi::register_backend<rhi::null_api>(registry)));

		constexpr azo::array preferred{ rhi::null_api::Id };
		const rhi::result<rhi::unique_device> device = rhi::device_builder{}.require_swapchain(false).dedicated_compute_queue().build(registry, preferred);

		EXPECT_TRUE(test::failed(device, rhi::error_code::eUnsupportedFeature));
	}

	TEST(DeviceBuilder, CarriesTheRequestedQueueCountsIntoTheDeviceCaps)
	{
		rhi::graphics_api_registry registry;
		ASSERT_TRUE(test::ok(rhi::register_backend<rhi::null_api>(registry)));

		constexpr azo::array preferred{ rhi::null_api::Id };
		const rhi::result<rhi::unique_device> device =
			rhi::device_builder{}.require_swapchain(false).clear_queues().graphics_queue(2).compute_queue(1).build(registry, preferred);

		ASSERT_TRUE(test::ok(device));

		const rhi::device_caps & caps = device.value().get().get_caps();
		EXPECT_EQ(caps.graphicsQueueCount, 2u);
		EXPECT_EQ(caps.computeQueueCount, 1u);

		EXPECT_EQ(caps.copyQueueCount, 0u);
	}

	TEST(DeviceBuilder, DefaultQueueSetAsksForAllThreeTypes)
	{
		rhi::graphics_api_registry registry;
		ASSERT_TRUE(test::ok(rhi::register_backend<rhi::null_api>(registry)));

		constexpr azo::array preferred{ rhi::null_api::Id };
		rhi::device_desc desc{};
		desc.requireSwapchain = false;

		const rhi::result<rhi::unique_device> device = rhi::create_device(registry, preferred, desc);
		ASSERT_TRUE(test::ok(device));

		const rhi::device_caps & caps = device.value().get().get_caps();
		EXPECT_EQ(caps.graphicsQueueCount, 1u);
		EXPECT_EQ(caps.computeQueueCount, 1u);
		EXPECT_EQ(caps.copyQueueCount, 1u);
	}

	TEST(DeviceBuilder, ValidationRunsBeforeTheBackendIsConsulted)
	{
		rhi::graphics_api_registry registry;
		ASSERT_TRUE(test::ok(rhi::register_backend<rhi::null_api>(registry)));

		constexpr azo::array preferred{ rhi::null_api::Id };
		const rhi::result<rhi::unique_device> device = rhi::device_builder{}.require_swapchain(false).graphics_queue(0).build(registry, preferred);

		EXPECT_TRUE(test::failed(device, rhi::error_code::eInvalidArgument));
	}

} // namespace
