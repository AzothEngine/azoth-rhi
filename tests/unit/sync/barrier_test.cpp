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
#include "azoth/rhi/commands/sync.hpp"
#include "azoth/rhi/core/resource_handles.hpp"
#include "azoth/rhi/core/result.hpp"
#include "azoth/rhi/device/device.hpp"
#include "azoth/core/stl/array.hpp"

#include "conformance/matchers.hpp"
#include "conformance/recording.hpp"
#include "conformance/samples.hpp"
#include "harness/backends.hpp"

#include <gtest/gtest.h>

#include <cstdint> // NOLINT

namespace rhi  = azo::rhi;
namespace test = azo::rhi::test;

namespace
{

	class barrier_test : public test::backend_test
	{
	};

	AZO_RHI_BACKEND_SUITE(barrier_test);

	[[nodiscard]] rhi::resource_state untouched_state() AZO_NOEXCEPT
	{
		return rhi::resource_state{ .use = rhi::resource_use::eDiscard };
	}

	[[nodiscard]] rhi::resource_state copy_destination_state() AZO_NOEXCEPT
	{
		return rhi::resource_state{
			.use	= rhi::resource_use::eCopyDst,
			.stages = rhi::stage::eCopy,
		};
	}

	[[nodiscard]] rhi::resource_state shader_read_state() AZO_NOEXCEPT
	{
		return rhi::resource_state{
			.use	= rhi::resource_use::eSampledRead,
			.stages = rhi::stage::eFragmentShading,
		};
	}

	TEST_P(barrier_test, RecordsAnEmptyBarrierBatch)
	{
		test::recording recording(dev());
		ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));

		rhi::error error{};
		EXPECT_TRUE(test::ok(recording.list().barriers(rhi::barrier_batch{}, error), error));
		EXPECT_TRUE(recording.end());
	}

	TEST_P(barrier_test, RecordsAMemoryBarrier)
	{
		test::recording recording(dev());
		ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));

		const azo::array memory
		{
			rhi::memory_barrier{
				.before = {
					.use	= rhi::resource_use::eStorageWrite,
					.stages = rhi::stage::eCompute,
				},
				.after = {
					.use	= rhi::resource_use::eStorageRead,
					.stages = rhi::stage::eFragmentShading,
				},
			},
		};

		rhi::error error{};
		EXPECT_TRUE(test::ok(recording.list().barriers(rhi::barrier_batch{ .memory = memory }, error), error));
		EXPECT_TRUE(recording.end());
	}

	TEST_P(barrier_test, TransitionsABufferThroughTheStatesACopyThenAReadWouldUse)
	{
		rhi::error error{};
		const rhi::buffer_handle buffer = dev().create_buffer(test::samples::storage_buffer(), error);
		ASSERT_TRUE(test::ok(buffer.is_valid(), error));

		test::recording recording(dev());
		ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));

		const azo::array toCopy
		{
			rhi::buffer_barrier{
				.buffer = buffer,
				.before = untouched_state(),
				.after	= copy_destination_state(),
			},
		};
		ASSERT_TRUE(test::ok(recording.list().barriers(rhi::barrier_batch{ .buffers = toCopy }, error), error));

		const azo::array toRead
		{
			rhi::buffer_barrier{
				.buffer = buffer,
				.before = copy_destination_state(),
				.after	= shader_read_state(),
			},
		};
		EXPECT_TRUE(test::ok(recording.list().barriers(rhi::barrier_batch{ .buffers = toRead }, error), error));

		EXPECT_TRUE(recording.end());
		EXPECT_TRUE(test::ok(dev().destroy(buffer, {}, &error), error));
	}

	TEST_P(barrier_test, RejectsABufferBarrierWhoseBeforeStateDisagreesWithWhatWasTracked)
	{
		AZO_RHI_REQUIRE_FULL_VALIDATION();

		rhi::error error{};
		const rhi::buffer_handle buffer = dev().create_buffer(test::samples::storage_buffer(), error);
		ASSERT_TRUE(test::ok(buffer.is_valid(), error));

		test::recording recording(dev());
		ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));

		const azo::array toCopy
		{
			rhi::buffer_barrier{
				.buffer = buffer,
				.before = untouched_state(),
				.after	= copy_destination_state(),
			},
		};
		ASSERT_TRUE(test::ok(recording.list().barriers(rhi::barrier_batch{ .buffers = toCopy }, error), error));

		const azo::array wrong
		{
			rhi::buffer_barrier{
				.buffer = buffer,
				.before = shader_read_state(),
				.after	= shader_read_state(),
			},
		};

		rhi::error wrongError{};
		EXPECT_FALSE(recording.list().barriers(rhi::barrier_batch{ .buffers = wrong }, wrongError)) << "a barrier claiming the wrong before-state was accepted";
		EXPECT_TRUE(test::error_is_populated(wrongError));

		AZO_DISCARD(recording.end());
		EXPECT_TRUE(test::ok(dev().destroy(buffer, {}, &error), error));
	}

	TEST_P(barrier_test, TransitionsATextureAcrossItsWholeSubresourceRange)
	{
		rhi::error error{};
		const rhi::texture_handle texture = dev().create_texture(test::samples::sampled_texture_2d(), error);
		ASSERT_TRUE(test::ok(texture.is_valid(), error));

		test::recording recording(dev());
		ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));

		const azo::array barriers
		{
			rhi::texture_barrier{
				.texture   = texture,
				.before	   = untouched_state(),
				.after	   = copy_destination_state(),
				.ownership = {},
				.range	   = test::samples::whole_color_range(),
			},
		};

		EXPECT_TRUE(test::ok(recording.list().barriers(rhi::barrier_batch{ .textures = barriers }, error), error));

		EXPECT_TRUE(recording.end());
		EXPECT_TRUE(test::ok(dev().destroy(texture, {}, &error), error));
	}

	TEST_P(barrier_test, TakesBuffersAndTexturesInOneBatch)
	{
		rhi::error error{};
		const rhi::buffer_handle buffer	  = dev().create_buffer(test::samples::storage_buffer(), error);
		const rhi::texture_handle texture = dev().create_texture(test::samples::sampled_texture_2d(), error);
		ASSERT_TRUE(test::ok(buffer.is_valid(), error));
		ASSERT_TRUE(test::ok(texture.is_valid(), error));

		test::recording recording(dev());
		ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));

		const azo::array buffers
		{
			rhi::buffer_barrier{
				.buffer = buffer,
				.before = untouched_state(),
				.after	= copy_destination_state(),
			},
		};

		const azo::array textures
		{
			rhi::texture_barrier{
				.texture   = texture,
				.before	   = untouched_state(),
				.after	   = copy_destination_state(),
				.ownership = {},
				.range	   = test::samples::whole_color_range(),
			},
		};

		EXPECT_TRUE(test::ok(recording.list().barriers(
								 rhi::barrier_batch{
									 .memory   = {},
									 .buffers  = buffers,
									 .textures = textures,
								 },
								 error),
			error));

		EXPECT_TRUE(recording.end());
		EXPECT_TRUE(test::ok(dev().destroy(texture, {}, &error), error));
		EXPECT_TRUE(test::ok(dev().destroy(buffer, {}, &error), error));
	}

	TEST_P(barrier_test, TracksTwoResourcesIndependently)
	{
		AZO_RHI_REQUIRE_FULL_VALIDATION();

		rhi::error error{};
		const rhi::buffer_handle moved	  = dev().create_buffer(test::samples::storage_buffer(), error);
		const rhi::buffer_handle pristine = dev().create_buffer(test::samples::storage_buffer(), error);
		ASSERT_TRUE(test::ok(moved.is_valid(), error));
		ASSERT_TRUE(test::ok(pristine.is_valid(), error));

		test::recording recording(dev());
		ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));

		const azo::array first
		{
			rhi::buffer_barrier{
				.buffer = moved,
				.before = untouched_state(),
				.after	= copy_destination_state(),
			},
		};
		ASSERT_TRUE(test::ok(recording.list().barriers(rhi::barrier_batch{ .buffers = first }, error), error));

		const azo::array second
		{
			rhi::buffer_barrier{
				.buffer = pristine,
				.before = untouched_state(),
				.after	= shader_read_state(),
			},
		};
		EXPECT_TRUE(test::ok(recording.list().barriers(rhi::barrier_batch{ .buffers = second }, error), error));

		EXPECT_TRUE(recording.end());
		EXPECT_TRUE(test::ok(dev().destroy(pristine, {}, &error), error));
		EXPECT_TRUE(test::ok(dev().destroy(moved, {}, &error), error));
	}

	TEST_P(barrier_test, StartsEachRecordingFromACleanSlate)
	{
		AZO_RHI_REQUIRE_FULL_VALIDATION();

		rhi::error error{};
		const rhi::buffer_handle buffer = dev().create_buffer(test::samples::storage_buffer(), error);
		ASSERT_TRUE(test::ok(buffer.is_valid(), error));

		const azo::array toCopy
		{
			rhi::buffer_barrier{
				.buffer = buffer,
				.before = untouched_state(),
				.after	= copy_destination_state(),
			},
		};

		{
			test::recording first(dev());
			ASSERT_TRUE(test::ok(first.is_recording(), first.get_error()));
			ASSERT_TRUE(test::ok(first.list().barriers(rhi::barrier_batch{ .buffers = toCopy }, error), error));
			ASSERT_TRUE(first.end());
		}

		{
			test::recording second(dev());
			ASSERT_TRUE(test::ok(second.is_recording(), second.get_error()));
			EXPECT_TRUE(test::ok(second.list().barriers(rhi::barrier_batch{ .buffers = toCopy }, error), error))
				<< "a new recording inherited the state tracked by the previous one";
			EXPECT_TRUE(second.end());
		}

		EXPECT_TRUE(test::ok(dev().destroy(buffer, {}, &error), error));
	}

	TEST_P(barrier_test, AcceptsAnOwnershipFieldThatTransfersNothing)
	{
		rhi::error error{};
		const rhi::buffer_handle buffer = dev().create_buffer(test::samples::storage_buffer(), error);
		ASSERT_TRUE(test::ok(buffer.is_valid(), error));

		test::recording recording(dev());
		ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));

		const azo::array barriers
		{
			rhi::buffer_barrier{
				.buffer	   = buffer,
				.before	   = untouched_state(),
				.after	   = copy_destination_state(),
				.ownership = rhi::queue_ownership{ .op = rhi::ownership_op::eNone },
			},
		};

		EXPECT_TRUE(test::ok(recording.list().barriers(rhi::barrier_batch{ .buffers = barriers }, error), error));

		EXPECT_TRUE(recording.end());
		EXPECT_TRUE(test::ok(dev().destroy(buffer, {}, &error), error));
	}

} // namespace
