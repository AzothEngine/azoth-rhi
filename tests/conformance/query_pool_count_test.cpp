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

#include "conformance/matchers.hpp"
#include "conformance/samples.hpp"
#include "harness/backends.hpp"

#include <gtest/gtest.h>

namespace rhi  = azo::rhi;
namespace test = azo::rhi::test;

namespace
{

	class query_pool_count_test : public test::backend_test
	{
	};

	AZO_RHI_BACKEND_SUITE(query_pool_count_test);

	TEST_P(query_pool_count_test, RefusesAPoolThatAskedForNoQueries)
	{
		rhi::error error{};
		const rhi::query_pool_handle pool = dev().create_query_pool(test::samples::timestamp_pool(0), error);
		EXPECT_FALSE(pool.is_valid()) << "a query pool that asked for no queries was created";
		EXPECT_TRUE(test::error_is_populated(error));

		if (pool.is_valid())
		{
			EXPECT_TRUE(test::ok(dev().destroy(pool, {}, &error), error));
		}
	}

	TEST_P(query_pool_count_test, CreatesAPoolThatAskedForOne)
	{
		AZO_RHI_REQUIRE_CAP(caps().supportsTimestampQueries || is_null_backend(), "timestamp queries");

		rhi::error error{};
		const rhi::query_pool_handle pool = dev().create_query_pool(test::samples::timestamp_pool(1), error);
		ASSERT_TRUE(test::ok(pool.is_valid(), error));
		EXPECT_TRUE(test::ok(dev().destroy(pool, {}, &error), error));
	}

} // namespace
