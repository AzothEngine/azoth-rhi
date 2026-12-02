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

#include "azoth/rhi/commands/command.hpp"
#include "azoth/rhi/commands/sync.hpp"
#include "azoth/rhi/core/enums.hpp"
#include "azoth/rhi/core/resource_handles.hpp"
#include "azoth/rhi/core/result.hpp"
#include "azoth/rhi/device/device.hpp"

#include "conformance/matchers.hpp"
#include "conformance/recording.hpp"
#include "conformance/samples.hpp"
#include "harness/backends.hpp"

#include <gtest/gtest.h>

#include <cstdint> // NOLINT

namespace rhi  = azo::rhi;
namespace test = azo::rhi::test;

namespace
{

	class timestamp_stage_test : public test::backend_test
	{
	};

	AZO_RHI_BACKEND_SUITE(timestamp_stage_test);

	constexpr std::uint32_t PoolQueries = 4;

	static_assert(rhi::queue_can_name_stage(rhi::queue_type::eGraphics, rhi::stage::eColorOutput));
	static_assert(!rhi::queue_can_name_stage(rhi::queue_type::eCompute, rhi::stage::eColorOutput));
	static_assert(!rhi::queue_can_name_stage(rhi::queue_type::eCopy, rhi::stage::eCompute));
	static_assert(rhi::queue_can_name_stage(rhi::queue_type::eCopy, rhi::stage::eAllCommands));

	TEST_P(timestamp_stage_test, RefusesAGraphicsStageOnACopyList)
	{
		AZO_RHI_REQUIRE_CAP(caps().supportsTimestampQueries, "timestamp queries");

		AZO_RHI_REQUIRE_HANDLE_VALIDATION();

		rhi::error error{};
		const rhi::query_pool_handle pool = dev().create_query_pool(test::samples::timestamp_pool(PoolQueries), error);
		ASSERT_TRUE(test::ok(pool.is_valid(), error));

		{
			test::recording recording(dev(), rhi::queue_type::eCopy);
			ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));

			rhi::error stageError{};
			EXPECT_FALSE(recording.list().write_timestamp(pool, 0, rhi::stage::eColorOutput, stageError))
				<< "a copy list wrote a timestamp at a stage only a graphics queue runs";
			EXPECT_TRUE(test::error_is_populated(stageError));

			EXPECT_TRUE(test::ok(recording.list().write_timestamp(pool, 0, rhi::stage::eCopy, error), error));

			EXPECT_TRUE(recording.end());
		}

		EXPECT_TRUE(test::ok(dev().destroy(pool, {}, &error), error));
	}

	TEST_P(timestamp_stage_test, AcceptsTheSameGraphicsStageOnAGraphicsList)
	{
		AZO_RHI_REQUIRE_CAP(caps().supportsTimestampQueries, "timestamp queries");

		rhi::error error{};
		const rhi::query_pool_handle pool = dev().create_query_pool(test::samples::timestamp_pool(PoolQueries), error);
		ASSERT_TRUE(test::ok(pool.is_valid(), error));

		{
			test::recording recording(dev());
			ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));

			EXPECT_TRUE(test::ok(recording.list().write_timestamp(pool, 0, rhi::stage::eColorOutput, error), error));
			EXPECT_TRUE(recording.end());
		}

		EXPECT_TRUE(test::ok(dev().destroy(pool, {}, &error), error));
	}

	TEST_P(timestamp_stage_test, RefusesAGraphicsStageOnAComputeList)
	{
		AZO_RHI_REQUIRE_CAP(caps().supportsTimestampQueries, "timestamp queries");

		AZO_RHI_REQUIRE_HANDLE_VALIDATION();

		rhi::error error{};
		const rhi::query_pool_handle pool = dev().create_query_pool(test::samples::timestamp_pool(PoolQueries), error);
		ASSERT_TRUE(test::ok(pool.is_valid(), error));

		{
			test::recording recording(dev(), rhi::queue_type::eCompute);
			ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));

			rhi::error stageError{};
			EXPECT_FALSE(recording.list().write_timestamp(pool, 0, rhi::stage::eVertexWork, stageError))
				<< "a compute list wrote a timestamp at a stage only a graphics queue runs";
			EXPECT_TRUE(test::error_is_populated(stageError));

			EXPECT_TRUE(test::ok(recording.list().write_timestamp(pool, 0, rhi::stage::eCompute, error), error));

			EXPECT_TRUE(recording.end());
		}

		EXPECT_TRUE(test::ok(dev().destroy(pool, {}, &error), error));
	}

} // namespace
