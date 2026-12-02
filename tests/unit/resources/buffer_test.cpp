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
#include <type_traits>
#include <utility>

namespace rhi  = azo::rhi;
namespace test = azo::rhi::test;

namespace
{

	class buffer_test : public test::backend_test
	{
	};

	AZO_RHI_BACKEND_SUITE(buffer_test);

	class device_local_mapping_test : public test::backend_test
	{
	protected:
		[[nodiscard]] rhi::device_desc make_device_desc() const override
		{
			rhi::device_desc desc		 = test::default_device_desc();
			desc.allowDeviceLocalMapping = m_allow;

			return desc;
		}

		bool m_allow = false;
	};

	AZO_RHI_BACKEND_SUITE(device_local_mapping_test);

	TEST_P(device_local_mapping_test, RefusesToMapDeviceLocalMemoryUnlessAsked)
	{
		rhi::error error{};
		const rhi::buffer_handle buffer = dev().create_buffer(test::samples::storage_buffer(), error);
		ASSERT_TRUE(test::ok(buffer.is_valid(), error)) << "the sample storage buffer is device local, and it did not create";

		rhi::error mapError{};
		const rhi::mapped_memory mapped = dev().map(buffer, {}, mapError);
		EXPECT_EQ(mapped.data, nullptr) << "device-local memory was mapped without device_desc::allowDeviceLocalMapping";
		EXPECT_TRUE(test::error_is_populated(mapError));

		EXPECT_TRUE(test::ok(dev().destroy(buffer, {}, &error), error));
	}

	TEST_P(device_local_mapping_test, ReportsWhetherDeviceLocalMemoryCouldBeMappedAtAll)
	{
		const bool unified = caps().deviceLocalMemoryIsHostVisible;
		EXPECT_EQ(unified, dev().get_caps().deviceLocalMemoryIsHostVisible);

		if (!unified)
		{
			SUCCEED() << current_backend().displayName << " keeps host and device memory apart, so the opt-in cannot apply";
		}
	}

	TEST_P(buffer_test, CreatesAndDestroysAStorageBuffer)
	{
		rhi::error error{};
		const rhi::buffer_handle buffer = dev().create_buffer(test::samples::storage_buffer(), error);

		ASSERT_TRUE(test::ok(buffer.is_valid(), error));
		EXPECT_TRUE(test::ok(dev().destroy(buffer, {}, &error), error));
	}

	TEST_P(buffer_test, TheThreeCreationOverloadsAllProduceAUsableBuffer)
	{
		const rhi::buffer_handle sentinel = dev().create_buffer(test::samples::storage_buffer());
		EXPECT_TRUE(sentinel.is_valid());

		rhi::error error{};
		const rhi::buffer_handle withError = dev().create_buffer(test::samples::storage_buffer(), error);
		EXPECT_TRUE(test::ok(withError.is_valid(), error));

		const rhi::result<rhi::buffer_handle> asResult = dev().create_buffer_with_result(test::samples::storage_buffer());
		ASSERT_TRUE(test::ok(asResult));
		EXPECT_TRUE(asResult.value().is_valid());

		EXPECT_NE(sentinel, withError);
		EXPECT_NE(withError, asResult.value());

		EXPECT_TRUE(test::ok(dev().destroy(sentinel, {}, &error), error));
		EXPECT_TRUE(test::ok(dev().destroy(withError, {}, &error), error));
		EXPECT_TRUE(test::ok(dev().destroy(asResult.value(), {}, &error), error));
	}

	TEST_P(buffer_test, AcceptsEveryMemoryUsageTheBaselineNeeds)
	{
		rhi::error error{};
		for (const rhi::buffer_desc & desc : { test::samples::storage_buffer(), test::samples::upload_buffer(), test::samples::readback_buffer() })
		{
			const rhi::buffer_handle buffer = dev().create_buffer(desc, error);
			EXPECT_TRUE(test::ok(buffer.is_valid(), error)) << "memory usage " << static_cast<int>(std::to_underlying(desc.memory)) << " was refused";
			if (buffer.is_valid())
			{
				EXPECT_TRUE(test::ok(dev().destroy(buffer, {}, &error), error));
			}
		}
	}

	TEST_P(buffer_test, HandsOutADistinctHandleForEveryLiveBuffer)
	{
		constexpr int count = 64;

		rhi::error error{};
		azo::vector<rhi::buffer_handle> buffers;
		buffers.reserve(count);

		for (int index = 0; index < count; ++index)
		{
			const rhi::buffer_handle buffer = dev().create_buffer(test::samples::storage_buffer(), error);
			ASSERT_TRUE(test::ok(buffer.is_valid(), error)) << "creation " << index << " failed";
			buffers.push_back(buffer);
		}

		for (std::size_t lhs = 0; lhs < buffers.size(); ++lhs)
		{
			for (std::size_t rhs = lhs + 1; rhs < buffers.size(); ++rhs)
			{
				ASSERT_NE(buffers.at(lhs), buffers.at(rhs)) << "two live buffers share a handle";
			}
		}

		for (const rhi::buffer_handle buffer : buffers)
		{
			EXPECT_TRUE(test::ok(dev().destroy(buffer, {}, &error), error));
		}
	}

	TEST_P(buffer_test, ReusesSlotsAfterDestructionWithoutReusingHandles)
	{
		rhi::error error{};

		const rhi::buffer_handle first = dev().create_buffer(test::samples::storage_buffer(), error);
		ASSERT_TRUE(test::ok(first.is_valid(), error));
		ASSERT_TRUE(test::ok(dev().destroy(first, {}, &error), error));

		const rhi::buffer_handle second = dev().create_buffer(test::samples::storage_buffer(), error);
		ASSERT_TRUE(test::ok(second.is_valid(), error));

		EXPECT_NE(first, second) << "a destroyed buffer's handle came back verbatim";

		EXPECT_TRUE(test::ok(dev().destroy(second, {}, &error), error));
	}

	TEST_P(buffer_test, RejectsDestroyingTheSameBufferTwice)
	{
		AZO_RHI_REQUIRE_HANDLE_VALIDATION();

		rhi::error error{};
		const rhi::buffer_handle buffer = dev().create_buffer(test::samples::storage_buffer(), error);
		ASSERT_TRUE(test::ok(buffer.is_valid(), error));

		ASSERT_TRUE(test::ok(dev().destroy(buffer, {}, &error), error));

		rhi::error secondError{};
		EXPECT_FALSE(dev().destroy(buffer, {}, &secondError)) << "a double destroy was accepted, which would free the native object twice";
		EXPECT_TRUE(test::error_is_populated(secondError));
	}

	TEST_P(buffer_test, RejectsDestroyingAHandleItNeverIssued)
	{
		AZO_RHI_REQUIRE_HANDLE_VALIDATION();

		rhi::error error{};
		EXPECT_FALSE(dev().destroy(
			rhi::buffer_handle{
				.index		= 4096,
				.generation = 7,
			},
			{},
			&error));
		EXPECT_TRUE(test::error_is_populated(error));

		rhi::error invalidError{};
		EXPECT_FALSE(dev().destroy(rhi::buffer_handle{}, {}, &invalidError));
	}

	TEST_P(buffer_test, RejectsAStaleHandleWhoseSlotWasAlreadyReissued)
	{
		AZO_RHI_REQUIRE_HANDLE_VALIDATION();

		rhi::error error{};
		const rhi::buffer_handle stale = dev().create_buffer(test::samples::storage_buffer(), error);
		ASSERT_TRUE(test::ok(stale.is_valid(), error));
		ASSERT_TRUE(test::ok(dev().destroy(stale, {}, &error), error));

		const rhi::buffer_handle successor = dev().create_buffer(test::samples::storage_buffer(), error);
		ASSERT_TRUE(test::ok(successor.is_valid(), error));

		rhi::error staleError{};
		EXPECT_FALSE(dev().destroy(stale, {}, &staleError)) << "a stale handle destroyed the resource that took over its slot";

		EXPECT_TRUE(test::ok(dev().destroy(successor, {}, &error), error));
	}

	TEST_P(buffer_test, AcceptsBothDestroyPolicies)
	{
		rhi::error error{};

		const rhi::buffer_handle deferred = dev().create_buffer(test::samples::storage_buffer(), error);
		ASSERT_TRUE(test::ok(deferred.is_valid(), error));
		EXPECT_TRUE(test::ok(dev().destroy(deferred, rhi::destroy_desc{ .policy = rhi::destroy_policy::eDeferUntilSafe }, &error), error));

		const rhi::buffer_handle immediate = dev().create_buffer(test::samples::storage_buffer(), error);
		ASSERT_TRUE(test::ok(immediate.is_valid(), error));
		EXPECT_TRUE(test::ok(dev().destroy(immediate, rhi::destroy_desc{ .policy = rhi::destroy_policy::eRequireAlreadyIdle }, &error), error));
	}

	TEST_P(buffer_test, ReportsAMemoryFootprintForADescBeforeAnythingIsCreated)
	{
		rhi::error error{};
		rhi::memory_info info{};

		const bool reported = dev().get_buffer_memory_info(test::samples::storage_buffer(), info, error);
		AZO_RHI_REQUIRE_SUPPORTED(reported, error, "buffer memory info");
	}

	TEST_P(buffer_test, ClearsTheOutputWhenAMemoryQueryFails)
	{
		rhi::memory_info info
		{
			.size	   = 12345,
			.alignment = 678,
		};
		rhi::error error{};

		rhi::buffer_desc absurd = test::samples::storage_buffer();
		absurd.size				= 0;

		if (dev().get_buffer_memory_info(absurd, info, error))
		{
			GTEST_SKIP() << "this backend accepts a zero-sized buffer desc, so there is no failure to observe";
		}

		EXPECT_EQ(info.size, 0u) << "a failed query left the caller's output untouched";
		EXPECT_EQ(info.alignment, 0u);
	}

	TEST_P(buffer_test, RefusesAnUnmapWithNoMapOutstanding)
	{
		rhi::error error{};
		const rhi::buffer_handle buffer = dev().create_buffer(test::samples::upload_buffer(), error);
		ASSERT_TRUE(test::ok(buffer.is_valid(), error));

		rhi::error neverMapped{};
		EXPECT_FALSE(dev().unmap(buffer, neverMapped)) << "a buffer that was never mapped was unmapped";
		EXPECT_EQ(neverMapped.code, rhi::error_code::eInvalidState);

		const rhi::mapped_memory mapped = dev().map(buffer, {}, error);
		if (mapped.data == nullptr)
		{
			AZO_DISCARD(dev().destroy(buffer));
		}

		AZO_RHI_REQUIRE_SUPPORTED(mapped.data != nullptr, error, "mapped memory");

		EXPECT_TRUE(test::ok(dev().unmap(buffer, error), error));

		rhi::error twice{};
		EXPECT_FALSE(dev().unmap(buffer, twice)) << "the same mapping was unmapped twice";
		EXPECT_EQ(twice.code, rhi::error_code::eInvalidState);

		EXPECT_TRUE(test::ok(dev().destroy(buffer, {}, &error), error));
	}

	TEST_P(buffer_test, KeepsANestedMapOpenUntilItsLastUnmap)
	{
		rhi::error error{};
		const rhi::buffer_handle buffer = dev().create_buffer(test::samples::upload_buffer(), error);
		ASSERT_TRUE(test::ok(buffer.is_valid(), error));

		const rhi::mapped_memory outer = dev().map(buffer, {}, error);
		if (outer.data == nullptr)
		{
			AZO_DISCARD(dev().destroy(buffer));
		}

		AZO_RHI_REQUIRE_SUPPORTED(outer.data != nullptr, error, "mapped memory");

		const rhi::mapped_memory inner = dev().map(buffer, {}, error);
		ASSERT_TRUE(test::ok(inner.data != nullptr, error)) << "a second map of a mapped buffer was refused";
		EXPECT_EQ(inner.data, outer.data);

		EXPECT_TRUE(test::ok(dev().unmap(buffer, error), error));
		std::memset(outer.data, 0x5A, static_cast<std::size_t>(test::samples::BufferSize));
		EXPECT_TRUE(test::ok(dev().unmap(buffer, error), error));

		rhi::error extra{};
		EXPECT_FALSE(dev().unmap(buffer, extra)) << "an unmap beyond the maps outstanding was accepted";
		EXPECT_EQ(extra.code, rhi::error_code::eInvalidState);

		EXPECT_TRUE(test::ok(dev().destroy(buffer, {}, &error), error));
	}

	TEST_P(buffer_test, DestroysABufferThatIsStillMapped)
	{
		rhi::error error{};
		const rhi::buffer_handle buffer = dev().create_buffer(test::samples::upload_buffer(), error);
		ASSERT_TRUE(test::ok(buffer.is_valid(), error));

		const rhi::mapped_memory mapped = dev().map(buffer, {}, error);
		if (mapped.data == nullptr)
		{
			AZO_DISCARD(dev().destroy(buffer));
		}

		AZO_RHI_REQUIRE_SUPPORTED(mapped.data != nullptr, error, "mapped memory");
		AZO_DISCARD(dev().map(buffer, {}, error));

		EXPECT_TRUE(test::ok(dev().destroy(buffer, {}, &error), error));
	}

	TEST_P(buffer_test, DestroysADeviceThatStillHoldsAMappedBuffer)
	{
		test::device_harness harness(current_backend());
		ASSERT_TRUE(harness.is_valid()) << test::describe(harness.get_error());

		rhi::error error{};
		const rhi::buffer_handle buffer = harness.get().create_buffer(test::samples::upload_buffer(), error);
		ASSERT_TRUE(test::ok(buffer.is_valid(), error));

		const bool mapped = harness.get().map(buffer, {}, error).data != nullptr;
		AZO_RHI_REQUIRE_SUPPORTED(mapped, error, "mapped memory");
	}

	TEST_P(buffer_test, NestsAsManyMapsAsTheCallerAsksFor)
	{
		rhi::error error{};
		const rhi::buffer_handle buffer = dev().create_buffer(test::samples::upload_buffer(), error);
		ASSERT_TRUE(test::ok(buffer.is_valid(), error));

		constexpr std::uint32_t depth = 300;
		std::uint32_t held			  = 0;
		rhi::error refused{};
		while (held < depth && dev().map(buffer, {}, refused).data != nullptr)
		{
			++held;
		}

		if (held == 0)
		{
			AZO_DISCARD(dev().destroy(buffer, {}, &error));
		}

		AZO_RHI_REQUIRE_SUPPORTED(held != 0, refused, "mapped memory");

		EXPECT_EQ(held, depth) << "a backend that maps imposed a nesting ceiling of its own at " << held << ": " << test::describe(refused);

		for (std::uint32_t i = 0; i < held; ++i)
		{
			ASSERT_TRUE(test::ok(dev().unmap(buffer, error), error)) << "unmap " << i << " of " << held;
		}

		rhi::error extra{};
		EXPECT_FALSE(dev().unmap(buffer, extra)) << "an unmap beyond the maps outstanding was accepted";
		EXPECT_EQ(extra.code, rhi::error_code::eInvalidState) << test::describe(extra);

		EXPECT_TRUE(test::ok(dev().destroy(buffer, {}, &error), error));
	}

	TEST_P(buffer_test, CountsMapsAndUnmapsFromSeveralThreadsAtOnce)
	{
		rhi::error error{};
		const rhi::buffer_handle buffer = dev().create_buffer(test::samples::upload_buffer(), error);
		ASSERT_TRUE(test::ok(buffer.is_valid(), error));

		rhi::error probe{};
		const bool mapped = dev().map(buffer, {}, probe).data != nullptr;
		if (!mapped)
		{
			AZO_DISCARD(dev().destroy(buffer, {}, &error));
		}

		AZO_RHI_REQUIRE_SUPPORTED(mapped, probe, "mapped memory");
		ASSERT_TRUE(test::ok(dev().unmap(buffer, error), error));

		constexpr int threads		  = 8;
		const std::uint32_t perThread = test::scaled_iterations(500);

		std::atomic<int> ready{ 0 };
		std::atomic<int> mapsRefused{ 0 };
		std::atomic<int> unmapsRefused{ 0 };

		azo::vector<std::thread> workers;
		workers.reserve(threads);
		for (int worker = 0; worker < threads; ++worker)
		{
			workers.emplace_back(
				[&]
				{
					ready.fetch_add(1, std::memory_order_release);
					while (ready.load(std::memory_order_acquire) < threads)
					{
						std::this_thread::yield();
					}

					for (std::uint32_t index = 0; index < perThread; ++index)
					{
						rhi::error mapError{};
						if (dev().map(buffer, {}, mapError).data == nullptr)
						{
							mapsRefused.fetch_add(1, std::memory_order_relaxed);
							continue;
						}

						rhi::error unmapError{};
						if (!dev().unmap(buffer, unmapError))
						{
							unmapsRefused.fetch_add(1, std::memory_order_relaxed);
						}
					}
				});
		}

		for (std::thread & worker : workers)
		{
			worker.join();
		}

		EXPECT_EQ(mapsRefused.load(), 0) << "a map was refused while eight threads each held at most one";
		EXPECT_EQ(unmapsRefused.load(), 0) << "an unmap was refused for a map that had been taken";

		rhi::error extra{};
		EXPECT_FALSE(dev().unmap(buffer, extra)) << "the maps and unmaps did not balance back to none outstanding";
		EXPECT_EQ(extra.code, rhi::error_code::eInvalidState) << test::describe(extra);

		EXPECT_TRUE(test::ok(dev().destroy(buffer, {}, &error), error));
		AZO_RHI_EXPECT_NO_VALIDATION_ERRORS(dev(), "mapping one buffer from eight threads ");
	}

	TEST_P(buffer_test, RefusesAMapRangeWhoseEndWrapsPastTheBuffer)
	{
		rhi::error error{};
		const rhi::buffer_handle buffer = dev().create_buffer(test::samples::upload_buffer(), error);
		ASSERT_TRUE(test::ok(buffer.is_valid(), error));

		rhi::error wrapped{};
		const rhi::mapped_memory mapped = dev().map(buffer,
			rhi::map_desc{
				.offset = 16,
				.size	= ~std::uint64_t{ 0 } - 8,
			},
			wrapped);
		EXPECT_EQ(mapped.data, nullptr) << "a map whose offset plus size wraps around was accepted, size " << mapped.size;
		EXPECT_TRUE(test::error_is_populated(wrapped));

		if (mapped.data != nullptr)
		{
			AZO_DISCARD(dev().unmap(buffer, error));
		}

		EXPECT_TRUE(test::ok(dev().destroy(buffer, {}, &error), error));
	}

	TEST_P(buffer_test, KeepsBufferAndTextureHandleDomainsApartAtCompileTime)
	{
		static_assert(!std::is_convertible_v<rhi::buffer_handle, rhi::texture_handle>);
		static_assert(!std::is_convertible_v<rhi::texture_handle, rhi::buffer_handle>);

		SUCCEED();
	}

} // namespace
