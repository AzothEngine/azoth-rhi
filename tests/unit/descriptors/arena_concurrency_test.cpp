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

#include "azoth/rhi/core/resource_handles.hpp"
#include "azoth/rhi/core/result.hpp"
#include "azoth/rhi/device/device.hpp"
#include "azoth/rhi/resources/descriptors.hpp"
#include "azoth/core/stl/flat_hash_set.hpp"
#include "azoth/core/stl/vector.hpp"

#include "conformance/matchers.hpp"
#include "conformance/samples.hpp"
#include "harness/backends.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint> // NOLINT
#include <thread>

namespace rhi  = azo::rhi;
namespace test = azo::rhi::test;

namespace
{

	class arena_concurrency_test : public test::backend_test
	{
	};

	AZO_RHI_BACKEND_SUITE(arena_concurrency_test);

	TEST_P(arena_concurrency_test, ConcurrentArenaAllocationIsGuardedByTheRhi)
	{
		rhi::error error{};
		const test::samples::uniform_layout layout;
		const rhi::descriptor_set_layout_handle setLayout = dev().create_descriptor_set_layout(layout.desc(), error);
		ASSERT_TRUE(test::ok(setLayout.is_valid(), error));

		constexpr int perThread = 200;

		rhi::error firstError{};
		rhi::error secondError{};
		rhi::descriptor_arena first	 = dev().create_descriptor_arena(test::samples::descriptor_arena(256, 1024), firstError);
		rhi::descriptor_arena second = dev().create_descriptor_arena(test::samples::descriptor_arena(256, 1024), secondError);
		ASSERT_TRUE(test::ok(first.is_valid(), firstError));
		ASSERT_TRUE(test::ok(second.is_valid(), secondError));

		const auto hammer = [setLayout](rhi::descriptor_arena & arena, azo::vector<rhi::descriptor_set_handle> & out)
		{
			for (int index = 0; index < perThread; ++index)
			{
				rhi::error allocError{};
				out.push_back(arena.allocate(
					rhi::descriptor_set_alloc_desc{
						.layout					 = setLayout,
						.variableDescriptorCount = 0,
						.debugName				 = "azoth.rhi.test.concurrentSet",
					},
					allocError));
			}
		};

		azo::vector<rhi::descriptor_set_handle> fromFirst;
		azo::vector<rhi::descriptor_set_handle> fromSecond;
		fromFirst.reserve(perThread);
		fromSecond.reserve(perThread);

		std::thread firstThread(
			[&]
			{
				hammer(first, fromFirst);
			});

		std::thread secondThread(
			[&]
			{
				hammer(second, fromSecond);
			});
		firstThread.join();
		secondThread.join();

		azo::flat_hash_set<std::uint64_t> seen;
		for (const azo::vector<rhi::descriptor_set_handle> * batch : { &fromFirst, &fromSecond })
		{
			for (const rhi::descriptor_set_handle handle : *batch)
			{
				ASSERT_TRUE(handle.is_valid()) << "an allocation inside the arena's declared capacity was refused";
				const auto key = (static_cast<std::uint64_t>(handle.index) << 32U) | handle.generation;
				EXPECT_TRUE(seen.insert(key).second) << "two sets came back naming index " << handle.index << " generation " << handle.generation;
			}
		}

		EXPECT_EQ(seen.size(), static_cast<std::size_t>(2 * perThread));
	}

} // namespace
