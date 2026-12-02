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
#include "azoth/rhi/backend/dispatch.hpp"
#include "azoth/rhi/builders/device_builder.hpp"
#include "azoth/rhi/device/device.hpp"
#include "azoth/rhi/device/threading.hpp"
#include "azoth/rhi/host/profiler.hpp"
#include "azoth/core/stl/array.hpp"
#include "azoth/core/stl/vector.hpp"

#include "conformance/matchers.hpp"
#include "conformance/samples.hpp"
#include "harness/backends.hpp"
#include "harness/spies.hpp"

#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint> // NOLINT
#include <semaphore>
#include <string_view>
#include <thread>
#include <utility>

namespace rhi  = azo::rhi;
namespace test = azo::rhi::test;

using test::scheduler;

namespace
{

	class threading_mode_test : public test::backend_test
	{
	};

	AZO_RHI_BACKEND_SUITE(threading_mode_test);

	struct thread_affine_scheduler final
	{
		std::binary_semaphore gate{ 1 };
		std::atomic<std::thread::id> owner;
		std::atomic<std::size_t> affinityViolations{ 0 };

		[[nodiscard]] rhi::sync_ops ops() AZO_NOEXCEPT
		{
			return rhi::sync_ops{
				.context = this,
				.create =
					[](void * context) AZO_NOEXCEPT
				{
					return context;
				},
				.destroy = [](void *, void *) AZO_NOEXCEPT {},
				.acquire =
					[](void * context, void *) AZO_NOEXCEPT
				{
					auto * self = static_cast<thread_affine_scheduler *>(context);
					self->gate.acquire();
					self->owner.store(std::this_thread::get_id(), std::memory_order_relaxed);
				},
				.tryAcquire =
					[](void * context, void *) AZO_NOEXCEPT
				{
					auto * self = static_cast<thread_affine_scheduler *>(context);
					if (!self->gate.try_acquire())
					{
						return false;
					}

					self->owner.store(std::this_thread::get_id(), std::memory_order_relaxed);
					return true;
				},
				.release =
					[](void * context, void *) AZO_NOEXCEPT
				{
					auto * self = static_cast<thread_affine_scheduler *>(context);
					if (self->owner.load(std::memory_order_relaxed) != std::this_thread::get_id())
					{
						self->affinityViolations.fetch_add(1, std::memory_order_relaxed);
					}

					self->gate.release();
				},
				.currentFiber =
					[](void *) AZO_NOEXCEPT
				{
					return rhi::fiber_id{ 0 };
				},
			};
		}
	};

	TEST(ThreadingMode, ADeviceIsDrivenByThreadsUnlessItSaysOtherwise)
	{
		EXPECT_EQ(rhi::device_desc{}.threading, rhi::threading_mode::eThreads);
		EXPECT_FALSE(rhi::device_desc{}.sync.is_complete()) << "a device that asked for nothing should carry no operations";
	}

	TEST(ThreadingMode, TheBuilderSetsTheModeAndTheOperationsTogether)
	{
		test::scheduler scheduler;

		const rhi::result<rhi::unique_device> cooperative = rhi::device_builder{}.require_swapchain(false).cooperative(scheduler.ops()).build<rhi::null_api>();
		EXPECT_TRUE(test::ok(cooperative)) << "Cooperative did not set the mode alongside the operations";

		const rhi::result<rhi::unique_device> halfSet =
			rhi::device_builder{}.require_swapchain(false).threading(rhi::threading_mode::eCooperative).build<rhi::null_api>();
		EXPECT_FALSE(halfSet.has_value()) << "the mode alone was taken for a cooperative device";
		EXPECT_EQ(halfSet.get_error().code, rhi::error_code::eInvalidArgument);

		const rhi::result<rhi::unique_device> single =
			rhi::device_builder{}.require_swapchain(false).threading(rhi::threading_mode::eSingleThreaded).build<rhi::null_api>();
		EXPECT_TRUE(test::ok(single));
	}

	TEST(SyncOps, APartlyFilledSetIsNotAMode)
	{
		test::scheduler scheduler;

		rhi::sync_ops ops = scheduler.ops();
		EXPECT_TRUE(ops.is_complete());

		ops.release = nullptr;
		EXPECT_FALSE(ops.is_complete()) << "a set with no release passed as complete, and release is the one that has to cross a fiber migration";

		EXPECT_FALSE(rhi::sync_ops{}.is_complete());

		rhi::sync_ops withoutProfiling = scheduler.ops();
		withoutProfiling.currentFiber  = nullptr;
		EXPECT_TRUE(withoutProfiling.is_complete());
	}

	TEST_P(threading_mode_test, ACooperativeDeviceWithoutOperationsIsRefusedByName)
	{
		rhi::device_desc desc = test::default_device_desc();
		desc.threading		  = rhi::threading_mode::eCooperative;

		const test::device_harness device{ current_backend(), desc };
		ASSERT_FALSE(device.is_valid()) << "a cooperative device came up with no operations to guard with";
		EXPECT_EQ(device.get_error().code, rhi::error_code::eInvalidArgument);
		EXPECT_TRUE(test::error_is_populated(device.get_error()));
	}

	TEST_P(threading_mode_test, EveryModeStillCreatesADevice)
	{
		test::scheduler scheduler;

		for (const rhi::threading_mode mode : { rhi::threading_mode::eSingleThreaded, rhi::threading_mode::eThreads, rhi::threading_mode::eCooperative })
		{
			rhi::device_desc desc = test::default_device_desc();
			desc.threading		  = mode;
			if (mode == rhi::threading_mode::eCooperative)
			{
				desc.sync = scheduler.ops();
			}

			const test::device_harness device{ current_backend(), desc };
			EXPECT_TRUE(test::ok(device.is_valid(), device.get_error())) << "mode " << static_cast<int>(std::to_underlying(mode));
		}
	}

	TEST_P(threading_mode_test, TwoSchedulersOneProcess)
	{
		test::scheduler first;
		test::scheduler second;

		rhi::device_desc firstDesc = test::default_device_desc();
		firstDesc.threading		   = rhi::threading_mode::eCooperative;
		firstDesc.sync			   = first.ops();

		rhi::device_desc secondDesc = test::default_device_desc();
		secondDesc.threading		= rhi::threading_mode::eCooperative;
		secondDesc.sync				= second.ops();

		const test::device_harness firstDevice{ current_backend(), firstDesc };
		const test::device_harness secondDevice{ current_backend(), secondDesc };

		ASSERT_TRUE(test::ok(firstDevice.is_valid(), firstDevice.get_error()));
		ASSERT_TRUE(test::ok(secondDevice.is_valid(), secondDevice.get_error()));

		EXPECT_NE(firstDesc.sync.context, secondDesc.sync.context);
		EXPECT_EQ(firstDesc.sync.context, &first);
		EXPECT_EQ(secondDesc.sync.context, &second);
	}

	TEST_P(threading_mode_test, CooperativeSuite)
	{
		test::scheduler scheduler;

		rhi::device_desc desc = test::default_device_desc();
		desc.threading		  = rhi::threading_mode::eCooperative;
		desc.sync			  = scheduler.ops();

		{
			const test::device_harness device{ current_backend(), desc };
			ASSERT_TRUE(test::ok(device.is_valid(), device.get_error()));

			EXPECT_GT(scheduler.created.load(std::memory_order_relaxed), 0u) << "the device never asked the host for a lock";

			const std::size_t before = scheduler.acquired.load(std::memory_order_relaxed);

			rhi::error error{};
			const rhi::buffer_handle buffer = device.get().create_buffer(test::samples::storage_buffer(), error);
			ASSERT_TRUE(test::ok(buffer.is_valid(), error));
			EXPECT_GT(scheduler.acquired.load(std::memory_order_relaxed), before) << "a create went through without taking the host's lock";

			EXPECT_TRUE(test::ok(device.get().destroy(buffer, {}, &error), error));
		}

		EXPECT_EQ(scheduler.destroyed.load(std::memory_order_relaxed), scheduler.created.load(std::memory_order_relaxed))
			<< "the device kept locks the host handed it";
	}

	TEST_P(threading_mode_test, ACollectTakesEveryGuardInTurnRatherThanAllOfThemAtOnce)
	{
		test::scheduler scheduler;

		rhi::device_desc desc = test::default_device_desc();
		desc.threading		  = rhi::threading_mode::eCooperative;
		desc.sync			  = scheduler.ops();

		const test::device_harness device{ current_backend(), desc };
		ASSERT_TRUE(test::ok(device.is_valid(), device.get_error()));

		rhi::error error{};
		const rhi::timeline_handle timeline = device.get().create_timeline(test::samples::timeline(), error);
		ASSERT_TRUE(test::ok(timeline.is_valid(), error));

		const rhi::buffer_handle buffer = device.get().create_buffer(test::samples::storage_buffer(), error);
		ASSERT_TRUE(test::ok(buffer.is_valid(), error));

		EXPECT_TRUE(test::ok(device.get().destroy(buffer,
								 rhi::destroy_desc{
									 .policy = rhi::destroy_policy::eDeferUntilSafe,
									 .safeAfter =
										 rhi::retire_point{
											 .timeline = timeline,
											 .value	   = 0,
										 },
								 },
								 &error),
			error));

		const std::size_t before = scheduler.acquired.load(std::memory_order_relaxed);
		EXPECT_TRUE(test::ok(device.get().collect_garbage(error), error));

		EXPECT_GT(scheduler.acquired.load(std::memory_order_relaxed), before) << "a collect drained a queue without taking the guard that queue is under";
		EXPECT_EQ(scheduler.held.load(std::memory_order_relaxed), 0u) << "the collect gave a lock back fewer times than it took one";
		EXPECT_EQ(scheduler.peakHeld.load(std::memory_order_relaxed), 1u) << "a guard was taken while another was still held";

		EXPECT_TRUE(test::ok(device.get().destroy(timeline, {}, &error), error));
	}

#ifdef AZOTH_RHI_ENABLE_PROFILING

	TEST_P(threading_mode_test, FiberZoneAttribution)
	{
		constexpr std::uint64_t fiber = 0x5eed;

		test::scheduler scheduler;
		scheduler.fiber.store(fiber, std::memory_order_relaxed);

		rhi::device_desc desc = test::default_device_desc();
		desc.threading		  = rhi::threading_mode::eCooperative;
		desc.sync			  = scheduler.ops();

		const test::device_harness device{ current_backend(), desc };
		ASSERT_TRUE(test::ok(device.is_valid(), device.get_error()));

		test::recording_profiler sink;
		const test::scoped_profiler scope(&sink);

		rhi::error error{};
		const rhi::buffer_handle buffer = device.get().create_buffer(test::samples::storage_buffer(), error);
		ASSERT_TRUE(test::ok(buffer.is_valid(), error));

		ASSERT_FALSE(sink.fiberEvents.empty()) << "a cooperative wait told the profiler nothing, so a zone across it lands on whichever worker resumed";
		ASSERT_EQ(sink.fiberEvents.size() % 2, 0u) << "a fiber was left without being entered again, or entered without being left";

		for (std::size_t i = 0; i + 1 < sink.fiberEvents.size(); i += 2)
		{
			EXPECT_FALSE(sink.fiberEvents.at(i).entered) << "the fiber was entered before the wait, not left";
			EXPECT_TRUE(sink.fiberEvents.at(i + 1).entered) << "the wait returned without the fiber being entered again";
			EXPECT_EQ(sink.fiberEvents.at(i).fiber, rhi::fiber_id{ fiber });
			EXPECT_EQ(sink.fiberEvents.at(i + 1).fiber, rhi::fiber_id{ fiber });

			EXPECT_FALSE(sink.fiberEvents.at(i + 1).named) << "the RHI invented a name for a fiber it only knows the identity of";
		}

		EXPECT_TRUE(test::ok(device.get().destroy(buffer, {}, &error), error));
	}

	TEST_P(threading_mode_test, ADeviceReportsToItsOwnProfilerRatherThanTheProcessOne)
	{
		constexpr std::uint64_t fiber = 0xd00d;

		test::scheduler scheduler;
		scheduler.fiber.store(fiber, std::memory_order_relaxed);

		test::recording_profiler mine;
		test::recording_profiler processWide;
		const rhi::scoped_profiler installed(&processWide);

		rhi::device_desc desc = test::default_device_desc();
		desc.threading		  = rhi::threading_mode::eCooperative;
		desc.sync			  = scheduler.ops();
		desc.profiler		  = &mine;

		const test::device_harness device{ current_backend(), desc };
		ASSERT_TRUE(test::ok(device.is_valid(), device.get_error()));

		rhi::error error{};
		const rhi::buffer_handle buffer = device.get().create_buffer(test::samples::storage_buffer(), error);
		ASSERT_TRUE(test::ok(buffer.is_valid(), error));

		EXPECT_FALSE(mine.fiberEvents.empty()) << "a suspension went somewhere other than the sink this device was given";
		EXPECT_TRUE(processWide.fiberEvents.empty()) << "a device with its own sink still reported to the process one";

		EXPECT_TRUE(test::ok(device.get().destroy(buffer, {}, &error), error));
	}

	TEST_P(threading_mode_test, AHostThatNamesNoFiberIsAskedForNone)
	{
		test::scheduler scheduler;

		rhi::device_desc desc  = test::default_device_desc();
		desc.threading		   = rhi::threading_mode::eCooperative;
		desc.sync			   = scheduler.ops();
		desc.sync.currentFiber = nullptr;

		const test::device_harness device{ current_backend(), desc };
		ASSERT_TRUE(test::ok(device.is_valid(), device.get_error()));

		test::recording_profiler sink;
		const test::scoped_profiler scope(&sink);

		rhi::error error{};
		const rhi::buffer_handle buffer = device.get().create_buffer(test::samples::storage_buffer(), error);
		ASSERT_TRUE(test::ok(buffer.is_valid(), error));

		EXPECT_TRUE(sink.fiberEvents.empty()) << "a host that reports no fiber was told about one anyway";

		EXPECT_GT(sink.beginZoneCalls, 0);

		EXPECT_TRUE(test::ok(device.get().destroy(buffer, {}, &error), error));
	}

#else

	TEST_P(threading_mode_test, CompiledOutProfilingRaisesNoFiberTransitions)
	{
		test::scheduler scheduler;
		scheduler.fiber.store(0x5eed, std::memory_order_relaxed);

		rhi::device_desc desc = test::default_device_desc();
		desc.threading		  = rhi::threading_mode::eCooperative;
		desc.sync			  = scheduler.ops();

		const test::device_harness device{ current_backend(), desc };
		ASSERT_TRUE(test::ok(device.is_valid(), device.get_error()));

		test::recording_profiler sink;
		const test::scoped_profiler scope(&sink);

		rhi::error error{};
		const rhi::buffer_handle buffer = device.get().create_buffer(test::samples::storage_buffer(), error);
		ASSERT_TRUE(test::ok(buffer.is_valid(), error));

		EXPECT_TRUE(sink.fiberEvents.empty()) << "a fiber transition was raised with AZOTH_RHI_ENABLE_PROFILING off";

		EXPECT_GT(scheduler.acquired.load(std::memory_order_relaxed), 0u);

		EXPECT_TRUE(test::ok(device.get().destroy(buffer, {}, &error), error));
	}

#endif

	TEST_P(threading_mode_test, SingleThreadedTakesNoLock)
	{
		test::scheduler scheduler;

		rhi::device_desc desc = test::default_device_desc();
		desc.threading		  = rhi::threading_mode::eSingleThreaded;
		desc.sync			  = scheduler.ops();

		const test::device_harness device{ current_backend(), desc };
		ASSERT_TRUE(test::ok(device.is_valid(), device.get_error()));

		rhi::error error{};
		const rhi::buffer_handle buffer = device.get().create_buffer(test::samples::storage_buffer(), error);
		ASSERT_TRUE(test::ok(buffer.is_valid(), error));

		EXPECT_EQ(scheduler.created.load(std::memory_order_relaxed), 0u) << "a single threaded device built locks it will never take";
		EXPECT_EQ(scheduler.acquired.load(std::memory_order_relaxed), 0u) << "a single threaded device took a lock";

		EXPECT_TRUE(test::ok(device.get().destroy(buffer, {}, &error), error));
	}

	TEST(ThreadingMode, FiberMigrationSafety)
	{
		{
			test::scheduler migrating;
			rhi::sync_ops ops		 = migrating.ops();
			rhi::profiler * profiler = nullptr;

			rhi::device_lock guard;
			ASSERT_TRUE(guard.bind(rhi::threading_mode::eCooperative, &ops, &profiler));

			guard.lock();
			const std::thread::id acquiredOn = std::this_thread::get_id();

			std::thread::id releasedOn{};
			int heldWhereReleased = 0;
			std::thread mover(
				[&]
				{
					releasedOn = std::this_thread::get_id();
					guard.unlock();
					heldWhereReleased = rhi::detail_rhi::guards_held();
				});
			mover.join();

			EXPECT_NE(releasedOn, acquiredOn) << "the release did not actually happen on another thread, so nothing migrated";
			EXPECT_EQ(rhi::detail_rhi::guards_held(), 0)
				<< "the acquiring thread still counts a guard that was released elsewhere, so its next allocator call traps";
			EXPECT_EQ(heldWhereReleased, 0) << "the releasing thread counts a guard it never took";
			EXPECT_EQ(migrating.held.load(std::memory_order_relaxed), 0u) << "the guard did not come back after a cross-thread release";

			std::atomic<bool> retaken{ false };
			std::thread next(
				[&]
				{
					guard.lock();
					retaken.store(true, std::memory_order_relaxed);
					guard.unlock();
				});

			const auto givenUp = std::chrono::steady_clock::now() + std::chrono::seconds(5);
			while (!retaken.load(std::memory_order_relaxed) && std::chrono::steady_clock::now() < givenUp)
			{
				std::this_thread::yield();
			}

			EXPECT_TRUE(retaken.load(std::memory_order_relaxed)) << "the guard could not be taken again after a release from another thread";
			next.join();
			guard.release();
		}

		{
			thread_affine_scheduler affine;
			rhi::sync_ops ops		 = affine.ops();
			rhi::profiler * profiler = nullptr;

			rhi::device_lock guard;
			ASSERT_TRUE(guard.bind(rhi::threading_mode::eCooperative, &ops, &profiler));

			guard.lock();
			std::thread mover(
				[&]
				{
					guard.unlock();
				});
			mover.join();

			EXPECT_EQ(rhi::detail_rhi::guards_held(), 0) << "the acquiring thread still counts a guard that was released elsewhere";

			EXPECT_EQ(affine.affinityViolations.load(std::memory_order_relaxed), 1u) << "an off-thread release by a thread-affine host was not reported";

			guard.release();
		}
	}

	enum class answered : std::uint8_t
	{
		eByANamedTest,

		eHere,

		eCallerObligation,
	};

	struct threading_rule final
	{
		std::string_view surface;
		::answered answered;
		std::string_view by;
	};

	constexpr azo::array ThreadingModel
	{
		threading_rule{
			.surface  = "Command recording",
			.answered = answered::eHere,
			.by		  = "recording takes no host lock in any mode",
		},
		threading_rule{
			.surface  = "command_list",
			.answered = answered::eHere,
			.by		  = "one list per thread, recorded concurrently",
		},
		threading_rule{
			.surface  = "command_pool",
			.answered = answered::eHere,
			.by		  = "one pool per thread, allocated from concurrently",
		},
		threading_rule{
			.surface  = "queue::submit",
			.answered = answered::eCallerObligation,
			.by		  = "concurrent submits need external serialization",
		},
		threading_rule{
			.surface  = "swapchain::resize",
			.answered = answered::eCallerObligation,
			.by		  = "invalidates acquired back buffers and views",
		},
		threading_rule{
			.surface  = "device_memory_allocator",
			.answered = answered::eHere,
			.by		  = "called concurrently by creates from several threads",
		},
		threading_rule{
			.surface  = "Profiler",
			.answered = answered::eHere,
			.by		  = "zones opened from several threads at once",
		},
		threading_rule{
			.surface  = "Device creates and destroys",
			.answered = answered::eByANamedTest,
			.by		  = "CreateGranularityPreserved",
		},
		threading_rule{
			.surface  = "descriptor_arena",
			.answered = answered::eByANamedTest,
			.by		  = "ConcurrentArenaAllocationIsGuardedByTheRhi",
		},
		threading_rule{
			.surface  = "Instance and device lifetime",
			.answered = answered::eByANamedTest,
			.by		  = "ConcurrentLifetimeIsGuardedByTheRhi",
		},
		threading_rule{
			.surface  = "Backend entry points",
			.answered = answered::eByANamedTest,
			.by		  = "gate_backend_lock_contract",
		},
		threading_rule{
			.surface  = "spin_lock",
			.answered = answered::eByANamedTest,
			.by		  = "FiberMigrationSafety",
		},
		threading_rule{
			.surface  = "sync_ops",
			.answered = answered::eByANamedTest,
			.by		  = "TwoSchedulersOneProcess",
		},
		threading_rule{
			.surface  = "queryInterface",
			.answered = answered::eByANamedTest,
			.by		  = "ConcurrentBlockQuery",
		},
		threading_rule{
			.surface  = "Validation registry",
			.answered = answered::eByANamedTest,
			.by		  = "WaitFreeRegistryRead",
		},
		threading_rule{
			.surface  = "Profiler zones under fibers",
			.answered = answered::eByANamedTest,
			.by		  = "FiberZoneAttribution",
		},
		threading_rule{
			.surface  = "allocation_tracker",
			.answered = answered::eByANamedTest,
			.by		  = "NoGlobalLockWhenSingleThreaded",
		},
		threading_rule{
			.surface  = "Backend catalog",
			.answered = answered::eByANamedTest,
			.by		  = "ConcurrentRegistration",
		},
		threading_rule{
			.surface  = "Module live object count",
			.answered = answered::eByANamedTest,
			.by		  = "ModuleUnloadRefusedWhileLive",
		},
		threading_rule{
			.surface  = "eDeviceLost",
			.answered = answered::eCallerObligation,
			.by		  = "releasing the device is the caller's, and is not synchronized",
		},
	};

	static_assert(ThreadingModel.size() == 20);

	TEST_P(threading_mode_test, ThreadingModelPreserved)
	{
		test::recording_profiler profiler;
		const rhi::scoped_profiler installed(&profiler);

		rhi::device_desc desc = test::default_device_desc();
		desc.threading		  = rhi::threading_mode::eThreads;

		const test::device_harness device{ current_backend(), desc };
		ASSERT_TRUE(test::ok(device.is_valid(), device.get_error()));

		constexpr int threads = 4;

		{
			std::atomic<int> recorded{ 0 };
			azo::vector<std::thread> workers;
			workers.reserve(threads);

			for (int worker = 0; worker < threads; ++worker)
			{
				workers.emplace_back(
					[&]
					{
						rhi::error error{};
						rhi::command_pool pool = device.get().create_command_pool(test::samples::command_pool(), error);
						if (!pool.is_valid())
						{
							return;
						}

						rhi::command_list list = pool.allocate("azoth.rhi.test.threadingModel", error);
						if (!list.is_valid() || !list.begin(error))
						{
							return;
						}

						for (int command = 0; command < 64; ++command)
						{
							AZO_DISCARD(list.set_viewport(
								rhi::viewport{
									.width	= 64.0f,
									.height = 64.0f,
								},
								error));
						}

						if (list.end(error))
						{
							recorded.fetch_add(1, std::memory_order_relaxed);
						}
					});
			}

			for (std::thread & worker : workers)
			{
				worker.join();
			}

			EXPECT_EQ(recorded.load(), threads) << "recording from several threads into their own lists did not come back clean";
		}

		{
			test::recording_device_allocator allocator;

			rhi::device_desc allocating = test::default_device_desc();
			allocating.threading		= rhi::threading_mode::eThreads;
			allocating.allocator		= &allocator;

			const test::device_harness placing{ current_backend(), allocating };
			if (placing.is_valid())
			{
				std::atomic<int> created{ 0 };
				azo::vector<std::thread> workers;
				workers.reserve(threads);

				for (int worker = 0; worker < threads; ++worker)
				{
					workers.emplace_back(
						[&]
						{
							rhi::error error{};
							const rhi::buffer_handle buffer = placing.get().create_buffer(test::samples::storage_buffer(), error);
							if (buffer.is_valid())
							{
								created.fetch_add(1, std::memory_order_relaxed);
								AZO_DISCARD(placing.get().destroy(buffer, {}, &error));
							}
						});
				}

				for (std::thread & worker : workers)
				{
					worker.join();
				}

				EXPECT_EQ(created.load(), threads) << "concurrent creates through one allocator lost one";

				rhi::error error{};
				EXPECT_TRUE(test::ok(placing.get().collect_garbage(error), error));
				EXPECT_EQ(allocator.outstanding_spans(), 0u) << "a span went back to the allocator twice or not at all";
			}
		}

#ifdef AZOTH_RHI_ENABLE_PROFILING
		{
			const std::size_t before = profiler.beginZoneCalls;

			azo::vector<std::thread> workers;
			workers.reserve(threads);

			for (int worker = 0; worker < threads; ++worker)
			{
				workers.emplace_back(
					[&]
					{
						rhi::error error{};
						for (int index = 0; index < 32; ++index)
						{
							const rhi::buffer_handle buffer = device.get().create_buffer(test::samples::storage_buffer(), error);
							if (buffer.is_valid())
							{
								AZO_DISCARD(device.get().destroy(buffer, {}, &error));
							}
						}
					});
			}

			for (std::thread & worker : workers)
			{
				worker.join();
			}

			EXPECT_GT(profiler.beginZoneCalls, before) << "the library did no profiled work, so nothing reached the sink concurrently";
			EXPECT_EQ(profiler.beginZoneCalls, profiler.endZoneCalls) << "zones opened and closed from several threads did not balance";
		}
#endif

		std::size_t here = 0;
		for (const threading_rule & rule : ThreadingModel)
		{
			switch (rule.answered)
			{
			case answered::eHere:			  ++here; break;
			case answered::eByANamedTest:	  EXPECT_FALSE(rule.by.empty()) << rule.surface << " names no test"; break;
			case answered::eCallerObligation: EXPECT_FALSE(rule.by.empty()) << rule.surface << " says nothing about what the caller owes"; break;
			}
		}

		EXPECT_EQ(here, 5u) << "the rules this test answers itself changed without the cases above changing with them";
	}

	TEST_P(threading_mode_test, CreateGranularityPreserved)
	{
		rhi::device_desc desc = test::default_device_desc();
		desc.threading		  = rhi::threading_mode::eThreads;

		const test::device_harness device{ current_backend(), desc };
		ASSERT_TRUE(test::ok(device.is_valid(), device.get_error()));

		std::atomic<bool> textureDone{ false };
		std::atomic<bool> keepBufferBusy{ true };
		std::atomic<std::size_t> buffers{ 0 };

		std::atomic<bool> creatorStopped{ false };

		std::thread creator(
			[&]
			{
				rhi::error error{};
				while (keepBufferBusy.load(std::memory_order_relaxed))
				{
					const rhi::buffer_handle handle = device.get().create_buffer(test::samples::storage_buffer(), error);
					if (!handle.is_valid())
					{
						break;
					}

					buffers.fetch_add(1, std::memory_order_relaxed);
					AZO_DISCARD(device.get().destroy(handle, {}, &error));
				}

				creatorStopped.store(true, std::memory_order_relaxed);
			});

		constexpr std::size_t atLeastBuffers = 8;
		constexpr int atLeastTextures		 = 64;
		constexpr auto progressDeadline		 = std::chrono::seconds(10);

		const auto givenUp = std::chrono::steady_clock::now() + progressDeadline;
		while (buffers.load(std::memory_order_relaxed) < atLeastBuffers && !creatorStopped.load(std::memory_order_relaxed) &&
			   std::chrono::steady_clock::now() < givenUp)
		{
			std::this_thread::yield();
		}

		const std::size_t beforeTextures = buffers.load(std::memory_order_relaxed);
		ASSERT_GE(beforeTextures, atLeastBuffers) << "the buffer thread created " << beforeTextures << " buffers in " << progressDeadline.count()
												  << " seconds, so either a device wide lock is holding it off or it never ran. Either way nothing below "
													 "would prove anything about granularity.";

		rhi::error error{};
		const auto texturesGivenUp = std::chrono::steady_clock::now() + progressDeadline;
		std::size_t afterTextures  = beforeTextures;

		for (int attempt = 0; attempt < atLeastTextures || afterTextures == beforeTextures; ++attempt)
		{
			const rhi::texture_handle texture = device.get().create_texture(test::samples::sampled_texture_2d(), error);
			if (!texture.is_valid())
			{
				break;
			}

			AZO_DISCARD(device.get().destroy(texture, {}, &error));
			textureDone.store(true, std::memory_order_relaxed);

			afterTextures = buffers.load(std::memory_order_relaxed);
			if (creatorStopped.load(std::memory_order_relaxed) || std::chrono::steady_clock::now() >= texturesGivenUp)
			{
				break;
			}
		}

		keepBufferBusy.store(false, std::memory_order_relaxed);
		creator.join();

		EXPECT_TRUE(textureDone.load(std::memory_order_relaxed)) << "texture creates never got through while buffers were being created";

		EXPECT_GT(afterTextures, beforeTextures) << "no buffer was created during the texture run, so the two never actually ran at the same time";
	}

} // namespace
