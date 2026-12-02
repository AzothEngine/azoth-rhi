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
#include "azoth/rhi/core/resource_handles.hpp"
#include "azoth/rhi/core/result.hpp"
#include "azoth/rhi/device/device.hpp"
#include "azoth/rhi/resources/resources.hpp"
#include "azoth/core/stl/vector.hpp"

#include "conformance/matchers.hpp"
#include "conformance/samples.hpp"
#include "harness/backends.hpp"
#include "harness/environment.hpp"

#include <gtest/gtest.h>

#include <atomic>
#include <cstdint> // NOLINT
#include <cstring>
#include <thread>
#include <utility>

namespace rhi  = azo::rhi;
namespace test = azo::rhi::test;

namespace
{

	class heap_test : public test::backend_test
	{
	};

	AZO_RHI_BACKEND_SUITE(heap_test);

	TEST_P(heap_test, CreatesAndDestroysAHeap)
	{
		rhi::error error{};
		const rhi::heap_handle heap = dev().create_heap(test::samples::gpu_heap(), error);

		ASSERT_TRUE(test::ok(heap.is_valid(), error));
		EXPECT_TRUE(test::ok(dev().destroy(heap, {}, &error), error));
	}

	TEST_P(heap_test, CreatesAHeapOfEachClass)
	{
		rhi::error error{};

		for (const rhi::heap_type type : { rhi::heap_type::eGpuLocal, rhi::heap_type::eCpuUpload, rhi::heap_type::eCpuReadback, rhi::heap_type::eTransient })
		{
			rhi::heap_desc desc = test::samples::gpu_heap();
			desc.type			= type;

			const rhi::heap_handle heap = dev().create_heap(desc, error);
			EXPECT_TRUE(test::ok(heap.is_valid(), error)) << "heap class " << static_cast<int>(std::to_underlying(type)) << " was refused";
			if (heap.is_valid())
			{
				EXPECT_TRUE(test::ok(dev().destroy(heap, {}, &error), error));
			}
		}
	}

	TEST_P(heap_test, PlacesABufferIntoAHeapItCreated)
	{
		AZO_RHI_REQUIRE_CAP(caps().supportsPlacedResources || is_null_backend(), "placed resources");

		rhi::error error{};
		const rhi::heap_handle heap = dev().create_heap(test::samples::gpu_heap(), error);
		ASSERT_TRUE(test::ok(heap.is_valid(), error));

		rhi::placed_buffer_desc placed{};
		placed.buffer = test::samples::storage_buffer();
		placed.heap	  = heap;
		placed.offset = 0;

		const rhi::buffer_handle buffer = dev().create_placed_buffer(placed, error);
		if (!buffer.is_valid())
		{
			AZO_DISCARD(dev().destroy(heap));
		}

		AZO_RHI_REQUIRE_SUPPORTED(buffer.is_valid(), error, "a placed buffer");

		EXPECT_TRUE(test::ok(dev().destroy(buffer, {}, &error), error));
		EXPECT_TRUE(test::ok(dev().destroy(heap, {}, &error), error));
	}

	TEST_P(heap_test, PlacesATextureIntoAHeapItCreated)
	{
		AZO_RHI_REQUIRE_CAP(caps().supportsPlacedResources || is_null_backend(), "placed resources");

		rhi::error error{};
		rhi::heap_desc heapDesc = test::samples::gpu_heap();
		heapDesc.allowTextures	= true;

		const rhi::heap_handle heap = dev().create_heap(heapDesc, error);
		ASSERT_TRUE(test::ok(heap.is_valid(), error));

		rhi::placed_texture_desc placed{};
		placed.texture = test::samples::sampled_texture_2d();
		placed.heap	   = heap;
		placed.offset  = 0;

		const rhi::texture_handle texture = dev().create_placed_texture(placed, error);
		if (!texture.is_valid())
		{
			AZO_DISCARD(dev().destroy(heap));
		}

		AZO_RHI_REQUIRE_SUPPORTED(texture.is_valid(), error, "a placed texture");

		EXPECT_TRUE(test::ok(dev().destroy(texture, {}, &error), error));
		EXPECT_TRUE(test::ok(dev().destroy(heap, {}, &error), error));
	}

	TEST_P(heap_test, RefusesToPlaceAResourceIntoAHeapThatDoesNotExist)
	{
		AZO_RHI_REQUIRE_HANDLE_VALIDATION();

		rhi::error error{};
		rhi::placed_buffer_desc placed{};
		placed.buffer = test::samples::storage_buffer();
		placed.heap	  = rhi::heap_handle{
			.index		= 8191,
			.generation = 5,
		};

		const rhi::buffer_handle buffer = dev().create_placed_buffer(placed, error);
		EXPECT_FALSE(buffer.is_valid()) << "a buffer was placed into a heap the device never created";
	}

	TEST_P(heap_test, ReportsAMemoryBudgetOrSaysItCannot)
	{
		rhi::error error{};
		rhi::memory_budget_info budget{};

		const bool reported = dev().query_memory_budget(rhi::heap_type::eGpuLocal, budget, error);
		EXPECT_TRUE(reported || test::error_is_populated(error));
		AZO_RHI_REQUIRE_SUPPORTED(reported, error, "a memory budget");

		EXPECT_EQ(budget.heap, rhi::heap_type::eGpuLocal) << "the budget came back describing a different heap class";
	}

	TEST_P(heap_test, MapsAHostVisibleBufferOrSaysItCannot)
	{
		rhi::error error{};
		const rhi::buffer_handle buffer = dev().create_buffer(test::samples::upload_buffer(), error);
		ASSERT_TRUE(test::ok(buffer.is_valid(), error));

		const rhi::mapped_memory mapped = dev().map(buffer,
			rhi::map_desc{
				.mode	= rhi::map_mode::eWrite,
				.offset = 0,
				.size	= test::samples::BufferSize,
			},
			error);
		if (mapped.data == nullptr)
		{
			EXPECT_TRUE(test::error_is_populated(error));
			AZO_DISCARD(dev().destroy(buffer));
		}

		AZO_RHI_REQUIRE_SUPPORTED(mapped.data != nullptr, error, "mapped memory");

		EXPECT_GE(mapped.size, test::samples::BufferSize) << "the mapping covers less than was asked for";

		std::memset(mapped.data, 0xAB, static_cast<std::size_t>(test::samples::BufferSize));

		if (!mapped.coherent)
		{
			EXPECT_TRUE(test::ok(dev().flush_mapped_range(buffer, 0, test::samples::BufferSize, error), error));
		}

		EXPECT_TRUE(test::ok(dev().unmap(buffer, error), error));
		EXPECT_TRUE(test::ok(dev().destroy(buffer, {}, &error), error));
	}

	TEST_P(heap_test, MapsTwoPlacedBuffersFromOneHeapAtOnce)
	{
		rhi::error error{};
		rhi::heap_desc heapDesc		= test::samples::gpu_heap();
		heapDesc.type				= rhi::heap_type::eCpuUpload;
		heapDesc.allowTextures		= false;
		const rhi::heap_handle heap = dev().create_heap(heapDesc, error);
		AZO_RHI_REQUIRE_SUPPORTED(heap.is_valid(), error, "an upload heap");

		constexpr std::uint64_t secondOffset = 1u << 16u;
		rhi::placed_buffer_desc placed{};
		placed.buffer					= test::samples::upload_buffer();
		placed.heap						= heap;
		const rhi::buffer_handle first	= dev().create_placed_buffer(placed, error);
		placed.offset					= secondOffset;
		const rhi::buffer_handle second = dev().create_placed_buffer(placed, error);
		ASSERT_TRUE(test::ok(first.is_valid() && second.is_valid(), error));

		const rhi::mapped_memory one = dev().map(first, {}, error);
		if (one.data == nullptr)
		{
			AZO_DISCARD(dev().destroy(first));
			AZO_DISCARD(dev().destroy(second));
			AZO_DISCARD(dev().destroy(heap));
		}

		AZO_RHI_REQUIRE_SUPPORTED(one.data != nullptr, error, "mapping a placed buffer");
		const rhi::mapped_memory two = dev().map(second, {}, error);
		ASSERT_TRUE(test::ok(two.data != nullptr, error)) << "a second placed buffer in a mapped heap would not map";
		EXPECT_NE(one.data, two.data);

		std::memset(one.data, 0x11, static_cast<std::size_t>(test::samples::BufferSize));
		std::memset(two.data, 0x22, static_cast<std::size_t>(test::samples::BufferSize));
		EXPECT_EQ(*static_cast<const std::uint8_t *>(one.data), 0x11) << "the two placed buffers mapped to overlapping memory";

		EXPECT_TRUE(test::ok(dev().unmap(first, error), error));
		EXPECT_EQ(*static_cast<const std::uint8_t *>(two.data), 0x22) << "unmapping one placed buffer took the other's mapping with it";
		EXPECT_TRUE(test::ok(dev().unmap(second, error), error));

		EXPECT_TRUE(test::ok(dev().destroy(first, {}, &error), error));
		EXPECT_TRUE(test::ok(dev().destroy(second, {}, &error), error));
		EXPECT_TRUE(test::ok(dev().destroy(heap, {}, &error), error));
	}

	TEST_P(heap_test, MapsTwoPlacedBuffersOfOneHeapFromTwoThreadsAtOnce)
	{
		rhi::error error{};
		rhi::heap_desc heapDesc		= test::samples::gpu_heap();
		heapDesc.type				= rhi::heap_type::eCpuUpload;
		heapDesc.allowTextures		= false;
		const rhi::heap_handle heap = dev().create_heap(heapDesc, error);
		AZO_RHI_REQUIRE_SUPPORTED(heap.is_valid(), error, "an upload heap");

		constexpr std::uint64_t secondOffset = 1u << 16u;
		rhi::placed_buffer_desc placed{};
		placed.buffer					= test::samples::upload_buffer();
		placed.heap						= heap;
		const rhi::buffer_handle first	= dev().create_placed_buffer(placed, error);
		placed.offset					= secondOffset;
		const rhi::buffer_handle second = dev().create_placed_buffer(placed, error);
		const bool placedBoth = first.is_valid() && second.is_valid();
		if (!placedBoth)
		{
			AZO_DISCARD(dev().destroy(first));
			AZO_DISCARD(dev().destroy(second));
			AZO_DISCARD(dev().destroy(heap));
		}

		AZO_RHI_REQUIRE_SUPPORTED(placedBoth, error, "a placed buffer");

		rhi::error probe{};
		const bool mappedFirst = dev().map(first, {}, probe).data != nullptr;
		if (!mappedFirst)
		{
			AZO_DISCARD(dev().destroy(first, {}, &error));
			AZO_DISCARD(dev().destroy(second, {}, &error));
			AZO_DISCARD(dev().destroy(heap, {}, &error));
		}

		AZO_RHI_REQUIRE_SUPPORTED(mappedFirst, probe, "mapping a placed buffer");
		ASSERT_TRUE(test::ok(dev().unmap(first, error), error));

		const std::uint32_t rounds = test::scaled_iterations(500);
		std::atomic<int> ready{ 0 };
		std::atomic<int> refused{ 0 };

		const auto hammer = [&](const rhi::buffer_handle buffer)
		{
			ready.fetch_add(1, std::memory_order_release);
			while (ready.load(std::memory_order_acquire) < 2)
			{
				std::this_thread::yield();
			}

			for (std::uint32_t round = 0; round < rounds; ++round)
			{
				rhi::error mapError{};
				if (dev().map(buffer, {}, mapError).data == nullptr)
				{
					refused.fetch_add(1, std::memory_order_relaxed);
					continue;
				}

				rhi::error unmapError{};
				if (!dev().unmap(buffer, unmapError))
				{
					refused.fetch_add(1, std::memory_order_relaxed);
				}
			}
		};

		std::thread onFirst(hammer, first);
		std::thread onSecond(hammer, second);
		onFirst.join();
		onSecond.join();

		EXPECT_EQ(refused.load(), 0) << "mapping two placed buffers of one heap at once was refused";

		rhi::error firstExtra{};
		EXPECT_FALSE(dev().unmap(first, firstExtra)) << "the first buffer did not balance back to none outstanding";
		EXPECT_EQ(firstExtra.code, rhi::error_code::eInvalidState) << test::describe(firstExtra);
		rhi::error secondExtra{};
		EXPECT_FALSE(dev().unmap(second, secondExtra)) << "the second buffer did not balance back to none outstanding";
		EXPECT_EQ(secondExtra.code, rhi::error_code::eInvalidState) << test::describe(secondExtra);

		const rhi::mapped_memory one = dev().map(first, {}, error);
		const rhi::mapped_memory two = dev().map(second, {}, error);
		ASSERT_TRUE(test::ok(one.data != nullptr && two.data != nullptr, error)) << "a placed buffer would not map after the threads were done";
		std::memset(one.data, 0x11, static_cast<std::size_t>(test::samples::BufferSize));
		std::memset(two.data, 0x22, static_cast<std::size_t>(test::samples::BufferSize));
		EXPECT_EQ(*static_cast<const std::uint8_t *>(one.data), 0x11) << "the two placed buffers mapped to overlapping memory";
		EXPECT_TRUE(test::ok(dev().unmap(first, error), error));
		EXPECT_TRUE(test::ok(dev().unmap(second, error), error));

		EXPECT_TRUE(test::ok(dev().destroy(first, {}, &error), error));
		EXPECT_TRUE(test::ok(dev().destroy(second, {}, &error), error));
		EXPECT_TRUE(test::ok(dev().destroy(heap, {}, &error), error));
		AZO_RHI_EXPECT_NO_VALIDATION_ERRORS(dev(), "mapping two placed buffers of one heap from two threads ");
	}

	TEST_P(heap_test, ClearsTheMappingWhenMapFails)
	{
		rhi::error error{};

		const rhi::mapped_memory mapped = dev().map(
			rhi::buffer_handle{
				.index		= 7777,
				.generation = 2,
			},
			rhi::map_desc{},
			error);

		EXPECT_EQ(mapped.data, nullptr);
		EXPECT_EQ(mapped.size, 0u) << "a failed map reported a size for a null pointer";
		EXPECT_TRUE(test::error_is_populated(error));
	}

	TEST_P(heap_test, SetsResidencyPrioritiesOrSaysItCannot)
	{
		rhi::error error{};
		const rhi::buffer_handle buffer = dev().create_buffer(test::samples::storage_buffer(), error);
		ASSERT_TRUE(test::ok(buffer.is_valid(), error));

		const azo::vector<rhi::residency_priority_desc> priorities
		{
			rhi::residency_priority_desc{
				.buffer	  = buffer,
				.texture  = {},
				.priority = rhi::residency_priority::eHigh,
			},
		};

		const bool prioritized = dev().set_residency_priority(priorities, error);
		if (!prioritized)
		{
			EXPECT_TRUE(test::error_is_populated(error));
			AZO_DISCARD(dev().destroy(buffer));
		}

		AZO_RHI_REQUIRE_SUPPORTED(prioritized, error, "residency priorities");

		EXPECT_TRUE(test::ok(dev().destroy(buffer, {}, &error), error));
	}

} // namespace
