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

#include "conformance/block_contract.hpp"

#include "azoth/rhi/backend/dispatch.hpp"
#include "azoth/rhi/backend/interface.hpp"
#include "azoth/rhi/commands/command.hpp"
#include "azoth/rhi/resources/descriptors.hpp"
#include "azoth/core/stl/vector.hpp"

#include "conformance/matchers.hpp"
#include "conformance/samples.hpp"

#include <gtest/gtest.h>

#include <atomic>
#include <cstddef>
#include <cstdint> // NOLINT
#include <thread>

namespace azo::rhi::test::oracle
{
	namespace
	{

		constexpr int ConcurrentQueryThreads = 8;

		constexpr int ConcurrentQueriesPerThread = 64;

		[[nodiscard]] const backend_object * published(void * impl)
		{
			return detail_rhi::object_of(impl);
		}

		template <typename Block>
		[[nodiscard]] const void * query_once(void * impl)
		{
			const backend_object * object = published(impl);
			if (object == nullptr || object->queryInterface == nullptr)
			{
				return nullptr;
			}

			return object->queryInterface(impl, interface_traits<Block>::Id, interface_traits<Block>::Version);
		}

		template <typename Block>
		void expect_answers_the_same_way_twice(void * impl, const char * what)
		{
			const backend_object * object = published(impl);
			ASSERT_NE(object, nullptr) << what << " has no interface entry point in its first word";
			ASSERT_NE(object->queryInterface, nullptr) << what << " left its interface entry point null";

			constexpr interface_id id		= interface_traits<Block>::Id;
			constexpr std::uint32_t version = interface_traits<Block>::Version;

			const void * first	= object->queryInterface(impl, id, version);
			const void * second = object->queryInterface(impl, id, version);
			ASSERT_NE(first, nullptr) << what << " publishes no block the RHI can drive it through";
			EXPECT_EQ(first, second) << what << " answered with a different block the second time, which the cached pointer would never see";

			EXPECT_EQ(first, detail_rhi::query_block<Block>(impl)) << what << " resolves to a different block through the RHI than through its own entry";

			const auto * block = static_cast<const Block *>(first);
			EXPECT_EQ(block->header.byteSize, sizeof(Block)) << what << " declared a size other than the layout it published";
			EXPECT_GE(block->header.version, 1u) << what << " published a block with no version";

			EXPECT_EQ(object->queryInterface(impl, make_interface_id("azoth.rhi.block.nobodyMintedThis"), 1), nullptr)
				<< what << " answered for a block it does not implement";
			EXPECT_EQ(object->queryInterface(impl, id, version + 1000), nullptr) << what << " handed back an older block than the caller asked for";
		}

		template <typename Block>
		void expect_answers_the_same_way_concurrently(void * impl, const char * what)
		{
			const void * expected = query_once<Block>(impl);
			ASSERT_NE(expected, nullptr) << what << " publishes no block to ask for concurrently";

			std::atomic<bool> start{ false };
			azo::vector<const void *> seen(ConcurrentQueryThreads, nullptr);
			azo::vector<std::thread> threads;
			threads.reserve(ConcurrentQueryThreads);

			for (int index = 0; index < ConcurrentQueryThreads; ++index)
			{
				threads.emplace_back(
					[&, index]
					{
						while (!start.load(std::memory_order_acquire))
						{
							std::this_thread::yield();
						}

						const void * mine = query_once<Block>(impl);
						for (int repeat = 1; repeat < ConcurrentQueriesPerThread; ++repeat)
						{
							if (query_once<Block>(impl) != mine)
							{
								mine = nullptr;
								break;
							}
						}

						seen.at(static_cast<std::size_t>(index)) = mine;
					});
			}

			start.store(true, std::memory_order_release);

			for (std::thread & thread : threads)
			{
				thread.join();
			}

			for (int index = 0; index < ConcurrentQueryThreads; ++index)
			{
				EXPECT_EQ(seen.at(static_cast<std::size_t>(index)), expected)
					<< what << " answered thread " << index << " with a block other than the one it answers on its own, so the pointer a per thread facade "
					<< "cached depends on which thread built it";
			}
		}

		void expect_callable_for_the_whole_life(rhi::device device)
		{
			rhi::error error{};

			command_pool pool = device.create_command_pool(samples::command_pool(queue_type::eGraphics), error);
			ASSERT_TRUE(ok(pool.is_valid(), error));

			void * poolImpl			= detail_rhi::facade_builder::impl_of(pool);
			const void * atCreation = query_once<command_pool_api>(poolImpl);
			ASSERT_NE(atCreation, nullptr) << "a command pool published no block when it was new";

			command_list list = pool.allocate("azoth.rhi.conformance.blockLifetime", error);
			ASSERT_TRUE(ok(list.is_valid(), error));
			EXPECT_TRUE(ok(list.begin(error), error));
			EXPECT_TRUE(ok(list.end(error), error));

			EXPECT_EQ(query_once<command_pool_api>(poolImpl), atCreation) << "a command pool answered differently once it had been used, and a facade built "
																			 "after that work would hold a pointer the first one never saw";
		}

	} // namespace

	void check_required_blocks(rhi::device device)
	{
		void * deviceImpl = detail_rhi::facade_builder::impl_of(device);
		ASSERT_NE(deviceImpl, nullptr) << "a valid device resolved to no implementation";

		EXPECT_NE(query_once<core_device_api>(deviceImpl), nullptr) << "the device publishes no core_device_api, which is the one block it cannot be driven "
																	   "without";

		rhi::error error{};

		rhi::queue queue = device.get_queue(queue_type::eGraphics, 0, error);
		ASSERT_TRUE(ok(queue.is_valid(), error));
		EXPECT_NE(query_once<queue_api>(detail_rhi::facade_builder::impl_of(queue)), nullptr)
			<< "a queue publishes no queue_api, so nothing can be submitted to it";

		command_pool pool = device.create_command_pool(samples::command_pool(queue_type::eGraphics), error);
		ASSERT_TRUE(ok(pool.is_valid(), error));
		EXPECT_NE(query_once<command_pool_api>(detail_rhi::facade_builder::impl_of(pool)), nullptr)
			<< "a command pool publishes no command_pool_api, so it can hand "
			   "out nothing";

		command_list list = pool.allocate("azoth.rhi.conformance.requiredBlocks", error);
		ASSERT_TRUE(ok(list.is_valid(), error));
		EXPECT_NE(query_once<render_command_api>(detail_rhi::facade_builder::impl_of(list)), nullptr)
			<< "a command list publishes no render_command_api, so nothing "
			   "can be recorded into it";

		descriptor_arena arena = device.create_descriptor_arena(samples::descriptor_arena(), error);
		ASSERT_TRUE(ok(arena.is_valid(), error));
		EXPECT_NE(query_once<descriptor_arena_api>(detail_rhi::facade_builder::impl_of(arena)), nullptr)
			<< "a descriptor arena publishes no descriptor_arena_api, so "
			   "no set can be allocated from it";
	}

	void check_caps_follow_blocks(rhi::device device)
	{
		void * deviceImpl		 = detail_rhi::facade_builder::impl_of(device);
		const device_caps & caps = device.get_caps();

		const bool present		 = query_once<present_api>(deviceImpl) != nullptr;
		const bool placedMemory	 = query_once<placed_memory_api>(deviceImpl) != nullptr;
		const bool pipelineCache = query_once<pipeline_cache_api>(deviceImpl) != nullptr;
		const bool residency	 = query_once<residency_api>(deviceImpl) != nullptr;
		const bool rayTracing	 = query_once<ray_tracing_api>(deviceImpl) != nullptr;
		const bool query		 = query_once<query_api>(deviceImpl) != nullptr;

		EXPECT_EQ(caps.supportsSurfaces, present) << "supportsSurfaces disagrees with whether the device published present_api";
		EXPECT_EQ(caps.supportsPlacedResources, placedMemory) << "supportsPlacedResources disagrees with whether the device published placed_memory_api";
		EXPECT_EQ(caps.supportsResourceAdoption, query_once<adoption_api>(deviceImpl) != nullptr)
			<< "supportsResourceAdoption disagrees with whether the device published adoption_api";
		EXPECT_EQ(caps.supportsPipelineCache, pipelineCache) << "supportsPipelineCache disagrees with whether the device published pipeline_cache_api";
		EXPECT_EQ(caps.supportsMemoryBudget, residency) << "supportsMemoryBudget disagrees with whether the device published residency_api";

		if (!caps.supportsScaledBlit)
		{
			for (std::size_t raw = 0; raw < FormatCount; ++raw)
			{
				const format_support support = device.get_format_support(static_cast<format>(raw));
				EXPECT_FALSE(support.blitSrc || support.blitDst) << "a format reports blit support on a device reporting no scaled blit";
			}
		}

		if (caps.supportsRayTracing)
		{
			EXPECT_TRUE(rayTracing) << "supportsRayTracing is set on a device that published no ray_tracing_api";
		}

		if (caps.supportsTimestampQueries)
		{
			EXPECT_TRUE(query) << "supportsTimestampQueries is set on a device that published no query_api";
		}

		EXPECT_FALSE(caps.supportsTimestampWritesInScope && !caps.supportsTimestampQueries)
			<< "the device allows timestamp writes inside a scope while reporting no timestamp queries";

		EXPECT_FALSE(caps.supportsOrderedTimestamps && !caps.supportsTimestampQueries)
			<< "the device orders a pair of timestamps while reporting no timestamp queries";

		EXPECT_FALSE(caps.supportsTimestampCalibration && !caps.supportsTimestampQueries)
			<< "the device correlates its timestamp clocks while reporting no timestamp queries";

		EXPECT_FALSE(caps.supportsSurfaces && !present) << "the device claims surfaces with no block to present through";
	}

	void check_block_stability(rhi::device device)
	{
		expect_answers_the_same_way_twice<core_device_api>(detail_rhi::facade_builder::impl_of(device), "the device");

		rhi::error error{};

		rhi::queue queue = device.get_queue(queue_type::eGraphics, 0, error);
		ASSERT_TRUE(ok(queue.is_valid(), error));
		expect_answers_the_same_way_twice<queue_api>(detail_rhi::facade_builder::impl_of(queue), "a queue");

		command_pool pool = device.create_command_pool(samples::command_pool(queue_type::eGraphics), error);
		ASSERT_TRUE(ok(pool.is_valid(), error));
		expect_answers_the_same_way_twice<command_pool_api>(detail_rhi::facade_builder::impl_of(pool), "a command pool");

		command_list list = pool.allocate("azoth.rhi.conformance.blockStability", error);
		ASSERT_TRUE(ok(list.is_valid(), error));
		expect_answers_the_same_way_twice<render_command_api>(detail_rhi::facade_builder::impl_of(list), "a command list");

		descriptor_arena arena = device.create_descriptor_arena(samples::descriptor_arena(), error);
		ASSERT_TRUE(ok(arena.is_valid(), error));
		expect_answers_the_same_way_twice<descriptor_arena_api>(detail_rhi::facade_builder::impl_of(arena), "a descriptor arena");

		expect_callable_for_the_whole_life(device);
	}

	void check_concurrent_block_query(rhi::device device)
	{
		expect_answers_the_same_way_concurrently<core_device_api>(detail_rhi::facade_builder::impl_of(device), "the device");

		rhi::error error{};

		rhi::queue queue = device.get_queue(queue_type::eGraphics, 0, error);
		ASSERT_TRUE(ok(queue.is_valid(), error));
		expect_answers_the_same_way_concurrently<queue_api>(detail_rhi::facade_builder::impl_of(queue), "a queue");

		command_pool pool = device.create_command_pool(samples::command_pool(queue_type::eGraphics), error);
		ASSERT_TRUE(ok(pool.is_valid(), error));
		expect_answers_the_same_way_concurrently<command_pool_api>(detail_rhi::facade_builder::impl_of(pool), "a command pool");

		command_list list = pool.allocate("azoth.rhi.conformance.concurrentQuery", error);
		ASSERT_TRUE(ok(list.is_valid(), error));
		expect_answers_the_same_way_concurrently<render_command_api>(detail_rhi::facade_builder::impl_of(list), "a command list");
	}

} // namespace azo::rhi::test::oracle
