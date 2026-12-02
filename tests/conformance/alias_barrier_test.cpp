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
#include "azoth/rhi/commands/command.hpp"
#include "azoth/rhi/commands/render.hpp"
#include "azoth/rhi/commands/sync.hpp"
#include "azoth/rhi/core/enums.hpp"
#include "azoth/rhi/core/resource_handles.hpp"
#include "azoth/rhi/core/result.hpp"
#include "azoth/rhi/device/device.hpp"
#include "azoth/rhi/resources/resources.hpp"
#include "azoth/core/stl/array.hpp"
#include "azoth/core/stl/vector.hpp"

#include "conformance/matchers.hpp"
#include "conformance/recording.hpp"
#include "conformance/samples.hpp"
#include "harness/backends.hpp"
#include "harness/environment.hpp"

#include <gtest/gtest.h>

#include <cstdint> // NOLINT
#include <cstring>

namespace rhi  = azo::rhi;
namespace test = azo::rhi::test;

namespace
{

	class alias_barrier_test : public test::backend_test
	{
	};

	AZO_RHI_BACKEND_SUITE(alias_barrier_test);

	constexpr std::uint8_t BeforePattern = 0xAAu;
	constexpr std::uint8_t AfterPattern	 = 0x55u;

	struct aliased_pair final
	{
		rhi::heap_handle heap{};
		rhi::buffer_handle before{};
		rhi::buffer_handle after{};

		[[nodiscard]] bool is_valid() const AZO_NOEXCEPT
		{
			return heap.is_valid() && before.is_valid() && after.is_valid();
		}
	};

	[[nodiscard]] aliased_pair place_overlapping(rhi::device device, rhi::error & error)
	{
		const rhi::buffer_desc desc = test::samples::storage_buffer();

		aliased_pair pair{};
		pair.heap = device.create_heap(test::samples::gpu_heap(), error);
		if (!pair.heap.is_valid())
		{
			return {};
		}

		const rhi::placed_buffer_desc placed
		{
			.buffer = desc,
			.heap	= pair.heap,
			.offset = 0,
		};
		pair.before = device.create_placed_buffer(placed, error);
		if (!pair.before.is_valid())
		{
			return pair;
		}

		pair.after = device.create_placed_buffer(placed, error);

		return pair;
	}

	void destroy_pair(rhi::device device, const aliased_pair & pair)
	{
		for (const rhi::buffer_handle buffer : { pair.after, pair.before })
		{
			if (buffer.is_valid())
			{
				AZO_DISCARD(device.destroy(buffer));
			}
		}

		if (pair.heap.is_valid())
		{
			AZO_DISCARD(device.destroy(pair.heap));
		}
	}

	[[nodiscard]] rhi::buffer_handle filled_upload_buffer(rhi::device device, const std::uint8_t pattern, rhi::error & error)
	{
		const rhi::buffer_handle upload = device.create_buffer(test::samples::upload_buffer(), error);
		if (!upload.is_valid())
		{
			return {};
		}

		const rhi::mapped_memory staging = device.map(upload, rhi::map_desc{ .mode = rhi::map_mode::eWrite }, error);
		if (staging.data == nullptr)
		{
			return {};
		}

		std::memset(staging.data, pattern, test::samples::BufferSize);
		if (!staging.coherent)
		{
			AZO_DISCARD(device.flush_mapped_range(upload, 0, test::samples::BufferSize, error));
		}

		AZO_DISCARD(device.unmap(upload, error));

		return upload;
	}

	[[nodiscard]] azo::array<rhi::buffer_barrier, 1> to_copy_dst(const rhi::buffer_handle buffer)
	{
		return {
			rhi::buffer_barrier{
				.buffer = buffer,
				.before = { .use = rhi::resource_use::eDiscard },
				.after	= {
					.use	= rhi::resource_use::eCopyDst,
					.stages = rhi::stage::eCopy,
				},
			},
		};
	}

	TEST_P(alias_barrier_test, IsRefusedInsideARenderingScope)
	{
		AZO_RHI_REQUIRE_FULL_VALIDATION();

		rhi::error error{};
		const rhi::texture_handle target = dev().create_texture(test::samples::color_target_2d(), error);
		ASSERT_TRUE(test::ok(target.is_valid(), error));

		const rhi::texture_view_handle view = dev().create_texture_view(target, test::samples::full_texture_view(), error);
		ASSERT_TRUE(test::ok(view.is_valid(), error));

		const aliased_pair pair = place_overlapping(dev(), error);

		{
			test::recording recording(dev());
			ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));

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
				.colors = colors,
				.width	= test::samples::TextureDim,
				.height = test::samples::TextureDim,
			};

			if (!recording.list().begin_rendering(rendering, error))
			{
				AZO_DISCARD(recording.end());
				destroy_pair(dev(), pair);
				AZO_DISCARD(dev().destroy(view));
				AZO_DISCARD(dev().destroy(target));
				GTEST_SKIP() << "this backend refused a rendering scope: " << test::describe(error);
			}

			const azo::array barriers
			{
				rhi::alias_barrier{
					.beforeBuffer = pair.before,
					.afterBuffer  = pair.after,
				},
			};

			rhi::error scopeError{};
			EXPECT_FALSE(recording.list().alias_barriers(barriers, scopeError)) << "an alias barrier was accepted inside a rendering scope";
			EXPECT_TRUE(test::error_is_populated(scopeError));

			EXPECT_TRUE(test::ok(recording.list().end_rendering(error), error)) << "the rendering scope did not survive the refusal";
			EXPECT_TRUE(test::ok(recording.end(), recording.get_error()));
		}

		destroy_pair(dev(), pair);
		AZO_DISCARD(dev().destroy(view, {}, &error));
		AZO_DISCARD(dev().destroy(target, {}, &error));
	}

	TEST_P(alias_barrier_test, AnEmptyBatchIsAcceptedAndRecordsNothing)
	{
		rhi::error error{};
		test::recording recording(dev());
		ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));

		EXPECT_TRUE(test::ok(recording.list().alias_barriers({}, error), error)) << "an empty alias batch was refused";
		EXPECT_TRUE(test::ok(recording.end(), recording.get_error()));
	}

	TEST_P(alias_barrier_test, AcceptsAnAliasedPairWithNothingElseRecorded)
	{
		AZO_RHI_REQUIRE_CAP(caps().supportsPlacedResources || is_null_backend(), "placed resources");

		rhi::error error{};
		const aliased_pair pair = place_overlapping(dev(), error);
		if (!pair.is_valid())
		{
			destroy_pair(dev(), pair);
			GTEST_SKIP() << "this backend refused an aliased placed pair: " << test::describe(error);
		}

		{
			test::recording recording(dev());
			ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));

			const azo::array barriers
			{
				rhi::alias_barrier{
					.beforeBuffer = pair.before,
					.afterBuffer  = pair.after,
				},
			};
			EXPECT_TRUE(test::ok(recording.list().alias_barriers(barriers, error), error)) << "a well-formed aliased pair was refused";
			EXPECT_TRUE(test::ok(recording.end(), recording.get_error()));
		}

		destroy_pair(dev(), pair);
	}

	TEST_P(alias_barrier_test, AcceptsAnAliasedPairAfterACopyIsAlreadyRecorded)
	{
		AZO_RHI_REQUIRE_CAP(caps().supportsPlacedResources || is_null_backend(), "placed resources");

		rhi::error error{};
		const aliased_pair pair = place_overlapping(dev(), error);
		if (!pair.is_valid())
		{
			destroy_pair(dev(), pair);
			GTEST_SKIP() << "this backend refused an aliased placed pair: " << test::describe(error);
		}

		const rhi::buffer_handle upload = filled_upload_buffer(dev(), BeforePattern, error);
		if (!upload.is_valid())
		{
			destroy_pair(dev(), pair);
			GTEST_SKIP() << "this backend does not expose a mapped upload buffer to copy from";
		}

		{
			test::recording recording(dev());
			ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));

			const azo::array toCopyDst = to_copy_dst(pair.before);
			ASSERT_TRUE(test::ok(recording.list().barriers(rhi::barrier_batch{ .buffers = toCopyDst }, error), error));
			ASSERT_TRUE(test::ok(recording.list().copy_buffer(pair.before, 0, upload, 0, test::samples::BufferSize, error), error));

			const azo::array barriers
			{
				rhi::alias_barrier{
					.beforeBuffer = pair.before,
					.afterBuffer  = pair.after,
				},
			};
			EXPECT_TRUE(test::ok(recording.list().alias_barriers(barriers, error), error)) << "an alias barrier was refused with a copy already recorded";
			EXPECT_TRUE(test::ok(recording.end(), recording.get_error()));
		}

		AZO_DISCARD(dev().destroy(upload, {}, &error));
		destroy_pair(dev(), pair);
	}

	TEST_P(alias_barrier_test, TheAfterResourceCarriesItsOwnWriteAndNotThePrecedingOne)
	{
		AZO_RHI_REQUIRE_CAP(caps().supportsPlacedResources || is_null_backend(), "placed resources");

		rhi::error error{};
		const aliased_pair pair = place_overlapping(dev(), error);
		if (!pair.is_valid())
		{
			destroy_pair(dev(), pair);
			GTEST_SKIP() << "this backend refused an aliased placed pair: " << test::describe(error);
		}

		const rhi::buffer_handle beforeSource = filled_upload_buffer(dev(), BeforePattern, error);
		const rhi::buffer_handle afterSource  = filled_upload_buffer(dev(), AfterPattern, error);
		const rhi::buffer_handle readback	  = dev().create_buffer(test::samples::readback_buffer(), error);
		if (!beforeSource.is_valid() || !afterSource.is_valid() || !readback.is_valid())
		{
			for (const rhi::buffer_handle buffer : { readback, afterSource, beforeSource })
			{
				if (buffer.is_valid())
				{
					AZO_DISCARD(dev().destroy(buffer, {}, &error));
				}
			}

			destroy_pair(dev(), pair);
			GTEST_SKIP() << "this backend does not expose the mapped buffers the round trip copies through";
		}

		const rhi::timeline_handle done = dev().create_timeline(test::samples::timeline(), error);
		ASSERT_TRUE(test::ok(done.is_valid(), error));

		{
			test::recording recording(dev());
			ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));

			const azo::array beforeToCopyDst = to_copy_dst(pair.before);
			ASSERT_TRUE(test::ok(recording.list().barriers(rhi::barrier_batch{ .buffers = beforeToCopyDst }, error), error));
			ASSERT_TRUE(test::ok(recording.list().copy_buffer(pair.before, 0, beforeSource, 0, test::samples::BufferSize, error), error));

			const azo::array barriers
			{
				rhi::alias_barrier{
					.beforeBuffer = pair.before,
					.afterBuffer  = pair.after,
				},
			};
			ASSERT_TRUE(test::ok(recording.list().alias_barriers(barriers, error), error));

			const azo::array afterToCopyDst = to_copy_dst(pair.after);
			ASSERT_TRUE(test::ok(recording.list().barriers(rhi::barrier_batch{ .buffers = afterToCopyDst }, error), error));
			ASSERT_TRUE(test::ok(recording.list().copy_buffer(pair.after, 0, afterSource, 0, test::samples::BufferSize, error), error));

			const azo::array afterToCopySrc
			{
				rhi::buffer_barrier{
					.buffer = pair.after,
					.before = {
						.use	= rhi::resource_use::eCopyDst,
						.stages = rhi::stage::eCopy,
					},
					.after = {
						.use	= rhi::resource_use::eCopySrc,
						.stages = rhi::stage::eCopy,
					},
				},
			};
			ASSERT_TRUE(test::ok(recording.list().barriers(rhi::barrier_batch{ .buffers = afterToCopySrc }, error), error));
			ASSERT_TRUE(test::ok(recording.list().copy_buffer(readback, 0, pair.after, 0, test::samples::BufferSize, error), error));
			ASSERT_TRUE(test::ok(recording.end(), recording.get_error()));

			rhi::queue queue = dev().get_queue(rhi::queue_type::eGraphics);
			azo::array<const rhi::command_list *, 1> lists{ &recording.list() };
			const azo::array signals
			{
				rhi::timeline_point{
					.timeline = done,
					.value	  = 1,
				},
			};
			ASSERT_TRUE(test::ok(queue.submit(
									 {
										 .commandLists = lists,
										 .signals	   = signals,
										 .debugName	   = "alias.roundTrip",
									 },
									 error),
				error));
			ASSERT_TRUE(test::ok(queue.wait(done, 1, test::WaitTimeoutNanoseconds, error), error)) << "the aliased round trip never completed";
		}

		const rhi::mapped_memory mapped = dev().map(readback, rhi::map_desc{ .mode = rhi::map_mode::eRead }, error);
		ASSERT_NE(mapped.data, nullptr) << "the readback buffer could not be mapped, so nothing was checked";
		if (!mapped.coherent)
		{
			ASSERT_TRUE(test::ok(dev().invalidate_mapped_range(readback, 0, test::samples::BufferSize, error), error));
		}

		azo::vector<std::uint8_t> observed(test::samples::BufferSize, 0);
		std::memcpy(observed.data(), mapped.data, observed.size());
		AZO_DISCARD(dev().unmap(readback, error));

		if (!is_null_backend())
		{
			const azo::vector<std::uint8_t> expected(test::samples::BufferSize, AfterPattern);
			EXPECT_EQ(observed, expected) << "the aliased buffer does not carry the write that followed the alias barrier";
		}

		AZO_DISCARD(dev().destroy(done, {}, &error));
		AZO_DISCARD(dev().destroy(readback, {}, &error));
		AZO_DISCARD(dev().destroy(afterSource, {}, &error));
		AZO_DISCARD(dev().destroy(beforeSource, {}, &error));
		destroy_pair(dev(), pair);
	}

} // namespace
