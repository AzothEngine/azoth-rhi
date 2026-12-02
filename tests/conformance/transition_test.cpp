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
#include "azoth/rhi/resources/resources.hpp"
#include "azoth/core/stl/array.hpp"

#include "conformance/matchers.hpp"
#include "conformance/recording.hpp"
#include "conformance/samples.hpp"
#include "harness/backends.hpp"

#include <gtest/gtest.h>


namespace rhi  = azo::rhi;
namespace test = azo::rhi::test;

namespace
{

	constexpr rhi::flags<rhi::resource_use> StorageRead{ rhi::resource_use::eStorageRead };
	constexpr rhi::flags<rhi::resource_use> CopyDst{ rhi::resource_use::eCopyDst };
	constexpr rhi::flags<rhi::resource_use> CopySrc{ rhi::resource_use::eCopySrc };

	class transition_test : public test::backend_test
	{
	};

	AZO_RHI_BACKEND_SUITE(transition_test);

	[[nodiscard]] rhi::buffer_handle make_buffer(rhi::device device, rhi::error & error)
	{
		return device.create_buffer(test::samples::storage_buffer(), error);
	}

	TEST_P(transition_test, LeavesTheResourceInTheStateItNames)
	{
		AZO_RHI_REQUIRE_FULL_VALIDATION();

		rhi::error error{};
		const rhi::buffer_handle buffer = make_buffer(dev(), error);
		ASSERT_TRUE(test::ok(buffer.is_valid(), error));

		{
			test::recording recording(dev());
			ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));

			EXPECT_TRUE(test::ok(recording.list().transition(buffer, StorageRead, CopyDst, error), error));

			const azo::array agreeing
			{
				rhi::buffer_barrier{
					.buffer = buffer,
					.before = { .use = CopyDst },
					.after	= { .use = CopySrc },
				},
			};

			EXPECT_TRUE(test::ok(recording.list().barriers(rhi::barrier_batch{ .buffers = agreeing }, error), error))
				<< "a barrier claiming the state transition named was refused, so transition did not record one";

			AZO_DISCARD(recording.end());
		}

		EXPECT_TRUE(test::ok(dev().destroy(buffer, {}, &error), error));
	}

	TEST_P(transition_test, IsSeenByTheStateTrackerLikeAnyOtherBarrier)
	{
		AZO_RHI_REQUIRE_FULL_VALIDATION();

		rhi::error error{};
		const rhi::buffer_handle buffer = make_buffer(dev(), error);
		ASSERT_TRUE(test::ok(buffer.is_valid(), error));

		{
			test::recording recording(dev());
			ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));

			ASSERT_TRUE(test::ok(recording.list().transition(buffer, StorageRead, CopyDst, error), error));

			const azo::array contradicting
			{
				rhi::buffer_barrier{
					.buffer = buffer,
					.before = { .use = StorageRead },
					.after	= { .use = CopySrc },
				},
			};

			rhi::error staleError{};
			EXPECT_FALSE(recording.list().barriers(rhi::barrier_batch{ .buffers = contradicting }, staleError))
				<< "a barrier claiming the state transition moved away from was accepted, so the transition went untracked";
			EXPECT_TRUE(test::error_is_populated(staleError));

			AZO_DISCARD(recording.end());
		}

		EXPECT_TRUE(test::ok(dev().destroy(buffer, {}, &error), error));
	}

	TEST_P(transition_test, CoversEveryLevelOfTheTextureAndNotJustTheFirst)
	{
		AZO_RHI_REQUIRE_FULL_VALIDATION();

		rhi::error error{};
		rhi::texture_desc desc = test::samples::color_target_2d();
		desc.mipLevels		   = 4;

		const rhi::texture_handle texture = dev().create_texture(desc, error);
		ASSERT_TRUE(test::ok(texture.is_valid(), error));

		{
			test::recording recording(dev());
			ASSERT_TRUE(test::ok(recording.is_recording(), recording.get_error()));

			ASSERT_TRUE(test::ok(recording.list().transition(texture, CopySrc, CopyDst, error), error));

			const azo::array lastLevel
			{
				rhi::texture_barrier{
					.texture = texture,
					.before	 = { .use = StorageRead },
					.after	 = { .use = CopySrc },
					.range	 = {
						.baseMip  = desc.mipLevels - 1,
						.mipCount = 1,
					},
				},
			};

			rhi::error staleError{};
			EXPECT_FALSE(recording.list().barriers(rhi::barrier_batch{ .textures = lastLevel }, staleError))
				<< "the last mip accepted a before-state contradicting the one transition named, so it was left untracked and the transition covered only mip "
				   "0";
			EXPECT_TRUE(test::error_is_populated(staleError));

			AZO_DISCARD(recording.end());
		}

		EXPECT_TRUE(test::ok(dev().destroy(texture, {}, &error), error));
	}

	TEST_P(transition_test, InheritsTheRefusalsOfTheBatchFormItRecordsThrough)
	{
		AZO_RHI_REQUIRE_FULL_VALIDATION();

		rhi::error error{};
		const rhi::texture_handle target = dev().create_texture(test::samples::color_target_2d(), error);
		ASSERT_TRUE(test::ok(target.is_valid(), error));

		const rhi::texture_view_handle view = dev().create_texture_view(target, test::samples::full_texture_view(), error);
		ASSERT_TRUE(test::ok(view.is_valid(), error));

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
				GTEST_SKIP() << "this backend refused a rendering scope: " << test::describe(error);
			}

			rhi::error scopeError{};
			EXPECT_FALSE(recording.list().transition(target, CopySrc, CopyDst, scopeError))
				<< "transition was accepted inside a rendering scope, so it is not recording through barriers";
			EXPECT_TRUE(test::error_is_populated(scopeError));

			EXPECT_TRUE(test::ok(recording.list().end_rendering(error), error));
			AZO_DISCARD(recording.end());
		}

		EXPECT_TRUE(test::ok(dev().destroy(view, {}, &error), error));
		EXPECT_TRUE(test::ok(dev().destroy(target, {}, &error), error));
	}

} // namespace
