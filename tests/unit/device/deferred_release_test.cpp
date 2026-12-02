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
#include "azoth/rhi/commands/sync.hpp"
#include "azoth/rhi/core/handle.hpp"
#include "azoth/rhi/device/device.hpp"
#include "azoth/rhi/device/threading.hpp"
#include "azoth/rhi/host/profiler.hpp"
#include "azoth/core/stl/array.hpp"

#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint> // NOLINT
#include <semaphore>
#include <thread>
#include <utility>

namespace rhi = azo::rhi;

namespace
{

	constexpr std::chrono::seconds SubmitDeadline{ 5 };

	using release_counts = azo::array<std::uint32_t, rhi::ResourceTypeCount>;

	struct fake_device;

	struct fake_queue final
	{
		const rhi::backend_object * object = nullptr;
		fake_device * device			   = nullptr;
	};

	struct fake_device final
	{
		const rhi::backend_object * object = nullptr;
		fake_queue queue{};
		rhi::device_caps caps{};

		std::atomic<std::uint32_t> deviceCalls{ 0 };
		std::atomic<std::uint32_t> submits{ 0 };
		std::atomic<bool> pending{ false };
		azo::array<std::atomic<std::uint32_t>, rhi::ResourceTypeCount> released{};

		std::binary_semaphore insideCreate{ 0 };
		std::binary_semaphore leaveCreate{ 0 };

		[[nodiscard]] release_counts releases() const AZO_NOEXCEPT
		{
			release_counts counts{};
			for (std::size_t kind = 0; kind < rhi::ResourceTypeCount; ++kind)
			{
				counts[kind] = released[kind].load(std::memory_order_relaxed); // NOLINT(*-pro-bounds-constant-array-index)
			}

			return counts;
		}
	};

	[[nodiscard]] fake_device * called(void * impl) AZO_NOEXCEPT
	{
		auto * device = static_cast<fake_device *>(impl);
		device->deviceCalls.fetch_add(1, std::memory_order_relaxed);

		return device;
	}

	const rhi::queue_api & queue_block() AZO_NOEXCEPT
	{
		static const rhi::queue_api block
		{
			.getType =
				[](void *) AZO_NOEXCEPT
			{
				return rhi::queue_type::eGraphics;
			},
			.submit =
				[](void * impl, const rhi::submit_desc &, rhi::error *) AZO_NOEXCEPT
			{
				static_cast<fake_queue *>(impl)->device->submits.fetch_add(1, std::memory_order_relaxed);
				return true;
			},
		};

		return block;
	}

	const rhi::core_device_api & core_block() AZO_NOEXCEPT
	{
		static const rhi::core_device_api block
		{
			.createTimeline =
				[](void * impl, const rhi::timeline_desc &, rhi::error *) AZO_NOEXCEPT
			{
				fake_device * device = called(impl);
				device->insideCreate.release();
				device->leaveCreate.acquire();

				return rhi::timeline_handle{
					.index		= 1,
					.generation = 1,
				};
			},
			.createCommandPool = [](void * impl, const rhi::command_pool_desc &, rhi::error *) AZO_NOEXCEPT -> void *
			{
				AZO_DISCARD(called(impl));
				return nullptr;
			},
			.getQueue = [](void * impl, rhi::queue_type, std::uint32_t, rhi::error *) AZO_NOEXCEPT -> void *
			{
				return &called(impl)->queue;
			},
			.getCaps = [](void * impl) AZO_NOEXCEPT -> const rhi::device_caps &
			{
				return called(impl)->caps;
			},
			.collectGarbage =
				[](void * impl, rhi::resource_type, rhi::error *) AZO_NOEXCEPT
			{
				AZO_DISCARD(called(impl));
				return true;
			},
			.collectGarbageTimeline =
				[](void * impl, rhi::resource_type, rhi::timeline_handle, std::uint64_t, rhi::error *) AZO_NOEXCEPT
			{
				AZO_DISCARD(called(impl));
				return true;
			},
		};

		return block;
	}

	const rhi::deferred_release_api & deferred_block() AZO_NOEXCEPT
	{
		static const rhi::deferred_release_api block
		{
			.hasPendingReleases =
				[](void * impl) AZO_NOEXCEPT
			{
				return called(impl)->pending.load(std::memory_order_relaxed);
			},
			.releaseCompleted =
				[](void * impl, const rhi::resource_type type) AZO_NOEXCEPT
			{
				// NOLINTNEXTLINE(*-pro-bounds-constant-array-index)
				called(impl)->released[static_cast<std::size_t>(std::to_underlying(type))].fetch_add(1, std::memory_order_relaxed);
			},
		};

		return block;
	}

	const rhi::backend_object * queue_object() AZO_NOEXCEPT
	{
		return rhi::publishing_object<rhi::published<rhi::queue_api, &queue_block>>();
	}

	const rhi::backend_object * bare_device_object() AZO_NOEXCEPT
	{
		return rhi::publishing_object<rhi::published<rhi::core_device_api, &core_block>>();
	}

	const rhi::backend_object * deferring_device_object() AZO_NOEXCEPT
	{
		return rhi::publishing_object<rhi::published<rhi::core_device_api, &core_block>, rhi::published<rhi::deferred_release_api, &deferred_block>>();
	}

	struct fake_backend final
	{
		fake_backend(const rhi::backend_object * published, const rhi::device_desc & desc) : blocks(prepared(impl, published), desc)
		{
			device = rhi::detail_rhi::facade_builder::make_device(&impl, &blocks);
			queue  = rhi::detail_rhi::facade_builder::make_queue(&impl.queue, blocks.queue(&impl.queue));
			impl.deviceCalls.store(0, std::memory_order_relaxed);
		}

		[[nodiscard]] static fake_device * prepared(fake_device & device, const rhi::backend_object * published) AZO_NOEXCEPT
		{
			device.object		= published;
			device.queue.object = queue_object();
			device.queue.device = &device;

			return &device;
		}

		fake_device impl;
		rhi::backend_block_set blocks;
		rhi::device device;
		rhi::queue queue;
	};

	struct counting_sync final
	{
		std::atomic<std::uint32_t> acquires{ 0 };
		std::atomic<std::uint32_t> tries{ 0 };

		[[nodiscard]] rhi::sync_ops ops() AZO_NOEXCEPT
		{
			return rhi::sync_ops{
				.context = this,
				.create =
					[](void *) AZO_NOEXCEPT
				{
					return static_cast<void *>(new std::atomic<bool>(false));
				},
				.destroy =
					[](void *, void * lock) AZO_NOEXCEPT
				{
					delete static_cast<std::atomic<bool> *>(lock);
				},
				.acquire =
					[](void * context, void * lock) AZO_NOEXCEPT
				{
					static_cast<counting_sync *>(context)->acquires.fetch_add(1, std::memory_order_relaxed);
					static_cast<std::atomic<bool> *>(lock)->store(true, std::memory_order_relaxed);
				},
				.tryAcquire =
					[](void * context, void * lock) AZO_NOEXCEPT
				{
					static_cast<counting_sync *>(context)->tries.fetch_add(1, std::memory_order_relaxed);
					return !static_cast<std::atomic<bool> *>(lock)->exchange(true, std::memory_order_relaxed);
				},
				.release =
					[](void *, void * lock) AZO_NOEXCEPT
				{
					static_cast<std::atomic<bool> *>(lock)->store(false, std::memory_order_relaxed);
				},
				.currentFiber =
					[](void *) AZO_NOEXCEPT
				{
					return rhi::fiber_id{};
				},
			};
		}
	};

	constexpr std::size_t TimelineKind = static_cast<std::size_t>(std::to_underlying(rhi::resource_type::eTimeline));

	TEST(deferred_release_test, ASubmitMakesNoDeviceCallOnABackendWithoutTheBlock)
	{
		fake_backend backend(bare_device_object(), rhi::device_desc{ .threading = rhi::threading_mode::eThreads });
		ASSERT_EQ(backend.blocks.device().deferredRelease, nullptr);

		EXPECT_TRUE(backend.queue.submit(rhi::submit_desc{}));
		EXPECT_EQ(backend.impl.submits.load(), 1u);
		EXPECT_EQ(backend.impl.deviceCalls.load(), 0u) << "a submit called into a device that exports no deferred release block";
	}

	TEST(deferred_release_test, ASubmitTriesNoGuardWhileNothingIsPending)
	{
		counting_sync sync;
		fake_backend backend(deferring_device_object(),
			rhi::device_desc{
				.threading = rhi::threading_mode::eCooperative,
				.sync	   = sync.ops(),
			});
		ASSERT_NE(backend.blocks.device().deferredRelease, nullptr);

		EXPECT_TRUE(backend.queue.submit(rhi::submit_desc{}));
		EXPECT_EQ(sync.tries.load(), 0u) << "a submit tried a type guard with nothing pending";
		EXPECT_EQ(backend.impl.releases(), release_counts{}) << "a submit swept a type with nothing pending";

		backend.impl.pending.store(true, std::memory_order_relaxed);
		EXPECT_TRUE(backend.queue.submit(rhi::submit_desc{}));
		EXPECT_EQ(sync.tries.load(), rhi::ResourceTypeCount);

		release_counts once{};
		once.fill(1);
		EXPECT_EQ(backend.impl.releases(), once) << "a submit with releases pending left a resource type unswept";
		EXPECT_EQ(sync.acquires.load(), 0u) << "a submit waited for a type guard";
	}

	TEST(deferred_release_test, ASubmitSkipsATypeWhoseGuardIsHeld)
	{
		counting_sync sync;
		fake_backend backend(deferring_device_object(),
			rhi::device_desc{
				.threading = rhi::threading_mode::eCooperative,
				.sync	   = sync.ops(),
			});
		backend.impl.pending.store(true, std::memory_order_relaxed);

		ASSERT_TRUE(backend.blocks.guard(rhi::resource_type::eTimeline).try_lock());
		EXPECT_TRUE(backend.queue.submit(rhi::submit_desc{}));
		backend.blocks.guard(rhi::resource_type::eTimeline).unlock();
		EXPECT_EQ(sync.acquires.load(), 0u) << "a submit waited for a type guard that was held";

		release_counts skipped{};
		skipped.fill(1);
		skipped[TimelineKind] = 0;
		EXPECT_EQ(backend.impl.releases(), skipped) << "a submit swept a type whose guard was held or skipped one that was free";

		EXPECT_TRUE(backend.queue.submit(rhi::submit_desc{}));
		EXPECT_EQ(backend.impl.released[TimelineKind].load(), 1u) << "a later submit never came back to the type it skipped";
	}

	TEST(deferred_release_test, ASubmitReturnsWhileAnotherThreadHoldsATypeGuard)
	{
		fake_backend backend(deferring_device_object(), rhi::device_desc{ .threading = rhi::threading_mode::eThreads });
		backend.impl.pending.store(true, std::memory_order_relaxed);

		std::thread creator(
			[&backend]
			{
				rhi::error error{};
				AZO_DISCARD(backend.device.create_timeline(rhi::timeline_desc{}, error));
			});
		backend.impl.insideCreate.acquire();

		std::binary_semaphore submitted{ 0 };
		std::thread submitter(
			[&backend, &submitted]
			{
				AZO_DISCARD(backend.queue.submit(rhi::submit_desc{}));
				submitted.release();
			});

		const bool returned			= submitted.try_acquire_for(SubmitDeadline);
		const release_counts during = backend.impl.releases();

		backend.impl.leaveCreate.release();
		submitter.join();
		creator.join();

		ASSERT_TRUE(returned) << "a submit waited on a type guard another thread held inside the backend";

		release_counts skipped{};
		skipped.fill(1);
		skipped[TimelineKind] = 0;
		EXPECT_EQ(during, skipped) << "a submit swept a type whose guard was held or skipped one that was free";

		EXPECT_TRUE(backend.queue.submit(rhi::submit_desc{}));
		EXPECT_EQ(backend.impl.released[TimelineKind].load(), 1u) << "a later submit never came back to the type it skipped";
	}

	TEST(device_lock_test, ATryLockWithNoLockAlwaysSucceedsAndCountsAGuard)
	{
		rhi::profiler * profiler = nullptr;
		rhi::device_lock lock;
		ASSERT_TRUE(lock.bind(rhi::threading_mode::eSingleThreaded, nullptr, &profiler));

		const int before = rhi::detail_rhi::guards_held();
		EXPECT_TRUE(lock.try_lock());
		EXPECT_EQ(rhi::detail_rhi::guards_held(), before + 1);
		lock.unlock();
		EXPECT_EQ(rhi::detail_rhi::guards_held(), before);
	}

	TEST(device_lock_test, ATryLockOnThreadsCountsOnlyTheGuardItTook)
	{
		rhi::profiler * profiler = nullptr;
		rhi::device_lock lock;
		ASSERT_TRUE(lock.bind(rhi::threading_mode::eThreads, nullptr, &profiler));

		const int before = rhi::detail_rhi::guards_held();
		ASSERT_TRUE(lock.try_lock());
		EXPECT_EQ(rhi::detail_rhi::guards_held(), before + 1);

		EXPECT_FALSE(lock.try_lock()) << "a held guard was taken twice";
		EXPECT_EQ(rhi::detail_rhi::guards_held(), before + 1) << "a try that failed counted a guard";

		lock.unlock();
		EXPECT_EQ(rhi::detail_rhi::guards_held(), before);

		EXPECT_TRUE(lock.try_lock()) << "an unlock left the guard held";
		lock.unlock();
	}

	TEST(device_lock_test, ACooperativeTryLockAsksTheHostAndCountsNoGuard)
	{
		counting_sync sync;
		const rhi::sync_ops ops	 = sync.ops();
		rhi::profiler * profiler = nullptr;
		rhi::device_lock lock;
		ASSERT_TRUE(lock.bind(rhi::threading_mode::eCooperative, &ops, &profiler));

		const int before = rhi::detail_rhi::guards_held();
		ASSERT_TRUE(lock.try_lock());
		EXPECT_FALSE(lock.try_lock()) << "a held guard was taken twice";
		EXPECT_EQ(sync.tries.load(), 2u);
		EXPECT_EQ(rhi::detail_rhi::guards_held(), before) << "a cooperative guard was counted against the thread that took it";

		lock.unlock();
		EXPECT_EQ(rhi::detail_rhi::guards_held(), before);
		EXPECT_TRUE(lock.try_lock()) << "an unlock left the guard held";
		lock.unlock();

		lock.release();
	}

} // namespace
