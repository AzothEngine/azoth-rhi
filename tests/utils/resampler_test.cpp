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
#include "azoth/rhi/resources/descriptors.hpp"
#include "azoth/rhi/resources/resources.hpp"
#include "azoth/rhi/utils/resampler.hpp"
#include "azoth/core/stl/array.hpp"

#include "conformance/matchers.hpp"
#include "conformance/recording.hpp"
#include "conformance/samples.hpp"
#include "harness/backends.hpp"

#include <gtest/gtest.h>

#include <cstdint> // NOLINT

namespace rhi	= azo::rhi;
namespace utils = azo::rhi::utils;
namespace test	= azo::rhi::test;

namespace
{

	class resampler_test : public test::backend_test
	{
	};

	AZO_RHI_BACKEND_SUITE(resampler_test);

	constexpr std::uint32_t Dim = 64;

	constexpr rhi::resource_state PromisedExit
	{
		.use	= rhi::resource_use::eSampledRead,
		.stages = rhi::stage::eFragmentShading,
	};

	[[nodiscard]] rhi::texture_desc resample_target(const std::uint32_t levels) AZO_NOEXCEPT
	{
		rhi::texture_desc desc = test::samples::mipped_texture_2d(Dim, levels);
		desc.usage			   = desc.usage | rhi::texture_usage::eStorage;

		return desc;
	}

	[[nodiscard]] azo::array<rhi::texture_barrier, 1> to_uploaded(const rhi::texture_handle texture, const std::uint32_t levels)
	{
		return {
			rhi::texture_barrier{
				.texture = texture,
				.before	 = { .use = rhi::resource_use::eDiscard },
				.after	 = {
					.use	= rhi::resource_use::eCopyDst,
					.stages = rhi::stage::eCopy,
				},
				.range = {
					.baseMip  = 0,
					.mipCount = levels,
				},
			},
		};
	}

	[[nodiscard]] azo::array<rhi::texture_barrier, 1> from_promised_exit(const rhi::texture_handle texture, const std::uint32_t levels)
	{
		return {
			rhi::texture_barrier{
				.texture = texture,
				.before	 = PromisedExit,
				.after	 = {
					.use	= rhi::resource_use::eCopySrc,
					.stages = rhi::stage::eCopy,
				},
				.range = {
					.baseMip  = 0,
					.mipCount = levels,
				},
			},
		};
	}

	void expect_exit_state_holds(rhi::device device, const std::uint32_t levels)
	{
		rhi::error error{};
		rhi::descriptor_arena arena = device.create_descriptor_arena(test::samples::descriptor_arena(), error);
		if (!arena.is_valid())
		{
			GTEST_SKIP() << "this backend did not give up a descriptor arena: " << test::describe(error);
		}

		azo::rhi::result<utils::resampler> made = utils::resampler::create(device,
			utils::resampler_desc{
				.arena	   = &arena,
				.debugName = "azoth.rhi.test.resampler",
			});
		if (!made.has_value())
		{
			GTEST_SKIP() << "no resampler for this backend: " << test::describe(made.get_error());
		}

		utils::resampler & resampler = made.value();

		const rhi::texture_handle texture = device.create_texture(resample_target(levels), error);
		ASSERT_TRUE(test::ok(texture.is_valid(), error));

		{
			test::recording recording(device);
			ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));

			const azo::array uploaded = to_uploaded(texture, levels);
			ASSERT_TRUE(test::ok(recording.list().barriers(rhi::barrier_batch{ .textures = uploaded }, error), error));

			ASSERT_TRUE(test::ok(resampler.generate_mips(recording.list(), texture, error), error));

			const azo::array exit = from_promised_exit(texture, levels);
			EXPECT_TRUE(test::ok(recording.list().barriers(rhi::barrier_batch{ .textures = exit }, error), error))
				<< "the resampler did not leave every level where its documentation says it does";

			EXPECT_TRUE(test::ok(recording.end(), recording.get_error()));
		}

		AZO_DISCARD(device.destroy(texture, {}, &error));
	}

	TEST_P(resampler_test, LeavesASingleLevelTextureWhereItsContractSaysItDoes)
	{
		AZO_RHI_REQUIRE_FULL_VALIDATION();
		expect_exit_state_holds(dev(), 1);
	}

	TEST_P(resampler_test, LeavesAWholeChainWhereItsContractSaysItDoes)
	{
		AZO_RHI_REQUIRE_FULL_VALIDATION();
		expect_exit_state_holds(dev(), 4);
	}

} // namespace
