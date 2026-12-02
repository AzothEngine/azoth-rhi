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
#include "azoth/rhi/core/resource_handles.hpp"
#include "azoth/rhi/core/result.hpp"
#include "azoth/rhi/device/device.hpp"
#include "azoth/core/stl/flat_hash_set.hpp"
#include "azoth/core/stl/vector.hpp"

#include "conformance/matchers.hpp"
#include "conformance/samples.hpp"
#include "harness/backends.hpp"
#include "harness/environment.hpp"
#include "harness/spies.hpp"

#include <gtest/gtest.h>

#include <atomic>
#include <cstddef>
#include <cstdint> // NOLINT
#include <thread>

namespace rhi  = azo::rhi;
namespace test = azo::rhi::test;

namespace
{

	class recycle_test : public test::backend_test
	{
	protected:
		[[nodiscard]] rhi::device_desc make_device_desc() const override
		{
			return test::default_device_desc();
		}
	};

	AZO_RHI_BACKEND_SUITE(recycle_test);

	TEST_P(recycle_test, NeverReissuesALiveHandleAcrossManyCreateAndDestroyRounds)
	{
		const std::uint32_t rounds = test::scaled_iterations(2000);

		rhi::error error{};
		azo::flat_hash_set<std::uint64_t> issued;
		issued.reserve(rounds);

		for (std::uint32_t round = 0; round < rounds; ++round)
		{
			const rhi::buffer_handle buffer = dev().create_buffer(test::samples::storage_buffer(), error);
			ASSERT_TRUE(test::ok(buffer.is_valid(), error)) << "round " << round << " could not allocate";

			const auto key = (static_cast<std::uint64_t>(buffer.index) << 32u) | buffer.generation;
			ASSERT_TRUE(issued.insert(key).second) << "round " << round << " reissued a handle that had already been handed out";

			ASSERT_TRUE(test::ok(dev().destroy(buffer, {}, &error), error)) << "round " << round << " could not release";
		}

		EXPECT_TRUE(test::ok(dev().collect_garbage(error), error));
	}

	TEST_P(recycle_test, HoldsManyResourcesLiveAtOnceAndReleasesThemAll)
	{
		const std::uint32_t count = test::scaled_iterations(4000);

		rhi::error error{};
		azo::vector<rhi::buffer_handle> buffers;
		buffers.reserve(count);

		for (std::uint32_t index = 0; index < count; ++index)
		{
			const rhi::buffer_handle buffer = dev().create_buffer(test::samples::storage_buffer(64), error);
			ASSERT_TRUE(test::ok(buffer.is_valid(), error)) << "allocation " << index << " of " << count << " failed";
			buffers.push_back(buffer);
		}

		for (std::size_t index = buffers.size(); index > 0; --index)
		{
			ASSERT_TRUE(test::ok(dev().destroy(buffers.at(index - 1), {}, &error), error)) << "release " << (index - 1) << " failed";
		}

		EXPECT_TRUE(test::ok(dev().collect_garbage(error), error));
	}

	TEST_P(recycle_test, RecyclesTexturesAndViewsTogetherWithoutLosingOrder)
	{
		const std::uint32_t rounds = test::scaled_iterations(500);

		rhi::error error{};
		for (std::uint32_t round = 0; round < rounds; ++round)
		{
			const rhi::texture_handle texture = dev().create_texture(test::samples::sampled_texture_2d(16), error);
			ASSERT_TRUE(test::ok(texture.is_valid(), error)) << "round " << round;

			const rhi::texture_view_handle view = dev().create_texture_view(texture, test::samples::full_texture_view(), error);
			ASSERT_TRUE(test::ok(view.is_valid(), error)) << "round " << round;

			ASSERT_TRUE(test::ok(dev().destroy(view, {}, &error), error)) << "round " << round;
			ASSERT_TRUE(test::ok(dev().destroy(texture, {}, &error), error)) << "round " << round;
		}

		EXPECT_TRUE(test::ok(dev().collect_garbage(error), error));
	}

	TEST_P(recycle_test, RecordsAndResetsAPoolManyTimesOver)
	{
		const std::uint32_t frames = test::scaled_iterations(500);

		rhi::error error{};
		rhi::command_pool pool = dev().create_command_pool(test::samples::command_pool(), error);
		ASSERT_TRUE(test::ok(pool.is_valid(), error));

		for (std::uint32_t frame = 0; frame < frames; ++frame)
		{
			rhi::command_list list = pool.allocate("azoth.rhi.test.recycleList", error);
			ASSERT_TRUE(test::ok(list.is_valid(), error)) << "frame " << frame;
			ASSERT_TRUE(test::ok(list.begin(error), error)) << "frame " << frame;
			ASSERT_TRUE(test::ok(list.end(error), error)) << "frame " << frame;
			ASSERT_TRUE(test::ok(pool.reset(rhi::retire_point{}, error), error)) << "frame " << frame;
		}
	}

	TEST_P(recycle_test, ReusesACommandPoolAcrossRepeatedFrameLoops)
	{
		const std::uint32_t frames = test::scaled_iterations(200);

		rhi::error error{};
		rhi::command_pool pool = dev().create_command_pool(test::samples::command_pool(), error);
		ASSERT_TRUE(test::ok(pool.is_valid(), error));

		const auto runFrames = [&](const std::uint32_t count)
		{
			for (std::uint32_t frame = 0; frame < count; ++frame)
			{
				rhi::command_list list = pool.allocate("azoth.rhi.test.flatList", error);
				ASSERT_TRUE(test::ok(list.is_valid(), error)) << "frame " << frame;
				ASSERT_TRUE(test::ok(list.begin(error), error)) << "frame " << frame;
				ASSERT_TRUE(test::ok(list.end(error), error)) << "frame " << frame;
				ASSERT_TRUE(test::ok(pool.reset(rhi::retire_point{}, error), error)) << "frame " << frame;
			}
		};

		runFrames(frames);
		runFrames(frames);
	}

	TEST_P(recycle_test, CreatesResourcesFromSeveralThreadsAtOnce)
	{
		constexpr int threads		  = 8;
		const std::uint32_t perThread = test::scaled_iterations(250);

		azo::vector<azo::vector<rhi::buffer_handle>> perThreadHandles(threads);
		std::atomic<int> ready{ 0 };
		std::atomic<bool> anyFailure{ false };

		azo::vector<std::thread> workers;
		workers.reserve(threads);
		for (int worker = 0; worker < threads; ++worker)
		{
			workers.emplace_back(
				[&, worker]
				{
					perThreadHandles.at(worker).reserve(perThread);

					ready.fetch_add(1, std::memory_order_release);
					while (ready.load(std::memory_order_acquire) < threads)
					{
						std::this_thread::yield();
					}

					rhi::error error{};
					for (std::uint32_t index = 0; index < perThread; ++index)
					{
						const rhi::buffer_handle buffer = dev().create_buffer(test::samples::storage_buffer(64), error);
						if (!buffer.is_valid())
						{
							anyFailure.store(true, std::memory_order_relaxed);
							return;
						}

						perThreadHandles.at(worker).push_back(buffer);
					}
				});
		}

		for (std::thread & worker : workers)
		{
			worker.join();
		}

		ASSERT_FALSE(anyFailure.load()) << "a concurrent creation failed";

		azo::flat_hash_set<std::uint64_t> seen;
		seen.reserve(static_cast<std::size_t>(threads) * perThread);
		for (const azo::vector<rhi::buffer_handle> & handles : perThreadHandles)
		{
			for (const rhi::buffer_handle handle : handles)
			{
				const auto key = (static_cast<std::uint64_t>(handle.index) << 32u) | handle.generation;
				ASSERT_TRUE(seen.insert(key).second) << "two threads were handed the same buffer handle";
			}
		}

		rhi::error error{};
		for (const azo::vector<rhi::buffer_handle> & handles : perThreadHandles)
		{
			for (const rhi::buffer_handle handle : handles)
			{
				ASSERT_TRUE(test::ok(dev().destroy(handle, {}, &error), error));
			}
		}

		EXPECT_TRUE(test::ok(dev().collect_garbage(error), error));
	}

	TEST_P(recycle_test, RecordsOnSeveralThreadsEachOwningItsOwnPool)
	{
		constexpr int threads	   = 4;
		const std::uint32_t frames = test::scaled_iterations(100);

		rhi::error setupError{};
		azo::vector<rhi::command_pool> pools;
		pools.reserve(threads);
		for (int worker = 0; worker < threads; ++worker)
		{
			rhi::command_pool pool = dev().create_command_pool(test::samples::command_pool(), setupError);
			ASSERT_TRUE(test::ok(pool.is_valid(), setupError)) << "could not create the pool for worker " << worker;
			pools.push_back(pool);
		}

		std::atomic<int> ready{ 0 };
		std::atomic<int> failures{ 0 };
		azo::vector<std::thread> workers;
		workers.reserve(threads);

		for (int worker = 0; worker < threads; ++worker)
		{
			workers.emplace_back(
				[&, worker]
				{
					rhi::command_pool & pool = pools.at(static_cast<std::size_t>(worker));

					ready.fetch_add(1, std::memory_order_release);
					while (ready.load(std::memory_order_acquire) < threads)
					{
						std::this_thread::yield();
					}

					rhi::error error{};
					for (std::uint32_t frame = 0; frame < frames; ++frame)
					{
						rhi::command_list list = pool.allocate("azoth.rhi.test.threadList", error);
						if (!list.is_valid() || !list.begin(error) || !list.end(error) || !pool.reset(rhi::retire_point{}, error))
						{
							failures.fetch_add(1, std::memory_order_relaxed);
							return;
						}
					}
				});
		}

		for (std::thread & worker : workers)
		{
			worker.join();
		}

		EXPECT_EQ(failures.load(), 0) << "concurrent recording on separate pools failed";
	}

	TEST_P(recycle_test, StaysValidationCleanAcrossTheWholeRun)
	{
		AZO_RHI_EXPECT_NO_VALIDATION_ERRORS(dev(), "the recycle run produced native validation errors");
	}

} // namespace
