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
#include "azoth/rhi/commands/command.hpp"
#include "azoth/rhi/core/resource_handles.hpp"
#include "azoth/rhi/core/result.hpp"
#include "azoth/rhi/device/device.hpp"
#include "azoth/core/stl/vector.hpp"

#include "conformance/matchers.hpp"
#include "conformance/samples.hpp"
#include "harness/backends.hpp"

#include <gtest/gtest.h>

#include <atomic>
#include <memory>
#include <thread>

namespace rhi  = azo::rhi;
namespace test = azo::rhi::test;

namespace
{

	class device_coexistence_test : public test::backend_test
	{
	protected:
		[[nodiscard]] static rhi::device_desc desc_with_mode(const rhi::validation_mode mode) AZO_NOEXCEPT
		{
			rhi::device_desc desc = test::default_device_desc();
			desc.validation		  = mode;

			return desc;
		}

		[[nodiscard]] std::unique_ptr<test::device_harness> make_device(const rhi::validation_mode mode) const
		{
			auto harness = std::make_unique<test::device_harness>(current_backend(), desc_with_mode(mode));
			if (!harness->is_valid())
			{
				const rhi::error error = harness->get_error();
				ADD_FAILURE() << current_backend().displayName
							  << " made a device for the fixture but not a second one: " << (error.message != nullptr ? error.message : "no diagnostic");
				return nullptr;
			}

			return harness;
		}
	};

	AZO_RHI_BACKEND_SUITE(device_coexistence_test);

	TEST_P(device_coexistence_test, TearsDownTwoDevicesThatWereCreatedWithDifferentValidationModes)
	{
		std::unique_ptr<test::device_harness> validating = make_device(rhi::validation_mode::eDeveloper);
		ASSERT_NE(validating, nullptr);

		std::unique_ptr<test::device_harness> quiet = make_device(rhi::validation_mode::eOff);
		ASSERT_NE(quiet, nullptr);

		quiet.reset();
		validating.reset();
	}

	TEST_P(device_coexistence_test, KeepsTheFirstDeviceUsableAfterASecondWithADifferentValidationModeIsCreated)
	{
		std::unique_ptr<test::device_harness> validating = make_device(rhi::validation_mode::eDeveloper);
		ASSERT_NE(validating, nullptr);

		std::unique_ptr<test::device_harness> quiet = make_device(rhi::validation_mode::eOff);
		ASSERT_NE(quiet, nullptr);

		rhi::error error{};
		rhi::device first = validating->get();

		const rhi::buffer_handle buffer = first.create_buffer(test::samples::storage_buffer(), error);
		ASSERT_TRUE(test::ok(buffer.is_valid(), error));

		rhi::command_pool pool = first.create_command_pool(test::samples::command_pool(), error);
		ASSERT_TRUE(test::ok(pool.is_valid(), error));

		rhi::command_list list = pool.allocate("azoth.rhi.test.coexistence", error);
		ASSERT_TRUE(test::ok(list.is_valid(), error));
		ASSERT_TRUE(test::ok(list.begin(error), error));
		EXPECT_TRUE(test::ok(list.clear_buffer(buffer, 0, test::samples::BufferSize, 0, error), error));
		EXPECT_TRUE(test::ok(list.end(error), error));

		EXPECT_TRUE(test::ok(first.destroy(buffer, {}, &error), error));
		EXPECT_TRUE(test::ok(first.collect_garbage(error), error));
		AZO_RHI_EXPECT_NO_VALIDATION_ERRORS(first, "a second device with a different validation mode was created alongside this one");
	}

	TEST_P(device_coexistence_test, TearsDownTwoDevicesThatWereCreatedWithTheSameValidationMode)
	{
		std::unique_ptr<test::device_harness> first = make_device(rhi::validation_mode::eDeveloper);
		ASSERT_NE(first, nullptr);

		std::unique_ptr<test::device_harness> second = make_device(rhi::validation_mode::eDeveloper);
		ASSERT_NE(second, nullptr);

		second.reset();
		first.reset();
	}

	TEST_P(device_coexistence_test, ConcurrentLifetimeIsGuardedByTheRhi)
	{
		constexpr int threads	= 4;
		constexpr int perThread = 8;

		std::atomic<int> created{ 0 };
		std::atomic<int> refused{ 0 };
		azo::vector<std::thread> workers;
		workers.reserve(threads);

		for (int worker = 0; worker < threads; ++worker)
		{
			workers.emplace_back(
				[&]
				{
					for (int i = 0; i < perThread; ++i)
					{
						const test::device_harness harness{ current_backend(), test::default_device_desc() };
						if (harness.is_valid())
						{
							created.fetch_add(1, std::memory_order_relaxed);
						}
						else
						{
							refused.fetch_add(1, std::memory_order_relaxed);
						}
					}
				});
		}

		for (std::thread & worker : workers)
		{
			worker.join();
		}

		EXPECT_EQ(created.load() + refused.load(), threads * perThread) << current_backend().displayName << " lost a device create between threads";
		EXPECT_GT(created.load(), 0) << current_backend().displayName << " refused every concurrent create, so this proved nothing";
	}

} // namespace
