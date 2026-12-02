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
#include "azoth/base/pp/noexcept.hpp"
#include "azoth/rhi/backend/support/bounded_count.hpp"
#include "azoth/rhi/commands/command.hpp"
#include "azoth/rhi/commands/render.hpp"
#include "azoth/rhi/commands/sync.hpp"
#include "azoth/rhi/core/enums.hpp"
#include "azoth/rhi/core/resource_handles.hpp"
#include "azoth/rhi/core/result.hpp"
#include "azoth/rhi/device/device.hpp"
#include "azoth/rhi/device/threading.hpp"
#include "azoth/rhi/resources/descriptors.hpp"
#include "azoth/rhi/resources/pipeline.hpp"
#include "azoth/core/stl/array.hpp"
#include "azoth/core/stl/vector.hpp"

#include "conformance/matchers.hpp"
#include "conformance/recording.hpp"
#include "conformance/samples.hpp"
#include "harness/backends.hpp"

#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint> // NOLINT
#include <cstring>
#include <string>
#include <string_view>
#include <thread>
#include <utility>

namespace rhi  = azo::rhi;
namespace test = azo::rhi::test;

namespace
{

	class command_test : public test::backend_test
	{
	};

	AZO_RHI_BACKEND_SUITE(command_test);

	TEST_P(command_test, CreatesACommandPoolForEachQueueTypeItHas)
	{
		rhi::error error{};

		for (const rhi::queue_type type : { rhi::queue_type::eGraphics, rhi::queue_type::eCompute, rhi::queue_type::eCopy })
		{
			if (dev().get_queue_count(type) == 0)
			{
				continue;
			}

			const rhi::command_pool pool = dev().create_command_pool(test::samples::command_pool(type), error);
			EXPECT_TRUE(test::ok(pool.is_valid(), error)) << "no pool for queue type " << static_cast<int>(std::to_underlying(type));
		}
	}

	TEST_P(command_test, AllocatesSeveralListsFromOnePool)
	{
		rhi::error error{};
		rhi::command_pool pool = dev().create_command_pool(test::samples::command_pool(), error);
		ASSERT_TRUE(test::ok(pool.is_valid(), error));

		azo::vector<rhi::command_list> lists;
		for (int index = 0; index < 8; ++index)
		{
			rhi::command_list list = pool.allocate("azoth.rhi.test.list", error);
			ASSERT_TRUE(test::ok(list.is_valid(), error)) << "allocation " << index << " failed";
			lists.push_back(list);
		}

		for (std::size_t lhs = 0; lhs < lists.size(); ++lhs)
		{
			for (std::size_t rhs = lhs + 1; rhs < lists.size(); ++rhs)
			{
				ASSERT_NE(&lists.at(lhs), &lists.at(rhs));
			}
		}
	}

	TEST_P(command_test, BracketsARecordingWithBeginAndEnd)
	{
		rhi::error error{};
		rhi::command_pool pool = dev().create_command_pool(test::samples::command_pool(), error);
		ASSERT_TRUE(test::ok(pool.is_valid(), error));

		rhi::command_list list = pool.allocate("azoth.rhi.test.list", error);
		ASSERT_TRUE(test::ok(list.is_valid(), error));

		EXPECT_TRUE(test::ok(list.begin(error), error));
		EXPECT_TRUE(test::ok(list.end(error), error));
	}

	TEST_P(command_test, RejectsBeginningAListThatIsAlreadyRecording)
	{
		AZO_RHI_REQUIRE_FULL_VALIDATION();

		rhi::error error{};
		rhi::command_pool pool = dev().create_command_pool(test::samples::command_pool(), error);
		ASSERT_TRUE(test::ok(pool.is_valid(), error));

		rhi::command_list list = pool.allocate("azoth.rhi.test.list", error);
		ASSERT_TRUE(test::ok(list.is_valid(), error));
		ASSERT_TRUE(test::ok(list.begin(error), error));

		rhi::error secondError{};
		EXPECT_FALSE(list.begin(secondError)) << "a second begin on a recording list was accepted";
		EXPECT_TRUE(test::error_is_populated(secondError));

		AZO_DISCARD(list.end(error));
	}

	TEST_P(command_test, RejectsEndingAListThatWasNeverBegun)
	{
		AZO_RHI_REQUIRE_FULL_VALIDATION();

		rhi::error error{};
		rhi::command_pool pool = dev().create_command_pool(test::samples::command_pool(), error);
		ASSERT_TRUE(test::ok(pool.is_valid(), error));

		rhi::command_list list = pool.allocate("azoth.rhi.test.list", error);
		ASSERT_TRUE(test::ok(list.is_valid(), error));

		rhi::error endError{};
		EXPECT_FALSE(list.end(endError)) << "end was accepted on a list that had not begun recording";
		EXPECT_TRUE(test::error_is_populated(endError));
	}

	TEST_P(command_test, RejectsEndingTheSameListTwice)
	{
		AZO_RHI_REQUIRE_FULL_VALIDATION();

		rhi::error error{};
		rhi::command_pool pool = dev().create_command_pool(test::samples::command_pool(), error);
		ASSERT_TRUE(test::ok(pool.is_valid(), error));

		rhi::command_list list = pool.allocate("azoth.rhi.test.list", error);
		ASSERT_TRUE(test::ok(list.is_valid(), error));
		ASSERT_TRUE(test::ok(list.begin(error), error));
		ASSERT_TRUE(test::ok(list.end(error), error));

		rhi::error secondError{};
		EXPECT_FALSE(list.end(secondError)) << "a closed list was closed again";
	}

	TEST_P(command_test, RejectsRecordingFromAThreadThatDidNotBeginTheList)
	{
		AZO_RHI_REQUIRE_FULL_VALIDATION();

		rhi::error error{};
		rhi::command_pool pool = dev().create_command_pool(test::samples::command_pool(), error);
		ASSERT_TRUE(test::ok(pool.is_valid(), error));

		rhi::command_list list = pool.allocate("azoth.rhi.test.list", error);
		ASSERT_TRUE(test::ok(list.is_valid(), error));
		ASSERT_TRUE(test::ok(list.begin(error), error));

		bool accepted = false;
		rhi::error foreignError{};
		std::thread other(
			[&]
			{
				accepted = list.end(foreignError);
			});
		other.join();

		EXPECT_FALSE(accepted) << "a command list was closed from a thread other than the one recording it";

		AZO_DISCARD(list.end(error));
	}

	TEST_P(command_test, RecordsTransferWorkOutsideAnyRenderingScope)
	{
		rhi::error error{};
		const rhi::buffer_handle source		 = dev().create_buffer(test::samples::upload_buffer(), error);
		const rhi::buffer_handle destination = dev().create_buffer(test::samples::storage_buffer(), error);
		ASSERT_TRUE(test::ok(source.is_valid(), error));
		ASSERT_TRUE(test::ok(destination.is_valid(), error));

		test::recording recording(dev());
		ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));
		rhi::command_list & list = recording.list();

		EXPECT_TRUE(test::ok(list.copy_buffer(destination, 0, source, 0, test::samples::BufferSize, error), error));
		EXPECT_TRUE(test::ok(list.clear_buffer(destination, 0, test::samples::BufferSize, 0, error), error));

		EXPECT_TRUE(recording.end());

		EXPECT_TRUE(test::ok(dev().destroy(destination, {}, &error), error));
		EXPECT_TRUE(test::ok(dev().destroy(source, {}, &error), error));
	}

	TEST_P(command_test, RecordsDynamicStateInsideARenderingScope)
	{
		rhi::error error{};
		const rhi::texture_handle target = dev().create_texture(test::samples::color_target_2d(), error);
		ASSERT_TRUE(test::ok(target.is_valid(), error));

		const rhi::texture_view_handle view = dev().create_texture_view(target, test::samples::full_texture_view(), error);
		ASSERT_TRUE(test::ok(view.is_valid(), error));

		const azo::array colors
		{
			rhi::rendering_attachment{
				.view  = view,
				.state = {
					.use	= rhi::resource_use::eColorTarget,
					.stages = rhi::stage::eColorOutput,
				},
				.load  = rhi::load_op::eClear,
				.store = rhi::store_op::eStore,
			},
		};
		const rhi::begin_rendering_desc rendering
		{
			.colors		  = colors,
			.depthStencil = nullptr,
			.x			  = 0,
			.y			  = 0,
			.width		  = 64,
			.height		  = 64,
			.layers		  = 1,
		};

		test::recording recording(dev());
		ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));
		rhi::command_list & list = recording.list();

		const bool begun = list.begin_rendering(rendering, error);
		if (!begun)
		{
			AZO_DISCARD(recording.end());
			AZO_DISCARD(dev().destroy(view));
			AZO_DISCARD(dev().destroy(target));
		}

		ASSERT_TRUE(test::ok(begun, error)) << "a single color target rendering scope was refused";

		EXPECT_TRUE(test::ok(list.set_viewport(
								 rhi::viewport{
									 .x		   = 0.0f,
									 .y		   = 0.0f,
									 .width	   = 64.0f,
									 .height   = 64.0f,
									 .minDepth = 0.0f,
									 .maxDepth = 1.0f,
								 },
								 error),
			error));
		EXPECT_TRUE(test::ok(list.set_scissor(
								 rhi::rect_2d{
									 .x		 = 0,
									 .y		 = 0,
									 .width	 = 64,
									 .height = 64,
								 },
								 error),
			error));
		EXPECT_TRUE(test::ok(list.set_blend_constants(0.0f, 0.0f, 0.0f, 1.0f, error), error));
		EXPECT_TRUE(test::ok(list.set_stencil_reference(1, error), error));
		EXPECT_TRUE(test::ok(list.set_depth_bias(0.0f, 0.0f, 0.0f, error), error));

		EXPECT_TRUE(test::ok(list.end_rendering(error), error));
		EXPECT_TRUE(recording.end());

		EXPECT_TRUE(test::ok(dev().destroy(view, {}, &error), error));
		EXPECT_TRUE(test::ok(dev().destroy(target, {}, &error), error));
	}

	TEST_P(command_test, RecordsBalancedDebugLabels)
	{
		test::recording recording(dev());
		ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));

		rhi::error error{};
		EXPECT_TRUE(test::ok(recording.list().begin_debug_label("azoth.rhi.test.outer", 0xFF0000FFu, error), error));
		EXPECT_TRUE(test::ok(recording.list().begin_debug_label("azoth.rhi.test.inner", 0, error), error));
		EXPECT_TRUE(test::ok(recording.list().end_debug_label(error), error));
		EXPECT_TRUE(test::ok(recording.list().end_debug_label(error), error));

		EXPECT_TRUE(recording.end());
	}

	TEST_P(command_test, RecordsDebugLabelsOnADeviceThatTurnedThemOff)
	{
		rhi::device_desc desc  = make_device_desc();
		desc.enableDebugLabels = false;

		const test::device_harness quiet(current_backend(), desc);
		ASSERT_TRUE(quiet.is_valid()) << test::describe(quiet.get_error());

		test::recording recording(quiet.get());
		ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));

		rhi::error error{};
		EXPECT_TRUE(test::ok(recording.list().begin_debug_label("azoth.rhi.test.outer", 0xFF0000FFu, error), error));
		EXPECT_TRUE(test::ok(recording.list().begin_debug_label("azoth.rhi.test.inner", 0, error), error));
		EXPECT_TRUE(test::ok(recording.list().end_debug_label(error), error));
		EXPECT_TRUE(test::ok(recording.list().end_debug_label(error), error));

		EXPECT_TRUE(recording.end());
	}

	TEST_P(command_test, ResetsAPoolAndRecordsFromItAgain)
	{
		rhi::error error{};
		rhi::command_pool pool = dev().create_command_pool(test::samples::command_pool(), error);
		ASSERT_TRUE(test::ok(pool.is_valid(), error));

		rhi::command_list list = pool.allocate("azoth.rhi.test.list", error);
		ASSERT_TRUE(test::ok(list.is_valid(), error));
		ASSERT_TRUE(test::ok(list.begin(error), error));
		ASSERT_TRUE(test::ok(list.end(error), error));

		ASSERT_TRUE(test::ok(pool.reset(rhi::retire_point{}, error), error));

		rhi::command_list afterReset = pool.allocate("azoth.rhi.test.listAfterReset", error);
		ASSERT_TRUE(test::ok(afterReset.is_valid(), error));
		EXPECT_TRUE(test::ok(afterReset.begin(error), error));
		EXPECT_TRUE(test::ok(afterReset.end(error), error));
	}

	TEST_P(command_test, SubmitsAClosedListToItsQueue)
	{
		rhi::error error{};
		rhi::queue queue = dev().get_queue(rhi::queue_type::eGraphics, 0, error);
		ASSERT_TRUE(test::ok(queue.is_valid(), error));

		rhi::command_pool pool = dev().create_command_pool(test::samples::command_pool(), error);
		ASSERT_TRUE(test::ok(pool.is_valid(), error));

		rhi::command_list list = pool.allocate("azoth.rhi.test.list", error);
		ASSERT_TRUE(test::ok(list.is_valid(), error));
		ASSERT_TRUE(test::ok(list.begin(error), error));
		ASSERT_TRUE(test::ok(list.end(error), error));

		azo::array<const rhi::command_list *, 1> lists{ &list };
		const rhi::submit_desc submit
		{
			.commandLists = lists,
			.debugName	  = "azoth.rhi.test.submit",
		};

		EXPECT_TRUE(test::ok(queue.submit(submit, error), error));
		EXPECT_TRUE(test::ok(queue.wait_idle(error), error));
	}

	TEST_P(command_test, SubmitsNothingWithoutComplaining)
	{
		rhi::error error{};
		rhi::queue queue = dev().get_queue(rhi::queue_type::eGraphics, 0, error);
		ASSERT_TRUE(test::ok(queue.is_valid(), error));

		EXPECT_TRUE(test::ok(queue.submit(rhi::submit_desc{ .debugName = "azoth.rhi.test.emptySubmit" }, error), error));
	}

	TEST_P(command_test, RecordsAQueryPoolResetAndTimestampWhenTimestampsAreSupported)
	{
		AZO_RHI_REQUIRE_CAP(caps().supportsTimestampQueries || is_null_backend(), "timestamp queries");

		rhi::error error{};
		const rhi::query_pool_handle pool = dev().create_query_pool(test::samples::timestamp_pool(), error);
		ASSERT_TRUE(test::ok(pool.is_valid(), error));

		test::recording recording(dev());
		ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));

		EXPECT_TRUE(test::ok(recording.list().reset_query_pool(pool, 0, 8, error), error));
		EXPECT_TRUE(test::ok(recording.list().write_timestamp(pool, 0, rhi::stage::eAllCommands, error), error));

		EXPECT_TRUE(recording.end());
		EXPECT_TRUE(test::ok(dev().destroy(pool, {}, &error), error));
	}

	TEST_P(command_test, RecordsARenderingScopeOverAColorAttachment)
	{
		rhi::error error{};
		const rhi::texture_handle target = dev().create_texture(test::samples::color_target_2d(), error);
		ASSERT_TRUE(test::ok(target.is_valid(), error));

		const rhi::texture_view_handle view = dev().create_texture_view(target, test::samples::full_texture_view(), error);
		ASSERT_TRUE(test::ok(view.is_valid(), error));

		const azo::array colors
		{
			rhi::rendering_attachment{
				.view  = view,
				.state = {
					.use	= rhi::resource_use::eColorTarget,
					.stages = rhi::stage::eColorOutput,
				},
				.load  = rhi::load_op::eClear,
				.store = rhi::store_op::eStore,
				.clearColor =
					rhi::clear_color{
						.r = 0.0f,
						.g = 0.0f,
						.b = 0.0f,
						.a = 1.0f,
					},
			},
		};

		const rhi::begin_rendering_desc rendering
		{
			.colors		  = colors,
			.depthStencil = nullptr,
			.x			  = 0,
			.y			  = 0,
			.width		  = 64,
			.height		  = 64,
			.layers		  = 1,
		};

		test::recording recording(dev());
		ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));

		const bool begun = recording.list().begin_rendering(rendering, error);
		if (!begun)
		{
			AZO_DISCARD(recording.end());
			AZO_DISCARD(dev().destroy(view));
			AZO_DISCARD(dev().destroy(target));
		}

		ASSERT_TRUE(test::ok(begun, error)) << "a single color target rendering scope was refused";

		EXPECT_TRUE(test::ok(recording.list().end_rendering(error), error));

		EXPECT_TRUE(recording.end());

		EXPECT_TRUE(test::ok(dev().destroy(view, {}, &error), error));
		EXPECT_TRUE(test::ok(dev().destroy(target, {}, &error), error));
	}

	constexpr std::uint32_t SmallOpenListBound = 16;

	TEST_P(command_test, HoldsOpenAsManyListsAsItsCapsPromiseAndNoFewer)
	{
		rhi::device_desc desc			 = make_device_desc();
		desc.maxOpenCommandListsPerQueue = SmallOpenListBound;

		const test::device_harness local(current_backend(), desc);
		ASSERT_TRUE(local.is_valid()) << test::describe(local.get_error());

		const std::uint32_t bound = local.get().get_caps().maxOpenCommandListsPerQueue;
		const bool bounded		  = bound != rhi::UnlimitedOpenCommandLists;
		if (bounded)
		{
			EXPECT_EQ(bound, SmallOpenListBound) << "a backend that bounds open lists did not report the setting it was given";
		}

		const std::uint32_t attempts = bounded ? bound + 1 : SmallOpenListBound * 2;

		rhi::error error{};
		rhi::queue queue = local.get().get_queue(rhi::queue_type::eGraphics, 0, error);
		ASSERT_TRUE(test::ok(queue.is_valid(), error));

		rhi::command_pool pool = local.get().create_command_pool(test::samples::command_pool(), error);
		ASSERT_TRUE(test::ok(pool.is_valid(), error));

		azo::vector<rhi::command_list> lists;
		lists.reserve(attempts);

		const auto started = std::chrono::steady_clock::now();

		std::uint32_t begun	   = 0;
		std::uint32_t refusals = 0;
		rhi::error refusal{};
		for (std::uint32_t index = 0; index < attempts; ++index)
		{
			rhi::command_list list = pool.allocate("azoth.rhi.test.list", error);
			ASSERT_TRUE(test::ok(list.is_valid(), error)) << "allocation " << index << " failed";
			lists.push_back(list);

			if (lists.back().begin(refusal))
			{
				++begun;
				continue;
			}

			EXPECT_TRUE(test::error_is_populated(refusal)) << "begin " << index << " was refused without saying why";
			EXPECT_EQ(refusal.code, rhi::error_code::eInvalidState) << "a refused begin reported something other than a state problem";
			lists.pop_back();
			++refusals;
			break;
		}

		const auto elapsed = std::chrono::steady_clock::now() - started;
		EXPECT_LT(std::chrono::duration_cast<std::chrono::milliseconds>(elapsed).count(), 2000) << "beginning " << begun << " lists waited on something";

		if (bounded)
		{
			EXPECT_EQ(begun, bound) << "a bounded backend stopped short of the bound it reported";
			EXPECT_EQ(refusals, 1u) << "a bounded backend did not refuse the list past its bound";
		}
		else
		{
			EXPECT_EQ(begun, attempts) << "an unbounded backend refused a begin";
			EXPECT_EQ(refusals, 0u) << "an unbounded backend refused a begin";
		}

		for (rhi::command_list & list : lists)
		{
			AZO_DISCARD(list.end(error));
		}

		// Metal keeps command buffers back for wait_idle. A saturated queue must still drain.
		EXPECT_TRUE(test::ok(queue.wait_idle(error), error)) << "waiting the queue out while it still holds every begun list was refused";

		ASSERT_FALSE(lists.empty());
		azo::array<const rhi::command_list *, 1> submitted{ &lists.back() };
		EXPECT_TRUE(test::ok(queue.submit(
								 rhi::submit_desc{
									 .commandLists = submitted,
									 .debugName	   = "azoth.rhi.test.submit",
								 },
								 error),
			error))
			<< "submitting with the queue full of begun lists was refused";
		EXPECT_TRUE(test::ok(queue.wait_idle(error), error));

		rhi::command_list after = pool.allocate("azoth.rhi.test.listAfterSubmit", error);
		ASSERT_TRUE(test::ok(after.is_valid(), error));
		EXPECT_TRUE(test::ok(after.begin(error), error)) << "a submitted list did not give its slot back";
		EXPECT_TRUE(test::ok(after.end(error), error));
	}

	TEST_P(command_test, CountsOpenListsCorrectlyWhenSeveralThreadsRecordAtOnce)
	{
		rhi::device_desc desc			 = make_device_desc();
		desc.maxOpenCommandListsPerQueue = SmallOpenListBound;

		const test::device_harness local(current_backend(), desc);
		ASSERT_TRUE(local.is_valid()) << test::describe(local.get_error());

		constexpr std::uint32_t threadCount = 4;
		constexpr std::uint32_t rounds		= 20;

		// One pool per thread. A command pool is recorded from one thread at a time.
		azo::array<std::thread, threadCount> threads;
		azo::array<bool, threadCount> refused{};
		for (std::uint32_t thread = 0; thread < threadCount; ++thread)
		{
			threads.at(thread) = std::thread(
				[&local, &refused, thread]
				{
					rhi::error error{};
					rhi::command_pool pool = local.get().create_command_pool(test::samples::command_pool(), error);
					if (!pool.is_valid())
					{
						refused.at(thread) = true;
						return;
					}

					for (std::uint32_t round = 0; round < rounds; ++round)
					{
						rhi::command_list list = pool.allocate("azoth.rhi.test.list", error);
						if (!list.is_valid() || !list.begin(error))
						{
							refused.at(thread) = true;
							return;
						}

						if (!list.end(error))
						{
							refused.at(thread) = true;
							return;
						}

						if (!pool.reset(rhi::retire_point{}, error))
						{
							refused.at(thread) = true;
							return;
						}
					}
				});
		}

		for (std::thread & worker : threads)
		{
			worker.join();
		}

		// Each thread holds at most one slot, so the queue stays below its open-list limit.
		for (std::uint32_t thread = 0; thread < threadCount; ++thread)
		{
			EXPECT_FALSE(refused.at(thread)) << "thread " << thread << " was refused while well inside the bound, so open slots are being lost";
		}
	}

	TEST_P(command_test, GivesEveryOpenSlotBackWhenItsPoolIsReset)
	{
		rhi::device_desc desc			 = make_device_desc();
		desc.maxOpenCommandListsPerQueue = SmallOpenListBound;

		const test::device_harness local(current_backend(), desc);
		ASSERT_TRUE(local.is_valid()) << test::describe(local.get_error());

		rhi::error error{};
		rhi::command_pool pool = local.get().create_command_pool(test::samples::command_pool(), error);
		ASSERT_TRUE(test::ok(pool.is_valid(), error));

		azo::vector<rhi::command_list> lists;
		for (std::uint32_t index = 0; index < SmallOpenListBound; ++index)
		{
			rhi::command_list list = pool.allocate("azoth.rhi.test.list", error);
			ASSERT_TRUE(test::ok(list.is_valid(), error));
			lists.push_back(list);
			ASSERT_TRUE(test::ok(lists.back().begin(error), error)) << "begin " << index << " was refused below the bound";
		}

		ASSERT_TRUE(test::ok(pool.reset(rhi::retire_point{}, error), error));

		// Use a second pool. A re-begun recycled list releases its own slot and hides the reset.
		rhi::command_pool other = local.get().create_command_pool(test::samples::command_pool(), error);
		ASSERT_TRUE(test::ok(other.is_valid(), error));

		azo::vector<rhi::command_list> fresh;
		for (std::uint32_t index = 0; index < SmallOpenListBound; ++index)
		{
			rhi::command_list list = other.allocate("azoth.rhi.test.listAfterReset", error);
			ASSERT_TRUE(test::ok(list.is_valid(), error));
			fresh.push_back(list);
			EXPECT_TRUE(test::ok(fresh.back().begin(error), error)) << "begin " << index << " on a second pool was refused, so the reset kept the slots";
		}

		for (rhi::command_list & list : fresh)
		{
			EXPECT_TRUE(test::ok(list.end(error), error));
		}
	}

	TEST_P(command_test, RefusesASubmitCarryingAListThatIsStillRecording)
	{
		rhi::device_desc desc = make_device_desc();
		desc.validation		  = rhi::validation_mode::eOff;

		const test::device_harness local(current_backend(), desc);
		ASSERT_TRUE(local.is_valid()) << test::describe(local.get_error());

		rhi::error error{};
		rhi::queue queue = local.get().get_queue(rhi::queue_type::eGraphics, 0, error);
		ASSERT_TRUE(test::ok(queue.is_valid(), error));

		rhi::command_pool pool = local.get().create_command_pool(test::samples::command_pool(), error);
		ASSERT_TRUE(test::ok(pool.is_valid(), error));

		rhi::command_list list = pool.allocate("azoth.rhi.test.list", error);
		ASSERT_TRUE(test::ok(list.is_valid(), error));
		ASSERT_TRUE(test::ok(list.begin(error), error));

		azo::array<const rhi::command_list *, 1> submitted{ &list };

		rhi::error refused{};
		EXPECT_FALSE(queue.submit(
			rhi::submit_desc{
				.commandLists = submitted,
				.debugName	  = "azoth.rhi.test.submit",
			},
			refused))
			<< "the backend submitted a list that was still recording";
		EXPECT_EQ(refused.code, rhi::error_code::eInvalidState);

		EXPECT_TRUE(test::ok(list.end(error), error));
		EXPECT_TRUE(test::ok(queue.submit(
								 rhi::submit_desc{
									 .commandLists = submitted,
									 .debugName	   = "azoth.rhi.test.submit",
								 },
								 error),
			error));
		EXPECT_TRUE(test::ok(queue.wait_idle(error), error));
	}

	TEST_P(command_test, RefusesASubmitCarryingANeverBegunListAndLeavesItsTimelineAlone)
	{
		rhi::device_desc desc = make_device_desc();
		desc.validation		  = rhi::validation_mode::eOff;

		const test::device_harness local(current_backend(), desc);
		ASSERT_TRUE(local.is_valid()) << test::describe(local.get_error());

		rhi::error error{};
		rhi::queue queue = local.get().get_queue(rhi::queue_type::eGraphics, 0, error);
		ASSERT_TRUE(test::ok(queue.is_valid(), error));

		const rhi::timeline_handle timeline = local.get().create_timeline(test::samples::timeline(), error);
		ASSERT_TRUE(test::ok(timeline.is_valid(), error));

		rhi::command_pool pool = local.get().create_command_pool(test::samples::command_pool(), error);
		ASSERT_TRUE(test::ok(pool.is_valid(), error));

		rhi::command_list list = pool.allocate("azoth.rhi.test.list", error);
		ASSERT_TRUE(test::ok(list.is_valid(), error));

		azo::array<const rhi::command_list *, 1> submitted{ &list };
		const azo::array signals
		{
			rhi::timeline_point{
				.timeline = timeline,
				.value	  = 7,
			},
		};

		rhi::error refused{};
		EXPECT_FALSE(queue.submit(
			rhi::submit_desc{
				.commandLists = submitted,
				.signals	  = signals,
				.debugName	  = "azoth.rhi.test.submit",
			},
			refused))
			<< "a never begun list was accepted for submission";
		EXPECT_EQ(refused.code, rhi::error_code::eInvalidState);

		AZO_DISCARD(queue.wait_idle(error));

		std::uint64_t reached = 0;
		EXPECT_TRUE(test::ok(queue.get_completed_value(timeline, reached, error), error));
		EXPECT_EQ(reached, 0u) << "a refused submit still advanced the timeline, so a caller fencing on it is told work completed that never ran";

		EXPECT_TRUE(test::ok(local.get().destroy(timeline, {}, &error), error));
	}

	TEST_P(command_test, HandlesASecondSubmitOfTheSameListTheWayItsCapsPromise)
	{
		rhi::device_desc desc = make_device_desc();
		desc.validation		  = rhi::validation_mode::eOff;

		const test::device_harness local(current_backend(), desc);
		ASSERT_TRUE(local.is_valid()) << test::describe(local.get_error());

		rhi::error error{};
		rhi::queue queue = local.get().get_queue(rhi::queue_type::eGraphics, 0, error);
		ASSERT_TRUE(test::ok(queue.is_valid(), error));

		const rhi::timeline_handle timeline = local.get().create_timeline(test::samples::timeline(), error);
		ASSERT_TRUE(test::ok(timeline.is_valid(), error));

		rhi::command_pool pool = local.get().create_command_pool(test::samples::command_pool(), error);
		ASSERT_TRUE(test::ok(pool.is_valid(), error));

		rhi::command_list list = pool.allocate("azoth.rhi.test.list", error);
		ASSERT_TRUE(test::ok(list.is_valid(), error));
		ASSERT_TRUE(test::ok(list.begin(error), error));
		ASSERT_TRUE(test::ok(list.end(error), error));

		azo::array<const rhi::command_list *, 1> submitted{ &list };
		const azo::array first
		{
			rhi::timeline_point{
				.timeline = timeline,
				.value	  = 1,
			},
		};

		const azo::array second
		{
			rhi::timeline_point{
				.timeline = timeline,
				.value	  = 2,
			},
		};

		ASSERT_TRUE(test::ok(queue.submit(
								 rhi::submit_desc{
									 .commandLists = submitted,
									 .signals	   = first,
									 .debugName	   = "azoth.rhi.test.submit",
								 },
								 error),
			error));
		ASSERT_TRUE(test::ok(queue.wait_idle(error), error));

		// A backend that processes no signals leaves this at zero.
		std::uint64_t before = 0;
		ASSERT_TRUE(test::ok(queue.get_completed_value(timeline, before, error), error));

		if (local.get().get_caps().supportsCommandListResubmit)
		{
			ASSERT_TRUE(test::ok(queue.submit(
									 rhi::submit_desc{
										 .commandLists = submitted,
										 .signals	   = second,
										 .debugName	   = "azoth.rhi.test.resubmit",
									 },
									 error),
				error));
			ASSERT_TRUE(test::ok(queue.wait_idle(error), error));

			std::uint64_t again = 0;
			EXPECT_TRUE(test::ok(queue.get_completed_value(timeline, again, error), error));
			EXPECT_GE(again, before) << "a backend that allows resubmission ran the work again without moving the timeline forward";
		}
		else
		{
			rhi::error refused{};
			EXPECT_FALSE(queue.submit(
				rhi::submit_desc{
					.commandLists = submitted,
					.signals	  = second,
					.debugName	  = "azoth.rhi.test.resubmit",
				},
				refused))
				<< "the same list was submitted twice without being begun again";
			EXPECT_EQ(refused.code, rhi::error_code::eInvalidState);

			AZO_DISCARD(queue.wait_idle(error));

			std::uint64_t reached = 0;
			EXPECT_TRUE(test::ok(queue.get_completed_value(timeline, reached, error), error));
			EXPECT_EQ(reached, before) << "a refused resubmit still moved the timeline";
		}

		EXPECT_TRUE(test::ok(list.begin(error), error));
		EXPECT_TRUE(test::ok(list.end(error), error));

		EXPECT_TRUE(test::ok(local.get().destroy(timeline, {}, &error), error));
	}

	// A small bound exercises counter exhaustion and an extra release checks underflow.
	TEST(BoundedCountRule, StopsAtItsBoundAndAtZero)
	{
		rhi::bounded_count counted;

		EXPECT_TRUE(counted.try_acquire(2));
		EXPECT_TRUE(counted.try_acquire(2));
		EXPECT_FALSE(counted.try_acquire(2)) << "the count went past its bound";
		EXPECT_EQ(counted.load(), 2u);

		EXPECT_TRUE(counted.try_release());
		EXPECT_TRUE(counted.try_release());
		EXPECT_FALSE(counted.try_release()) << "the count went below zero";
		EXPECT_EQ(counted.load(), 0u);
	}

	TEST(SubmitRefusal, AnswersEveryCombinationOfListStateBackendAndPendingWork)
	{
		using rhi::list_lifecycle;
		using rhi::submit_refusal_for;

		for (const bool resubmits : { false, true })
		{
			for (const bool pending : { false, true })
			{
				EXPECT_STREQ(submit_refusal_for(list_lifecycle::eFresh, resubmits, pending), rhi::SubmitOfNeverBegunList);
				EXPECT_STREQ(submit_refusal_for(list_lifecycle::eRecording, resubmits, pending), rhi::SubmitOfRecordingList);
				EXPECT_EQ(submit_refusal_for(list_lifecycle::eEnded, resubmits, pending), nullptr) << "an ended list was refused";
			}
		}

		EXPECT_STREQ(submit_refusal_for(list_lifecycle::eSubmitted, false, false), rhi::SubmitOfSubmittedList);
		EXPECT_STREQ(submit_refusal_for(list_lifecycle::eSubmitted, false, true), rhi::SubmitOfSubmittedList);

		EXPECT_STREQ(submit_refusal_for(list_lifecycle::eSubmitted, true, true), rhi::SubmitOfPendingList);
		EXPECT_EQ(submit_refusal_for(list_lifecycle::eSubmitted, true, false), nullptr) << "a drained list was refused on a backend that resubmits";
	}

	TEST_P(command_test, BeginsAListAgainAfterItsSubmissionCompletedOnADefaultPool)
	{
		rhi::error error{};

		// The default pool is eBulkReset. Its buffers cannot be reset in place.
		rhi::command_pool pool = dev().create_command_pool(test::samples::command_pool(), error);
		ASSERT_TRUE(test::ok(pool.is_valid(), error));

		rhi::command_list list = pool.allocate("azoth.rhi.test.list", error);
		ASSERT_TRUE(test::ok(list.is_valid(), error));

		rhi::queue queue = dev().get_queue(rhi::queue_type::eGraphics, 0, error);
		ASSERT_TRUE(test::ok(queue.is_valid(), error));

		azo::array<const rhi::command_list *, 1> submitted{ &list };

		for (int round = 0; round < 4; ++round)
		{
			ASSERT_TRUE(test::ok(list.begin(error), error)) << "round " << round;
			ASSERT_TRUE(test::ok(list.end(error), error)) << "round " << round;
			ASSERT_TRUE(test::ok(queue.submit(
									 rhi::submit_desc{
										 .commandLists = submitted,
										 .debugName	   = "azoth.rhi.test.submit",
									 },
									 error),
				error))
				<< "round " << round;
			ASSERT_TRUE(test::ok(queue.wait_idle(error), error)) << "round " << round;
		}
	}

	TEST_P(command_test, BeginsAListAgainWhileItsEarlierSubmissionIsStillExecuting)
	{
		rhi::device_desc desc = make_device_desc();
		desc.validation		  = rhi::validation_mode::eOff;

		const test::device_harness local(current_backend(), desc);
		ASSERT_TRUE(local.is_valid()) << test::describe(local.get_error());

		if (std::string_view(current_backend().shortName) == "null")
		{
			GTEST_SKIP() << "nothing executes on null, so a submission is never still in flight to begin over";
		}

		rhi::error error{};
		rhi::queue queue = local.get().get_queue(rhi::queue_type::eGraphics, 0, error);
		ASSERT_TRUE(test::ok(queue.is_valid(), error));

		const rhi::timeline_handle blocker = local.get().create_timeline(test::samples::timeline(), error);
		ASSERT_TRUE(test::ok(blocker.is_valid(), error));

		rhi::command_pool pool = local.get().create_command_pool(test::samples::command_pool(), error);
		ASSERT_TRUE(test::ok(pool.is_valid(), error));

		rhi::command_list list = pool.allocate("azoth.rhi.test.list", error);
		ASSERT_TRUE(test::ok(list.is_valid(), error));
		ASSERT_TRUE(test::ok(list.begin(error), error));
		ASSERT_TRUE(test::ok(list.end(error), error));

		azo::array<const rhi::command_list *, 1> submitted{ &list };
		const azo::array held
		{
			rhi::timeline_point{
				.timeline = blocker,
				.value	  = 1,
			},
		};
		ASSERT_TRUE(test::ok(queue.submit(
								 rhi::submit_desc{
									 .commandLists = submitted,
									 .waits		   = held,
									 .debugName	   = "azoth.rhi.test.blocked",
								 },
								 error),
			error));

		// The buffer is still queued behind an unsignaled wait. begin must record somewhere else.
		EXPECT_TRUE(test::ok(list.begin(error), error)) << "beginning a list whose earlier submission is still executing was refused";
		EXPECT_TRUE(test::ok(list.end(error), error));

		EXPECT_TRUE(test::ok(queue.signal(blocker, 1, error), error));
		EXPECT_TRUE(test::ok(queue.wait_idle(error), error));

		EXPECT_TRUE(test::ok(local.get().destroy(blocker, {}, &error), error));
	}

	TEST_P(command_test, RefusesToResetAPoolWhoseListIsStillExecuting)
	{
		rhi::device_desc desc = make_device_desc();
		desc.validation		  = rhi::validation_mode::eOff;

		const test::device_harness local(current_backend(), desc);
		ASSERT_TRUE(local.is_valid()) << test::describe(local.get_error());

		if (std::string_view(current_backend().shortName) == "null")
		{
			GTEST_SKIP() << "nothing executes on null, so a pool never holds a running list";
		}

		if (!local.get().get_caps().supportsCommandListResubmit)
		{
			GTEST_SKIP() << "this backend does not track per list completion, so it cannot tell a running list from a finished one";
		}

		rhi::error error{};
		rhi::queue queue = local.get().get_queue(rhi::queue_type::eGraphics, 0, error);
		ASSERT_TRUE(test::ok(queue.is_valid(), error));

		const rhi::timeline_handle blocker = local.get().create_timeline(test::samples::timeline(), error);
		ASSERT_TRUE(test::ok(blocker.is_valid(), error));

		rhi::command_pool pool = local.get().create_command_pool(test::samples::command_pool(), error);
		ASSERT_TRUE(test::ok(pool.is_valid(), error));

		rhi::command_list list = pool.allocate("azoth.rhi.test.list", error);
		ASSERT_TRUE(test::ok(list.is_valid(), error));
		ASSERT_TRUE(test::ok(list.begin(error), error));
		ASSERT_TRUE(test::ok(list.end(error), error));

		azo::array<const rhi::command_list *, 1> submitted{ &list };
		const azo::array held
		{
			rhi::timeline_point{
				.timeline = blocker,
				.value	  = 1,
			},
		};
		ASSERT_TRUE(test::ok(queue.submit(
								 rhi::submit_desc{
									 .commandLists = submitted,
									 .waits		   = held,
									 .debugName	   = "azoth.rhi.test.blocked",
								 },
								 error),
			error));

		rhi::error refused{};
		EXPECT_FALSE(pool.reset({}, refused)) << "a pool was reset while one of its lists was still executing";
		EXPECT_EQ(refused.code, rhi::error_code::eInvalidState);

		EXPECT_TRUE(test::ok(queue.signal(blocker, 1, error), error));
		EXPECT_TRUE(test::ok(queue.wait_idle(error), error));
		EXPECT_TRUE(test::ok(pool.reset({}, error), error)) << "a pool was refused after its work had drained";

		EXPECT_TRUE(test::ok(local.get().destroy(blocker, {}, &error), error));
	}

	TEST_P(command_test, RefusesToResetAPoolWhoseListWasBegunAgainOverARunningSubmission)
	{
		rhi::device_desc desc = make_device_desc();
		desc.validation		  = rhi::validation_mode::eOff;

		const test::device_harness local(current_backend(), desc);
		ASSERT_TRUE(local.is_valid()) << test::describe(local.get_error());

		if (std::string_view(current_backend().shortName) == "null")
		{
			GTEST_SKIP() << "nothing executes on null, so a pool never holds a running list";
		}

		if (!local.get().get_caps().supportsCommandListResubmit)
		{
			GTEST_SKIP() << "this backend does not track per list completion, so it cannot tell a running list from a finished one";
		}

		rhi::error error{};
		rhi::queue queue = local.get().get_queue(rhi::queue_type::eGraphics, 0, error);
		ASSERT_TRUE(test::ok(queue.is_valid(), error));

		const rhi::timeline_handle blocker = local.get().create_timeline(test::samples::timeline(), error);
		ASSERT_TRUE(test::ok(blocker.is_valid(), error));

		rhi::command_pool pool = local.get().create_command_pool(test::samples::command_pool(), error);
		ASSERT_TRUE(test::ok(pool.is_valid(), error));

		rhi::command_list list = pool.allocate("azoth.rhi.test.list", error);
		ASSERT_TRUE(test::ok(list.is_valid(), error));
		ASSERT_TRUE(test::ok(list.begin(error), error));
		ASSERT_TRUE(test::ok(list.end(error), error));

		azo::array<const rhi::command_list *, 1> submitted{ &list };
		const azo::array held
		{
			rhi::timeline_point{
				.timeline = blocker,
				.value	  = 1,
			},
		};
		ASSERT_TRUE(test::ok(queue.submit(
								 rhi::submit_desc{
									 .commandLists = submitted,
									 .waits		   = held,
									 .debugName	   = "azoth.rhi.test.blocked",
								 },
								 error),
			error));

		EXPECT_TRUE(test::ok(list.begin(error), error)) << "beginning a list whose earlier submission is still executing was refused";
		EXPECT_TRUE(test::ok(list.end(error), error));

		// The earlier recording still executes from memory the pool owns. The pool cannot be reset.
		rhi::error refused{};
		EXPECT_FALSE(pool.reset({}, refused)) << "a pool was reset while the submission its list was begun over was still executing";
		EXPECT_EQ(refused.code, rhi::error_code::eInvalidState);

		EXPECT_TRUE(test::ok(queue.submit(
								 rhi::submit_desc{
									 .commandLists = submitted,
									 .debugName	   = "azoth.rhi.test.rerecorded",
								 },
								 error),
			error))
			<< "the new recording was refused while the earlier one was still queued";

		EXPECT_TRUE(test::ok(queue.signal(blocker, 1, error), error));
		EXPECT_TRUE(test::ok(queue.wait_idle(error), error));
		EXPECT_TRUE(test::ok(pool.reset({}, error), error)) << "a pool was refused after its work had drained";

		EXPECT_TRUE(test::ok(local.get().destroy(blocker, {}, &error), error));
	}

	TEST_P(command_test, DestroysADeviceWhoseSubmissionIsBlockedOnAWaitNobodySignals)
	{
		rhi::device_desc desc = make_device_desc();
		desc.validation		  = rhi::validation_mode::eOff;

		// Drop the harness callback so a leak can only be announced on stderr.
		desc.nativeValidation.onMessage		  = nullptr;
		desc.nativeValidation.messageUserData = nullptr;
		testing::internal::CaptureStderr();

		const auto started = std::chrono::steady_clock::now();

		{
			const test::device_harness local(current_backend(), desc);
			if (!local.is_valid())
			{
				AZO_DISCARD(testing::internal::GetCapturedStderr());
			}

			ASSERT_TRUE(local.is_valid()) << test::describe(local.get_error());

			rhi::error error{};
			rhi::queue queue = local.get().get_queue(rhi::queue_type::eGraphics, 0, error);
			ASSERT_TRUE(test::ok(queue.is_valid(), error));

			const rhi::timeline_handle blocker = local.get().create_timeline(test::samples::timeline(), error);
			ASSERT_TRUE(test::ok(blocker.is_valid(), error));

			rhi::command_pool pool = local.get().create_command_pool(test::samples::command_pool(), error);
			ASSERT_TRUE(test::ok(pool.is_valid(), error));

			rhi::command_list list = pool.allocate("azoth.rhi.test.list", error);
			ASSERT_TRUE(test::ok(list.is_valid(), error));
			ASSERT_TRUE(test::ok(list.begin(error), error));
			ASSERT_TRUE(test::ok(list.end(error), error));

			azo::array<const rhi::command_list *, 1> submitted{ &list };
			const azo::array held
			{
				rhi::timeline_point{
					.timeline = blocker,
					.value	  = 1,
				},
			};
			ASSERT_TRUE(test::ok(queue.submit(
									 rhi::submit_desc{
										 .commandLists = submitted,
										 .waits		   = held,
										 .debugName	   = "azoth.rhi.test.stuck",
									 },
									 error),
				error));

			// Nothing signals the blocker. The device goes out of scope with work that cannot complete.
		}

		// Leaves slack above the backend's 2-second drain bound.
		const auto spent		   = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - started);
		const std::string reported = testing::internal::GetCapturedStderr();
		EXPECT_LT(spent.count(), 4000) << "destroying a device with an unsatisfiable wait took " << spent.count() << "ms, so the backend does not bound the drain";

		// Elapsed time approximates a drain timeout. A timeout must report leaked device objects.
		if (spent.count() >= 1900)
		{
			EXPECT_NE(reported.find("did not drain in time"), std::string::npos)
				<< "a device leaked its objects without reporting it, stderr held: " << reported;
		}
	}

	TEST_P(command_test, DestroysADeviceThatStillHasSubmittedWorkInFlight)
	{
		rhi::device_desc desc = make_device_desc();
		desc.validation		  = rhi::validation_mode::eOff;

		rhi::error error{};
		{
			const test::device_harness local(current_backend(), desc);
			ASSERT_TRUE(local.is_valid()) << test::describe(local.get_error());

			rhi::queue queue = local.get().get_queue(rhi::queue_type::eGraphics, 0, error);
			ASSERT_TRUE(test::ok(queue.is_valid(), error));

			rhi::command_pool pool = local.get().create_command_pool(test::samples::command_pool(), error);
			ASSERT_TRUE(test::ok(pool.is_valid(), error));

			rhi::command_list list = pool.allocate("azoth.rhi.test.list", error);
			ASSERT_TRUE(test::ok(list.is_valid(), error));
			ASSERT_TRUE(test::ok(list.begin(error), error));
			ASSERT_TRUE(test::ok(list.end(error), error));

			azo::array<const rhi::command_list *, 1> submitted{ &list };
			ASSERT_TRUE(test::ok(queue.submit(
									 rhi::submit_desc{
										 .commandLists = submitted,
										 .debugName	   = "azoth.rhi.test.submit",
									 },
									 error),
				error));

			// No wait_idle on purpose. The submission may still run when the device goes out of scope.
		}

		SUCCEED() << "the device tore down without waiting on its own submitted work";
	}

	struct native_messages final
	{
		std::atomic<int> errors{ 0 };
		azo::array<char, 256> first{};

		static void record(rhi::validation_message_severity severity, const char * message, void * userData) AZO_NOEXCEPT
		{
			auto * self = static_cast<native_messages *>(userData);

			if (severity != rhi::validation_message_severity::eError)
			{
				return;
			}

			if (self->errors.fetch_add(1, std::memory_order_relaxed) == 0 && message != nullptr)
			{
				// The layer owns the text only for the length of this call.
				std::string_view(message).copy(self->first.data(), self->first.size() - 1);
			}
		}
	};

	// Metal compiles source at run time. The suite needs no shader compiler of its own.
	constexpr const char * CountingKernel = R"MSL(
#include <metal_stdlib>
kernel void azothRhiTestCount(uint index [[thread_position_in_grid]])
{
}
)MSL";

	TEST_P(command_test, WritesATimestampBetweenBindingAComputePipelineAndDispatchingIt)
	{
		if (!caps().supportsTimestampQueries)
		{
			GTEST_SKIP() << "this device reports no timestamp queries, so there is no write to put between the two";
		}

		if (!caps().supportsShaderSource)
		{
			GTEST_SKIP() << "this backend takes no shader source, and the command suite has no shader compiler to make a binary with";
		}

		rhi::error error{};
		const rhi::pipeline_layout_handle layout = dev().create_pipeline_layout(rhi::pipeline_layout_desc{ .debugName = "azoth.rhi.test.layout" }, error);
		ASSERT_TRUE(test::ok(layout.is_valid(), error));

		const rhi::shader_binary kernel
		{
			.stage			 = rhi::shader_stage::eCompute,
			.format			 = rhi::shader_binary_format::eBackendNative,
			.data			 = CountingKernel,
			.size			 = std::strlen(CountingKernel),
			.entryPoint		 = "azothRhiTestCount",
			.isSource		 = true,
			.threadgroupSize = {
				.x = 1,
				.y = 1,
				.z = 1,
			},
		};

		const rhi::compute_pipeline_handle pipeline = dev().create_compute_pipeline(
			rhi::compute_pipeline_desc{
				.layout	   = layout,
				.shader	   = kernel,
				.debugName = "azoth.rhi.test.counting",
			},
			error);
		if (!pipeline.is_valid())
		{
			AZO_DISCARD(dev().destroy(layout));
		}

		ASSERT_TRUE(test::ok(pipeline.is_valid(), error)) << "a backend that takes shader source refused a source compute pipeline";

		const rhi::query_pool_handle pool = dev().create_query_pool(test::samples::timestamp_pool(2), error);
		ASSERT_TRUE(test::ok(pool.is_valid(), error));

		{
			test::recording recording(dev());
			ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));

			EXPECT_TRUE(test::ok(recording.list().reset_query_pool(pool, 0, 2, error), error));
			EXPECT_TRUE(test::ok(recording.list().set_compute_pipeline(pipeline, error), error));

			// Adapters that sample only at stage boundaries may refuse this write as unsupported.
			rhi::error wrote{};
			if (!recording.list().write_timestamp(pool, 0, rhi::stage::eCompute, wrote))
			{
				EXPECT_EQ(wrote.code, rhi::error_code::eUnsupportedFeature) << "a mid dispatch timestamp was refused for an unexpected reason";
			}

			// The bound pipeline must survive the timestamp write or its refusal.
			EXPECT_TRUE(test::ok(recording.list().dispatch(1, 1, 1, error), error)) << "a dispatch was refused after a timestamp was written before it";

			ASSERT_TRUE(recording.end());
		}

		EXPECT_TRUE(test::ok(dev().destroy(pool, {}, &error), error));
		EXPECT_TRUE(test::ok(dev().destroy(pipeline, {}, &error), error));
		EXPECT_TRUE(test::ok(dev().destroy(layout, {}, &error), error));
	}

	TEST_P(command_test, DispatchesNothingWhenAGroupCountIsZero)
	{
		if (!caps().supportsShaderSource)
		{
			GTEST_SKIP() << "this backend takes no shader source, and the command suite has no shader compiler to make a binary with";
		}

		rhi::error error{};
		const rhi::pipeline_layout_handle layout = dev().create_pipeline_layout(rhi::pipeline_layout_desc{ .debugName = "azoth.rhi.test.layout" }, error);
		ASSERT_TRUE(test::ok(layout.is_valid(), error));

		const rhi::shader_binary kernel
		{
			.stage			 = rhi::shader_stage::eCompute,
			.format			 = rhi::shader_binary_format::eBackendNative,
			.data			 = CountingKernel,
			.size			 = std::strlen(CountingKernel),
			.entryPoint		 = "azothRhiTestCount",
			.isSource		 = true,
			.threadgroupSize = {
				.x = 1,
				.y = 1,
				.z = 1,
			},
		};

		const rhi::compute_pipeline_handle pipeline = dev().create_compute_pipeline(
			rhi::compute_pipeline_desc{
				.layout	   = layout,
				.shader	   = kernel,
				.debugName = "azoth.rhi.test.counting",
			},
			error);
		if (!pipeline.is_valid())
		{
			AZO_DISCARD(dev().destroy(layout));
		}

		ASSERT_TRUE(test::ok(pipeline.is_valid(), error)) << "a backend that takes shader source refused a source compute pipeline";

		rhi::queue queue = dev().get_queue(rhi::queue_type::eGraphics, 0, error);
		ASSERT_TRUE(test::ok(queue.is_valid(), error));

		rhi::command_pool pool = dev().create_command_pool(test::samples::command_pool(), error);
		ASSERT_TRUE(test::ok(pool.is_valid(), error));
		rhi::command_list list = pool.allocate("azoth.rhi.test.emptyDispatch", error);
		ASSERT_TRUE(test::ok(list.is_valid(), error));
		ASSERT_TRUE(test::ok(list.begin(error), error));

		EXPECT_TRUE(test::ok(list.set_compute_pipeline(pipeline, error), error));
		EXPECT_TRUE(test::ok(list.dispatch(0, 1, 1, error), error)) << "a dispatch with no groups along x was refused";
		EXPECT_TRUE(test::ok(list.dispatch(1, 0, 1, error), error)) << "a dispatch with no groups along y was refused";
		EXPECT_TRUE(test::ok(list.dispatch(1, 1, 0, error), error)) << "a dispatch with no groups along z was refused";
		ASSERT_TRUE(test::ok(list.end(error), error));

		azo::array<const rhi::command_list *, 1> lists{ &list };
		EXPECT_TRUE(test::ok(queue.submit(
								 rhi::submit_desc{
									 .commandLists = lists,
									 .debugName	   = "azoth.rhi.test.emptyDispatch",
								 },
								 error),
			error));
		EXPECT_TRUE(test::ok(queue.wait_idle(error), error));

		EXPECT_TRUE(test::ok(dev().destroy(pipeline, {}, &error), error));
		EXPECT_TRUE(test::ok(dev().destroy(layout, {}, &error), error));
	}

	TEST_P(command_test, ReusesAListTheSameWayWhicheverResetModeItsPoolAsked)
	{
		rhi::device_desc desc = make_device_desc();

		// The decorator refuses a second begin while recording. Use a device without it to reach the backend rule.
		desc.validation = rhi::validation_mode::eOff;

		// Native validation must catch invalid begin calls while the decorator is disabled.
		native_messages seen{};
		desc.nativeValidation.apiValidation	  = rhi::native_validation_policy::eEnabled;
		desc.nativeValidation.onMessage		  = &native_messages::record;
		desc.nativeValidation.messageUserData = &seen;

		const test::device_harness local(current_backend(), desc);
		ASSERT_TRUE(local.is_valid()) << test::describe(local.get_error());

		rhi::error error{};
		rhi::queue queue = local.get().get_queue(rhi::queue_type::eGraphics, 0, error);
		ASSERT_TRUE(test::ok(queue.is_valid(), error));

		for (const rhi::list_reuse reuse : { rhi::list_reuse::eBulkReset, rhi::list_reuse::ePerListReset })
		{
			const bool perList = reuse == rhi::list_reuse::ePerListReset;

			rhi::command_pool_desc poolDesc = test::samples::command_pool();
			poolDesc.reuse					= reuse;

			rhi::error made{};
			rhi::command_pool pool = local.get().create_command_pool(poolDesc, made);
			if (!pool.is_valid())
			{
				EXPECT_EQ(made.code, rhi::error_code::eUnsupportedFeature) << "a pool reuse mode was refused for an unexpected reason";
				continue;
			}

			rhi::command_list list = pool.allocate("azoth.rhi.test.list", error);
			ASSERT_TRUE(test::ok(list.is_valid(), error)) << "perListReset " << perList;

			azo::array<const rhi::command_list *, 1> submitted{ &list };

			for (int round = 0; round < 3; ++round)
			{
				ASSERT_TRUE(test::ok(list.begin(error), error)) << "perListReset " << perList << " round " << round;
				ASSERT_TRUE(test::ok(list.end(error), error)) << "perListReset " << perList << " round " << round;
				ASSERT_TRUE(test::ok(queue.submit(
										 rhi::submit_desc{
											 .commandLists = submitted,
											 .debugName	   = "azoth.rhi.test.submit",
										 },
										 error),
					error));
				ASSERT_TRUE(test::ok(queue.wait_idle(error), error));
			}

			EXPECT_TRUE(test::ok(list.begin(error), error)) << "perListReset " << perList;
			EXPECT_TRUE(test::ok(list.begin(error), error)) << "re-begin while recording was refused, perListReset " << perList;
			EXPECT_TRUE(test::ok(list.end(error), error)) << "perListReset " << perList;

			ASSERT_TRUE(test::ok(queue.submit(
									 rhi::submit_desc{
										 .commandLists = submitted,
										 .debugName	   = "azoth.rhi.test.submit",
									 },
									 error),
				error));
			ASSERT_TRUE(test::ok(queue.wait_idle(error), error));
			EXPECT_TRUE(test::ok(list.begin(error), error)) << "re-begin after completion was refused, perListReset " << perList;
			EXPECT_TRUE(test::ok(list.end(error), error)) << "perListReset " << perList;
		}

		// A successful begin can still report VUID-vkBeginCommandBuffer-commandBuffer-00049.
		EXPECT_EQ(seen.errors.load(), 0) << "the native validation layer reported " << seen.errors.load() << " error(s), first: " << seen.first.data();
	}

	TEST_P(command_test, AsksForQueuesWhileAnotherThreadIsSubmitting)
	{
		rhi::device_desc desc = make_device_desc();
		desc.validation		  = rhi::validation_mode::eOff;
		desc.threading		  = rhi::threading_mode::eThreads;

		const test::device_harness local(current_backend(), desc);
		ASSERT_TRUE(local.is_valid()) << test::describe(local.get_error());

		rhi::error error{};
		rhi::queue graphics = local.get().get_queue(rhi::queue_type::eGraphics, 0, error);
		ASSERT_TRUE(test::ok(graphics.is_valid(), error));

		rhi::command_pool pool = local.get().create_command_pool(test::samples::command_pool(), error);
		ASSERT_TRUE(test::ok(pool.is_valid(), error));

		rhi::command_list list = pool.allocate("azoth.rhi.test.list", error);
		ASSERT_TRUE(test::ok(list.is_valid(), error));

		std::atomic<bool> stop{ false };

		// submit and get_queue may access shared queue bookkeeping from different threads.
		std::thread submitter(
			[&]
			{
				rhi::error mine{};
				azo::array<const rhi::command_list *, 1> one{ &list };
				for (int round = 0; round < 200 && !stop.load(); ++round)
				{
					if (!list.begin(mine) || !list.end(mine))
					{
						break;
					}

					if (!graphics.submit(
							rhi::submit_desc{
								.commandLists = one,
								.debugName	  = "azoth.rhi.test.submit",
							},
							mine))
					{
						break;
					}

					if (!graphics.wait_idle(mine))
					{
						break;
					}
				}

				stop.store(true);
			});

		std::thread fetcher(
			[&]
			{
				rhi::error mine{};
				constexpr azo::array asked{ rhi::queue_type::eCompute, rhi::queue_type::eCopy, rhi::queue_type::eGraphics };
				for (std::size_t round = 0; round < 600 && !stop.load(); ++round)
				{
					AZO_DISCARD(local.get().get_queue(asked.at(round % asked.size()), 0, mine));
				}
			});

		fetcher.join();
		submitter.join();

		EXPECT_TRUE(test::ok(graphics.wait_idle(error), error));
	}

	TEST_P(command_test, ReportsWhetherItCanSubmitACommandListTwice)
	{
		const std::string_view backend = current_backend().shortName;

		// Vulkan and Null resubmit drained lists and D3D12 completed ones. Metal commits a list once.
		const bool expected = backend == "null" || backend == "vulkan" || backend == "d3d12";

		EXPECT_EQ(dev().get_caps().supportsCommandListResubmit, expected) << "the resubmit cap does not match what " << backend << " can actually do";
	}

	TEST_P(command_test, RefusesASubmitOfAListWhoseEarlierSubmissionIsStillExecuting)
	{
		rhi::device_desc desc = make_device_desc();
		desc.validation		  = rhi::validation_mode::eOff;

		const test::device_harness local(current_backend(), desc);
		ASSERT_TRUE(local.is_valid()) << test::describe(local.get_error());

		if (!local.get().get_caps().supportsCommandListResubmit)
		{
			GTEST_SKIP() << "this backend refuses every resubmit, so a pending one cannot be told apart";
		}

		if (std::string_view(current_backend().shortName) == "null")
		{
			GTEST_SKIP() << "nothing executes on null, so a submission is never still in flight to catch";
		}

		rhi::error error{};
		rhi::queue queue = local.get().get_queue(rhi::queue_type::eGraphics, 0, error);
		ASSERT_TRUE(test::ok(queue.is_valid(), error));

		const rhi::timeline_handle blocker = local.get().create_timeline(test::samples::timeline(), error);
		ASSERT_TRUE(test::ok(blocker.is_valid(), error));

		rhi::command_pool pool = local.get().create_command_pool(test::samples::command_pool(), error);
		ASSERT_TRUE(test::ok(pool.is_valid(), error));

		rhi::command_list list = pool.allocate("azoth.rhi.test.list", error);
		ASSERT_TRUE(test::ok(list.is_valid(), error));
		ASSERT_TRUE(test::ok(list.begin(error), error));
		ASSERT_TRUE(test::ok(list.end(error), error));

		azo::array<const rhi::command_list *, 1> submitted{ &list };

		// Nothing has signaled 1 so this submission cannot start. The refusal below is deterministic.
		const azo::array held
		{
			rhi::timeline_point{
				.timeline = blocker,
				.value	  = 1,
			},
		};
		ASSERT_TRUE(test::ok(queue.submit(
								 rhi::submit_desc{
									 .commandLists = submitted,
									 .waits		   = held,
									 .debugName	   = "azoth.rhi.test.blocked",
								 },
								 error),
			error));

		rhi::error refused{};
		EXPECT_FALSE(queue.submit(
			rhi::submit_desc{
				.commandLists = submitted,
				.debugName	  = "azoth.rhi.test.whilePending",
			},
			refused))
			<< "a list was submitted again while its earlier submission was still executing";
		EXPECT_EQ(refused.code, rhi::error_code::eInvalidState);

		// Let the blocked submission through so the device can drain before teardown.
		EXPECT_TRUE(test::ok(queue.signal(blocker, 1, error), error));
		EXPECT_TRUE(test::ok(queue.wait_idle(error), error));

		EXPECT_TRUE(test::ok(local.get().destroy(blocker, {}, &error), error));
	}

	TEST_P(command_test, RebeginsOneListFarMoreTimesThanTheBackendHoldsWithoutEverSubmittingIt)
	{
		rhi::error error{};
		rhi::command_pool pool = dev().create_command_pool(test::samples::command_pool(), error);
		ASSERT_TRUE(test::ok(pool.is_valid(), error));

		rhi::command_list list = pool.allocate("azoth.rhi.test.list", error);
		ASSERT_TRUE(test::ok(list.is_valid(), error));

		for (int round = 0; round < 200; ++round)
		{
			ASSERT_TRUE(test::ok(list.begin(error), error)) << "begin was refused on round " << round << ", so a discarded recording never gave its slot back";
			ASSERT_TRUE(test::ok(list.end(error), error)) << "end was refused on round " << round;
		}
	}

	TEST_P(command_test, DestroysADeviceHoldingAListThatPushedConstantsAndNeverEnded)
	{
		const test::device_harness local(current_backend(), make_device_desc());
		ASSERT_TRUE(local.is_valid()) << test::describe(local.get_error());

		rhi::error error{};
		const test::samples::uniform_layout setLayout;
		const rhi::descriptor_set_layout_handle set = local.get().create_descriptor_set_layout(setLayout.desc(), error);
		ASSERT_TRUE(test::ok(set.is_valid(), error));

		const test::samples::simple_pipeline_layout pipelineLayout(set);
		const rhi::pipeline_layout_handle layout = local.get().create_pipeline_layout(pipelineLayout.desc(), error);
		ASSERT_TRUE(test::ok(layout.is_valid(), error));

		rhi::command_pool pool = local.get().create_command_pool(test::samples::command_pool(), error);
		ASSERT_TRUE(test::ok(pool.is_valid(), error));

		rhi::command_list list = pool.allocate("azoth.rhi.test.list", error);
		ASSERT_TRUE(test::ok(list.is_valid(), error));
		ASSERT_TRUE(test::ok(list.begin(error), error));

		const azo::array<std::uint32_t, 4> constants{ 1, 2, 3, 4 };
		EXPECT_TRUE(test::ok(list.push_constants(layout, rhi::shader_stage::eAll, 0, sizeof(constants), constants.data(), error), error));
	}

	TEST_P(command_test, BeginsARecycledListThatPushedConstantsAndNeverEnded)
	{
		const test::device_harness local(current_backend(), make_device_desc());
		ASSERT_TRUE(local.is_valid()) << test::describe(local.get_error());

		rhi::error error{};
		const test::samples::uniform_layout setLayout;
		const rhi::descriptor_set_layout_handle set = local.get().create_descriptor_set_layout(setLayout.desc(), error);
		ASSERT_TRUE(test::ok(set.is_valid(), error));

		const test::samples::simple_pipeline_layout pipelineLayout(set);
		const rhi::pipeline_layout_handle layout = local.get().create_pipeline_layout(pipelineLayout.desc(), error);
		ASSERT_TRUE(test::ok(layout.is_valid(), error));

		rhi::command_pool pool = local.get().create_command_pool(test::samples::command_pool(), error);
		ASSERT_TRUE(test::ok(pool.is_valid(), error));

		rhi::command_list list = pool.allocate("azoth.rhi.test.list", error);
		ASSERT_TRUE(test::ok(list.is_valid(), error));
		ASSERT_TRUE(test::ok(list.begin(error), error));

		const azo::array<std::uint32_t, 4> constants{ 1, 2, 3, 4 };
		ASSERT_TRUE(test::ok(list.push_constants(layout, rhi::shader_stage::eAll, 0, sizeof(constants), constants.data(), error), error));

		ASSERT_TRUE(test::ok(pool.reset(rhi::retire_point{}, error), error));

		rhi::command_list recycled = pool.allocate("azoth.rhi.test.listAgain", error);
		ASSERT_TRUE(test::ok(recycled.is_valid(), error));
		EXPECT_TRUE(test::ok(recycled.begin(error), error));
	}

	TEST_P(command_test, DestroysADeviceHoldingAListLeftInsideARenderingScope)
	{
		const test::device_harness local(current_backend(), make_device_desc());
		ASSERT_TRUE(local.is_valid()) << test::describe(local.get_error());

		rhi::error error{};
		const rhi::texture_handle target = local.get().create_texture(test::samples::color_target_2d(), error);
		ASSERT_TRUE(test::ok(target.is_valid(), error));

		const rhi::texture_view_handle view = local.get().create_texture_view(target, test::samples::full_texture_view(), error);
		ASSERT_TRUE(test::ok(view.is_valid(), error));

		const azo::array colors
		{
			rhi::rendering_attachment{
				.view  = view,
				.state = {
					.use	= rhi::resource_use::eColorTarget,
					.stages = rhi::stage::eColorOutput,
				},
				.load  = rhi::load_op::eClear,
				.store = rhi::store_op::eStore,
			},
		};
		const rhi::begin_rendering_desc rendering
		{
			.colors		  = colors,
			.depthStencil = nullptr,
			.x			  = 0,
			.y			  = 0,
			.width		  = 64,
			.height		  = 64,
			.layers		  = 1,
		};

		rhi::command_pool pool = local.get().create_command_pool(test::samples::command_pool(), error);
		ASSERT_TRUE(test::ok(pool.is_valid(), error));

		rhi::command_list list = pool.allocate("azoth.rhi.test.list", error);
		ASSERT_TRUE(test::ok(list.is_valid(), error));
		ASSERT_TRUE(test::ok(list.begin(error), error));

		ASSERT_TRUE(test::ok(list.begin_rendering(rendering, error), error)) << "a single color target rendering scope was refused";
	}

	TEST_P(command_test, ADefaultConstructedPoolAndListAreInert)
	{
		EXPECT_FALSE(rhi::command_pool{}.is_valid());
		EXPECT_FALSE(rhi::command_list{}.is_valid());
	}

} // namespace
