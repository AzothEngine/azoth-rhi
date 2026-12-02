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
#include "azoth/core/stl/array.hpp"

#include "conformance/backend_contract.hpp"
#include "conformance/matchers.hpp"
#include "conformance/overload_contract.hpp"
#include "conformance/samples.hpp"
#include "harness/backends.hpp"

#include <gtest/gtest.h>

#include <cstdint> // NOLINT

namespace rhi  = azo::rhi;
namespace test = azo::rhi::test;

namespace
{

	class backend_contract_test : public test::backend_test
	{
	};

	AZO_RHI_BACKEND_SUITE(backend_contract_test);

	TEST_P(backend_contract_test, SatisfiesTheDeviceIdentityContract)
	{
		test::oracle::check_device_identity(dev(), current_backend());
	}

	TEST_P(backend_contract_test, SatisfiesTheQueueContract)
	{
		test::oracle::check_queue_availability(dev());
	}

	TEST_P(backend_contract_test, SatisfiesTheResourceLifecycleContract)
	{
		test::oracle::check_resource_lifecycle(dev());
	}

	TEST_P(backend_contract_test, SatisfiesTheErrorReportingContract)
	{
		test::oracle::check_overloads_agree(dev());
		test::oracle::check_failures_carry_diagnostics(dev());
	}

	TEST_P(backend_contract_test, SatisfiesTheCommandListContract)
	{
		test::oracle::check_command_list_lifecycle(dev());
	}

	TEST_P(backend_contract_test, SatisfiesTheGarbageCollectionContract)
	{
		test::oracle::check_garbage_collection(dev());
	}

	TEST_P(backend_contract_test, SatisfiesTheWholeContractInOneRun)
	{
		test::oracle::check_whole_contract(dev(), current_backend());
	}

	TEST_P(backend_contract_test, SurvivesTheContractRunTwiceOnOneDevice)
	{
		test::oracle::check_whole_contract(dev(), current_backend());
		test::oracle::check_whole_contract(dev(), current_backend());
	}

	TEST_P(backend_contract_test, RunsAWholeFrameShapedSequenceEndToEnd)
	{
		rhi::error error{};

		const rhi::timeline_handle frameTimeline = dev().create_timeline(test::samples::timeline(), error);
		ASSERT_TRUE(test::ok(frameTimeline.is_valid(), error));

		const rhi::buffer_handle upload = dev().create_buffer(test::samples::upload_buffer(), error);
		const rhi::buffer_handle target = dev().create_buffer(test::samples::storage_buffer(), error);
		ASSERT_TRUE(test::ok(upload.is_valid(), error));
		ASSERT_TRUE(test::ok(target.is_valid(), error));

		rhi::queue queue = dev().get_queue(rhi::queue_type::eGraphics, 0, error);
		ASSERT_TRUE(test::ok(queue.is_valid(), error));

		rhi::command_pool pool = dev().create_command_pool(test::samples::command_pool(), error);
		ASSERT_TRUE(test::ok(pool.is_valid(), error));

		rhi::command_list list = pool.allocate("azoth.rhi.test.frame", error);
		ASSERT_TRUE(test::ok(list.is_valid(), error));
		ASSERT_TRUE(test::ok(list.begin(error), error));

		const azo::array toCopy
		{
			rhi::buffer_barrier{
				.buffer = target,
				.before = { .use = rhi::resource_use::eDiscard },
				.after	= {
					.use	= rhi::resource_use::eCopyDst,
					.stages = rhi::stage::eCopy,
				},
			},
		};
		ASSERT_TRUE(test::ok(list.barriers(rhi::barrier_batch{ .buffers = toCopy }, error), error));
		ASSERT_TRUE(test::ok(list.copy_buffer(target, 0, upload, 0, test::samples::BufferSize, error), error));
		ASSERT_TRUE(test::ok(list.end(error), error));

		azo::array<const rhi::command_list *, 1> lists{ &list };
		const azo::array signals
		{
			rhi::timeline_point{
				.timeline	= frameTimeline,
				.value		= 1,
				.waitStages = rhi::stage::eAllCommands,
			},
		};

		const rhi::submit_desc submit
		{
			.commandLists = lists,
			.signals	  = signals,
			.debugName	  = "azoth.rhi.test.frameSubmit",
		};
		ASSERT_TRUE(test::ok(queue.submit(submit, error), error));
		ASSERT_TRUE(test::ok(queue.wait_idle(error), error));

		const rhi::destroy_desc retired
		{
			.policy = rhi::destroy_policy::eDeferUntilSafe,
			.safeAfter =
				rhi::retire_point{
					.timeline = frameTimeline,
					.value	  = 1,
				},
		};
		EXPECT_TRUE(test::ok(dev().destroy(target, retired, &error), error));
		EXPECT_TRUE(test::ok(dev().destroy(upload, retired, &error), error));
		EXPECT_TRUE(test::ok(dev().collect_garbage(frameTimeline, 1, error), error));
		EXPECT_TRUE(test::ok(dev().destroy(frameTimeline, {}, &error), error));

		AZO_RHI_EXPECT_NO_VALIDATION_ERRORS(dev(), "the frame sequence produced native validation errors");
	}

	TEST_P(backend_contract_test, RunsSeveralFramesThroughOnePoolWithoutDrift)
	{
		constexpr std::uint64_t frames = 8;

		rhi::error error{};
		const rhi::timeline_handle timeline = dev().create_timeline(test::samples::timeline(), error);
		ASSERT_TRUE(test::ok(timeline.is_valid(), error));

		rhi::queue queue = dev().get_queue(rhi::queue_type::eGraphics, 0, error);
		ASSERT_TRUE(test::ok(queue.is_valid(), error));

		rhi::command_pool pool = dev().create_command_pool(test::samples::command_pool(), error);
		ASSERT_TRUE(test::ok(pool.is_valid(), error));

		for (std::uint64_t frame = 1; frame <= frames; ++frame)
		{
			const rhi::buffer_handle transient = dev().create_buffer(test::samples::storage_buffer(), error);
			ASSERT_TRUE(test::ok(transient.is_valid(), error)) << "frame " << frame << " could not allocate";

			rhi::command_list list = pool.allocate("azoth.rhi.test.frameList", error);
			ASSERT_TRUE(test::ok(list.is_valid(), error)) << "frame " << frame << " could not allocate a list";
			ASSERT_TRUE(test::ok(list.begin(error), error)) << "frame " << frame << " could not begin";
			ASSERT_TRUE(test::ok(list.clear_buffer(transient, 0, test::samples::BufferSize, 0, error), error));
			ASSERT_TRUE(test::ok(list.end(error), error));

			azo::array<const rhi::command_list *, 1> lists{ &list };
			const azo::array signals
			{
				rhi::timeline_point{
					.timeline	= timeline,
					.value		= frame,
					.waitStages = rhi::stage::eAllCommands,
				},
			};
			ASSERT_TRUE(test::ok(queue.submit(
									 rhi::submit_desc{
										 .commandLists = lists,
										 .signals	   = signals,
									 },
									 error),
				error))
				<< "frame " << frame;
			ASSERT_TRUE(test::ok(queue.wait_idle(error), error));

			const rhi::destroy_desc retired
			{
				.policy = rhi::destroy_policy::eDeferUntilSafe,
				.safeAfter =
					rhi::retire_point{
						.timeline = timeline,
						.value	  = frame,
					},
			};
			ASSERT_TRUE(test::ok(dev().destroy(transient, retired, &error), error));
			ASSERT_TRUE(test::ok(dev().collect_garbage(timeline, frame, error), error));
			ASSERT_TRUE(test::ok(pool.reset(
									 rhi::retire_point{
										 .timeline = timeline,
										 .value	   = frame,
									 },
									 error),
				error))
				<< "frame " << frame << " could not reset its pool";
		}

		AZO_RHI_EXPECT_NO_VALIDATION_ERRORS(dev(), "running " << frames << " frames produced native validation errors");
		EXPECT_TRUE(test::ok(dev().destroy(timeline, {}, &error), error));
	}

	TEST_P(backend_contract_test, KeepsTwoDevicesOnTheSameBackendIndependent)
	{
		test::device_harness second(current_backend(), make_device_desc());
		if (!second.is_valid())
		{
			GTEST_SKIP() << "this backend does not allow a second device: " << test::describe(second.get_error());
		}

		test::oracle::check_whole_contract(dev(), current_backend());
		test::oracle::check_whole_contract(second.get(), current_backend());

		test::oracle::check_resource_lifecycle(dev());
	}

} // namespace
