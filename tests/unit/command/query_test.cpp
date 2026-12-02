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
#include "azoth/rhi/commands/render.hpp"
#include "azoth/rhi/commands/sync.hpp"
#include "azoth/rhi/core/enums.hpp"
#include "azoth/rhi/core/flags.hpp"
#include "azoth/rhi/core/resource_handles.hpp"
#include "azoth/rhi/core/result.hpp"
#include "azoth/rhi/device/device.hpp"
#include "azoth/rhi/resources/query.hpp"
#include "azoth/rhi/resources/resources.hpp"
#include "azoth/core/stl/array.hpp"

#include "conformance/matchers.hpp"
#include "conformance/recording.hpp"
#include "conformance/samples.hpp"
#include "harness/backends.hpp"

#include <gtest/gtest.h>

#include <cstdint> // NOLINT
#include <cstring>

namespace rhi  = azo::rhi;
namespace test = azo::rhi::test;

namespace
{

	class query_test : public test::backend_test
	{
	};

	AZO_RHI_BACKEND_SUITE(query_test);

	constexpr std::uint32_t PoolQueries	 = 8;
	constexpr std::uint64_t ResultStride = sizeof(std::uint64_t);

	constexpr std::uint64_t Unwritten = ~0ull;

	[[nodiscard]] bool submit_and_wait(rhi::device device, rhi::command_list & list, rhi::error & error)
	{
		rhi::queue queue = device.get_queue(rhi::queue_type::eGraphics, 0, error);
		if (!queue.is_valid())
		{
			return false;
		}

		azo::array<const rhi::command_list *, 1> lists{ &list };
		const rhi::submit_desc submit
		{
			.commandLists = lists,
			.debugName	  = "azoth.rhi.test.querySubmit",
		};

		return queue.submit(submit, error) && queue.wait_idle(error);
	}

	[[nodiscard]] bool read_timestamp_pair(rhi::device device, rhi::buffer_handle results, std::uint64_t & first, std::uint64_t & second, rhi::error & error)
	{
		const rhi::mapped_memory mapped = device.map(results,
			rhi::map_desc{
				.mode	= rhi::map_mode::eRead,
				.offset = 0,
				.size	= ResultStride * 2,
			},
			error);
		if (mapped.data == nullptr)
		{
			return false;
		}

		azo::array<std::uint64_t, 2> values{};
		std::memcpy(values.data(), mapped.data, sizeof(values));
		AZO_DISCARD(device.unmap(results));

		first  = values.at(0);
		second = values.at(1);

		return true;
	}

	TEST_P(query_test, ResolvesAPairOfTimestampsThatRunForward)
	{
		AZO_RHI_REQUIRE_CAP(caps().supportsTimestampQueries, "timestamp queries");

		rhi::error error{};
		const rhi::query_pool_handle pool = dev().create_query_pool(test::samples::timestamp_pool(PoolQueries), error);
		ASSERT_TRUE(test::ok(pool.is_valid(), error)) << "a device reporting timestamp queries refused to create a pool";

		const rhi::buffer_handle results = dev().create_buffer(test::samples::readback_buffer(), error);
		ASSERT_TRUE(test::ok(results.is_valid(), error));
		const rhi::buffer_handle scratch = dev().create_buffer(test::samples::storage_buffer(), error);
		ASSERT_TRUE(test::ok(scratch.is_valid(), error));

		{
			test::recording recording(dev());
			ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));

			EXPECT_TRUE(test::ok(recording.list().reset_query_pool(pool, 0, PoolQueries, error), error));
			EXPECT_TRUE(test::ok(recording.list().write_timestamp(pool, 0, rhi::stage::eAllCommands, error), error));
			EXPECT_TRUE(test::ok(recording.list().clear_buffer(scratch, 0, test::samples::BufferSize, 0u, error), error));
			EXPECT_TRUE(test::ok(recording.list().write_timestamp(pool, 1, rhi::stage::eAllCommands, error), error));
			EXPECT_TRUE(test::ok(recording.list().resolve_query_data(pool, 0, 2, results, 0, error), error));

			ASSERT_TRUE(recording.end());
			ASSERT_TRUE(test::ok(submit_and_wait(dev(), recording.list(), error), error));
		}

		std::uint64_t first	 = 0;
		std::uint64_t second = 0;
		const bool read = read_timestamp_pair(dev(), results, first, second, error);
		if (!read)
		{
			AZO_DISCARD(dev().destroy(pool));
			AZO_DISCARD(dev().destroy(results));
			AZO_DISCARD(dev().destroy(scratch));
		}

		AZO_RHI_REQUIRE_SUPPORTED(read, error, "mapped memory");

		if (!is_null_backend())
		{
			EXPECT_NE(first, Unwritten) << "the first timestamp slot was never written";
			EXPECT_NE(second, Unwritten) << "the second timestamp slot was never written";

			if (caps().supportsOrderedTimestamps)
			{
				EXPECT_GE(second, first) << "the timestamp written after the work is earlier than the one written before it";
			}
		}

		EXPECT_TRUE(test::ok(dev().destroy(pool, {}, &error), error));
		EXPECT_TRUE(test::ok(dev().destroy(results, {}, &error), error));
		EXPECT_TRUE(test::ok(dev().destroy(scratch, {}, &error), error));

		if (!caps().supportsOrderedTimestamps)
		{
			GTEST_SKIP() << current_backend().displayName << " does not report supportsOrderedTimestamps, so the pair it resolved carries no order to check";
		}
	}

	TEST_P(query_test, TimesARenderingScopeThroughTheScopesOwnWrites)
	{
		AZO_RHI_REQUIRE_CAP(caps().supportsTimestampQueries, "timestamp queries");

		rhi::error error{};
		const rhi::query_pool_handle pool = dev().create_query_pool(test::samples::timestamp_pool(PoolQueries), error);
		ASSERT_TRUE(test::ok(pool.is_valid(), error));

		const rhi::buffer_handle results = dev().create_buffer(test::samples::readback_buffer(), error);
		ASSERT_TRUE(test::ok(results.is_valid(), error));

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

		const rhi::rendering_timestamp_writes writes
		{
			.pool		= pool,
			.beginQuery = 0,
			.endQuery	= 1,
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
			.timestamps	  = &writes,
		};

		{
			test::recording recording(dev());
			ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));

			EXPECT_TRUE(test::ok(recording.list().reset_query_pool(pool, 0, PoolQueries, error), error));
			const bool begun = recording.list().begin_rendering(rendering, error);
			if (!begun)
			{
				AZO_DISCARD(recording.end());
				AZO_DISCARD(dev().destroy(pool));
				AZO_DISCARD(dev().destroy(results));
				AZO_DISCARD(dev().destroy(view));
				AZO_DISCARD(dev().destroy(target));
			}

			ASSERT_TRUE(test::ok(begun, error)) << "a single color target rendering scope was refused";
			EXPECT_TRUE(test::ok(recording.list().end_rendering(error), error));
			EXPECT_TRUE(test::ok(recording.list().resolve_query_data(pool, 0, 2, results, 0, error), error));

			ASSERT_TRUE(recording.end());
			ASSERT_TRUE(test::ok(submit_and_wait(dev(), recording.list(), error), error));
		}

		std::uint64_t opened = 0;
		std::uint64_t closed = 0;
		const bool read = read_timestamp_pair(dev(), results, opened, closed, error);
		if (!read)
		{
			AZO_DISCARD(dev().destroy(pool));
			AZO_DISCARD(dev().destroy(results));
			AZO_DISCARD(dev().destroy(view));
			AZO_DISCARD(dev().destroy(target));
		}

		AZO_RHI_REQUIRE_SUPPORTED(read, error, "mapped memory");

		if (!is_null_backend())
		{
			EXPECT_NE(opened, Unwritten) << "the scope opened without writing its begin timestamp";
			EXPECT_NE(closed, Unwritten) << "the scope closed without writing its end timestamp";
			EXPECT_GE(closed, opened) << "the rendering scope closed before it opened";
		}

		EXPECT_TRUE(test::ok(dev().destroy(pool, {}, &error), error));
		EXPECT_TRUE(test::ok(dev().destroy(results, {}, &error), error));
		EXPECT_TRUE(test::ok(dev().destroy(view, {}, &error), error));
		EXPECT_TRUE(test::ok(dev().destroy(target, {}, &error), error));
	}

	TEST_P(query_test, AcceptsOrRefusesAMidScopeWriteExactlyAsTheCapabilitySays)
	{
		AZO_RHI_REQUIRE_CAP(caps().supportsTimestampQueries, "timestamp queries");

		rhi::error error{};
		const rhi::query_pool_handle pool = dev().create_query_pool(test::samples::timestamp_pool(PoolQueries), error);
		ASSERT_TRUE(test::ok(pool.is_valid(), error));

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
			AZO_DISCARD(dev().destroy(pool));
			AZO_DISCARD(dev().destroy(view));
			AZO_DISCARD(dev().destroy(target));
		}

		ASSERT_TRUE(test::ok(begun, error)) << "a single color target rendering scope was refused";

		rhi::error writeError{};
		const bool written = recording.list().write_timestamp(pool, 2, rhi::stage::eAllCommands, writeError);

		if (caps().supportsTimestampWritesInScope)
		{
			EXPECT_TRUE(test::ok(written, writeError)) << "a device reporting mid-scope timestamp writes refused one";
		}
		else
		{
			EXPECT_FALSE(written) << "a device reporting no mid-scope timestamp writes accepted one anyway";
			EXPECT_TRUE(test::error_is_populated(writeError));
		}

		EXPECT_TRUE(test::ok(recording.list().end_rendering(error), error));
		EXPECT_TRUE(recording.end());

		EXPECT_TRUE(test::ok(dev().destroy(pool, {}, &error), error));
		EXPECT_TRUE(test::ok(dev().destroy(view, {}, &error), error));
		EXPECT_TRUE(test::ok(dev().destroy(target, {}, &error), error));
	}

	TEST_P(query_test, RefusesAQueryPastTheEndOfThePool)
	{
		AZO_RHI_REQUIRE_CAP(caps().supportsTimestampQueries, "timestamp queries");

		AZO_RHI_REQUIRE_CAP(!is_null_backend(), "a backend that remembers how large a pool it created");

		rhi::error error{};
		const rhi::query_pool_handle pool = dev().create_query_pool(test::samples::timestamp_pool(PoolQueries), error);
		ASSERT_TRUE(test::ok(pool.is_valid(), error));

		test::recording recording(dev());
		ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));

		rhi::error writeError{};
		EXPECT_FALSE(recording.list().write_timestamp(pool, PoolQueries, rhi::stage::eAllCommands, writeError))
			<< "a timestamp was written past the end of the pool";
		EXPECT_TRUE(test::error_is_populated(writeError));

		rhi::error resetError{};
		EXPECT_FALSE(recording.list().reset_query_pool(pool, PoolQueries - 1, 2, resetError)) << "a reset ran past the end of the pool";
		EXPECT_TRUE(test::error_is_populated(resetError));

		EXPECT_TRUE(recording.end());
		EXPECT_TRUE(test::ok(dev().destroy(pool, {}, &error), error));
	}

	TEST_P(query_test, RefusesAStageMaskNamingMoreThanOneStage)
	{
		AZO_RHI_REQUIRE_CAP(caps().supportsTimestampQueries, "timestamp queries");

		AZO_RHI_REQUIRE_HANDLE_VALIDATION();

		rhi::error error{};
		const rhi::query_pool_handle pool = dev().create_query_pool(test::samples::timestamp_pool(PoolQueries), error);
		ASSERT_TRUE(test::ok(pool.is_valid(), error));

		test::recording recording(dev());
		ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));

		EXPECT_TRUE(test::ok(recording.list().reset_query_pool(pool, 0, PoolQueries, error), error));

		rhi::error maskError{};
		EXPECT_FALSE(recording.list().write_timestamp(pool, 0, rhi::flags<rhi::stage>(rhi::stage::eCompute) | rhi::stage::eCopy, maskError))
			<< "a timestamp was written at a mask naming two stages";
		EXPECT_TRUE(test::error_is_populated(maskError));

		EXPECT_TRUE(test::ok(recording.list().write_timestamp(pool, 0, rhi::stage::eCompute, error), error));

		EXPECT_TRUE(recording.end());
		EXPECT_TRUE(test::ok(dev().destroy(pool, {}, &error), error));
	}

	TEST_P(query_test, RefusesRenderingWritesNamingAPoolThisDeviceNeverCreated)
	{
		AZO_RHI_REQUIRE_CAP(caps().supportsTimestampQueries, "timestamp queries");

		AZO_RHI_REQUIRE_CAP(!is_null_backend(), "a backend that remembers which pools it created");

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

		const rhi::rendering_timestamp_writes writes
		{
			.pool =
				rhi::query_pool_handle{
					.index		= 9001,
					.generation = 3,
				},
			.beginQuery = 0,
			.endQuery	= 1,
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
			.timestamps	  = &writes,
		};

		test::recording recording(dev());
		ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));

		rhi::error beginError{};
		EXPECT_FALSE(recording.list().begin_rendering(rendering, beginError)) << "a rendering scope opened against a query pool that does not exist";
		EXPECT_TRUE(test::error_is_populated(beginError));

		EXPECT_TRUE(recording.end());
		EXPECT_TRUE(test::ok(dev().destroy(view, {}, &error), error));
		EXPECT_TRUE(test::ok(dev().destroy(target, {}, &error), error));
	}

	TEST_P(query_test, CalibratesTheTwoClocksOrSaysItCannot)
	{
		rhi::error error{};
		rhi::timestamp_calibration calibration{};
		const bool calibrated = dev().calibrate_timestamp(rhi::queue_type::eGraphics, calibration, error);

		if (!caps().supportsTimestampCalibration)
		{
			EXPECT_FALSE(calibrated && calibration.calibrated) << "a device reporting no timestamp calibration returned a calibrated pair";
			return;
		}

		ASSERT_TRUE(test::ok(calibrated, error)) << "a device reporting timestamp calibration refused to calibrate";
		EXPECT_EQ(calibration.queueType, rhi::queue_type::eGraphics) << "the calibration came back describing a different queue";

		if (!is_null_backend())
		{
			EXPECT_TRUE(calibration.calibrated) << "the pair came back uncalibrated on a device that reports calibration";
			EXPECT_GT(calibration.gpuPeriodNanoseconds, 0.0f) << "a zero period makes every resolved timestamp meaningless";
		}
	}

} // namespace
