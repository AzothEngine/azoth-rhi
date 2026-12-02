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

#include "azoth/rhi/backend/dispatch.hpp"
#include "azoth/rhi/device/device.hpp"
#include "azoth/rhi/device/threading.hpp"
#include "azoth/rhi/host/allocator.hpp"

#include "conformance/matchers.hpp"
#include "conformance/samples.hpp"
#include "harness/backends.hpp"
#include "harness/spies.hpp"

#include <gtest/gtest.h>

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint> // NOLINT
#include <limits>
#include <new>
#include <string>
#include <type_traits>
#include <vector>

namespace rhi  = azo::rhi;
namespace test = azo::rhi::test;

namespace
{

	class allocator_seam_test : public testing::Test
	{
	protected:
		void TearDown() override
		{
			ASSERT_EQ(rhi::get_device_memory_allocator(), nullptr) << "a case leaked its device allocator into the next one";
		}
	};

	TEST_F(allocator_seam_test, NothingIsInstalledByDefault)
	{
		EXPECT_EQ(rhi::get_device_memory_allocator(), nullptr);
	}

	TEST_F(allocator_seam_test, InstallingADeviceAllocatorIsVisibleAndReversible)
	{
		test::recording_device_allocator allocator;
		{
			const test::scoped_device_allocator scope(&allocator);
			EXPECT_EQ(rhi::get_device_memory_allocator(), &allocator);
		}

		EXPECT_EQ(rhi::get_device_memory_allocator(), nullptr);
	}

	TEST_F(allocator_seam_test, ADeviceAllocatorReportsNoStatisticsByDefault)
	{
		class minimal_allocator final : public rhi::device_memory_allocator
		{
		public:
			bool allocate(rhi::device /*device*/, const rhi::memory_request & /*request*/, rhi::memory_span & /*out*/) override
			{
				return false;
			}

			void free(rhi::device /*device*/, const rhi::memory_span & /*span*/) override {}
		};

		const minimal_allocator allocator;
		const rhi::memory_stats stats = allocator.stats();

		EXPECT_EQ(stats.heapCount, 0u);
		EXPECT_EQ(stats.liveAllocations, 0u);
	}

	TEST_F(allocator_seam_test, AMemorySpanIsValidOnlyOnceItNamesAHeap)
	{
		constexpr rhi::memory_span empty{};
		static_assert(!empty.is_valid());

		constexpr rhi::memory_span granted
		{
			.heap =
				rhi::heap_handle{
					.index		= 2,
					.generation = 1,
				},
			.offset	  = 0,
			.size	  = 256,
			.userData = nullptr,
		};
		static_assert(granted.is_valid());

		SUCCEED();
	}

	TEST_F(allocator_seam_test, HeapTypeForUsageMapsEveryMemoryUsageOntoAHeapClass)
	{
		static_assert(rhi::heap_type_for_usage(rhi::memory_usage::eCpuUpload) == rhi::heap_type::eCpuUpload);
		static_assert(rhi::heap_type_for_usage(rhi::memory_usage::eCpuToGpu) == rhi::heap_type::eCpuUpload);
		static_assert(rhi::heap_type_for_usage(rhi::memory_usage::eCpuReadback) == rhi::heap_type::eCpuReadback);

		static_assert(rhi::heap_type_for_usage(rhi::memory_usage::eGpuOnly) == rhi::heap_type::eGpuLocal);
		static_assert(rhi::heap_type_for_usage(rhi::memory_usage::eGpuToCpu) == rhi::heap_type::eGpuLocal);
		static_assert(rhi::heap_type_for_usage(rhi::memory_usage::eTransient) == rhi::heap_type::eGpuLocal);
		static_assert(rhi::heap_type_for_usage(rhi::memory_usage::eReserved) == rhi::heap_type::eGpuLocal);

		SUCCEED();
	}

	TEST_F(allocator_seam_test, TheAllocatorInterfacesAreNeitherCopyableNorMovable)
	{
		static_assert(!std::is_copy_constructible_v<rhi::device_memory_allocator>);
		static_assert(!std::is_move_constructible_v<rhi::device_memory_allocator>);

		SUCCEED();
	}

	class device_allocator_routing_test : public test::backend_test
	{
	};

	AZO_RHI_BACKEND_SUITE(device_allocator_routing_test);

	TEST_P(device_allocator_routing_test, TwoAllocatorsOneProcess)
	{
		test::recording_device_allocator first;
		test::recording_device_allocator second;

		rhi::device_desc firstDesc	= test::default_device_desc();
		firstDesc.allocator			= &first;
		rhi::device_desc secondDesc = test::default_device_desc();
		secondDesc.allocator		= &second;

		const test::device_harness one{ current_backend(), firstDesc };
		const test::device_harness two{ current_backend(), secondDesc };
		if (!one.is_valid() || !two.is_valid())
		{
			GTEST_SKIP() << current_backend().displayName << " cannot place resources, so it cannot honor an allocator";
		}

		rhi::error error{};
		const rhi::buffer_handle fromOne = one.get().create_buffer(test::samples::storage_buffer(), error);
		ASSERT_TRUE(test::ok(fromOne.is_valid(), error));

		EXPECT_EQ(first.outstanding_spans(), 1u) << "a create did not reach the allocator its device was given";
		EXPECT_EQ(second.outstanding_spans(), 0u) << "one device's create reached another device's allocator";

		const rhi::buffer_handle fromTwo = two.get().create_buffer(test::samples::storage_buffer(), error);
		ASSERT_TRUE(test::ok(fromTwo.is_valid(), error));

		EXPECT_EQ(first.outstanding_spans(), 1u);
		EXPECT_EQ(second.outstanding_spans(), 1u) << "the second device's create did not reach its own allocator";

		EXPECT_TRUE(test::ok(one.get().destroy(fromOne, {}, &error), error));
		EXPECT_TRUE(test::ok(two.get().destroy(fromTwo, {}, &error), error));
		EXPECT_EQ(first.outstanding_spans(), 1u) << "a deferred destroy released its span before the collect";

		EXPECT_TRUE(test::ok(one.get().collect_garbage(error), error));
		EXPECT_EQ(first.outstanding_spans(), 0u) << "a collect did not return the span its device's allocator granted";
		EXPECT_EQ(second.outstanding_spans(), 1u) << "one device's collect returned another device's span";

		EXPECT_TRUE(test::ok(two.get().collect_garbage(error), error));
		EXPECT_EQ(second.outstanding_spans(), 0u);
	}

	TEST_P(device_allocator_routing_test, NoGlobalLockWhenSingleThreaded)
	{
		test::scheduler scheduler;
		test::recording_device_allocator allocator;

		rhi::device_desc desc = test::default_device_desc();
		desc.threading		  = rhi::threading_mode::eSingleThreaded;
		desc.sync			  = scheduler.ops();
		desc.allocator		  = &allocator;

		const test::device_harness device{ current_backend(), desc };
		if (!device.is_valid())
		{
			GTEST_SKIP() << current_backend().displayName << " cannot place resources, so it cannot honor an allocator";
		}

		rhi::error error{};
		const rhi::buffer_handle buffer = device.get().create_buffer(test::samples::storage_buffer(), error);
		ASSERT_TRUE(test::ok(buffer.is_valid(), error));
		EXPECT_EQ(allocator.outstanding_spans(), 1u) << "the create did not route through the installed allocator";

		EXPECT_TRUE(test::ok(device.get().destroy(buffer, {}, &error), error));
		EXPECT_TRUE(test::ok(device.get().collect_garbage(error), error));

		EXPECT_EQ(scheduler.acquired.load(std::memory_order_relaxed), 0u) << "a single threaded device took a lock on the create path";
		EXPECT_EQ(scheduler.created.load(std::memory_order_relaxed), 0u) << "a single threaded device asked the host for a lock it cannot need";
	}

	TEST_P(device_allocator_routing_test, NoGuardAcrossAReentrantCall)
	{
		test::scheduler scheduler;
		test::recording_device_allocator allocator;

		rhi::device_desc desc = test::default_device_desc();
		desc.threading		  = rhi::threading_mode::eCooperative;
		desc.sync			  = scheduler.ops();
		desc.allocator		  = &allocator;

		const test::device_harness device{ current_backend(), desc };
		if (!device.is_valid())
		{
			GTEST_SKIP() << current_backend().displayName << " cannot place resources, so it cannot honor an allocator";
		}

		scheduler.peakHeld.store(0, std::memory_order_relaxed);

		rhi::error error{};
		const rhi::buffer_handle buffer = device.get().create_buffer(test::samples::storage_buffer(), error);
		ASSERT_TRUE(test::ok(buffer.is_valid(), error));
		EXPECT_EQ(scheduler.peakHeld.load(std::memory_order_relaxed), 1u) << "a buffer create held one guard while taking another";

		const rhi::texture_handle texture = device.get().create_texture(test::samples::sampled_texture_2d(), error);
		ASSERT_TRUE(test::ok(texture.is_valid(), error));
		EXPECT_EQ(scheduler.peakHeld.load(std::memory_order_relaxed), 1u) << "a texture create held one guard while taking another";

		EXPECT_TRUE(test::ok(device.get().destroy(buffer, {}, &error), error));
		EXPECT_TRUE(test::ok(device.get().destroy(texture, {}, &error), error));
		EXPECT_TRUE(test::ok(device.get().collect_garbage(error), error));
		EXPECT_EQ(scheduler.peakHeld.load(std::memory_order_relaxed), 1u) << "a collect held one guard while taking another";
		EXPECT_EQ(allocator.outstanding_spans(), 0u);
	}

	TEST_P(device_allocator_routing_test, TheRhiNeverCallsTheAllocatorWhileHoldingAGuard)
	{
		test::recording_device_allocator allocator;

		rhi::device_desc desc = test::default_device_desc();
		desc.allocator		  = &allocator;

		const test::device_harness device{ current_backend(), desc };
		if (!device.is_valid())
		{
			GTEST_SKIP() << current_backend().displayName << " cannot place resources, so it cannot honor an allocator";
		}

		const std::uint64_t before = rhi::detail_rhi::reentrancy_violations();

		rhi::error error{};

		const rhi::buffer_handle immediate = device.get().create_buffer(test::samples::storage_buffer(), error);
		ASSERT_TRUE(test::ok(immediate.is_valid(), error));

		EXPECT_TRUE(test::ok(device.get().destroy(immediate, rhi::destroy_desc{ .policy = rhi::destroy_policy::eRequireAlreadyIdle }, &error), error));

		const rhi::buffer_handle deferred = device.get().create_buffer(test::samples::storage_buffer(), error);
		ASSERT_TRUE(test::ok(deferred.is_valid(), error));
		EXPECT_TRUE(test::ok(device.get().destroy(deferred, {}, &error), error));
		EXPECT_TRUE(test::ok(device.get().collect_garbage(error), error));

		EXPECT_EQ(rhi::detail_rhi::reentrancy_violations(), before) << "the RHI called the allocator while holding a device guard";
		EXPECT_EQ(allocator.outstanding_spans(), 0u) << "a span the allocator granted was never handed back";
	}

} // namespace
