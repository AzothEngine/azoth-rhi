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
#include "azoth/rhi/commands/command.hpp"
#include "azoth/rhi/commands/sync.hpp"
#include "azoth/rhi/core/enums.hpp"
#include "azoth/rhi/core/resource_handles.hpp"
#include "azoth/rhi/core/result.hpp"
#include "azoth/rhi/device/device.hpp"
#include "azoth/core/stl/array.hpp"

#include "conformance/matchers.hpp"
#include "conformance/recording.hpp"
#include "conformance/samples.hpp"
#include "harness/backends.hpp"

#include <gtest/gtest.h>


namespace rhi  = azo::rhi;
namespace test = azo::rhi::test;

namespace
{

	class barrier_state_test : public test::backend_test
	{
	};

	AZO_RHI_BACKEND_SUITE(barrier_state_test);

	constexpr rhi::resource_state Nothing{};
	constexpr rhi::resource_state Discard{ .use = rhi::resource_use::eDiscard };
	constexpr rhi::resource_state CopyDst
	{
		.use	= rhi::resource_use::eCopyDst,
		.stages = rhi::stage::eCopy,
	};

	[[nodiscard]] rhi::buffer_handle make_buffer(rhi::device device, rhi::error & error)
	{
		return device.create_buffer(test::samples::storage_buffer(), error);
	}

	TEST_P(barrier_state_test, RefusesAnEmptyAfterStateOnAPlainBarrier)
	{
		AZO_RHI_REQUIRE_FULL_VALIDATION();

		rhi::error error{};
		const rhi::buffer_handle buffer = make_buffer(dev(), error);
		ASSERT_TRUE(test::ok(buffer.is_valid(), error));

		{
			test::recording recording(dev());
			ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));

			const azo::array empty
			{
				rhi::buffer_barrier{
					.buffer = buffer,
					.before = Nothing,
					.after	= Nothing,
				},
			};

			rhi::error emptyError{};
			EXPECT_FALSE(recording.list().barriers(rhi::barrier_batch{ .buffers = empty }, emptyError))
				<< "a barrier leaving the resource in no state at all was accepted";
			EXPECT_TRUE(test::error_is_populated(emptyError));

			AZO_DISCARD(recording.end());
		}

		EXPECT_TRUE(test::ok(dev().destroy(buffer, {}, &error), error));
	}

	TEST_P(barrier_state_test, AcceptsAnEmptyAfterStateOnAReleaseBarrier)
	{
		AZO_RHI_REQUIRE_FULL_VALIDATION();

		rhi::error error{};
		const rhi::buffer_handle buffer = make_buffer(dev(), error);
		ASSERT_TRUE(test::ok(buffer.is_valid(), error));

		{
			test::recording recording(dev());
			ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));

			const azo::array released
			{
				rhi::buffer_barrier{
					.buffer	   = buffer,
					.before	   = Nothing,
					.after	   = Nothing,
					.ownership = {
						.op			 = rhi::ownership_op::eRelease,
						.counterpart = rhi::queue_type::eCompute,
					},
				},
			};

			EXPECT_TRUE(test::ok(recording.list().barriers(rhi::barrier_batch{ .buffers = released }, error), error))
				<< "a release naming no after-state was refused";

			AZO_DISCARD(recording.end());
		}

		EXPECT_TRUE(test::ok(dev().destroy(buffer, {}, &error), error));
	}

	TEST_P(barrier_state_test, RefusesAnEmptyAfterStateOnAnAcquireBarrier)
	{
		AZO_RHI_REQUIRE_FULL_VALIDATION();

		rhi::error error{};
		const rhi::buffer_handle buffer = make_buffer(dev(), error);
		ASSERT_TRUE(test::ok(buffer.is_valid(), error));

		{
			test::recording recording(dev());
			ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));

			const azo::array released
			{
				rhi::buffer_barrier{
					.buffer	   = buffer,
					.before	   = Nothing,
					.after	   = Nothing,
					.ownership = {
						.op			 = rhi::ownership_op::eRelease,
						.counterpart = rhi::queue_type::eCompute,
					},
				},
			};
			ASSERT_TRUE(test::ok(recording.list().barriers(rhi::barrier_batch{ .buffers = released }, error), error));

			const azo::array acquired
			{
				rhi::buffer_barrier{
					.buffer	   = buffer,
					.before	   = Nothing,
					.after	   = Nothing,
					.ownership = {
						.op			 = rhi::ownership_op::eAcquire,
						.counterpart = rhi::queue_type::eCompute,
					},
				},
			};

			rhi::error acquireError{};
			EXPECT_FALSE(recording.list().barriers(rhi::barrier_batch{ .buffers = acquired }, acquireError))
				<< "an acquire naming no after-state was accepted, so the release exemption is reaching the wrong half";
			EXPECT_TRUE(test::error_is_populated(acquireError));

			AZO_DISCARD(recording.end());
		}

		EXPECT_TRUE(test::ok(dev().destroy(buffer, {}, &error), error));
	}

	TEST_P(barrier_state_test, RefusesDiscardAsAnAfterState)
	{
		AZO_RHI_REQUIRE_FULL_VALIDATION();

		rhi::error error{};
		const rhi::buffer_handle buffer = make_buffer(dev(), error);
		ASSERT_TRUE(test::ok(buffer.is_valid(), error));

		{
			test::recording recording(dev());
			ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));

			const azo::array discarded
			{
				rhi::buffer_barrier{
					.buffer = buffer,
					.before = Nothing,
					.after	= Discard,
				},
			};

			rhi::error discardError{};
			EXPECT_FALSE(recording.list().barriers(rhi::barrier_batch{ .buffers = discarded }, discardError))
				<< "a barrier naming eDiscard as the state it leaves behind was accepted";
			EXPECT_TRUE(test::error_is_populated(discardError));

			AZO_DISCARD(recording.end());
		}

		EXPECT_TRUE(test::ok(dev().destroy(buffer, {}, &error), error));
	}

	TEST_P(barrier_state_test, StillTakesAnEmptyBeforeState)
	{
		AZO_RHI_REQUIRE_FULL_VALIDATION();

		rhi::error error{};
		const rhi::buffer_handle buffer = make_buffer(dev(), error);
		ASSERT_TRUE(test::ok(buffer.is_valid(), error));

		{
			test::recording recording(dev());
			ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));

			const azo::array onward
			{
				rhi::buffer_barrier{
					.buffer = buffer,
					.before = Nothing,
					.after	= CopyDst,
				},
			};
			EXPECT_TRUE(test::ok(recording.list().barriers(rhi::barrier_batch{ .buffers = onward }, error), error))
				<< "an empty before-state was refused";

			AZO_DISCARD(recording.end());
		}

		EXPECT_TRUE(test::ok(dev().destroy(buffer, {}, &error), error));
	}

} // namespace
