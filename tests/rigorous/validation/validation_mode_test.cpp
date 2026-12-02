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
#include "azoth/rhi/commands/command.hpp"
#include "azoth/rhi/commands/sync.hpp"
#include "azoth/rhi/core/resource_handles.hpp"
#include "azoth/rhi/core/result.hpp"
#include "azoth/rhi/device/device.hpp"
#include "azoth/rhi/resources/resources.hpp"
#include "azoth/core/stl/array.hpp"

#include "conformance/matchers.hpp"
#include "conformance/recording.hpp"
#include "conformance/samples.hpp"
#include "harness/backends.hpp"
#include "harness/environment.hpp"

#include <gtest/gtest.h>


namespace rhi  = azo::rhi;
namespace test = azo::rhi::test;

namespace
{

	class validation_mode_test : public test::backend_test
	{
	};

	AZO_RHI_BACKEND_SUITE(validation_mode_test);

	TEST_P(validation_mode_test, TheDeviceWasCreatedWithTheModeThisBinaryWasBuiltFor)
	{
		EXPECT_EQ(make_device_desc().validation, test::ValidationMode);
	}

	TEST_P(validation_mode_test, RefusesADoubleDestroyInEveryMode)
	{
		rhi::error error{};
		const rhi::buffer_handle buffer = dev().create_buffer(test::samples::storage_buffer(), error);
		ASSERT_TRUE(test::ok(buffer.is_valid(), error));
		ASSERT_TRUE(test::ok(dev().destroy(buffer, {}, &error), error));

		rhi::error secondError{};
		EXPECT_FALSE(dev().destroy(buffer, {}, &secondError)) << "a double destroy was accepted, which would free the native object twice";
		EXPECT_TRUE(test::error_is_populated(secondError));
	}

	TEST_P(validation_mode_test, RefusesAZeroCountQueryPoolInEveryMode)
	{
		rhi::error error{};
		const rhi::query_pool_handle pool = dev().create_query_pool(test::samples::timestamp_pool(0), error);
		EXPECT_FALSE(pool.is_valid()) << "a query pool that asked for no queries was created";
		EXPECT_TRUE(test::error_is_populated(error));

		if (pool.is_valid())
		{
			EXPECT_TRUE(test::ok(dev().destroy(pool, {}, &error), error));
		}
	}

	TEST_P(validation_mode_test, TracksResourceStateOnlyWhenTheModeSaysItWill)
	{
		rhi::error error{};
		const rhi::buffer_handle buffer = dev().create_buffer(test::samples::storage_buffer(), error);
		ASSERT_TRUE(test::ok(buffer.is_valid(), error));

		test::recording recording(dev());
		ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));

		constexpr rhi::resource_state untouched{ .use = rhi::resource_use::eDiscard };
		constexpr rhi::resource_state copyDst
		{
			.use	= rhi::resource_use::eCopyDst,
			.stages = rhi::stage::eCopy,
		};

		constexpr rhi::resource_state shaderRead
		{
			.use	= rhi::resource_use::eSampledRead,
			.stages = rhi::stage::eFragmentShading,
		};

		const azo::array first
		{
			rhi::buffer_barrier{
				.buffer = buffer,
				.before = untouched,
				.after	= copyDst,
			},
		};
		ASSERT_TRUE(test::ok(recording.list().barriers(rhi::barrier_batch{ .buffers = first }, error), error));

		const azo::array wrong
		{
			rhi::buffer_barrier{
				.buffer = buffer,
				.before = shaderRead,
				.after	= copyDst,
			},
		};

		rhi::error wrongError{};
		const bool acceptedWrongState = recording.list().barriers(rhi::barrier_batch{ .buffers = wrong }, wrongError);

		if constexpr (test::ValidatesFully)
		{
			EXPECT_FALSE(acceptedWrongState) << "state is tracked in this mode, so a mismatched before-state has to be refused";
			EXPECT_TRUE(test::error_is_populated(wrongError));
		}
		else
		{
			EXPECT_TRUE(acceptedWrongState) << "state tracking ran in a mode that promised not to pay for it";
		}

		AZO_DISCARD(recording.end());
		EXPECT_TRUE(test::ok(dev().destroy(buffer, {}, &error), error));
	}

	TEST_P(validation_mode_test, RefusesAnAliasBarrierNamingAnUnresolvableHandleInEveryMode)
	{
		AZO_RHI_REQUIRE_CAP(caps().supportsPlacedResources || is_null_backend(), "placed resources");

		rhi::error error{};
		const rhi::heap_handle heap = dev().create_heap(test::samples::gpu_heap(), error);
		AZO_RHI_REQUIRE_SUPPORTED(heap.is_valid(), error, "a heap to place over");

		const rhi::placed_buffer_desc placed
		{
			.buffer = test::samples::storage_buffer(),
			.heap	= heap,
			.offset = 0,
		};
		const rhi::buffer_handle before = dev().create_placed_buffer(placed, error);
		const rhi::buffer_handle after	= dev().create_placed_buffer(placed, error);
		const bool placedBoth = before.is_valid() && after.is_valid();
		if (!placedBoth)
		{
			AZO_DISCARD(dev().destroy(before));
			AZO_DISCARD(dev().destroy(after));
			AZO_DISCARD(dev().destroy(heap));
		}

		AZO_RHI_REQUIRE_SUPPORTED(placedBoth, error, "an aliased placed pair");

		ASSERT_TRUE(test::ok(dev().destroy(after, {}, &error), error));
		ASSERT_TRUE(after.is_valid()) << "the handle stopped reading as valid, so nothing below reaches the resolve";

		{
			test::recording recording(dev());
			ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));

			const azo::array barriers
			{
				rhi::alias_barrier{
					.beforeBuffer = before,
					.afterBuffer  = after,
				},
			};

			rhi::error aliasError{};
			EXPECT_FALSE(recording.list().alias_barriers(barriers, aliasError)) << "an alias barrier naming a destroyed buffer was swallowed";
			EXPECT_TRUE(test::error_is_populated(aliasError));

			AZO_DISCARD(recording.end());
		}

		AZO_DISCARD(dev().destroy(before, {}, &error));
		AZO_DISCARD(dev().destroy(heap, {}, &error));
	}

	TEST_P(validation_mode_test, ChecksTheCommandListLifecycleOnlyWhenTheModeSaysItWill)
	{
		rhi::error error{};
		rhi::command_pool pool = dev().create_command_pool(test::samples::command_pool(), error);
		ASSERT_TRUE(test::ok(pool.is_valid(), error));

		rhi::command_list list = pool.allocate("azoth.rhi.test.list", error);
		ASSERT_TRUE(test::ok(list.is_valid(), error));
		ASSERT_TRUE(test::ok(list.begin(error), error));

		rhi::error secondError{};
		[[maybe_unused]] const bool acceptedSecondBegin = list.begin(secondError);

		if constexpr (test::ValidatesFully)
		{
			EXPECT_FALSE(acceptedSecondBegin) << "the lifecycle is checked in this mode, so a second begin has to be refused";
			EXPECT_EQ(secondError.code, rhi::error_code::eValidationFailed);
		}
		else
		{
			EXPECT_NE(secondError.code, rhi::error_code::eValidationFailed) << "the lifecycle check ran in a mode that promised not to";
		}

		AZO_DISCARD(list.end(error));
	}

	TEST_P(validation_mode_test, EveryModeStillCreatesAndDestroysResourcesCorrectly)
	{
		rhi::error error{};

		const rhi::buffer_handle buffer	  = dev().create_buffer(test::samples::storage_buffer(), error);
		const rhi::texture_handle texture = dev().create_texture(test::samples::sampled_texture_2d(), error);
		ASSERT_TRUE(test::ok(buffer.is_valid(), error));
		ASSERT_TRUE(test::ok(texture.is_valid(), error));

		EXPECT_TRUE(test::ok(dev().destroy(texture, {}, &error), error));
		EXPECT_TRUE(test::ok(dev().destroy(buffer, {}, &error), error));
		EXPECT_TRUE(test::ok(dev().collect_garbage(error), error));
	}

	TEST_P(validation_mode_test, NoModeLeavesNativeValidationComplaining)
	{
		rhi::error error{};
		const rhi::buffer_handle buffer = dev().create_buffer(test::samples::storage_buffer(), error);
		ASSERT_TRUE(test::ok(buffer.is_valid(), error));

		{
			test::recording recording(dev());
			ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));
			EXPECT_TRUE(test::ok(recording.list().clear_buffer(buffer, 0, test::samples::BufferSize, 0, error), error));
			EXPECT_TRUE(recording.end());
		}

		EXPECT_TRUE(test::ok(dev().destroy(buffer, {}, &error), error));
		AZO_RHI_EXPECT_NO_VALIDATION_ERRORS(dev(), "a clean run under " << AZOTH_RHI_TEST_CONFIGURATION_NAME << " still produced errors");
	}

} // namespace
